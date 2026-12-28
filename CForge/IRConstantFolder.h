#pragma once
#include "BasicBlockBuilder.h"
#include <unordered_map>


struct ExprKey {
	size_t vnL;
	BinaryOp op;
	size_t vnR;

	bool operator==(const ExprKey& other) const noexcept {
		return vnL == other.vnL && op == other.op && vnR == other.vnR;
	}
};
struct ExprKeyHash {
	size_t operator()(const ExprKey& key) const noexcept {
		auto combine = [](size_t seed, size_t val) {
			seed ^= val + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
			return seed;
			};
		size_t h = 0;
		h = combine(h, key.vnL);
		h = combine(h, static_cast<size_t>(key.op));
		h = combine(h, key.vnR);
		return h;
	}
};
struct ConstVNKey {
	size_t index;
	uint64_t bits;
	size_t size;

	bool operator==(const ConstVNKey& other) const noexcept {
		return index == other.index && bits == other.bits && size == other.size;
	}
};
struct ConstVNKeyHash {
	size_t operator()(const ConstVNKey& key) const noexcept {
		auto combine = [](size_t seed, size_t val) {
			seed ^= val + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
			return seed;
			};
		size_t h = 0;
		h = combine(h, key.index);
		h = combine(h, static_cast<size_t>(key.bits));
		h = combine(h, static_cast<size_t>(key.size));
		return h;
	}
};
struct StackSlotKey {
	int64_t offset; // relative to rbp
	size_t  size;
	auto operator<=>(const StackSlotKey&) const = default;
};
struct StackSlotKeyHash {
	size_t operator()(const StackSlotKey& key) const noexcept {
		const size_t h1 = std::hash<int64_t>{}(key.offset);
		const size_t h2 = std::hash<size_t>{}(key.size);

		// Boost-style combine (adapted for 64-bit size_t)
		size_t seed = h1;
		seed ^= h2 + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
		return seed;
	}
};
struct StackSlotQuery {
	StackSlotKey key;
	bool exact = true; // false if a dynamic index makes the exact offset unknown
};

class IRConstantFolder {
public:
	IRConstantFolder(CFGProgram* program, std::pmr::polymorphic_allocator<char>& allocator) : program(program), _allocator(&allocator) {}
	void FoldConstants(bool optimize = true);

private:
	// Constant folding algorithm to evaluate constant expressions at compile time.
	IRExpr* FoldExpr(IRExpr* expr);
	void FoldInstruction(Instruction* ins);

	//Local value numbering algorithm to remove redundant computations and propagate constants through the program.
	//--------------------------------------------------------------------------------------------------------------//
    //                                                                                                              //
    //                                                   LVN			                                            //
    //                                                                                                              //
    //--------------------------------------------------------------------------------------------------------------//
	void AnalyzeInstruction(Instruction* ins);
	ConstVNKey MakeConstVNKey(const IRExprConst& c, size_t size);

	//Handle Algebraic Identities and Constant Folding for Binary Operations
	void AnalyzeBinaryOp(Instruction* ins, TACBinop& bin);

	IRExpr* FoldBinaryOp(BinaryOp op, IRExprConst* left, IRExprConst* right);
	size_t GetOrCreateVN(IRExpr* expr);
	void EnsureVNTableSize(size_t vn) {
		if (vn >= vnTable.size()) {
			vnTable.resize(vn + 1);
		}
	}

	struct VNInfo {
		std::optional<IRExprTemp> leader;
		IRExprConst* constant = nullptr;
	};

	static std::optional<StackSlotQuery> TryGetStackSlot(const IRExpr* expr, size_t size) {
		if (!expr) return std::nullopt;
		const auto* mem = std::get_if<IRExprMem>(&expr->expr);
		if (!mem || !mem->address) return std::nullopt;

		const auto* addr = std::get_if<IRAddress>(&mem->address->expr);
		if (!addr) return std::nullopt;

		const auto* obj = std::get_if<Register::StackObject>(&addr->addr);
		if (!obj) return std::nullopt;

		int64_t offset = static_cast<int64_t>(obj->offset) + mem->disp;

		if (!mem->index) {
			return StackSlotQuery{ StackSlotKey{ offset, size }, true };
		}

		if (const auto* idxConst = std::get_if<IRExprConst>(&mem->index->expr)) {
			const int64_t idx = std::visit([](auto&& v) -> int64_t {
				return static_cast<int64_t>(v);
				}, idxConst->data);

			const int64_t scale = mem->scale ? static_cast<int64_t>(mem->scale) : 1;
			offset += idx * scale;
			return StackSlotQuery{ StackSlotKey{ offset, size }, true };
		}

		// Dynamic index: base object is known, exact offset is not
		return StackSlotQuery{ StackSlotKey{ static_cast<int64_t>(obj->offset), size }, false };
	}
	void InvalidateRange(int64_t baseOffset, size_t storeSize) {
		std::erase_if(stackConsts, [&](const auto& entry) {
			const auto& key = entry.first;
			const int64_t aStart = baseOffset;
			const int64_t aEnd = baseOffset + static_cast<int64_t>(storeSize);
			const int64_t bStart = key.offset;
			const int64_t bEnd = key.offset + static_cast<int64_t>(key.size);
			return aStart < bEnd && bStart < aEnd;
			});
	}

	std::vector<VNInfo> vnTable; // index 0 unused; vnTable[vn] holds leader + optional constant
	std::unordered_map<size_t, size_t> adressToVN;
	std::unordered_map<size_t, size_t> tempToVN;
	std::unordered_map<size_t, size_t> stackObjectToVN;
	std::unordered_map<ConstVNKey, size_t, ConstVNKeyHash> constToVN;
	std::unordered_map<ExprKey, size_t, ExprKeyHash> exprToVN;
	std::unordered_map<StackSlotKey, IRExprConst, StackSlotKeyHash> stackConsts;
	std::unordered_set<const Instruction*> deadInstructions;

	CFGProgram* program;
	std::pmr::polymorphic_allocator<char>* _allocator;
	size_t nextVN = 1;


};
