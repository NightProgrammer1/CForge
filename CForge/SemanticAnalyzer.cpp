#include "SemanticAnalyzer.h"
#include "include/fmt/format.h"
#include <algorithm>

QualifiedType SemanticAnalyzer::AnalyzeExpression(NodeExpr* expr)
{

	if (!expr) return QualifiedType{};
	struct Visitor
	{
		SemanticAnalyzer* analyzer;
		NodeExpr& expr;

		QualifiedType operator()(const NodeExprLiteral&) const {
			return expr.type;
		}
		QualifiedType operator()(NodeExprCall& call) const {
			auto funcSymbol = analyzer->symbols.LookupFunction(call.name);

			if (!funcSymbol || !funcSymbol->hasBody) {
				analyzer->ReportError("Semantic Error: Call to undeclared function '" + call.name );
			}

			if (call.args.size() != funcSymbol->paramTypes.size()) {
				analyzer->ReportError("Semantic Error: Incorrect argument count for function '" + call.name );
			}
			for (size_t i = 0; i < call.args.size(); ++i) {
				auto argType = analyzer->AnalyzeExpression(call.args[i]);
				auto expectedType = funcSymbol->paramTypes[i];
				//Decay array to pointer if the parameter is a pointer
				if (TypeInfo::IsArray(argType) && TypeInfo::IsPointer(expectedType))
				{
					argType = QualifiedType::MakePointer(argType.base_type->element);
				}
				if (!TypeInfo::SameType(argType, expectedType)) {
					analyzer->ReportError("Type Error: Argument " + std::to_string(i + 1) + ": " + TypeInfo::TypeToString(argType) + " in call to '"
						+ call.name + "' has mismatched type.");
				}
			}

			auto function = std::find_if(analyzer->ast.items.begin(), analyzer->ast.items.end(), [&](NodeTopLevel& top)
				{
					if (auto func = std::get_if<NodeFunction*>(&top.decl)) {
						if (!(*func)->body.has_value()) { return false; } return ((*func)->name == call.name) ? true : false;
					}
					return false;
				}
			);
			if (function == analyzer->ast.items.end()) { exit(EXIT_FAILURE); };


			call.func = (std::get<NodeFunction*>(function->decl));

			return funcSymbol->returnType;

		}
		QualifiedType operator()(NodeExprAssignment& assign) const
		{
			auto exprType = analyzer->AnalyzeExpression(assign.expr);
			auto targetType = analyzer->AnalyzeExpression(assign.target);
			if (!TypeInfo::SameType(exprType, targetType) || (TypeInfo::GetPointerDepth(targetType) != (TypeInfo::GetPointerDepth(exprType)))) {
				analyzer->ReportError("Type Error: Cannot convert expression of type "
					+ TypeInfo::TypeToString(exprType)
					+ " to " + TypeInfo::TypeToString(targetType) );
			}

			return assign.target->type;

		}
		QualifiedType operator()(NodeExprIdent& expr) const {
			auto symbol = analyzer->symbols.LookupVariable(expr.name);

			if (!symbol)
			{
				analyzer->ReportError("Semantic Error: Identifier '" + expr.name + "' not found");
				return QualifiedType{};
			}

			expr.symbol = symbol;
			expr.type = symbol->type;
			expr.id = symbol->id;
			expr.name = symbol->name;
			return symbol->type;
		}
		QualifiedType operator()(const NodeExprVoid&) const
		{
			return QualifiedType{};
		}

		QualifiedType operator()(const NodeExprCompare& expr) const
		{
			auto leftType = analyzer->AnalyzeExpression(expr.left);
			auto rightType = analyzer->AnalyzeExpression(expr.right);

			if (!leftType || !rightType) {
				analyzer->ReportError("Type Error: Invalid operand types in comparison.");
			}

			if (expr.op == TokenType::_and || expr.op == TokenType::_or) {
				if (!TypeInfo::IsScalar(leftType) || !TypeInfo::IsScalar(rightType)) {
					analyzer->ReportError("Type Error: Logical operators (&&, ||) require scalar operands.");
				}
			}
			else {
				// Relational / Equality comparison (<, <=, >, >=, ==, !=)
				if (leftType != rightType) {
					if (!TypeInfo::CanCompare(leftType, rightType)) {
						analyzer->ReportError("Type Error: Comparison operands must have matching types.");
					}
				}
			}

			// Comparisons and logical operations ALWAYS evaluate to Bool 
			return QualifiedType{ Type::MakeBool() };
		}
		QualifiedType operator()(NodeExprBinary& expr) const
		{
			auto leftType = analyzer->AnalyzeExpression(expr.left);
			auto rightType = analyzer->AnalyzeExpression(expr.right);

			//Handles array decay
			if (TypeInfo::IsArray(leftType))
			{
				expr.left->type = QualifiedType::MakePointer(leftType.base_type->element);
			}
			if (TypeInfo::IsArray(rightType))
			{
				expr.right->type = QualifiedType::MakePointer(rightType.base_type->element);
			}
			if (auto commonType = Type::GetCommonType(leftType.base_type, rightType.base_type))
			{
				return QualifiedType{ commonType };
			}

			analyzer->ReportError("Invalid binary type combination in binary expression: " + TypeInfo::TypeToString(leftType) + " - " + TypeInfo::TypeToString(rightType));

			return QualifiedType{};

		}
		QualifiedType operator()(NodeExprUnary& unary) const
		{
			QualifiedType child_type;
			if (unary.expr) {
				child_type = analyzer->AnalyzeExpression(unary.expr);
			}
			if (unary.op == TokenType::_sizeof) {

				if (!child_type.base_type) {
					analyzer->ReportError("invalid application of 'sizeof' to incomplete type");
				}
				else if (child_type.base_type->kind == Type::Kind::Void) {
					analyzer->ReportError("invalid application of 'sizeof' to incomplete type 'void'");

				}
				return QualifiedType{ Type::MakeInt() };
			}
			if (unary.op == TokenType::ampersand) {
				if (auto ident = std::get_if<NodeExprIdent>(&unary.expr->var)) {
					if (auto symbol = analyzer->symbols.LookupVariable(ident->name)) {
						symbol->isAddressTaken = true;
					}
				}
				auto result = TypeInfo::MakePointerType(child_type);
				return result;
			}
			else if (unary.op == TokenType::star)
			{
				if (!TypeInfo::IsPointer(child_type) && !TypeInfo::IsArray(child_type)) {
					analyzer->ReportError("Semantic Error: Cannot dereference non-pointer/non-array type!");
				}

				if (!child_type.base_type->element) {
					analyzer->ReportError("Internal Error: Pointer or Array missing element type!");
				}

				// Dereferencing yields the pointed-to/element type
				auto result_type = child_type.base_type->element;

				// it automatically decays to a pointer to its first element (int*)
				if (TypeInfo::IsArray(result_type)) {
					result_type = TypeInfo::MakePointerType(result_type.base_type->element);
				}
				//unary.expr->type = result_type;
				return result_type;
			}
			else if (unary.op == TokenType::post_increment || unary.op == TokenType::post_decrement || unary.op == TokenType::pre_increment || unary.op == TokenType::pre_decrement)
			{
				if (!TypeInfo::IsArithmetic(child_type) && !TypeInfo::IsPointer(child_type))
				{
					analyzer->ReportError("Error: Post-increment/decrement requires a numeric or pointer operand!");
				}
				if (!analyzer->IsLValue(*unary.expr))
				{
					analyzer->ReportError("Error: Expression is not assignable (must be an lvalue)!");
				}
			}
			
			
			return child_type;
		}
		QualifiedType operator()(NodeExprTernary& ternary) const {

			auto condExpr = analyzer->AnalyzeExpression(ternary.condition);

			if (!analyzer->EvaluatesToBool(condExpr)) {
				analyzer->ReportError("Type Error: Ternary condition must be boolean.");
			}

			auto leftCond = analyzer->AnalyzeExpression(ternary.left);
			auto rightCond = analyzer->AnalyzeExpression(ternary.right);

			if (auto commonType = Type::GetCommonType(leftCond.base_type, rightCond.base_type))
			{
				auto constant = leftCond.mod.is_const || rightCond.mod.is_const;
				return QualifiedType{ commonType, Modifier{ constant } };
			}
			return QualifiedType{}; 
		
		};
		QualifiedType operator()(const NodeExprInitList& list) const
		{
			if (list.values.empty()) {
				return QualifiedType{};
			}

			// baseline element type
			QualifiedType elementType = analyzer->AnalyzeExpression(list.values[0]);

			for (size_t i = 1; i < list.values.size(); i++) {
				QualifiedType nextType = analyzer->AnalyzeExpression(list.values[i]);

				// handle mixed types (e.g., int + float -> float)
				elementType = QualifiedType{ Type::GetCommonType(elementType.base_type, nextType.base_type) };

				if (!elementType.base_type) {
					analyzer->ReportError("Semantic Error: Incompatible types in initializer list.");
				}
			}


			auto arr = std::make_shared<Type>(Type::Kind::Array);
			arr->element = elementType;
			arr->array_size = list.values.size();

			return QualifiedType{ arr };
		}
		QualifiedType operator()(NodeExprArrayAccess& access) const
		{
			//  Resolve base variable type
			auto currentType = analyzer->AnalyzeExpression(access.array);

			// Validate indices and peel type layers
			for (const auto& indexExpr : access.indices) {
				// Validate index expression
				auto indexType = analyzer->AnalyzeExpression(indexExpr);
				assert(indexType.base_type && "Index expression has no type");
				if (indexType.base_type->kind != Type::Kind::Int) {
					analyzer->ReportError("Type Error: Array indices must evaluate to integer type.");
				}

				// Handle Array Decay if currentType is an array lvalue
				if (TypeInfo::IsArray(currentType)) {
					currentType = currentType.base_type->element;
				}
				// Handle Pointer Subscripting (e.g., ptr[i])
				else if (TypeInfo::IsPointer(currentType)) {
					currentType = currentType.base_type->element;
				}
				else {
					analyzer->ReportError("Type Error: Subscripted object is not an array or pointer.");
				}
			}

			return currentType;
		}

	};

	Visitor visitor{ this, *expr };
	QualifiedType calculated_type = std::visit(visitor, expr->var);
	expr->type = calculated_type;

	return calculated_type;
}

void SemanticAnalyzer::AnalyzeStatement(NodeStatement& statement)
{
	struct Visitor
	{
		SemanticAnalyzer* analyzer;
		void operator()(const NodeStatementExit& stat)
		{
			auto exitType = analyzer->AnalyzeExpression(stat.expr);
			if (*exitType.base_type != Type{ Type::Kind::Int }) {
				analyzer->ReportError("Type Error: Exit code must be an integer.");
			}
		}
		void operator()(NodeStatementVar& stat)
		{

			if (stat.initializer) {
				auto exprType = analyzer->AnalyzeExpression(stat.initializer);
				auto& declaredType = stat.type;


				if (TypeInfo::IsArray(declaredType)) {
					//exprType = TypeInfo::MakePointerType(exprType.base_type->element);
					stat.initializer->type = analyzer->EvaluateArrayVariable(stat);
					return;
				}

				if (!analyzer->IsAssignable(declaredType, *stat.initializer)) {

					analyzer->ReportError("Type Error: Cannot assign expression of type "
						+ TypeInfo::TypeToString(exprType)
						+ " to variable '" + stat.name + "'");
				}
			}
			stat.id = ValueID::Create();
			auto symbol = std::make_shared<Symbol>(stat.name, stat.type, stat.id, 0, false);
			stat.symbol = symbol;
			if (!analyzer->symbols.DeclareVariable(symbol)) {
				analyzer->ReportError("Semantic Error: Variable '" + stat.name
					+ "' already declared in this scope.");
			}


		}
		void operator()(const NodeBlock& block)
		{
			analyzer->AnalyzeBlock(block);
		}
		void operator()(const NodeStatementIf& _if)
		{
			auto condType = analyzer->AnalyzeExpression(_if.condition);
			if (!analyzer->EvaluatesToBool(condType)) {
				analyzer->ReportError("Type Error: IF condition must be boolean.");
			}

			analyzer->AnalyzeStatement(*_if.thenBody);

			if (_if.elseBody) {
				analyzer->AnalyzeStatement(*_if.elseBody);
			}
		}
		void operator()(const NodeStatementWhile& _while)
		{
			analyzer->inLoop++;
			auto exprType = analyzer->AnalyzeExpression(_while.condition);
			if (!analyzer->EvaluatesToBool(exprType)) {
				analyzer->ReportError("Type Error: IF condition must be boolean.");
			}
			analyzer->AnalyzeStatement(*_while.body);
			if (_while.update) {
				analyzer->AnalyzeExpression(_while.update);
			}

			analyzer->inLoop--;

		}

		void operator()(const NodeStatementBreak& _break)
		{
			if (analyzer->inLoop <= 0 && analyzer->inSwitch <= 0) {
				analyzer->ReportError("'break' statement not within loop or switch");
			}
		}

		void operator()(const NodeStatementContinue& _continue)
		{
			if (analyzer->inLoop <= 0) {
				analyzer->ReportError("'continue' statement not within a loop");
			}
		}
		void operator()(NodeStatementExpr& stat)
		{
			analyzer->AnalyzeExpression((stat.expr));
		}
		void operator()(NodeStatementReturn& _ret)
		{
			if (!analyzer->currentFunctionReturnType) {
				analyzer->ReportError("Semantic Error: Return statement outside of function.");
			}

			analyzer->currentFunctionHasReturn = true;
			auto expectedType = analyzer->currentFunctionReturnType;

			_ret.retType = expectedType;
			
			if (_ret.expr) {
				auto actualType = analyzer->AnalyzeExpression(_ret.expr);

				if (!actualType.base_type) {
					analyzer->ReportError("Return expression has no type");
					return;
				}


				if (*expectedType.base_type == Type{} && *actualType.base_type != Type{}) {
					analyzer->ReportError("Type Error: Cannot return a value from a void function.");
				}
				
				
				if (!analyzer->IsAssignable(actualType, *_ret.expr)) {
					analyzer->ReportError("Type Error: Function return type mismatch in '"
						+ analyzer->currentFunctionName.value_or("function") + "' : "
						+ "Expected: " + TypeInfo::TypeToString(expectedType) + " "
						+ "Got: " + TypeInfo::TypeToString(actualType));
				}
				
			}
			else {
				if (*expectedType.base_type != Type{}) {
					analyzer->ReportError("Type Error: Non-void function must return a value.");
				}
			}
		}


		void operator()(const NodeStatementAssignment& assign)
		{

			auto varType = analyzer->AnalyzeExpression(assign.target);
			if (varType.mod.is_const)
			{
				analyzer->ReportError(std::string("Type Error: Cannot assign")
					+ " to " + TypeInfo::TypeToString(varType) + "");
			}
			auto exprType = analyzer->AnalyzeExpression(assign.expr);
			if ((!TypeInfo::IsArithmetic(varType) && !TypeInfo::IsArithmetic(varType)) && (!TypeInfo::SameType(exprType, varType, false) 
				|| (TypeInfo::GetPointerDepth(varType) != (TypeInfo::GetPointerDepth(exprType))))) {
				analyzer->ReportError("Type Error: Cannot convert expression of type "
					+ TypeInfo::TypeToString(exprType)
					+ " to " + TypeInfo::TypeToString(varType) + "");
			}


			return;


		}
		void operator()(const NodeStamentSwitch& _switch) {
			analyzer->inSwitch++;

			if (_switch.condition) {
				auto condType = analyzer->AnalyzeExpression(_switch.condition);

				if (!TypeInfo::IsInteger(condType)) {
					analyzer->ReportError("Type Error: Expecting integer expression in switch");
				}

				if (!analyzer->EvaluatesToBool(condType)) {
					analyzer->ReportError("Type Error: IF condition must be boolean.");
				}
			}
			for (auto _case : _switch.cases) {

				if (_case.integerExpr) {
					auto expr = analyzer->AnalyzeExpression(_case.integerExpr);

					if (!TypeInfo::IsInteger(expr)) {
						analyzer->ReportError("Type Error:Expecting integer expression in case");
					}
				}
				for (auto stat : _case.statements) {
					analyzer->AnalyzeStatement(*stat);
				}
			}
			analyzer->inSwitch--;

		}
	};
	Visitor visitor{ this };
	std::visit(visitor, statement.stat);
}

QualifiedType SemanticAnalyzer::FlattenInitList(NodeExpr& expr, std::vector<const NodeExpr*>& out_scalars, QualifiedType arrType) {
	auto exprType = AnalyzeExpression(&expr);
	if (auto* initList = std::get_if<NodeExprInitList>(&expr.var)) {

		for (auto* child : initList->values) {
			if (child != nullptr) {
				FlattenInitList(*child, out_scalars, arrType);
			}
		}
	}
	else {
		// It's a scalar leaf expression (NodeExprIntLit, NodeExprIdent)
		if (!TypeInfo::SameType(exprType, TypeInfo::GetBaseType(arrType), false)) {
			ReportError("Type Error: Cannot assign expression of type "
				+ TypeInfo::TypeToString(exprType)
				+ " to: " + TypeInfo::TypeToString(arrType) );
		}
		out_scalars.push_back(&expr);
	}

	return exprType;
}

QualifiedType SemanticAnalyzer::EvaluateArrayVariable(NodeStatementVar& arr)
{
	std::vector<size_t> dimSizes = TypeInfo::GetArrayDimensions(arr.type);

	for (size_t i = 1; i < dimSizes.size(); ++i)
	{
		if (dimSizes[i] == 0)
		{
			ReportError("Error: Declaration of array '" + arr.name
				+ "' must have bounds for all dimensions except the first");
		}
	}

	if (arr.initializer)
	{

		// Deduce dimension[0] if omitted 
		if (!dimSizes.empty() && dimSizes[0] == 0)
		{
			size_t inferredFirstDim = 0;

			if (auto* initList = std::get_if<NodeExprInitList>(&arr.initializer->var))
			{
				inferredFirstDim = initList->values.size();
			}

			if (inferredFirstDim == 0)
			{
				ReportError("Error: Array initializer for '" + arr.name + "' cannot be empty");
			}

			dimSizes[0] = inferredFirstDim;
			arr.type = TypeInfo::SetArrayDimensionSize(arr.type, 0, inferredFirstDim);
		}
	}
	else if (!dimSizes.empty() && dimSizes[0] == 0)
	{
		ReportError("Error: Definition of array '" + arr.name + "' with missing explicit bound requires an initializer");
	}


	arr.id = ValueID::Create();

	auto symbol = std::make_shared<Symbol>(arr.name, arr.type, arr.id);

	arr.symbol = symbol;
	ValidateArrayInitializer(arr);
	symbols.DeclareVariable(symbol);


	return arr.type.base_type->element;
}

void SemanticAnalyzer::ValidateArrayInitializer(const NodeStatementVar& arr) {
	if (!arr.initializer) return;

	// Calculate overall array capacity
	std::vector<int> resolved_dims;
	size_t total_capacity = 1;
	auto dimensions = TypeInfo::GetArrayDimensions(arr.type);
	for (auto dim : dimensions) {
		resolved_dims.push_back(dim);
		total_capacity *= dim;
	}

	std::vector<const NodeExpr*> flat_scalars;
	auto list = arr.initializer;
	auto type = FlattenInitList(*list, flat_scalars, arr.type);



	if (flat_scalars.size() > total_capacity) {
		ReportError("Excess elements in array initializer: capacity is " + std::to_string(total_capacity) + ", but got " + std::to_string(flat_scalars.size()));
	}

	ValidateInitList(*list, resolved_dims, 0);


}

void SemanticAnalyzer::ValidateInitList(NodeExpr& expr, const std::vector<int>& resolved_dims, size_t depth) {

	if (auto* initList = std::get_if<NodeExprInitList>(&expr.var)) {

		if (initList->values.empty()) {
			return;
		}
		if (depth >= resolved_dims.size()) {
			ReportError("Too many levels of braces in initializer list");
		}

		size_t max_allowed_elements = resolved_dims[depth];

		if (initList->values.size() > max_allowed_elements) {
			ReportError("Too many initializers for dimension " + std::to_string(depth) +
				": expected at most " + std::to_string(max_allowed_elements) +
				", got " + std::to_string(initList->values.size()) );
		}
		else if (initList->values.size() < max_allowed_elements)
		{
			size_t missing = max_allowed_elements - initList->values.size();
			for (size_t i = 0; i < missing; i++) {
				auto val = _allocator.new_object<NodeExpr>(NodeExprLiteral{ 0 });
				initList->values.push_back(val);
			}
		}
		for (auto* child : initList->values) {
			if (child != nullptr) {
				if (std::holds_alternative<NodeExprInitList>(child->var)) {
					ValidateInitList(*child, resolved_dims, depth + 1);
				}

			}

		}
	}
}

void SemanticAnalyzer::AnalyzeFunction(NodeFunction& func)
{

	currentFunctionName = func.name;
	currentFunctionReturnType = func.retType;
	currentFunctionHasReturn = false;

	symbols.stackOffset = 0;
	symbols.EnterScope();
	for (auto& var : func.parameters)
	{
		var.id = ValueID::Create();
		if (TypeInfo::IsArray(var.type))
		{
			var.type = QualifiedType::MakePointer(var.type.base_type->element);
		}
		symbols.DeclareParameter(var.name, var.type, var.id);

	}

	AnalyzeBlock(func.body.value(), false);


	if (func.retType.base_type->kind != Type::Kind::Void && !currentFunctionHasReturn) {
		ReportError("Semantic Error: Function '" + func.name
			+ "' has non-void return type but is missing a return statement");
	}
	size_t total_bytes = symbols.stackOffset;
	if (total_bytes % 16 != 0) {
		total_bytes += (16 - (total_bytes % 16));
	}
	func.stack_size = total_bytes;
	symbols.SetFunctionHasReturn(func.name, currentFunctionHasReturn);

	symbols.ExitScope();

	currentFunctionName.reset();

}

void SemanticAnalyzer::AnalyzeBlock(const NodeBlock& block, bool createScope) {
	if (createScope) symbols.EnterScope();

	for (const auto& stat : block.statements) {
		AnalyzeStatement(*stat);
	}

	if (createScope) symbols.ExitScope();
}

void SemanticAnalyzer::AnalyzeProg(NodeProg& prog)
{


	for (const auto& item : ast.items)
	{
		if (auto func = std::get_if<NodeFunction*>(&item.decl))
		{
			ParseFunction(*func);
		}
		else if (auto var = std::get_if<NodeStatementVar*>(&item.decl))
		{
			ParseGlobalVar(*var);
		}
	}





}

void SemanticAnalyzer::ParseGlobalVar(NodeStatementVar* varDecl)
{

	if (varDecl->initializer)
	{
		auto exprType = AnalyzeExpression(varDecl->initializer);
		auto& declaredType = varDecl->type;
		if (!IsAssignable(declaredType, *varDecl->initializer)) {
			ReportError("Type Error: Cannot assign expression of type "
				+ TypeInfo::TypeToString(exprType)
				+ " to variable '" + varDecl->name + "' of type " + TypeInfo::TypeToString(declaredType));
		}
	}
	varDecl->id = ValueID::Create();

	auto symbol = std::make_shared<Symbol>(varDecl->name, varDecl->type, varDecl->id, 0, false, true);
	varDecl->symbol = symbol;
	if (!symbols.DeclareVariable(symbol)) {
		ReportError("Semantic Error: Variable '" + varDecl->name
			+ "' already declared in this scope.");
	}
}

void SemanticAnalyzer::ParseFunction(NodeFunction* func)
{
	std::vector<QualifiedType> paramTypes;
	for (const auto& param : func->parameters) {
		paramTypes.push_back(param.type);
	}

	auto existing = symbols.LookupFunction(func->name);


	if (existing.has_value()) {
		// Check for prototype mismatch
		if (!TypeInfo::SameType(existing->returnType, func->retType) || existing->paramTypes.size() != paramTypes.size())
		{
			ReportError("Error: Redeclaration of " + func->name + " with different signature!");
		}
		for (size_t i = 0; i < paramTypes.size(); i++)
		{
			auto funcParamType = paramTypes[i];
			auto existingFuncParamType = existing->paramTypes[i];
			if (!TypeInfo::SameType(existingFuncParamType, funcParamType)) {
				ReportError("Error: Redeclaration of " + func->name + " with different signature!");
			}
		}

		if (func->body.has_value() && existing->hasBody) {
			ReportError("Error: Redefinition of function " + func->name);
		}
	}

	bool hasBody = func->body.has_value();
	symbols.DeclareFunction(func->name, func->retType, paramTypes, hasBody);

	if (hasBody) {
		AnalyzeFunction(*func);
	}

}

void SemanticAnalyzer::ReportError(const std::string& error) {
	fmt::println("{}", error);
	
	_hadSemanticError = true;
}

bool SemanticAnalyzer::EvaluatesToBool(const QualifiedType& type)
{
	if (type.base_type) {
		switch (type.base_type->kind)
		{
		case Type::Kind::Pointer:
			return true;
		case Type::Kind::Int:
			return true;
		case Type::Kind::Bool:
			return true;
		default:
			return false;
		}
	}

	return false;
}

bool SemanticAnalyzer::IsLValue(const NodeExpr& expr)
{
	return std::visit(
		[this](const auto& node) -> bool {
			using T = std::decay_t<decltype(node)>;

			if constexpr (std::is_same_v<T, NodeExprIdent>) {
				return true;
			}
			else if constexpr (std::is_same_v<T, NodeExprArrayAccess>) {
				return true;
			}

			// Only Pointer Dereference (*p) produces an LValue
			else if constexpr (std::is_same_v<T, NodeExprUnary>) {
				if (node.op == TokenType::star) { // *ptr
					return true;
				}
				return false;
			}
			// Everything else (Literals, Binary Ops, Function Calls, Casts) is an RValue
			else {
				return false;
			}
		}, expr.var);
}

bool SemanticAnalyzer::IsAssignable(const QualifiedType& dest, const NodeExpr& src) {

	if (!dest.base_type) return false;
	if (TypeInfo::IsArithmetic(dest) && TypeInfo::IsArithmetic(src.type)) {
		return true;
	}
	if (TypeInfo::SameType(dest, src.type, false)) {
		return true;
	}


	// Allow any integer literal with a value of 0 (like NULL) to be assigned to ANY pointer type
	if (dest.base_type->kind == Type::Kind::Pointer) {
		if (auto intLit = std::get_if<NodeExprLiteral>(&src.var)) {

			return std::visit([](auto&& val) {
				if (val == 0) {
					return true;
				}
				return false;
				}, intLit->value);

		}
	}

	return false;
}
