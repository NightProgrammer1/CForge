#pragma once
#include "ASTTypes.h"
#include <unordered_map>
#include <memory_resource>

struct Scope
{
	std::unordered_map<size_t, ConstValue> variable;
};



class ConstantFolder
{
public:
	ConstantFolder(NodeProg& program, std::pmr::polymorphic_allocator<char>& allocator)
		: ast(&program), _allocator(&allocator) {
	}

	void FoldProgram(bool optimize)
	{
		AnalyzeProg(*ast, optimize);
	}

private:
	std::optional<ConstValue> Fold(NodeExpr* expr, bool optimize = true, ExprContext ctx = ExprContext::RValue);
	std::optional<ConstValue> EvaluateExpr(const NodeExpr* expr, ExprContext ctx = ExprContext::RValue);
	std::optional<ConstValue> EvaluateBinOp(TokenType op, const NodeExpr* lhsExpr, const NodeExpr* rhsExpr,
		const std::shared_ptr<Type>& commonType);
	std::optional<NodeStatement> AnalyzeStatement(NodeStatement& statement, bool optimize);


	void AnalyzeBlock(NodeBlock& block, bool optimize);

	void AnalyzeFunction(NodeFunction& func, bool optimize);

	void AnalyzeProg(NodeProg& prog, bool optimize);

	void EnterScope();
	void ExitScope();

	NodeExpr* ToNodeExpr(ConstValue& value, const QualifiedType& type);
	
	ConstValue* GetVariable(const size_t ID);

	size_t GetID(const NodeExpr* expr);

	bool GenerateVariable(const size_t& ID, ConstValue&& value);

	bool GenerateVariable(const size_t& ID, const ConstValue& value);
	
	void SetVariableValue(const size_t& ID, ConstValue&& value);

	void InvalidateVariable(const size_t& ID);

	void ReportError(const std::string& error);
	
	std::unordered_map<size_t, ConstValue> _allEnvVariables;
	std::vector<Scope> constants;
	NodeProg* ast;
	std::pmr::polymorphic_allocator<char>* _allocator;
	std::optional<int> _lastReturnValue;


};