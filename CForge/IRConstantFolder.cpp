#include "IRConstantFolder.h"
#include <cstring>

void IRConstantFolder::FoldConstants(bool optimize) {

	if (optimize) {
		for (auto& function : program.functions) {

			for (auto& block : function.blocks) {
				nextVN = 1;
				tempToVN.clear();
				stackObjectToVN.clear();
				constToVN.clear();
				exprToVN.clear();
				vnTable.clear();
				deadInstructions.clear();
				adressToVN.clear();
				for (auto& ins : block.ins) {
					FoldInstruction(ins);
					if (!deadInstructions.contains(ins)) {
						AnalyzeInstruction(ins);
					}
				}

				for (size_t i = block.ins.size(); i-- > 0; ) {
					if (deadInstructions.contains(block.ins[i])) {
						block.ins.erase(block.ins.begin() + static_cast<ptrdiff_t>(i));
					}
				}
			}
		}
	}

}

IRExpr* IRConstantFolder::FoldExpr(IRExpr* expr) {
	if (!expr) return nullptr;

	if (auto value = std::get_if<IRExprConst>(&expr->expr)) {
		size_t vn = GetOrCreateVN(expr);
		EnsureVNTableSize(vn);
		if (vnTable[vn].constant == nullptr) {
			vnTable[vn].constant = _allocator->new_object<IRExprConst>(*value);
		}
		return expr;
	}
	else if (auto temp = std::get_if<IRExprTemp>(&expr->expr)) {
		auto vnIt = tempToVN.find(temp->virtualRegister.id);
		if (vnIt == tempToVN.end()) {
			return nullptr;
		}

		size_t vn = vnIt->second;
		if (vn < vnTable.size() && vnTable[vn].constant != nullptr) {
			return _allocator->new_object<IRExpr>(*(vnTable[vn].constant));
		}

		return nullptr;
	}

	return nullptr;

}

void IRConstantFolder::FoldInstruction(Instruction* ins) {

	if (auto bin = std::get_if<TACBinop>(&ins->expr)) {
		if (!bin->left || !bin->right || !bin->dst) return;

		if (auto foldedLeft = FoldExpr(bin->left))
			bin->left = foldedLeft;
		if (auto foldedRight = FoldExpr(bin->right))
			bin->right = foldedRight;

		auto binaryOp = std::get_if<BinaryOp>(&bin->op);
		auto leftConst = std::get_if<IRExprConst>(&bin->left->expr);
		auto rightConst = std::get_if<IRExprConst>(&bin->right->expr);

		if (binaryOp && leftConst && rightConst) {
			if (IRExpr* folded = FoldBinaryOp(*binaryOp, leftConst, rightConst)) {
				if (auto* c = std::get_if<IRExprConst>(&folded->expr)) {
					size_t vnConst = GetOrCreateVN(folded);
					EnsureVNTableSize(vnConst);
					vnTable[vnConst].constant = c;

					if (auto* dstTemp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
						tempToVN[dstTemp->virtualRegister.id] = vnConst;
						deadInstructions.insert(ins);
					}
				}
			}
		}
		else {
			AnalyzeBinaryOp(ins, *bin);
		}

	}
	else if (auto move = std::get_if<TACMove>(&ins->expr)) {
		if (!move->dst || !move->src) return;

		if (auto foldedSrc = FoldExpr(move->src)) {
			move->src = foldedSrc;
		}

		auto* dstTemp = std::get_if<IRExprTemp>(&move->dst->expr);
		auto* constSrc = std::get_if<IRExprConst>(&move->src->expr);

		if (dstTemp && constSrc) {
			size_t vnConst = GetOrCreateVN(move->src);
			EnsureVNTableSize(vnConst);
			vnTable[vnConst].constant = constSrc;
			tempToVN[dstTemp->virtualRegister.id] = vnConst;
			//deadInstructions.insert(ins); TODO: add cross block analysis to remove dead moves
		}
	}
	else if (auto move = std::get_if<TACMoveMem>(&ins->expr)) {
		if (!move->dst || !move->src) return;

		if (auto foldedSrc = FoldExpr(move->src)) {
			move->src = foldedSrc;
		}
	}
	else if (auto call = std::get_if<TACCall>(&ins->expr)) {
		if (!call->dst) return;

		for (auto& arg : call->args) {
			if (auto foldedArg = FoldExpr(arg)) {
				arg = foldedArg;
			}
		}
	}
	else if (auto ret = std::get_if<TACReturn>(&ins->expr)) {
		if (!ret->value) return;
		if (auto foldedValue = FoldExpr(ret->value)) {
			ret->value = foldedValue;
		}
	}
	else if (auto jump = std::get_if<TACRelationalCJump>(&ins->expr))
	{
		if (!jump->left || !jump->right) return;
		if (auto foldedLeft = FoldExpr(jump->left))
			jump->left = foldedLeft;
		if (auto foldedRight = FoldExpr(jump->right))
			jump->right = foldedRight;

		const auto* leftConst = std::get_if<IRExprConst>(&jump->left->expr);
		const auto* rightConst = std::get_if<IRExprConst>(&jump->right->expr);
		if (!leftConst || !rightConst) return;

		auto taken = std::visit([op = jump->op](const auto& l, const auto& r) -> std::optional<bool> {
			using L = std::decay_t<decltype(l)>;
			using R = std::decay_t<decltype(r)>;

			// Adjust to your ConstValue::Scalar variant alternatives (int/long/double/etc.)
			if constexpr (std::is_arithmetic_v<L> && std::is_arithmetic_v<R>) {
				switch (op) {
				case RelationalOp::Equal:        return l == r;
				case RelationalOp::NotEqual:     return l != r;
				case RelationalOp::Less:         return l < r;
				case RelationalOp::LessEqual:    return l <= r;
				case RelationalOp::Greater:      return l > r;
				case RelationalOp::GreaterEqual: return l >= r;
				}
			}
			return std::nullopt;
			}, leftConst->data, rightConst->data);

		if (!taken.has_value()) return;

		if (*taken) {
			ins->expr = TACJump{ jump->labelFalse };
		}
		else {
			deadInstructions.insert(ins);
		}
	}
}


size_t IRConstantFolder::GetOrCreateVN(IRExpr* expr) {
	if (auto value = std::get_if<IRExprConst>(&expr->expr)) {
		ConstVNKey key = MakeConstVNKey(*value, expr->type.Size());
		if (auto it = constToVN.find(key); it != constToVN.end()) {
			return it->second;
		}

		size_t vn = nextVN++;
		constToVN.emplace(key, vn);
		return vn;
	}
	else if (auto temp = std::get_if<IRExprTemp>(&expr->expr)) {
		auto id = temp->virtualRegister.id;
		if (auto it = tempToVN.find(id); it != tempToVN.end()) {
			return it->second;
		}

		size_t vn = nextVN++;
		EnsureVNTableSize(vn);
		tempToVN.emplace(id, vn);
		if (!vnTable[vn].leader.has_value()) {
			vnTable[vn].leader = *temp;
		}
		return vn;
	}
	else if (auto stackObj = std::get_if<IRExprStackObject>(&expr->expr)) {
		auto id = stackObj->id.id;
		if (auto it = stackObjectToVN.find(id); it != stackObjectToVN.end()) {
			return it->second;
		}

		size_t vn = nextVN++;
		stackObjectToVN.emplace(id, vn);
		return vn;
	}
	else if (auto mem = std::get_if<IRExprMem>(&expr->expr)) {
		size_t addrVN = GetOrCreateVN(mem->address);
		if (addrVN == 0) return 0;

		// If a store forwarded a value VN for this address, return that value VN.
		if (auto it = adressToVN.find(addrVN); it != adressToVN.end()) {
			return it->second;
		}

		// Otherwise, allocate a distinct VN for this memory load so unforwarded
		// memory reads don't all collapse onto 0.
		size_t vn = nextVN++;
		EnsureVNTableSize(vn);
		return vn;
	}
	else if (auto addr = std::get_if<IRExprAddressOf>(&expr->expr)) {
		return GetOrCreateVN(addr->object);

	}
	
	return 0;
}

//Local value numbering algorithm to remove redundant computations and propagate constants through the program.
void IRConstantFolder::AnalyzeInstruction(Instruction* ins) {

	if (auto bin = std::get_if<TACBinop>(&ins->expr)) {
		if (!bin->left || !bin->right || !bin->dst) return;
		if (deadInstructions.contains(ins)) return;

		
		auto rewriteIfLeader = [&](IRExpr*& operand, size_t vn) {
			if (vn == 0) return;
			if (auto* tempExpr = std::get_if<IRExprTemp>(&operand->expr)) {
				if (vn < vnTable.size() && vnTable[vn].leader.has_value()) {
					const IRExprTemp& leaderTemp = *vnTable[vn].leader;
					if (leaderTemp.virtualRegister.id != tempExpr->virtualRegister.id) {
						operand = _allocator->new_object<IRExpr>(leaderTemp, operand->type);
					}
				}
			}
			};

		auto vnL = GetOrCreateVN(bin->left);
		auto vnR = GetOrCreateVN(bin->right);

		rewriteIfLeader(bin->left, vnL);
		rewriteIfLeader(bin->right, vnR);

		auto binaryOp = std::get_if<BinaryOp>(&bin->op);
		if (!binaryOp) return;

		// Same value number (non-zero): e.g., x - x == 0 or x ^ x == 0
		if (vnL != 0 && vnL == vnR) {
			if (*binaryOp == BinaryOp::Sub /* || *binaryOp == BinaryOp::BitwiseXor*/) {
				IRExprConst zeroConst{ 0 };
				auto* zeroExpr = _allocator->new_object<IRExpr>(zeroConst, bin->dst->type);
				if (auto* c = std::get_if<IRExprConst>(&zeroExpr->expr)) {
					size_t vnZero = GetOrCreateVN(zeroExpr);
					EnsureVNTableSize(vnZero);
					vnTable[vnZero].constant = c;

					if (auto* dstTemp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
						tempToVN[dstTemp->virtualRegister.id] = vnZero;
						deadInstructions.insert(ins);
						return;
					}
				}
			}
		}

		size_t keyL = vnL;
		size_t keyR = vnR;

		// Normalize operand VNs for commutative operations
		if (*binaryOp == BinaryOp::Add || *binaryOp == BinaryOp::Mul) {
			if (keyR < keyL) {
				std::swap(keyL, keyR);
			}
		}

		bool hasMemOperand =
			std::holds_alternative<IRExprMem>(bin->left->expr) ||
			std::holds_alternative<IRExprMem>(bin->right->expr) ||
			std::holds_alternative<IRExprStackObject>(bin->left->expr) ||
			std::holds_alternative<IRExprStackObject>(bin->right->expr);

		if (!hasMemOperand) {
			auto key = ExprKey{ keyL, *binaryOp, keyR };
			if (auto it = exprToVN.find(key); it != exprToVN.end()) {
				size_t existingVN = it->second;
				EnsureVNTableSize(existingVN);
				auto& vnInfo = vnTable[existingVN];

				if (vnInfo.constant != nullptr) {
					if (auto* dstTemp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
						tempToVN[dstTemp->virtualRegister.id] = existingVN;
						// Only mark dead if dstTemp is proven not used in other blocks.
						return;
					}
				}

				if (vnInfo.leader.has_value()) {
					const IRExprTemp& leaderTemp = *vnInfo.leader;

					if (auto* dstTemp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
						tempToVN[dstTemp->virtualRegister.id] = existingVN;

						if (dstTemp->virtualRegister.id != leaderTemp.virtualRegister.id) {
							// Only mark dead if dstTemp is proven not used in other blocks.
							return;
						}
						return;
					}

					ins->expr = TACMove{
						bin->dst,
						_allocator->new_object<IRExpr>(leaderTemp, bin->dst->type)
					};
					return;
				}

				if (auto* dstTemp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
					tempToVN[dstTemp->virtualRegister.id] = existingVN;
					vnInfo.leader = *dstTemp;
				}
				return;
			}
			else {
				size_t newVN = nextVN++;
				EnsureVNTableSize(newVN);
				exprToVN.emplace(key, newVN);

				if (auto* dstTemp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
					tempToVN[dstTemp->virtualRegister.id] = newVN;
					if (!vnTable[newVN].leader.has_value()) {
						vnTable[newVN].leader = *dstTemp;
					}
				}
				return;
			}
		}

		// Memory-reading binop: do not reuse/cache in exprToVN, but still bind dstTemp.
		if (auto* dstTemp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
			size_t vnDst = GetOrCreateVN(bin->dst);
			if (vnDst != 0) {
				EnsureVNTableSize(vnDst);
				tempToVN[dstTemp->virtualRegister.id] = vnDst;
				if (!vnTable[vnDst].leader.has_value()) {
					vnTable[vnDst].leader = *dstTemp;
				}
			}
		}
	}
	else if (auto move = std::get_if<TACMove>(&ins->expr)) {
		if (!move->src || !move->dst) return;

		size_t vnSrc = GetOrCreateVN(move->src);
		if (vnSrc == 0) return;
		EnsureVNTableSize(vnSrc);

		if (auto* srcTemp = std::get_if<IRExprTemp>(&move->src->expr)) {
			if (vnTable[vnSrc].leader.has_value()) {
				const IRExprTemp& leaderTemp = *vnTable[vnSrc].leader;
				if (leaderTemp.virtualRegister.id != srcTemp->virtualRegister.id) {
					move->src = _allocator->new_object<IRExpr>(leaderTemp, move->src->type);
				}
			}
		}

		if (auto* dstTemp = std::get_if<IRExprTemp>(&move->dst->expr)) {
			tempToVN[dstTemp->virtualRegister.id] = vnSrc;
			auto& leader = vnTable[vnSrc].leader;
			if (!leader.has_value()) {
				leader = *dstTemp;
			}
		}
	}
	else if (auto address = std::get_if<TACAddressOf>(&ins->expr)) {
		if (!address->dst || !address->object) return;

		size_t vnObj = GetOrCreateVN(address->object);

		if (auto* dstTemp = std::get_if<IRExprTemp>(&address->dst->expr)) {
			tempToVN[dstTemp->virtualRegister.id] = vnObj;
			EnsureVNTableSize(vnObj);

			auto& leader = vnTable[vnObj].leader;
			if (!leader.has_value()) {
				leader = *dstTemp;
			}
			else if (dstTemp->virtualRegister.id != leader->virtualRegister.id) {
				deadInstructions.insert(ins);
			}
		}
	}
	else if (auto load = std::get_if<TACLoad>(&ins->expr)) {
		if (!load->src || !load->dst) return;
		if (deadInstructions.contains(ins)) return;

		size_t addrVN = GetOrCreateVN(load->src);
		EnsureVNTableSize(addrVN);

		// Rewrite address operand to its leader temp if one exists
		if (auto* srcTemp = std::get_if<IRExprTemp>(&load->src->expr)) {
			if (addrVN != 0 && vnTable[addrVN].leader.has_value()) {
				const IRExprTemp& leaderTemp = *vnTable[addrVN].leader;
				if (leaderTemp.virtualRegister.id != srcTemp->virtualRegister.id) {
					load->src = _allocator->new_object<IRExpr>(leaderTemp, load->src->type);
				}
			}
		}

		auto* dstTemp = std::get_if<IRExprTemp>(&load->dst->expr);

		// Check if we have a locally forwarded value VN for this address VN
		if (auto it = adressToVN.find(addrVN); it != adressToVN.end()) {
			size_t valVN = it->second;
			EnsureVNTableSize(valVN);
			auto& valInfo = vnTable[valVN];

			if (valInfo.constant != nullptr) {
				auto* constExpr = _allocator->new_object<IRExpr>(*(valInfo.constant), load->dst->type);
				ins->expr = TACMove{ load->dst, constExpr };
				if (dstTemp) {
					tempToVN[dstTemp->virtualRegister.id] = valVN;
				}
				deadInstructions.insert(ins);
				return;
			}

			if (!valInfo.leader.has_value()) {
				if (dstTemp) {
					tempToVN[dstTemp->virtualRegister.id] = valVN;
					valInfo.leader = *dstTemp;
				}
				return;
			}

			const IRExprTemp& leaderTemp = *valInfo.leader;
			if (dstTemp) {
				tempToVN[dstTemp->virtualRegister.id] = valVN;
				if (dstTemp->virtualRegister.id == leaderTemp.virtualRegister.id) {
					deadInstructions.insert(ins);
					return;
				}
			}
			ins->expr = TACMove{
				load->dst,
				_allocator->new_object<IRExpr>(leaderTemp, load->dst->type)
			};
			return;
		}

		// Normal load: assign/record VN for destination temp
		if (dstTemp) {
			size_t vnDst = GetOrCreateVN(load->dst);
			EnsureVNTableSize(vnDst);
			tempToVN[dstTemp->virtualRegister.id] = vnDst;
			if (!vnTable[vnDst].leader.has_value()) {
				vnTable[vnDst].leader = *dstTemp;
			}
		}
	}
	else if (auto move = std::get_if<TACMoveMem>(&ins->expr)) {
		if (!move->src || !move->dst) return;

		size_t vnSrc = GetOrCreateVN(move->src);
		if (vnSrc != 0) {
			EnsureVNTableSize(vnSrc);

			if (auto* srcConst = std::get_if<IRExprConst>(&move->src->expr)) {
				if (vnTable[vnSrc].constant == nullptr) {
					vnTable[vnSrc].constant = srcConst;
				}
			}
			else if (auto* srcTemp = std::get_if<IRExprTemp>(&move->src->expr)) {
				if (vnTable[vnSrc].leader.has_value()) {
					const IRExprTemp& leaderTemp = *vnTable[vnSrc].leader;
					if (leaderTemp.virtualRegister.id != srcTemp->virtualRegister.id) {
						move->src = _allocator->new_object<IRExpr>(leaderTemp, move->src->type);
						vnSrc = GetOrCreateVN(move->src);
						if (vnSrc != 0) {
							EnsureVNTableSize(vnSrc);
						}
					}
				}
			}
		}

		size_t vnDst = GetOrCreateVN(move->dst);
		if (vnDst != 0) {
			EnsureVNTableSize(vnDst);

			if (auto* dstTemp = std::get_if<IRExprTemp>(&move->dst->expr)) {
				if (vnTable[vnDst].leader.has_value()) {
					const IRExprTemp& leaderTemp = *vnTable[vnDst].leader;
					if (leaderTemp.virtualRegister.id != dstTemp->virtualRegister.id) {
						move->dst = _allocator->new_object<IRExpr>(leaderTemp, move->dst->type);
						vnDst = GetOrCreateVN(move->dst);
						if (vnDst != 0) {
							EnsureVNTableSize(vnDst);
						}
					}
				}
			}

			// Without alias analysis, a store may alias other tracked addresses.
			adressToVN.clear();
			if (vnDst != 0 && vnSrc != 0) {
				adressToVN[vnDst] = vnSrc;
			}
		}
		}
	else if (auto call = std::get_if<TACCall>(&ins->expr)) {
		adressToVN.clear();

		for (auto& arg : call->args) {
			if (!arg) continue;
			size_t vnSrc = GetOrCreateVN(arg);
			if (auto* argTemp = std::get_if<IRExprTemp>(&arg->expr)) {
				if (vnSrc != 0 && vnSrc < vnTable.size() && vnTable[vnSrc].leader.has_value()) {
					const IRExprTemp& leaderTemp = *vnTable[vnSrc].leader;
					if (leaderTemp.virtualRegister.id != argTemp->virtualRegister.id) {
						arg = _allocator->new_object<IRExpr>(leaderTemp, arg->type);
					}
				}
			}
		}

		if (call->dst) {
			if (auto* dstTemp = std::get_if<IRExprTemp>(&call->dst->expr)) {
				size_t vnDst = GetOrCreateVN(call->dst);
				if (vnDst != 0) {
					EnsureVNTableSize(vnDst);
					tempToVN[dstTemp->virtualRegister.id] = vnDst;
					if (!vnTable[vnDst].leader.has_value()) {
						vnTable[vnDst].leader = *dstTemp;
					}
				}
			}
		}
	}
	else if (auto jump = std::get_if<TACRelationalCJump>(&ins->expr))
	{
		if (!jump->left || !jump->right) return;
		int a = 5;
	}

}

ConstVNKey IRConstantFolder::MakeConstVNKey(const IRExprConst& c, size_t size) {
	ConstVNKey key{};
	key.index = c.data.index();
	key.size = size;

	std::visit([&](const auto& val) {
		using T = std::decay_t<decltype(val)>;
		if constexpr (std::is_floating_point_v<T>) {
			T norm = (val == static_cast<T>(0)) ? static_cast<T>(0) : val;
			key.bits = 0;
			std::memcpy(&key.bits, &norm, sizeof(norm));
		}
		else if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) {
			key.bits = static_cast<uint64_t>(val);
		}
		else {
			key.bits = 0;
		}
		}, c.data);

	return key;
}

void IRConstantFolder::AnalyzeBinaryOp(Instruction* ins, TACBinop& bin)
{
	if (!bin.left || !bin.right || !bin.dst) return;

	auto binaryOp = std::get_if<BinaryOp>(&bin.op);
	if (!binaryOp) return;

	auto leftConst = std::get_if<IRExprConst>(&bin.left->expr);
	auto rightConst = std::get_if<IRExprConst>(&bin.right->expr);

	auto bindDstToExprVN = [&](IRExpr* srcExpr) {
		size_t vnSrc = GetOrCreateVN(srcExpr);
		EnsureVNTableSize(vnSrc);
		if (auto* dstTemp = std::get_if<IRExprTemp>(&bin.dst->expr)) {
			tempToVN[dstTemp->virtualRegister.id] = vnSrc;
			if (!vnTable[vnSrc].leader.has_value()) {
				vnTable[vnSrc].leader = *dstTemp;
			}
		}
		};

	auto foldToZeroConst = [&](IRExprConst* zeroSource) -> bool {
		IRExpr* zeroExpr = FoldBinaryOp(BinaryOp::Mul, zeroSource, zeroSource);
		if (!zeroExpr) return false;
		auto* c = std::get_if<IRExprConst>(&zeroExpr->expr);
		if (!c) return false;

		size_t vnZero = GetOrCreateVN(zeroExpr);
		EnsureVNTableSize(vnZero);
		vnTable[vnZero].constant = c;

		if (auto* dstTemp = std::get_if<IRExprTemp>(&bin.dst->expr)) {
			tempToVN[dstTemp->virtualRegister.id] = vnZero;
			deadInstructions.insert(ins);
		}
		return true;
		};

	if (leftConst && !rightConst) {
		bool handledIdentity = false;
		bool handledZero = false;

		std::visit([&](const auto& leftVal) {
			using T = std::decay_t<decltype(leftVal)>;
			switch (*binaryOp) {
			case BinaryOp::Add:
				if (leftVal == static_cast<T>(0)) {
					ins->expr = TACMove{ bin.dst, bin.right };
					handledIdentity = true;
				}
				break;

			case BinaryOp::Sub:
				// 0 - x requires negation rather than a direct move.
				break;

			case BinaryOp::Mul:
				if (leftVal == static_cast<T>(0)) {
					handledZero = foldToZeroConst(leftConst);
				}
				else if (leftVal == static_cast<T>(1)) {
					ins->expr = TACMove{ bin.dst, bin.right };
					handledIdentity = true;
				}
				break;

			case BinaryOp::Div:
				if (leftVal == static_cast<T>(0)) {
					handledZero = foldToZeroConst(leftConst);
				}
				break;

			case BinaryOp::Mod:
				if (leftVal == static_cast<T>(0)) {
					handledZero = foldToZeroConst(leftConst);
				}
				break;
			/*
			case BinaryOp::BitwiseAnd:
				if constexpr (std::is_integral_v<T>) {
					if (leftVal == static_cast<T>(0)) {
						handledZero = foldToZeroConst(leftConst);
					}
					else if (leftVal == static_cast<T>(~static_cast<T>(0))) {
						ins->expr = TACMove{ bin.dst, bin.right };
						handledIdentity = true;
					}
				}
				break;

			case BinaryOp::BitwiseOr:
			case BinaryOp::BitwiseXor:
				if constexpr (std::is_integral_v<T>) {
					if (leftVal == static_cast<T>(0)) {
						ins->expr = TACMove{ bin.dst, bin.right };
						handledIdentity = true;
					}
				}
				break;

			case BinaryOp::ShiftLeft:
			case BinaryOp::ShiftRight:
				if constexpr (std::is_integral_v<T>) {
					if (leftVal == static_cast<T>(0)) {
						handledZero = foldToZeroConst(leftConst);
					}
				}
				break;
			*/
			default:
				break;
			}
			}, leftConst->data);

		if (handledZero) return;
		if (handledIdentity) {
			bindDstToExprVN(bin.right);
			return;
		}
	}
	else if (!leftConst && rightConst) {
		bool handledIdentity = false;
		bool handledZero = false;

		std::visit([&](const auto& rightVal) {
			using T = std::decay_t<decltype(rightVal)>;
			switch (*binaryOp) {
			case BinaryOp::Add:
			case BinaryOp::Sub:
				if (rightVal == static_cast<T>(0)) {
					ins->expr = TACMove{ bin.dst, bin.left };
					handledIdentity = true;
				}
				break;

			case BinaryOp::Mul:
				if (rightVal == static_cast<T>(0)) {
					handledZero = foldToZeroConst(rightConst);
				}
				else if (rightVal == static_cast<T>(1)) {
					ins->expr = TACMove{ bin.dst, bin.left };
					handledIdentity = true;
				}
				break;

			case BinaryOp::Div:
				if (rightVal == static_cast<T>(1)) {
					ins->expr = TACMove{ bin.dst, bin.left };
					handledIdentity = true;
				}
				break;

			case BinaryOp::Mod:
				if (rightVal == static_cast<T>(1)) {
					handledZero = foldToZeroConst(rightConst);
				}
				break;
			/*
			case BinaryOp::BitwiseAnd:
				if constexpr (std::is_integral_v<T>) {
					if (rightVal == static_cast<T>(0)) {
						handledZero = foldToZeroConst(rightConst);
					}
					else if (rightVal == static_cast<T>(~static_cast<T>(0))) {
						ins->expr = TACMove{ bin.dst, bin.left };
						handledIdentity = true;
					}
				}
				break;

			case BinaryOp::BitwiseOr:
			case BinaryOp::BitwiseXor:
			case BinaryOp::ShiftLeft:
			case BinaryOp::ShiftRight:
				if constexpr (std::is_integral_v<T>) {
					if (rightVal == static_cast<T>(0)) {
						ins->expr = TACMove{ bin.dst, bin.left };
						handledIdentity = true;
					}
				}
				break;
			*/
			default:
				break;
			}
			}, rightConst->data);

		if (handledZero) return;
		if (handledIdentity) {
			bindDstToExprVN(bin.left);
			return;
		}
	}

	size_t vnDst = GetOrCreateVN(bin.dst);
	EnsureVNTableSize(vnDst);
	if (auto* dstTemp = std::get_if<IRExprTemp>(&bin.dst->expr)) {
		tempToVN[dstTemp->virtualRegister.id] = vnDst;
		if (!vnTable[vnDst].leader.has_value()) {
			vnTable[vnDst].leader = *dstTemp;
		}
	}
}

IRExpr* IRConstantFolder::FoldBinaryOp(BinaryOp op, IRExprConst* left, IRExprConst* right) {


	return std::visit([&](const auto& leftVal, const auto& rightVal) -> IRExpr* {
		switch (op) {
		case BinaryOp::Add:
			return _allocator->new_object<IRExpr>(IRExprConst{ leftVal + rightVal });
		case BinaryOp::Sub:
			return _allocator->new_object<IRExpr>(IRExprConst{ leftVal - rightVal });
		case BinaryOp::Mul:
			return _allocator->new_object<IRExpr>(IRExprConst{ leftVal * rightVal });
		case BinaryOp::Div:
			if (rightVal != 0) {
				return _allocator->new_object<IRExpr>(IRExprConst{ leftVal / rightVal });
			}
			return nullptr;
		default:
			return nullptr;
		}
		}, left->data, right->data);

	return nullptr;
}
