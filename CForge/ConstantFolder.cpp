#include "ConstantFolder.h"
#include <algorithm>
#include <unordered_set>
#include "SymbolTable.h"
#include <cassert>


std::optional<ConstValue> ConstantFolder::EvaluateExpr(const NodeExpr* expr, ExprContext ctx) {
	if (!expr) return std::nullopt;

	struct Visitor {
		ConstantFolder* folder;
		ExprContext ctx;
		const NodeExpr* expr;

		std::optional<ConstValue> operator()(const NodeExprLiteral& lit) {
			ConstValue::Scalar scalarVal = std::visit([](auto&& val) -> ConstValue::Scalar {
				return val;
				}, lit.value);
			return ConstValue{ scalarVal };
		}

		std::optional<ConstValue> operator()(const NodeExprVoid&) {
			return std::nullopt;
		}

		std::optional<ConstValue> operator()(const NodeExprIdent& var) {
			if (!var.type.mod.is_const || TypeInfo::IsPointer(var.type)) {
				return std::nullopt;
			}
			if (auto value = folder->GetVariable(var.id)) {
				return *value;
			}
			return std::nullopt;
		}

		std::optional<ConstValue> operator()(const NodeExprBinary& bin) {
			return folder->EvaluateBinOp(bin.op, bin.left, bin.right, expr->type.base_type);
		}

		std::optional<ConstValue> operator()(const NodeExprCompare& bin) {
			return folder->EvaluateBinOp(bin.op, bin.left, bin.right, expr->type.base_type);
		}

		std::optional<ConstValue> operator()(const NodeExprUnary& un) {
			if (un.op == TokenType::_sizeof) {
				return ConstValue{ un.expr->type.Size() };
			}

			if (un.op == TokenType::ampersand) {
				if (auto var = std::get_if<NodeExprIdent>(&un.expr->var)) {
					return ConstValue{ ConstValue::Pointer{ var->id } };
				}
				return folder->EvaluateExpr(un.expr, ExprContext::LValue);
			}

			if (un.op == TokenType::star) {
				auto ptrVal = folder->EvaluateExpr(un.expr);
				if (ctx == ExprContext::LValue) {
					return ptrVal;
				}
				if (ptrVal && ptrVal->is_pointer()) {
					const auto* ptr = ptrVal->get_pointer();
					if (auto arrayVal = folder->GetVariable(ptr->variable_id)) {
						std::vector<size_t> finalIndices = ptr->indices;
						if (finalIndices.empty()) {
							finalIndices.push_back(ptr->element_offset);
						}
						else {
							finalIndices.back() += ptr->element_offset;
						}
						if (auto value = ConstValue::get_value_from_array(&*arrayVal, finalIndices)) {
							return *value;
						}
					}
				}
				return std::nullopt;
			}

			if (auto* ident = std::get_if<NodeExprIdent>(&un.expr->var)) {
				auto var = folder->GetVariable(ident->id);
				if (!var) return std::nullopt;

				ConstValue originalVal = *var;
				return std::visit([this, var, un](auto val) -> std::optional<ConstValue> {
					using T = decltype(val);
					if constexpr (std::is_same_v<T, bool>) {
						if (un.op == TokenType::_not) {
							return ConstValue{ ConstValue::Scalar{ !val } };
						}
						return std::nullopt;
					}
					else {
						T mutatedVal = val;
						T resultVal = val;
						switch (un.op) {
						case TokenType::pre_increment:
							resultVal = ++mutatedVal;
							*var = ConstValue{ ConstValue::Scalar{ mutatedVal } };
							return ConstValue{ ConstValue::Scalar{ resultVal } };
						case TokenType::post_increment:
							resultVal = mutatedVal++;
							*var = ConstValue{ ConstValue::Scalar{ mutatedVal } };
							return ConstValue{ ConstValue::Scalar{ resultVal } };
						case TokenType::pre_decrement:
							resultVal = --mutatedVal;
							*var = ConstValue{ ConstValue::Scalar{ mutatedVal } };
							return ConstValue{ ConstValue::Scalar{ resultVal } };
						case TokenType::post_decrement:
							resultVal = mutatedVal--;
							*var = ConstValue{ ConstValue::Scalar{ mutatedVal } };
							return ConstValue{ ConstValue::Scalar{ resultVal } };
						case TokenType::_not:
							return ConstValue{ ConstValue::Scalar{ !val } };
						case TokenType::negate:
							return ConstValue{ ConstValue::Scalar{ -val } };
						default:
							return std::nullopt;
						}
					}
				}, originalVal.get_scalar());
			}

			auto val = folder->EvaluateExpr(un.expr);
			if (!val || !val->is_scalar()) return std::nullopt;
			return std::visit([un](auto val) -> std::optional<ConstValue> {
				using T = decltype(val);
				switch (un.op) {
				case TokenType::_not:
					return ConstValue{ ConstValue::Scalar{ !val } };
				case TokenType::negate:
					if constexpr (std::is_same_v<T, bool>) {
						return std::nullopt;
					}
					else {
						return ConstValue{ ConstValue::Scalar{ -val } };
					}
				default:
					return std::nullopt;
				}
			}, val->get_scalar());
		}

		std::optional<ConstValue> operator()(const NodeMemberAccess& access) {
			if (access.isArrow || !access.resolvedField) return std::nullopt;
			auto baseVal = folder->EvaluateExpr(access.base, ctx);
			if (!baseVal || !baseVal->is_array()) return std::nullopt;
			auto elements = baseVal->get_array();
			size_t idx = access.resolvedField->fieldIndex;
			if (idx >= elements->size()) return std::nullopt;
			return (*elements)[idx];
		}

		std::optional<ConstValue> operator()(const NodeExprTernary&) {
			return std::nullopt;
		}

		std::optional<ConstValue> operator()(const NodeExprCall& call) {
			assert(call.func->body && "Function has no body");
			folder->EnterScope();
			for (size_t i = 0; i < call.func->parameters.size(); ++i) {
				if (i >= call.args.size()) {
					folder->ExitScope();
					return std::nullopt;
				}
				if (auto foldedArg = folder->EvaluateExpr(call.args[i])) {
					if (!folder->GenerateVariable(call.func->parameters[i].id, std::move(*foldedArg))) {
						folder->ExitScope();
						return std::nullopt;
					}
				}
				else {
					folder->ExitScope();
					return std::nullopt;
				}
			}
			folder->ExitScope();
			return std::nullopt;
		}

		std::optional<ConstValue> operator()(const NodeExprAssignment& assign) {
			auto val = folder->EvaluateExpr(assign.expr);
			if (!val) return std::nullopt;
			auto id = folder->GetID(assign.target);
			if (id == ValueID::INVALID_ID) return std::nullopt;
			folder->SetVariableValue(id, std::move(*val));
			return val;
		}

		std::optional<ConstValue> operator()(const NodeExprInitList& assign) {
			std::vector<ConstValue> arrayVal;
			for (auto value : assign.values) {
				if (auto val = folder->EvaluateExpr(value)) {
					arrayVal.push_back(std::move(*val));
				}
				else {
					return std::nullopt;
				}
			}
			return ConstValue{ arrayVal };
		}

		std::optional<ConstValue> operator()(const NodeExprArrayAccess& access) {
			size_t arrayId = folder->GetID(access.array);
			std::vector<size_t> indices;
			for (auto* idxExpr : access.indices) {
				if (auto val = folder->EvaluateExpr(idxExpr)) {
					if (auto* scalar = std::get_if<int>(&val->get_scalar())) {
						indices.push_back(*scalar);
					}
				}
				else {
					return std::nullopt;
				}
			}

			if (ctx == ExprContext::LValue) {
				return ConstValue{ ConstValue::Pointer{ arrayId, std::move(indices) } };
			}
			if (auto val = folder->GetVariable(arrayId)) {
				if (val->is_array()) {
					if (auto* result = ConstValue::get_value_from_array(&*val, indices)) {
						return *result;
					}
				}
			}
			return std::nullopt;
		}
	};

	return std::visit(Visitor{ this, ctx, expr }, expr->var);
}

std::optional<ConstValue> ConstantFolder::EvaluateBinOp(TokenType op, const NodeExpr* lhsExpr,
	const NodeExpr* rhsExpr, const std::shared_ptr<Type>& commonType) {
	auto lhsVal = EvaluateExpr(lhsExpr);
	auto rhsVal = EvaluateExpr(rhsExpr);
	if (!lhsVal || !rhsVal || !lhsVal->is_scalar() || !rhsVal->is_scalar()) return std::nullopt;
	if (!commonType) return std::nullopt;

	ConstValue::Scalar lPromoted = ConstValue::cast_to_type(lhsVal->get_scalar(), commonType);
	ConstValue::Scalar rPromoted = ConstValue::cast_to_type(rhsVal->get_scalar(), commonType);

	return std::visit([op](auto&& l, auto&& r) -> std::optional<ConstValue> {
		using CommonPrimitive = std::decay_t<decltype(l)>;
		if constexpr (!std::is_same_v<CommonPrimitive, std::decay_t<decltype(r)>>) {
			return std::nullopt;
		}
		else {
			switch (op) {
			case TokenType::plus:
				return ConstValue{ ConstValue::Scalar{ static_cast<CommonPrimitive>(l + r) } };
			case TokenType::sub:
				return ConstValue{ ConstValue::Scalar{ static_cast<CommonPrimitive>(l - r) } };
			case TokenType::star:
				return ConstValue{ ConstValue::Scalar{ static_cast<CommonPrimitive>(l * r) } };
			case TokenType::div:
				if (r == 0) return std::nullopt;
				return ConstValue{ ConstValue::Scalar{ static_cast<CommonPrimitive>(l / r) } };
			case TokenType::less:
				return ConstValue{ ConstValue::Scalar{ l < r } };
			case TokenType::less_equal:
				return ConstValue{ ConstValue::Scalar{ l <= r } };
			case TokenType::greater:
				return ConstValue{ ConstValue::Scalar{ l > r } };
			case TokenType::greater_equal:
				return ConstValue{ ConstValue::Scalar{ l >= r } };
			case TokenType::equal_equal:
				return ConstValue{ ConstValue::Scalar{ l == r } };
			case TokenType::not_equal:
				return ConstValue{ ConstValue::Scalar{ l != r } };
			case TokenType::_and:
				return ConstValue{ ConstValue::Scalar{ static_cast<bool>(l && r) } };
			default:
				return std::nullopt;
			}
		}
	}, lPromoted, rPromoted);
}

std::optional<ConstValue> ConstantFolder::Fold(NodeExpr* expr, bool optimize, ExprContext ctx) {
	if (!expr) return std::nullopt;



	return std::visit([&](auto& node) -> std::optional<ConstValue> {
		using T = std::decay_t<decltype(node)>;
		
		if (!optimize) {
			if constexpr (std::is_same_v<T, NodeExprUnary>) {
				if (node.op == TokenType::_sizeof) {
					return ConstValue{ node.expr->type.Size() };
				}
			}

			return std::nullopt;
		}
		if constexpr (std::is_same_v<T, NodeExprBinary> || std::is_same_v<T, NodeExprCompare>)
		{
			auto lhsVal = EvaluateExpr(node.left, ctx);
			auto rhsVal = EvaluateExpr(node.right, ctx);

			if (!lhsVal && !rhsVal) return std::nullopt;

			(!lhsVal && rhsVal) ? node.right = ToNodeExpr(*rhsVal, node.right->type) : node.left = ToNodeExpr(*lhsVal, node.left->type);

		}
		else if constexpr (std::is_same_v<T, NodeExprInitList>) {
			std::vector<ConstValue> arrayVal;
			bool canFold = true;
			for (size_t i = 0; i < node.values.size(); ++i)
			{
				if (auto value = Fold(node.values[i]))
				{
					node.values[i] = ToNodeExpr(*value, node.values[i]->type);
					arrayVal.push_back(*value);
				}
				else { canFold = false; }
			}
			if (canFold) {
				return arrayVal;
			}
			return std::nullopt;
		}
		else if constexpr (std::is_same_v<T, NodeExprAssignment>) {
			if (auto value = Fold(node.expr)) {
				node.expr = ToNodeExpr(*value, expr->type);
			}

			return std::nullopt;
		}
		if (auto evalResult = EvaluateExpr(expr, ctx)) {

			return evalResult;
		}
		return std::nullopt;

		}, expr->var);

}

std::optional<NodeStatement> ConstantFolder::AnalyzeStatement(NodeStatement& statement, bool optimize)
{
	struct Visitor
	{
		ConstantFolder* analyzer;
		bool optimize = true;
		std::optional<NodeStatement> operator()(NodeStatementExit& stat)
		{
			return NodeStatement{ stat };
		}
		std::optional<NodeStatement> operator()(NodeStatementVar& var)
		{

			auto baseType = TypeInfo::GetBaseType(var.type);
			auto value = analyzer->Fold(var.initializer, optimize);

			if (value && value->is_scalar())
			{
				var.initializer = analyzer->ToNodeExpr(*value, var.initializer->type);
			}
			if (!baseType.mod.is_const || var.symbol->isAddressTaken) { return NodeStatement{ var }; }
			if (!var.initializer) {

				auto dims = TypeInfo::GetArrayDimensions(var.type);
				ConstValue defaultValue = !dims.empty()
					? ConstValue::create_array(dims)
					: ConstValue{};

				if (!analyzer->GenerateVariable(var.id, std::move(defaultValue))) {
					analyzer->ReportError("ConstFolder: Failed to generate const value for variable: " + var.name);
					return NodeStatement{ var };
				}
				return std::nullopt;
			}
			if (value)
			{
				if (analyzer->GenerateVariable(var.id, std::move(*value))) {
				}
			}
			return NodeStatement{ var };
		}
		std::optional<NodeStatement> operator()(NodeBlock& block)
		{
			analyzer->EnterScope();
			analyzer->AnalyzeBlock(block, optimize);
			analyzer->ExitScope();
			return NodeStatement{ block };
		}
		std::optional<NodeStatement> operator()(NodeStatementIf& _if)
		{
			if (auto value = analyzer->Fold(_if.condition, optimize)) {
				bool is_true = false;
				std::visit([&is_true, this](auto&& arg) {
					using T = std::decay_t<decltype(arg)>;

					if constexpr (std::is_same_v<T, ConstValue::Scalar>) {
						is_true = std::visit([](auto&& s) -> bool {
							return s != 0;
							}, arg);
					}
					else if constexpr (std::is_same_v<T, std::vector<ConstValue>>) {
						is_true = true;
					}
					else if constexpr (std::is_same_v<T, ConstValue::Pointer>) {
						is_true = (analyzer->GetVariable(arg.variable_id) != nullptr);
					}
					}, value->data);


				if (is_true) {
					return analyzer->AnalyzeStatement(*_if.thenBody, optimize);
				}
				if (_if.elseBody) {
					return analyzer->AnalyzeStatement(*_if.elseBody, optimize);
				}
				return std::nullopt; // Eliminate the entire if statement (DCE)

			}

			// Dynamic condition: analyze branches normally without flattening
			if (_if.thenBody) {
				if (auto analyzedThen = analyzer->AnalyzeStatement(*_if.thenBody, optimize)) {
					*_if.thenBody = *analyzedThen;
				}
			}

			if (_if.elseBody) {
				if (auto analyzedElse = analyzer->AnalyzeStatement(*_if.elseBody, optimize)) {
					*_if.elseBody = *analyzedElse;
				}
			}
			return NodeStatement{ _if };
		}
		std::optional<NodeStatement> operator()(NodeStatementWhile& _while)
		{
			auto condVal = analyzer->Fold(_while.condition, optimize);
			if (!condVal) { analyzer->AnalyzeStatement(*_while.body, optimize); return NodeStatement{ _while }; };

			bool is_true = false;
			std::visit([&is_true, this](auto&& arg) {
				using T = std::decay_t<decltype(arg)>;

				if constexpr (std::is_same_v<T, ConstValue::Scalar>) {
					is_true = std::visit([](auto&& s) -> bool {
						return s != 0;
						}, arg);
				}
				else if constexpr (std::is_same_v<T, std::vector<ConstValue>>) {
					is_true = true;
				}
				else if constexpr (std::is_same_v<T, ConstValue::Pointer>) {
					is_true = (analyzer->GetVariable(arg.variable_id) != nullptr);
				}
				}, condVal->data);
			if (!is_true) { return std::nullopt; }

			analyzer->AnalyzeStatement(*_while.body, optimize);
			if (_while.update) {
				analyzer->Fold(_while.update);
			}
			return NodeStatement{ _while };
		}

		std::optional<NodeStatement> operator()(NodeStatementBreak& _break)
		{
			return NodeStatement{ _break };
		}
		std::optional<NodeStatement> operator()(NodeStatementContinue& _continue)
		{
			return NodeStatement{ _continue };
		}
		std::optional<NodeStatement> operator()(NodeStatementExpr& stat)
		{

			if (auto value = analyzer->Fold(stat.expr, optimize))
			{
				stat.expr = analyzer->ToNodeExpr(*value, stat.expr->type);
			}
			return NodeStatement{ stat };
		}
		std::optional<NodeStatement> operator()(NodeStatementReturn& _ret)
		{

			if (auto value = analyzer->Fold(_ret.expr, optimize))
			{
				_ret.expr = analyzer->ToNodeExpr(*value, _ret.retType);
			}
			return NodeStatement{ _ret };
		}
		std::optional<NodeStatement> operator()(NodeStatementAssignment& assign)
		{
			if (auto value = analyzer->Fold(assign.expr, optimize)) {
				if (value->is_scalar())
				{
					assign.expr = analyzer->ToNodeExpr(*value, assign.target->type);
				}
			}
			return NodeStatement{ assign };
		}

		std::optional<NodeStatement> operator()(NodeStamentSwitch& _switch) {
			if (auto value = analyzer->Fold(_switch.condition, true, ExprContext::LValue)) {
				_switch.condition = analyzer->ToNodeExpr(*value, _switch.condition->type);
			}

			std::unordered_set<int64_t> seenCases;
			bool hasDefault = false;
			for (auto _case : _switch.cases) {

				if (_case.integerExpr) {
					if (auto value = analyzer->Fold(_case.integerExpr)) {
						_case.integerExpr = analyzer->ToNodeExpr(*value, _case.integerExpr->type);

						assert(value->is_scalar() && "Value is not scalar");
						auto [it, inserted] = std::visit([&seenCases](auto& val) { return seenCases.insert(val); }, value->get_scalar());

						if (!inserted) {
							analyzer->ReportError("Duplicate case value in switch statement");
						}
					}
					else
					{
						analyzer->ReportError("Expecting constant integer expression in case");
					}
				}
				else
				{
					if (hasDefault) { analyzer->ReportError("More than one default case in switch statement"); }
					hasDefault = true;
				}
				for (auto stat : _case.statements) {
					analyzer->AnalyzeStatement(*stat, optimize);
				}
			}

			return NodeStatement{ _switch };
		}
	};

	Visitor visitor{ this, optimize };
	return std::visit(visitor, statement.stat);
}

void ConstantFolder::AnalyzeBlock(NodeBlock& block, bool optimize) {
	for (auto& entry : block.statements) {
		auto* stmtPtr = std::get_if<NodeStatement*>(&entry);
		if (!stmtPtr || !*stmtPtr) continue;

		std::optional<NodeStatement> updated = AnalyzeStatement(**stmtPtr, optimize);
		if (!updated) {
			*stmtPtr = nullptr;
		}
		else
		{
			**stmtPtr = std::move(*updated);
		}
	}
}

void ConstantFolder::AnalyzeFunction(NodeFunction& func, bool optimize)
{

	if (!func.parameters.empty()) {
		//return;
	}
	EnterScope();
	AnalyzeBlock(func.body.value(), optimize);
	ExitScope();
}

void ConstantFolder::AnalyzeProg(NodeProg& prog, bool optimize)
{
	EnterScope();
	for (auto& stat : prog.items) {

		std::visit([&](auto* node) {
			using T = std::decay_t<decltype(*node)>;

			if constexpr (std::is_same_v<T, NodeFunction>) {
				AnalyzeFunction(*node, optimize);
			}
			else if constexpr (std::is_same_v<T, NodeStatementVar>) {
				if (node->initializer) {
					auto evaluated = EvaluateExpr(node->initializer);

					if (!evaluated) {
						ReportError("Error: Global variable '" + node->name
							+ "' initializer must be a compile-time constant.\n");
					}

					node->compiled_constant = *evaluated;
					GenerateVariable(node->id, *evaluated);
				}
				else {
					node->compiled_constant = ConstValue{ 0 };
				}
			}

			}, stat.decl);

	}




	ExitScope();
}

void ConstantFolder::EnterScope() { constants.emplace_back(); }

void ConstantFolder::ExitScope() { constants.pop_back(); }

NodeExpr* ConstantFolder::ToNodeExpr(ConstValue& value, const QualifiedType& type)
{
	if (value.is_scalar()) {
		return std::visit([&](auto&& val) -> NodeExpr* {
			return _allocator->new_object<NodeExpr>(NodeExprLiteral{ val }, type);
			}, value.get_scalar());
	}

	
	auto* arr = value.get_array(); // or value.get_array()
	if (!arr || !type.base_type) {
		ReportError("ICE: Cannot convert ConstValue to NodeExpr");
		return nullptr;
	}

	NodeExprInitList initList;
	initList.values.reserve(arr->size());

	// Struct initializer list: map each slot to its corresponding StructField type
	if (TypeInfo::IsStruct(type)) {
		const NodeStruct* structDecl = type.base_type->struct_decl;
		if (!structDecl || structDecl->fields.size() != arr->size()) {
			ReportError("ICE: Struct ConstArray size mismatch during ToNodeExpr");
			return nullptr;
		}

		for (size_t i = 0; i < arr->size(); ++i) {
			const QualifiedType& fieldType = structDecl->fields[i].type;
			NodeExpr* elemExpr = ToNodeExpr((*arr)[i], fieldType);
			if (!elemExpr) {
				return nullptr;
			}
			initList.values.push_back(elemExpr);
		}

		return _allocator->new_object<NodeExpr>(std::move(initList), type);
	}

	// Array initializer list: all slots share the element type
	if (TypeInfo::IsArray(type)) {
		const QualifiedType& elemType = type.base_type->element;
		for (ConstValue& elem : *arr) {
			NodeExpr* elemExpr = ToNodeExpr(elem, elemType);
			if (!elemExpr) {
				return nullptr;
			}
			initList.values.push_back(elemExpr);
		}

		return _allocator->new_object<NodeExpr>(std::move(initList), type);
	}

	ReportError("ICE: Unexpected aggregate ConstValue for non-aggregate type");
	return nullptr;
}

ConstValue* ConstantFolder::GetVariable(const size_t ID)
{
	auto find = std::find_if(
		constants.rbegin(), constants.rend(),
		[&](const Scope& s) {
			return s.variable.contains(ID);
		}
	);
	if (find != constants.rend())
	{
		return &find->variable.at(ID);
	}
	return nullptr;
}

size_t ConstantFolder::GetID(const NodeExpr* expr)
{
	if (auto* identifier = std::get_if<NodeExprIdent>(&expr->var))
	{
		return identifier->id;
	}
	else if (auto* access = std::get_if<NodeExprArrayAccess>(&expr->var))
	{
		return GetID(access->array);
	}

	return ValueID::INVALID_ID;
}

bool ConstantFolder::GenerateVariable(const size_t& ID, ConstValue&& value)
{
	if (ID == ValueID::INVALID_ID) return false;
	else if (constants.empty()) { constants.emplace_back(); }
	constants.back().variable[ID] = std::move(value);


	return true;

}

bool ConstantFolder::GenerateVariable(const size_t& ID, const ConstValue& value)
{
	if (ID == ValueID::INVALID_ID) return false;
	else if (constants.empty()) { constants.emplace_back(); }
	constants.back().variable[ID] = value;

	return true;

}

void ConstantFolder::SetVariableValue(const size_t& ID, ConstValue&& value)
{
	if (ID == ValueID::INVALID_ID) return;

	auto find = std::find_if(
		constants.rbegin(), constants.rend(),
		[&](const Scope& s) {
			return s.variable.contains(ID);
		}
	);
	if (find != constants.rend())
	{
		find->variable.at(ID) = std::move(value);
	}
}

void ConstantFolder::InvalidateVariable(const size_t& ID)
{

	if (ID == ValueID::INVALID_ID) return;
	auto find = std::find_if(
		constants.rbegin(), constants.rend(),
		[&](const Scope& s) {
			return s.variable.contains(ID);
		}
	);

	if (find != constants.rend())
	{
		find->variable.erase(ID);
	}
}

void ConstantFolder::ReportError(const std::string& error) {
	std::cerr << error << std::endl;
	exit(EXIT_FAILURE);
}
