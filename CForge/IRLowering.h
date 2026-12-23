#pragma once
#include "IRTypes.h"
#include "SymbolTable.h"


struct CondTarget {
	std::string trueLabel;
	std::string falseLabel;
};

class LabelScope {
public:
	LabelScope(std::vector<CondTarget>& stack, CondTarget target)
		: stack_(stack) {
		stack_.push_back(std::move(target));
	}
	~LabelScope() {
		if (!stack_.empty()) stack_.pop_back();
	}
	LabelScope(const LabelScope&) = delete;
	LabelScope& operator=(const LabelScope&) = delete;
private:
	std::vector<CondTarget>& stack_;
};



class IRLowering
{
public:

	IRLowering(const NodeProg& program, std::pmr::polymorphic_allocator<char>& allocator) : ast(&program), _allocator(&allocator){}


	IRProgram Lower()
	{
		IRProgram irTree;

		for (const auto& item : ast->items)
		{
			if (auto func = std::get_if<NodeFunction*>(&item.decl))
			{
				ParseFunction(irTree, *func);
			}
			else if (auto var = std::get_if<NodeStatementVar*>(&item.decl))
			{
				ParseGlobalVar(irTree, *var);
			}
		}
		return irTree;
	}


	
private:
	
	IRExpr* LowerExpr(const NodeExpr& expr, ExprContext ctx = ExprContext::RValue);

	IRExpr* EnsureAddress(IRExpr* expr) const
	{
		return _allocator->new_object<IRExpr>(IRExprAddressOf{ expr });
	}

	


	IRExpr* CastTo(IRExpr* expr, const QualifiedType& targetType)
	{
		if (!expr) return nullptr;

		if (std::holds_alternative<IRExprConst>(expr->expr)) {
			return expr;
		}
		QualifiedType srcType = expr->type;
		if (srcType == targetType)
		{
			return expr;
		}

		auto dstTemp = CreateTemp(targetType);
		Emit(IRStatementCast{ dstTemp, expr, srcType, targetType });
		return dstTemp;
	}
	void LowerStatement(NodeStatement& stat);

	void LowerInitializer(
		IRExpr* base,
		NodeExpr& initializer,
		const QualifiedType& targetType,
		size_t baseOffset);

	void LowerCondition(const NodeExpr& expr, const std::string& trueLabel, const std::string& falseLabel);

	static size_t GetArrayStride(const NodeExprArrayAccess& access, size_t dim);

	static QualifiedType SliceArrayType(QualifiedType type, size_t consumedDims);

	static IRExpr* LowerAddress(IRExpr* expr)
	{
		if (auto mem = std::get_if<IRExprMem>(&expr->expr))
		{
			return mem->address;
		}
		else if (auto add = std::get_if<IRExprAddressOf>(&expr->expr))
		{
			return add->object;
		}


		return expr;
	}





	IRExpr* GetTemp(const size_t& id, const QualifiedType& type) const
	{
		auto vreg = Register::VReg{ id };
		return _allocator->new_object<IRExpr>(IRExprTemp{ vreg }, type);
	}
	IRExpr* CreateTemp(const QualifiedType& type) const
	{
		auto vreg = Register::VReg{ValueID::Create(), type.Size()};
		return _allocator->new_object<IRExpr>(IRExprTemp{vreg}, type);
	}
	void Emit(AnyIRStatement&& statement)
	{
		statements.emplace_back(_allocator->new_object<IRStatement>(std::move(statement)));
	}
	void Emit(IRStatement* stmt)
	{
		statements.push_back(stmt);
	}

	std::string GetFreshLabel(const std::string& label)
	{
		return label + std::to_string(label_counter++);
	}

	static size_t GetID(const NodeExprIdent* ident)
	{

		if(ident)
			return ident->symbol->id;

		return 0;
	}
	IRExpr* MakeConst(const ConstValue::Scalar& value) const
	{
		return _allocator->new_object<IRExpr>(IRExprConst{ value });
	}
	void PushLoop(const std::string& start, const std::string& end) {
		continueLabels.push_back(start);
		breakLabels.push_back(end);
	}
	void PushBreak(const std::string& _break) {
		breakLabels.push_back(_break);
	}
	void PopLoop() {
		if (!continueLabels.empty()) {
			continueLabels.pop_back();
		}
		if (!breakLabels.empty()) {
			breakLabels.pop_back();
		}
	}

	static void ParseGlobalVar(IRProgram& tree, const NodeStatementVar* var)
	{
		IRGlobalVariable globalVar;
		globalVar.name = var->name;
		globalVar.type = var->type;
		globalVar.id = var->id;
		// Evaluate its compile-time initial value if present
		if (var->initializer) {
			globalVar.initial_value = var->compiled_constant;
		}
		tree.globals.push_back(std::move(globalVar));
	}
	void ParseFunction(IRProgram& tree, const NodeFunction* func);


	std::vector<std::string> breakLabels;
	std::vector<std::string> continueLabels;
	std::vector<CondTarget> conditionalLabels;
	std::string currentFunctionReturnLabel;
	const NodeProg* ast;
	std::vector<IRStatement*> statements;
	std::pmr::polymorphic_allocator<char>* _allocator;
	size_t label_counter = 0;


};