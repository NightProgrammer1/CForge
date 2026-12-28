#pragma once
#include "types.h"
#include "SymbolTable.h"
#include "ASTTypes.h"
#include <memory_resource>


class SemanticAnalyzer
{
public:
	SemanticAnalyzer(NodeProg& program, std::pmr::polymorphic_allocator<char>& allocator) : ast(program), _allocator(allocator) {}
	// Returns true if succefully parsed without semantic errors
	bool Analyze()
	{

		symbols.EnterScope(); // Global scope
		AnalyzeProg(ast);
		symbols.ExitScope();

		return !_hadSemanticError;
	}
private:

	QualifiedType AnalyzeExpression(NodeExpr* expr);


	
	void AnalyzeStatement(NodeStatement& statement);


	QualifiedType FlattenInitList(NodeExpr& expr, std::vector<const NodeExpr*>& out_scalars, QualifiedType arrType);
    QualifiedType AnalyzeInitList(
        const NodeExprInitList& list,
        const QualifiedType& targetType);

	void AnalyzeInitValue(NodeExpr& expr, const QualifiedType& expectedType);
	QualifiedType EvaluateArrayVariable(NodeStatementVar& arr);
	void AnalyzeStructVariable(const NodeStatementVar& _struct);
	void ValidateArrayInitializer( const NodeStatementVar& arr );
	void ValidateInitList(
		NodeExpr& expr,
		const std::vector<int>& resolved_dims,
		size_t depth
	);
	void AnalyzeFunction(NodeFunction& func);
	void AnalyzeBlock(const NodeBlock& block, bool createScope = true);
	void AnalyzeProg(NodeProg& prog);

	
	
	void ParseGlobalVar(NodeStatementVar* varDecl);
	void ParseFunction(NodeFunction* func);
	void LayoutStruct(NodeStruct* structNode);
	void ReportError(const std::string& error);


	bool EvaluatesToBool(const QualifiedType& type);
	bool IsLValue(const NodeExpr& expr);
	bool IsAssignable(const QualifiedType& dest, NodeExpr& src);
	bool IsAssignable(const QualifiedType& destType, const QualifiedType& srcType);

	static QualifiedType SliceArrayType(QualifiedType type, size_t consumedDims)
	{
		while (consumedDims > 0 && TypeInfo::IsArray(type)) {
			if (!type.base_type || !type.base_type->element) {
				break;
			}
			type = type.base_type->element;
			--consumedDims;
		}
		return type;
	}

	SymbolTable symbols;
	std::optional<std::string> currentFunctionName;
	QualifiedType currentFunctionReturnType;
	NodeProg& ast;
	size_t inLoop = 0;
	size_t inSwitch = 0;
	std::pmr::polymorphic_allocator<char>& _allocator;
	bool currentFunctionHasReturn = false;
	bool _hadSemanticError = false;
};