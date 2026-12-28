#include "IRLowering.h"

namespace {
	constexpr bool IsValidSibScale(size_t stride) noexcept
	{
		return stride == 1 || stride == 2 || stride == 4 || stride == 8;
	}

	bool TryExtractConstOffset(const IRExpr* expr, int64_t& out) noexcept
	{
		if (!expr) return false;
		if (const auto* c = std::get_if<IRExprConst>(&expr->expr))
		{
			out = std::visit([](auto&& v) -> int64_t {
				if constexpr (std::is_floating_point_v<std::decay_t<decltype(v)>>)
				{
					return 0;
				}
				else
				{
					return static_cast<int64_t>(v);
				}
				}, c->data);
			return true;
		}
		return false;
	}
}
IRExpr* IRLowering::LowerExpr(const NodeExpr& expr, ExprContext ctx)
{

		
	struct Visitor
	{
		IRLowering* irLowering;
		const NodeExpr& expr;
		ExprContext ctx;

		IRExpr* operator()(const NodeExprLiteral& lit)
		{
			ConstValue::Scalar scalarVal = std::visit([](auto&& val) -> ConstValue::Scalar {
				return val; 
			}, lit.value);

			return irLowering->_allocator->new_object<IRExpr>(IRExprConst{ scalarVal }, expr.type);
		}

		IRExpr* operator()(const NodeExprIdent& ident)
		{
			const QualifiedType& type = ident.type;


			
			if (ident.symbol->isGlobal)
			{
				auto globalRef = irLowering->_allocator->new_object<IRExpr>(
					IRAddress{ident.symbol->name},
					type);
				return irLowering->EnsureAddress((globalRef));

			}

			if (ident.symbol->stackOffset == 0)
			{
				return irLowering->GetTemp(ident.id, type);
			}

			Register::StackObject object;
			object.id = ident.id;
			object.size = type.Size();
			object.alignment = TypeInfo::GetTypeAlignment(type);
			object.offset = ident.symbol->stackOffset;

			auto addr = irLowering->_allocator->new_object<IRExpr>(
				IRAddress{ object },
				type);

			

			return irLowering->EnsureAddress((addr));
		}
		IRExpr* operator()(const NodeExprVoid&)
		{

			return nullptr;
		}
		IRExpr* operator()(const NodeExprBinary& binary)
		{
				
			auto left = irLowering->LowerExpr(*binary.left);
			auto right = irLowering->LowerExpr(*binary.right);

			auto leftInfo = binary.left->type;
			auto rightInfo = binary.right->type;

			bool leftPointer = TypeInfo::IsPointer(leftInfo);
			bool rightPointer = TypeInfo::IsPointer(rightInfo);

			if (binary.op == TokenType::plus)
			{
				if (leftPointer && !rightPointer)
				{
					if (auto baseType = leftInfo.base_type->element)
					{
						auto elemSize = static_cast<int>(TypeInfo::GetTypeSize(baseType));
						auto sizeExpr = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ elemSize });
						right = irLowering->_allocator->new_object<IRExpr>(IRExprBinop{ BinaryOp::Mul, right, sizeExpr }, expr.type);
					}
				}
				else if (!leftPointer && rightPointer)
				{
					if (auto baseType = rightInfo.base_type->element)
					{
						auto elemSize = static_cast<int>(TypeInfo::GetTypeSize(baseType));
						auto sizeExpr = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ elemSize });
						left = irLowering->_allocator->new_object<IRExpr>(IRExprBinop{ BinaryOp::Mul, left, sizeExpr }, expr.type);
					}
				}

			}
			else if (binary.op == TokenType::sub)
			{
				if (leftPointer && !rightPointer) {
					if (auto baseType = leftInfo.base_type->element)
					{
						auto elemSize = static_cast<int>(TypeInfo::GetTypeSize(baseType));
						auto sizeExpr = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ elemSize });
						right = irLowering->_allocator->new_object<IRExpr>(IRExprBinop{ BinaryOp::Mul, right, sizeExpr }, expr.type);
					}
				}
				else if (leftPointer && rightPointer)
				{
					// Emit (left - right) / sizeof(*left)
					auto diff = irLowering->_allocator->new_object<IRExpr>(IRExprBinop{ BinaryOp::Sub, left, right }, expr.type);
					if (auto baseType = TypeInfo::GetBaseType(leftInfo))
					{
						int elemSize = static_cast<int>(TypeInfo::GetTypeSize(leftInfo.base_type->element));
						auto sizeExpr = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ elemSize });
						return irLowering->_allocator->new_object<IRExpr>(IRExprBinop{ BinaryOp::Div, diff, sizeExpr }, expr.type);
					}
				}
			}
				

			return irLowering->_allocator->new_object<IRExpr>(IRExprBinop{ TokenToBinaryOp(binary.op), left, right }, expr.type);
		}
		IRExpr* operator()(const NodeExprCompare& comp)
		{

			if (comp.op == TokenType::_or)
			{
				auto result = irLowering->_allocator->new_object<IRExpr>(
					IRExprTemp{ ValueID::Create() }, expr.type
				);
				std::string labelTrue = irLowering->GetFreshLabel("L_or_true_");
				std::string labelFalse = irLowering->GetFreshLabel("L_or_false_");
				std::string labelEnd = irLowering->GetFreshLabel("L_or_end_");

				// 1. Evaluate left; if non-zero, short-circuit to true
				auto left = irLowering->LowerExpr(*comp.left);
				irLowering->Emit(IRStatementCJump{ /* cond != 0 -> labelTrue, or branch helper */ left, labelTrue });

				// 2. Evaluate right; if non-zero -> true, else -> false
				auto right = irLowering->LowerExpr(*comp.right);
				irLowering->Emit(IRStatementCJump{ right, labelTrue });
				irLowering->Emit(IRStatementJump{ labelFalse });

				// 3. Materialize boolean 1 / 0
				irLowering->Emit(IRStatementLabel{ labelTrue });
				irLowering->Emit(IRStatementMove{ result, irLowering->MakeConst(1) });
				irLowering->Emit(IRStatementJump{ labelEnd });

				irLowering->Emit(IRStatementLabel{ labelFalse });
				irLowering->Emit(IRStatementMove{ result, irLowering->MakeConst(0) });

				irLowering->Emit(IRStatementLabel{ labelEnd });
				return result;
			}
			else {
				auto left = irLowering->LowerExpr(*comp.left);
				auto right = irLowering->LowerExpr(*comp.right);
				return irLowering->_allocator->new_object<IRExpr>(IRExprBinop{ ConvertToIROp(comp.op), left, right }, expr.type);
			}
		}
		IRExpr* operator()(const NodeExprCall& funcCall)
		{
			IRExprCall call;
			call.func_name = funcCall.name;
			for (auto& arg : funcCall.args)
			{
				auto loweredArg = irLowering->LowerExpr(*arg);
					
				if (TypeInfo::IsStruct(arg->type) || TypeInfo::IsArray(arg->type))
				{
					loweredArg = irLowering->_allocator->new_object<IRExpr>(IRExprAddressOf{ irLowering->EnsureAddress(loweredArg) });
				}
				call.args.push_back(loweredArg);
			}
			bool isVoid = funcCall.func->retType && TypeInfo::IsVoid(funcCall.func->retType);
			if (isVoid)
			{
				// Void function: emit direct statement call with no destination
				auto callExpr = irLowering->_allocator->new_object<IRExpr>(call);
				irLowering->Emit(IRStatementExp{ callExpr });
				return nullptr;
			}
			auto resultTemp = irLowering->_allocator->new_object<IRExpr>(
				IRExprTemp{ Register::VReg{ ValueID::Create()}}, funcCall.func->retType
			);

			// Bind call destination to the result temporary
			call.dst = resultTemp;

			auto callExpr = irLowering->_allocator->new_object<IRExpr>(call);
			irLowering->Emit(IRStatementExp{ callExpr });

			return resultTemp;
				
		}
		IRExpr* operator()(const NodeExprUnary& un)
		{
			switch (un.op)
			{
			case TokenType::ampersand:
				{
					auto target = irLowering->LowerExpr(*un.expr, ExprContext::LValue);
					return irLowering->_allocator->new_object<IRExpr>(IRExprAddressOf{ irLowering->EnsureAddress(target) }, expr.type);
				}
			case TokenType::star:
				{
					auto address = irLowering->LowerExpr(*un.expr);
					auto exprType = expr.type;


					IRExpr* result = nullptr;
					if (exprType && TypeInfo::IsPointer(exprType) && exprType.base_type->element)
					{
						if (TypeInfo::IsArray(exprType.base_type->element))
						{
							// Dereferencing a pointer-to-array yields an array lvalue.
							return address;
						}

					}

					if (ctx == ExprContext::RValue)
					{
						result = irLowering->_allocator->new_object<IRExpr>(IRExprMem{ address }, exprType);
					}
					else
					{
						result = irLowering->_allocator->new_object<IRExpr>(IRExprMem{ address }, QualifiedType::MakePointer(QualifiedType{ Type::MakeChar() }));
					}
					return result;
					break;
				}
			case TokenType::post_increment:
				{
					auto target = irLowering->LowerExpr(*un.expr, ExprContext::RValue);

					size_t typeSize = TypeInfo::GetTypeSize(un.expr->type);

					IRExpr* oldTemp = irLowering->CreateTemp(un.expr->type);

					IRExpr* stride = nullptr;
					if (TypeInfo::IsPointer(un.expr->type)) {
						size_t elementSize = TypeInfo::GetTypeSize(un.expr->type.base_type->element);
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ static_cast<int>(elementSize) });
					}
					else {
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ 1 });
					}

					irLowering->Emit(IRStatementMove{ oldTemp, target });

					auto calculation = IRExprBinop{ BinaryOp::Add, oldTemp, stride };
					auto calcExpr = irLowering->_allocator->new_object<IRExpr>(calculation, un.expr->type);

					irLowering->Emit(IRStatementMove{ target, calcExpr });

					return oldTemp;
					break;

				}
			case TokenType::pre_increment:
				{
					auto target = irLowering->LowerExpr(*un.expr, ExprContext::RValue);
					IRExpr* stride = nullptr;
					size_t elementSize = TypeInfo::GetTypeSize(un.expr->type.base_type->element);
					if (TypeInfo::IsPointer(un.expr->type)) {
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ static_cast<int>(elementSize) });
					}
					else {
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ 1 });
					}

					auto calculation = IRExprBinop{ BinaryOp::Add, target, stride };
					auto calcExpr = irLowering->_allocator->new_object<IRExpr>(calculation);

					irLowering->Emit(IRStatementMove{ target, calcExpr });

					return target;
					break;

				}
			case TokenType::pre_decrement:
				{
					auto target = irLowering->LowerExpr(*un.expr, ExprContext::RValue);
					IRExpr* stride = nullptr;
					size_t elementSize = TypeInfo::GetTypeSize(un.expr->type.base_type->element);
					if (TypeInfo::IsPointer(un.expr->type)) {
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ static_cast<int>(elementSize) });
					}
					else {
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ 1 });
					}

					auto calculation = IRExprBinop{ BinaryOp::Sub, target, stride };
					auto calcExpr = irLowering->_allocator->new_object<IRExpr>(calculation);

					irLowering->Emit(IRStatementMove{ target, calcExpr });

					return target;
					break;

				}
			case TokenType::post_decrement:
				{
					auto target = irLowering->LowerExpr(*un.expr, ExprContext::RValue);


					IRExpr* oldTemp = irLowering->CreateTemp(un.expr->type);

					IRExpr* stride = nullptr;
					size_t elementSize = TypeInfo::GetTypeSize(un.expr->type.base_type->element);
					if (TypeInfo::IsPointer(un.expr->type)) {
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ static_cast<int>(elementSize) }, QualifiedType{ Type::MakeInt() });
					}
					else {
						stride = irLowering->_allocator->new_object<IRExpr>(IRExprConst{ 1 }, QualifiedType{ Type::MakeInt() });
					}

					irLowering->Emit(IRStatementMove{ oldTemp, target });

					auto calculation = IRExprBinop{ BinaryOp::Sub, oldTemp, stride };
					auto calcExpr = irLowering->_allocator->new_object<IRExpr>(calculation);

					irLowering->Emit(IRStatementMove{ target, calcExpr });

					return oldTemp;
					break;

				}
			case TokenType::_not:
				{
					auto target = irLowering->LowerExpr(*un.expr, ExprContext::RValue);
					auto zero = irLowering->MakeConst(0); 

					return irLowering->_allocator->new_object<IRExpr>(
						IRExprBinop{ RelationalOp::Equal, target, zero },
						expr.type
					);
				}
			case TokenType::negate:
				{
					auto target = irLowering->LowerExpr(*un.expr, ExprContext::RValue);

					return irLowering->_allocator->new_object<IRExpr>(
						IRExprBinop{ BinaryOp::Sub, irLowering->MakeConst(0), target },
						expr.type
					);
				}
			default:
				return nullptr;
				break;
			}
			return nullptr;
		}

			
		IRExpr* operator()(const NodeMemberAccess& access)
		{
			if (!access.resolvedField || !access.base) {
				return nullptr;
			}

			const StructField* field = access.resolvedField;
			const QualifiedType fieldType = field->type;
			const int64_t fieldOffset = static_cast<int64_t>(field->offset);

			IRExpr* baseExpr = irLowering->LowerExpr(*access.base, ExprContext::LValue);
			if (!baseExpr) {
				return nullptr;
			}

			// If access.base is a pointer, dereference/use the pointer value as the base.
			if (TypeInfo::IsPointer(access.base->type)) {
				IRExpr* ptrVal = irLowering->EnsureAddress(irLowering->LowerExpr(*access.base, ExprContext::RValue));
				if (!ptrVal) {
					return nullptr;
				}
				IRExprMem mem{};
				mem.address = ptrVal;
				mem.index = nullptr;
				mem.scale = 1;
				mem.disp = fieldOffset;
				return irLowering->_allocator->new_object<IRExpr>(mem, fieldType);
			}

			IRExprMem mem{};
			mem.address = baseExpr;
			mem.index = nullptr;
			mem.scale = 1;
			mem.disp = fieldOffset;

			// Fold into an existing IRExprMem when possible (e.g., nested struct or array element).
			if (const auto* baseMem = std::get_if<IRExprMem>(&baseExpr->expr)) {
				if (baseMem->address) {
					mem.address = baseMem->address;
					mem.index = baseMem->index;
					mem.scale = baseMem->scale;
					mem.disp += baseMem->disp;
				}
			}

			return irLowering->_allocator->new_object<IRExpr>(mem, fieldType);
		}
		IRExpr* operator()(const NodeExprTernary& ternary) {


			
			std::string labelFalse = irLowering->GetFreshLabel("tern_false_");
			std::string labelTrue = irLowering->GetFreshLabel("tern_true_");
			std::string labelEnd = irLowering->GetFreshLabel("tern_end_");

			irLowering->LowerCondition(*ternary.condition, labelTrue, labelFalse);

			auto resultTemp = irLowering->CreateTemp(expr.type);

			irLowering->Emit(IRStatementLabel{ labelTrue });

			auto thenVal = irLowering->LowerExpr(*ternary.left);
			auto coercedThen = irLowering->CastTo(thenVal, expr.type);
			irLowering->Emit(IRStatementMove{ resultTemp, coercedThen });
			irLowering->Emit(IRStatementJump{ labelEnd });

			// False path (target when condVal is zero)
			irLowering->Emit(IRStatementLabel{ labelFalse });
			auto elseVal = irLowering->LowerExpr(*ternary.right);
			auto coercedElse = irLowering->CastTo(elseVal, expr.type);
			irLowering->Emit(IRStatementMove{ resultTemp, coercedElse });

			// Join point
			irLowering->Emit(IRStatementLabel{ labelEnd });
			return resultTemp;

			return nullptr;
		}
		IRExpr* operator()(const NodeExprAssignment& assign)
		{
			IRExpr* src = irLowering->LowerExpr(*assign.expr);

			IRExpr* dst = irLowering->LowerExpr(*assign.target, ExprContext::RValue);

			auto move = irLowering->_allocator->new_object<IRStatement>(
				IRStatementMove{ dst, src }
			);
			irLowering->Emit(move);

			return dst;
		}
		IRExpr* operator()(const NodeExprInitList& list)
		{
			for (auto& element : list.values)
			{
				if (std::holds_alternative<NodeExprInitList>(element->var)) {
					irLowering->LowerExpr(*element);
				}
				else {
					auto dst = irLowering->_allocator->new_object<IRExpr>(IRExprTemp{ Register::VReg{.id = ValueID::Create()} });
					auto src = irLowering->LowerExpr(*element);
					irLowering->Emit(IRStatementMove{ dst, src });
				}
			}
			return nullptr;
		}
		IRExpr* operator()(const NodeExprArrayAccess& access)
		{
			if (!access.array || access.indices.empty()) return nullptr;

			auto* arrayExpr = access.array;
			const size_t totalDimensions = TypeInfo::GetArrayDimensions(arrayExpr->type).size();
			const QualifiedType elemType = TypeInfo::GetBaseType(arrayExpr->type);
			const QualifiedType resultType = expr.type;

			const QualifiedType offsetType = QualifiedType::MakePointer(resultType);

			IRExpr* baseLVal = irLowering->LowerExpr(*arrayExpr, ExprContext::LValue);
			if (!baseLVal) return nullptr;

			IRExprMem mem{};
			mem.address = baseLVal;
			mem.index = nullptr;
			mem.scale = 1;
			mem.disp = 0;

			if (const auto* baseMem = std::get_if<IRExprMem>(&baseLVal->expr))
			{
				if (!baseMem->index && baseMem->address)
				{
					mem.address = baseMem->address;
					mem.disp = baseMem->disp;
				}
			}
			size_t dynamicCount = 0;
			IRExpr* lastDynamicIdx = nullptr;
			size_t lastDynamicStride = 1;
			IRExpr* dynamicOffset = nullptr;

			for (size_t i = 0; i < access.indices.size(); ++i)
			{
				IRExpr* indexExpr = irLowering->LowerExpr(*access.indices[i], ExprContext::RValue);
				if (!indexExpr) return nullptr;

				const size_t stride = irLowering->GetArrayStride(access, i);
				int64_t constIdx = 0;
				if (TryExtractConstOffset(indexExpr, constIdx))
				{
					mem.disp += constIdx * static_cast<int64_t>(stride);
					continue;
				}

				++dynamicCount;
				lastDynamicIdx = indexExpr;
				lastDynamicStride = stride;

				IRExpr* dimOffset = indexExpr;
				if (stride != 1)
				{
					auto* strideExpr = irLowering->_allocator->new_object<IRExpr>(
						IRExprConst{ static_cast<uint64_t>(stride) },
						offsetType
					);
					dimOffset = irLowering->_allocator->new_object<IRExpr>(
						IRExprBinop{ BinaryOp::Mul, indexExpr, strideExpr },
						offsetType
					);
				}

				dynamicOffset = dynamicOffset
					? irLowering->_allocator->new_object<IRExpr>(
						IRExprBinop{ BinaryOp::Add, dynamicOffset, dimOffset },
						offsetType
					)
					: dimOffset;
			}

			// Fast path: single dynamic index with a legal x86-64 SIB scale
			if (dynamicCount == 1 && lastDynamicIdx && IsValidSibScale(lastDynamicStride))
			{
				IRExpr* idx64 = lastDynamicIdx;
				if (lastDynamicIdx->type.base_type->is_signed && lastDynamicIdx->type.Size() < 8)
				{
					//idx64 = irLowering->_allocator->new_object<IRExpr>(
						//IRExprCast{ lastDynamicIdx, offsetType },
						//offsetType
					//);
				}

				mem.index = irLowering->EnsureAddress(idx64);
				mem.scale = static_cast<uint8_t>(lastDynamicStride);
				return irLowering->_allocator->new_object<IRExpr>(mem, resultType);
			}

			// Fallback: multiple dynamic indices or non-SIB stride
			if (dynamicOffset)
			{
				IRExpr* baseAddrExpr = irLowering->_allocator->new_object<IRExpr>(IRExprAddressOf{ irLowering->EnsureAddress(mem.address) }, offsetType);
				IRExpr* offsetExpr = dynamicOffset;
				if (mem.disp != 0)
				{
					auto* dispExpr = irLowering->_allocator->new_object<IRExpr>(
						IRExprConst{ mem.disp },
						offsetType
					);
					offsetExpr = irLowering->_allocator->new_object<IRExpr>(
						IRExprBinop{ BinaryOp::Add, offsetExpr, dispExpr },
						offsetType
					);
					mem.disp = 0; // folded into offsetExpr; avoid double-counting in emission
				}

				mem.address = irLowering->_allocator->new_object<IRExpr>(
					IRExprBinop{ BinaryOp::Add, baseAddrExpr, offsetExpr },
					offsetType
				);
				mem.index = nullptr;
				mem.scale = 1;
			}

			return irLowering->_allocator->new_object<IRExpr>(mem, resultType);
		}
			
	} visitor{ this, expr, ctx  };

	return std::visit(visitor, expr.var);
		
}

void IRLowering::LowerStatement(NodeStatement& stat)
{

	struct Visitor 
	{
		IRLowering* irLowering;

		void operator()(NodeStatementExit& exit) {

		}
		void operator()(NodeStatementVar& var)
		{
				
			// All variables are stored directly into stack
			Register::StackObject stackObject;
			stackObject.id = var.id;
			stackObject.size = var.type.base_type->Size();
			stackObject.alignment = TypeInfo::GetTypeAlignment(var.type); 
			stackObject.offset = var.symbol->stackOffset;

			auto dst = irLowering->_allocator->new_object<IRExpr>(
				IRAddress{ stackObject }, var.type
			);

			dst = irLowering->EnsureAddress(dst);
			if ((TypeInfo::IsStruct(var.type) || TypeInfo::IsArray(var.type)) && var.initializer)
			{
				irLowering->LowerInitializer(dst, *var.initializer, var.type, 0);
				return;
			}
			if (var.initializer) {
				auto src = irLowering->LowerExpr(*var.initializer);
				auto casted = irLowering->CastTo(src, var.type);

				auto move = irLowering->_allocator->new_object<IRStatement>(
					IRStatementMove{ dst, casted }
				);
				irLowering->Emit(move);
			}
			else {
				// Optional: Emit default zero-initialization or just register allocation
				// depending on your language semantics (e.g., dst = 0)
			}
		}
		void operator()(const NodeBlock& block)
		{
			for (auto& stat : block.statements)
			{
				if (auto statement = std::get_if<NodeStatement*>(&stat))
					irLowering->LowerStatement(*(*statement));
			}
		}
		void operator()(const NodeStatementIf& ifStmt)
		{
			const std::string labelTrue = irLowering->GetFreshLabel("if_true_");
			const std::string labelFalse = irLowering->GetFreshLabel("if_false_");
			const std::string labelEnd = irLowering->GetFreshLabel("if_end_");

			LabelScope guard(irLowering->conditionalLabels, CondTarget{ labelTrue, labelFalse });

			// Lower condition directly into branches 
			irLowering->LowerCondition(*ifStmt.condition, labelTrue, labelFalse);

			// Then branch
			irLowering->Emit(IRStatementLabel{ labelTrue });
			irLowering->LowerStatement(*ifStmt.thenBody);
			irLowering->Emit(IRStatementJump{ labelEnd });

			// Else branch (always emit labelFalse so jumps to it resolve)
			irLowering->Emit(IRStatementLabel{ labelFalse });
			if (ifStmt.elseBody) {
				irLowering->LowerStatement(*ifStmt.elseBody);
			}

			irLowering->Emit(IRStatementLabel{ labelEnd });
		}
		void operator()(const NodeStatementWhile& _while)
		{
			std::string condLabel =
				irLowering->GetFreshLabel("while_cond");

			std::string bodyLabel =
				irLowering->GetFreshLabel("while_body");

			std::string endLabel =
				irLowering->GetFreshLabel("while_end");
			std::string labelStep = 
				irLowering->GetFreshLabel("for_step_");

			// Condition block
			irLowering->Emit(IRStatementLabel{ condLabel });

			auto cond = irLowering->LowerExpr(*_while.condition);
			irLowering->Emit(IRStatementCJump{
				cond,
				endLabel
			});
			// Body
			irLowering->Emit(IRStatementLabel{ bodyLabel });

			irLowering->PushLoop(_while.update ? labelStep : condLabel, endLabel);

			irLowering->LowerStatement(*_while.body);

			if (_while.update) {
				irLowering->Emit(IRStatementLabel{ labelStep });
				irLowering->LowerExpr(*_while.update);
			}
			irLowering->Emit(IRStatementJump{ condLabel });

			// Exit
			irLowering->Emit(IRStatementLabel{ endLabel });
			irLowering->PopLoop();
		}
		void operator()(NodeStatementBreak& _break)
		{
			assert(!irLowering->breakLabels.empty() && "Break outside of loop");
			irLowering->Emit(IRStatementJump{ irLowering->breakLabels.back() });
		}
		void operator()(NodeStatementContinue& _continue)
		{
			assert(!irLowering->continueLabels.empty() && "Continue outside of loop");
			irLowering->Emit(IRStatementJump{ irLowering->continueLabels.back() });

		}
		void operator()(const NodeStatementExpr& expr)
		{
			auto expression = irLowering->LowerExpr(*expr.expr);

		}
		void operator()(const NodeStatementReturn& _return)
		{
			auto src = irLowering->LowerExpr(*_return.expr);
			auto casted = irLowering->CastTo(src, _return.retType);
			irLowering->Emit(IRStatementReturn{ casted });

			irLowering->Emit(IRStatementJump{ irLowering->currentFunctionReturnLabel });
		}
		void operator()(const NodeStatementAssignment& assign)
		{
			auto src = irLowering->LowerExpr(*assign.expr);
			auto dst = irLowering->LowerExpr(*assign.target, ExprContext::LValue);
			dst = irLowering->EnsureAddress(dst);

			if (assign.expr && TypeInfo::IsStruct(assign.expr->type)) {
				src = irLowering->_allocator->new_object<IRExpr>(IRExprAddressOf{ src });
			}
			auto casted = irLowering->CastTo(src, assign.target->type);
			irLowering->Emit(IRStatementMove{ dst, casted });
		}
		void operator()(const NodeStamentSwitch& _switch) {
			std::string endLabel = irLowering->GetFreshLabel("switch_end_");
			std::string defaultLabel = irLowering->GetFreshLabel("switch_default_");
					
			irLowering->PushBreak(endLabel);
			auto condVal = irLowering->LowerExpr(*_switch.condition);

			// Emit case dispatch tests and collect body labels
			std::vector<std::string> caseBodyLabels;
			caseBodyLabels.reserve(_switch.cases.size());

			for (const auto& _case : _switch.cases) {

				if (_case.integerExpr) { // Normal Case
					auto caseVal = irLowering->LowerExpr(*_case.integerExpr);
					std::string bodyLabel = irLowering->GetFreshLabel("switch_case_");
					std::string nextCheckLabel = irLowering->GetFreshLabel("switch_next_");

					irLowering->Emit(IRRelationalCJump{ RelationalOp::Equal, condVal, caseVal, bodyLabel });
					irLowering->Emit(IRStatementLabel{ nextCheckLabel });

					caseBodyLabels.push_back(std::move(bodyLabel));
				}
				else
				{
					irLowering->Emit(IRStatementJump{ defaultLabel });
					caseBodyLabels.push_back(std::move(defaultLabel));
				}
			}

			// Jump to default (or end) if no case matched

			// Emit case bodies in source order (fallthrough works naturally)
			for (size_t i = 0; i < _switch.cases.size(); ++i) {
				irLowering->Emit(IRStatementLabel{ caseBodyLabels[i] });
				for (auto* stat : _switch.cases[i].statements) {
					irLowering->LowerStatement(*stat);
				}
			}
			// irLowering->PopBreakTarget();
			irLowering->Emit(IRStatementLabel{ endLabel });

			irLowering->PopLoop();
		}
	} visitor{ this };

	std::visit(visitor, stat.stat);
}

void IRLowering::LowerInitializer(IRExpr* base, NodeExpr& initializer, const QualifiedType& targetType,
	size_t baseOffset)
{
	if (!base) return;

	// Normalize base if it's already a displacement-only IRExprMem
	IRExpr* effectiveBase = base;
	size_t effectiveOffset = baseOffset;
	if (auto* baseMem = std::get_if<IRExprMem>(&base->expr)) {
		if (!baseMem->index && baseMem->address) {
			effectiveBase = baseMem->address;
			effectiveOffset += baseMem->disp;
		}
	}

	if (auto* list = std::get_if<NodeExprInitList>(&initializer.var)) {
		// Struct initializer list
		if (targetType.base_type && TypeInfo::IsStruct(targetType)) {
			const NodeStruct* structDecl = targetType.base_type->struct_decl;
			if (!structDecl) return;

			const size_t count = std::min(list->values.size(), structDecl->fields.size());
			for (size_t i = 0; i < count; ++i) {
				const StructField& field = structDecl->fields[i];
				LowerInitializer(
					effectiveBase,
					*list->values[i],
					field.type,
					effectiveOffset + field.offset
				);
			}
			// TODO: zero-fill any remaining fields / struct padding if not already zeroed
			return;
		}

		// Array initializer list
		if (targetType.base_type && TypeInfo::IsArray(targetType)) {
			const QualifiedType& elemType = targetType.base_type->element;
			const size_t stride = Memory::AlignTo(elemType.Size(), TypeInfo::GetTypeAlignment(elemType));
			const size_t count = list->values.size();

			for (size_t i = 0; i < count; ++i) {
				LowerInitializer(
					effectiveBase,
					*list->values[i],
					elemType,
					effectiveOffset + i * stride
				);
			}
			// TODO: zero-fill remaining elements if count < maxElems
			return;
		}
	}

	// Leaf scalar or aggregate copy expression
	auto destination = _allocator->new_object<IRExpr>(
		IRExprMem{ effectiveBase, nullptr, 1, effectiveOffset },
		targetType
	);

	auto src = LowerExpr(initializer);
	Emit(IRStatementMove{ destination, src });
}

void IRLowering::LowerCondition(const NodeExpr& expr, const std::string& trueLabel, const std::string& falseLabel)
{
	if (auto* comp = std::get_if<NodeExprCompare>(&expr.var)) {
		if (comp->op == TokenType::_or) {
			std::string evalRight = GetFreshLabel("L_or_rhs_");
			LowerCondition(*comp->left, trueLabel, evalRight);
			Emit(IRStatementLabel{ evalRight });
			LowerCondition(*comp->right, trueLabel, falseLabel);
			return;
		}
		if (comp->op == TokenType::_and) {
			std::string evalRight = GetFreshLabel("L_and_rhs_");
			LowerCondition(*comp->left, evalRight, falseLabel);
			Emit(IRStatementLabel{ evalRight });
			LowerCondition(*comp->right, trueLabel, falseLabel);
			return;
		}
	}

	if (auto* un = std::get_if<NodeExprUnary>(&expr.var)) {
		if (un->op == TokenType::_not) { // !x
			LowerCondition(*un->expr, falseLabel, trueLabel);
			return;
		}
	}

	// Leaf expression: evaluate once, branch to trueLabel / falseLabel
	IRExpr* val = LowerExpr(expr);
	Emit(IRStatementCJump{ val, falseLabel }); // or branch on val != 0 -> trueLabel, else -> falseLabel
	Emit(IRStatementJump{ trueLabel , });
}

size_t IRLowering::GetArrayStride(const NodeExprArrayAccess& access, size_t dim)
{
	const auto& arrayType = access.array->type;
	auto arrayDimensions = TypeInfo::GetArrayDimensions(arrayType);

	if (dim >= arrayDimensions.size()) {
		auto elementType = arrayType.base_type->element;
		return TypeInfo::GetTypeSize(elementType);
	}

	auto scalarType = TypeInfo::GetBaseType(arrayType);
	size_t stride = TypeInfo::GetTypeSize(scalarType);


	for (size_t i = dim + 1; i < arrayDimensions.size(); ++i) {
		stride *= arrayDimensions[i];
	}

	return stride;
}

void IRLowering::ParseFunction(IRProgram& tree, const NodeFunction* func)
{
	statements.clear();
	IRFunction irFunction;
	currentFunctionReturnLabel = "L_return_" + func->name;
	irFunction.name = func->name;
	irFunction.returnType = func->retType;
	irFunction.stackSize = func->stack_size;
	for (const auto& parameter : func->parameters)
	{
		irFunction.parameters.push_back(Register::VReg(parameter.id, TypeInfo::GetTypeSize(parameter.type)));
	}
	for (const auto& stat : func->body->statements) {
		if (auto statement = std::get_if<NodeStatement*>(&stat)) {
			if (!*statement) continue;
			LowerStatement(*(*statement));
		}
	}


	if (TypeInfo::IsVoid(func->retType))
	{
		Emit(IRStatementReturn{ nullptr });

	}

	Emit(IRStatementLabel{ currentFunctionReturnLabel });
	irFunction.statements = std::move(statements);
	tree.functions.push_back(std::move(irFunction));
}
