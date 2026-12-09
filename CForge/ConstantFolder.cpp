#include "ConstantFolder.h"
#include <algorithm>
#include <unordered_set>
#include "SymbolTable.h"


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
			auto lhsVal = ASTEvaluator::EvaluateExpr(node.left, constants, ctx);
			auto rhsVal = ASTEvaluator::EvaluateExpr(node.right, constants, ctx);

			if (!lhsVal && !rhsVal) return std::nullopt;

			(!lhsVal && rhsVal) ? node.right = ToNodeExpr(*rhsVal) : node.left = ToNodeExpr(*lhsVal);

		}
		else if constexpr (std::is_same_v<T, NodeExprInitList>) {
			std::vector<ConstValue> arrayVal;
			bool canFold = true;
			for (size_t i = 0; i < node.values.size(); ++i)
			{
				if (auto value = Fold(node.values[i]))
				{
					node.values[i] = ToNodeExpr(*value);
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
				node.expr = ToNodeExpr(*value);
			}

			return std::nullopt;
		}
		if (auto evalResult = ASTEvaluator::EvaluateExpr(expr, constants, ctx)) {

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
				var.initializer = analyzer->ToNodeExpr(*value);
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
				stat.expr = analyzer->ToNodeExpr(*value);
			}
			return NodeStatement{ stat };
		}
		std::optional<NodeStatement> operator()(NodeStatementReturn& _ret)
		{

			if (auto value = analyzer->Fold(_ret.expr, optimize))
			{
				_ret.expr = analyzer->ToNodeExpr(*value);
			}
			return NodeStatement{ _ret };
		}
		std::optional<NodeStatement> operator()(NodeStatementAssignment& assign)
		{
			if (auto value = analyzer->Fold(assign.expr, optimize)) {
				if (value->is_scalar())
				{
					assign.expr = analyzer->ToNodeExpr(*value);
				}
			}
			return NodeStatement{ assign };
		}

		std::optional<NodeStatement> operator()(NodeStamentSwitch& _switch) {
			if (auto value = analyzer->Fold(_switch.condition, true, ExprContext::LValue)) {
				_switch.condition = analyzer->ToNodeExpr(*value);
			}

			std::unordered_set<int64_t> seenCases;
			bool hasDefault = false;
			for (auto _case : _switch.cases) {

				if (_case.integerExpr) {
					if (auto value = analyzer->Fold(_case.integerExpr)) {
						_case.integerExpr = analyzer->ToNodeExpr(*value);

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

void ConstantFolder::AnalyzeBlock(NodeBlock& block, bool optimize)
{
	std::vector<NodeStatement*> newStatements;
	newStatements.reserve(block.statements.size());

	for (NodeStatement* stat : block.statements) {
		if (!stat) continue;

		auto updatedStat = AnalyzeStatement(*stat, optimize);

		if (updatedStat) {
			*stat = std::move(*updatedStat);
			newStatements.push_back(stat);

		}
	}

	block.statements = std::move(newStatements);
}

void ConstantFolder::AnalyzeFunction(NodeFunction& func, bool optimize)
{

	if (!func.parameters.empty()) {
		return;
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
					auto evaluated = ASTEvaluator::EvaluateExpr(node->initializer, constants);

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

NodeExpr* ConstantFolder::ToNodeExpr(const ConstValue& value)
{

	if (!value.is_scalar()) {
		ReportError("ICE: Cannot convert ConstValue to NodeExpr");
	}
	return std::visit([this](auto&& val) -> NodeExpr* {
		return _allocator->new_object<NodeExpr>(NodeExprLiteral{ val });
		}, value.get_scalar());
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
