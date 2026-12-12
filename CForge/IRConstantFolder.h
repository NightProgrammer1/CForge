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
	Memory::OperandSize size;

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


class IRConstantFolder {
public:
	IRConstantFolder(CFGProgram& program, std::pmr::polymorphic_allocator<char>& allocator) : program(program), _allocator(&allocator) {}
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
	ConstVNKey MakeConstVNKey(const IRExprConst& c);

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

	std::vector<VNInfo> vnTable; // index 0 unused; vnTable[vn] holds leader + optional constant
	std::unordered_map<size_t, size_t> adressToVN;
	std::unordered_map<size_t, size_t> tempToVN;
	std::unordered_map<size_t, size_t> stackObjectToVN;
	std::unordered_map<ConstVNKey, size_t, ConstVNKeyHash> constToVN;
	std::unordered_map<ExprKey, size_t, ExprKeyHash> exprToVN;
	std::unordered_set<const Instruction*> deadInstructions;

	CFGProgram& program;
	std::pmr::polymorphic_allocator<char>* _allocator;
	size_t nextVN = 1;


};
