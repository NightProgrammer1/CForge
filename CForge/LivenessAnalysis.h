#pragma once
#include "BasicBlockBuilder.h"
#include <unordered_set>
#include <unordered_map>


struct UseDef
{
    std::unordered_set<Register::VReg> use = {};
    std::unordered_set<Register::VReg> def = {};
};

struct BlockLiveness
{
    UseDef useDefs;

    std::unordered_set<Register::VReg> liveIn = {};
    std::unordered_set<Register::VReg> liveOut = {};
};
struct InstructionLiveness
{
    std::unordered_set<size_t> liveIn;
    std::unordered_set<size_t> liveOut;
};


struct LiveInterval
{
    size_t start = SIZE_MAX;
    size_t end = 0;

    bool crossesCall = false;
};

struct StackUseDef
{
    std::unordered_set<size_t> use;
    std::unordered_set<size_t> def;
};

struct StackBlockLiveness
{
    StackUseDef useDefs;
    std::unordered_set<size_t> liveIn;
    std::unordered_set<size_t> liveOut;
};


class LivenessAnalysis
{
public:
    


    size_t ComputeLiveStackObjectSize(MachineFunction& function) {
		auto liveStacks = CollectLiveStackObjects(function.cfg);

        
        size_t totalBytes = 0;
        for (const auto& obj : function.stackObjects) // replace with your StackObject container
        {
            if (!liveStacks.contains(obj.id))
                continue;

            // If StackObject has an `alignment` field, align before adding `obj.size`
            totalBytes = Memory::AlignTo(totalBytes, obj.alignment);
            totalBytes += obj.size;
        }

        return Memory::AlignTo(totalBytes, 16);
        
    }
    std::unordered_map<size_t, StackBlockLiveness> AnalyzeAndEliminateDeadStores(CFG& cfg)
    {
		info.clear();
        // 1. Compute USE / DEF per block (USE before DEF on each instruction)
        for (auto& block : cfg.blocks)
        {
            auto& blockInfo = info[block.id];

            for (auto* ins : block.ins)
            {
                if (auto ud = Collect(ins))
                {
                    for (const auto& stackId : ud->stack.use)
                    {
                        if (!blockInfo.useDefs.def.contains(stackId))
                            blockInfo.useDefs.use.insert(stackId);
                    }

                    for (const auto& stackId : ud->stack.def)
                    {
                        blockInfo.useDefs.def.insert(stackId);
                    }
                }
            }
        }

        // 2. Backward fixpoint iteration for liveIn / liveOut
        bool changed = true;
        while (changed)
        {
            changed = false;

            for (auto it = cfg.blocks.rbegin(); it != cfg.blocks.rend(); ++it)
            {
                auto& block = *it;
                auto& B = info[block.id];

                auto oldLiveIn = B.liveIn;
                auto oldLiveOut = B.liveOut;

                B.liveOut.clear();
                for (auto successor : GetSuccessors(cfg, block.id))
                {
                    auto succIt = info.find(successor);
                    if (succIt != info.end())
                    {
                        B.liveOut.insert(succIt->second.liveIn.begin(), succIt->second.liveIn.end());
                    }
                }

                B.liveIn = B.useDefs.use;
                for (const auto& stackId : B.liveOut)
                {
                    if (!B.useDefs.def.contains(stackId))
                        B.liveIn.insert(stackId);
                }

                if (B.liveIn != oldLiveIn || B.liveOut != oldLiveOut)
                {
                    changed = true;
                }
            }
        }

        // 3. Backward per-instruction walk to eliminate dead stores to StackObjects
        for (auto& block : cfg.blocks)
        {
            auto live = info[block.id].liveOut;

            for (size_t idx = block.ins.size(); idx-- > 0; )
            {
                auto* ins = block.ins[idx];
                auto ud = Collect(ins);

                if (ud && !HasSideEffects(ins) &&
                    ud->stack.def.size() == 1 &&
                    ud->stack.use.empty() &&
                    ud->vreg.use.empty())
                {
                    size_t defStackId = *ud->stack.def.begin();
                    if (!live.contains(defStackId))
                    {
                        block.ins.erase(block.ins.begin() + static_cast<std::ptrdiff_t>(idx));
                        continue;
                    }
                }

                if (ud)
                {
                    for (size_t id : ud->stack.def)
                        live.erase(id);
                    for (size_t id : ud->stack.use)
                        live.insert(id);
                }
            }
        }

        EraseDeadInstructions(cfg);
        return info;
    }
    std::unordered_set<size_t> CollectLiveStackObjects(const CFG& cfg)
    {
        std::unordered_set<size_t> liveStacks;

        for (const auto& block : cfg.blocks)
        {
            for (auto* ins : block.ins)
            {
                if (auto ud = Collect(ins))
                {
                    liveStacks.insert(ud->stack.use.begin(), ud->stack.use.end());
                    liveStacks.insert(ud->stack.def.begin(), ud->stack.def.end());
                }
            }
        }

        return liveStacks;
    }
    std::vector<std::pair<Register::VReg, LiveInterval>>
        GetLiveIntervals(
            const MachineFunction& func)
    {

        std::unordered_map<Register::VReg, LiveInterval> intervalMap;
        std::vector<size_t> callPositions;
        size_t position = 1;

        for (const auto& param : func.parameters) {
            LiveInterval interval;
            interval.start = 0;
            interval.end = 0;
            intervalMap[Register::VReg{ param }] = interval;
        }
        for (const auto& block : func.cfg.blocks)
        {
            for (auto* ins : block.ins)
            {
                if (std::holds_alternative<TACCall>(ins->expr)) {
                    callPositions.push_back(position);
                }
                

                if (auto ud = Collect(ins))
                {
                   
                    for (const auto& vreg : ud->vreg.def)
                    {
                        auto& interval = intervalMap[vreg];

                        interval.start = std::min(interval.start, position);
                        interval.end = std::max(interval.end, position);

                    }
                    for (const auto& vreg : ud->vreg.use)
                    {
                        auto& interval = intervalMap[vreg];

                        interval.start = std::min(interval.start, position);
                        interval.end = std::max(interval.end, position);
                    }
                    
                }
                position++;
            }
        }
        for (auto& [vreg, interval] : intervalMap)
        {
            for (size_t callPos : callPositions)
            {
                if (interval.start < callPos && interval.end > callPos)
                {
                    interval.crossesCall = true;
                    break;
                }
            }
        }
        std::vector<std::pair<Register::VReg, LiveInterval>> intervals;

        for (auto& [vreg, interval] : intervalMap)
        {
            intervals.emplace_back(vreg, interval);
        }

      
        return intervals;
    }
private:

	void EraseDeadInstructions(CFG& function) {
        // Collect temp IDs that are actually read (used) anywhere in the function
        std::unordered_set<size_t> usedTemps;
        CollectUsedTemps(function, usedTemps);

        // Erase pure temp-defining instructions whose dst temp is never read
        for (auto& block : function.blocks) {
            for (size_t i = block.ins.size(); i-- > 0; ) {
                Instruction* ins = block.ins[i];
                if (!ins) continue;

                if (auto* bin = std::get_if<TACBinop>(&ins->expr)) {
                    if (auto* temp = std::get_if<IRExprTemp>(&bin->dst->expr)) {
                        if (!usedTemps.contains(temp->virtualRegister.id)) {
                            block.ins.erase(block.ins.begin() + static_cast<ptrdiff_t>(i));
                        }
                    }
                }
                else if (auto* mv = std::get_if<TACMove>(&ins->expr)) {
                    if (auto* temp = std::get_if<IRExprTemp>(&mv->dst->expr)) {
                        if (!usedTemps.contains(temp->virtualRegister.id)) {
                            block.ins.erase(block.ins.begin() + static_cast<ptrdiff_t>(i));
                        }
                    }
                }
            }
        }
	}
    void CollectUsedTemps(const CFG& function, std::unordered_set<size_t>& usedTemps) const {
        auto addOperandTemps = [&](const IRExpr* expr) {
            if (!expr) return;
            if (const auto* t = std::get_if<IRExprTemp>(&expr->expr)) {
                usedTemps.insert(t->virtualRegister.id);
            }
            else if (const auto* mem = std::get_if<IRExprMem>(&expr->expr)) {
                if (mem->address) {
                    if (const auto* addrTemp = std::get_if<IRExprTemp>(&mem->address->expr)) {
                        usedTemps.insert(addrTemp->virtualRegister.id);
                    }
                }
            }
            else if (const auto* addr = std::get_if<IRExprAddressOf>(&expr->expr)) {
                if (addr->object) {
                    if (const auto* objTemp = std::get_if<IRExprTemp>(&addr->object->expr)) {
                        usedTemps.insert(objTemp->virtualRegister.id);
                    }
                }
            }
            };

        for (const auto& block : function.blocks) {
            for (const auto* ins : block.ins) {
                if (!ins) continue;

                if (const auto* bin = std::get_if<TACBinop>(&ins->expr)) {
                    addOperandTemps(bin->left);
                    addOperandTemps(bin->right);
                }
                else if (const auto* move = std::get_if<TACMove>(&ins->expr)) {
                    addOperandTemps(move->src);
                    // If move->dst writes through memory rather than a bare temp, its address is read.
                    if (move->dst && !std::holds_alternative<IRExprTemp>(move->dst->expr)) {
                        addOperandTemps(move->dst);
                    }
                }
                else if (const auto* moveMem = std::get_if<TACMoveMem>(&ins->expr)) {
                    addOperandTemps(moveMem->src);
                    addOperandTemps(moveMem->dst);
                }
                else if (const auto* load = std::get_if<TACLoad>(&ins->expr)) {
                    addOperandTemps(load->src);
                }
                else if (const auto* addrOf = std::get_if<TACAddressOf>(&ins->expr)) {
                    addOperandTemps(addrOf->object);
                }
                else if (const auto* call = std::get_if<TACCall>(&ins->expr)) {
                    for (const auto* arg : call->args) {
                        addOperandTemps(arg);
                    }
                    if (call->dst && !std::holds_alternative<IRExprTemp>(call->dst->expr)) {
                        addOperandTemps(call->dst);
                    }
                }
                else if (const auto* ret = std::get_if<TACReturn>(&ins->expr)) {
                    addOperandTemps(ret->value);
                }
            }
        }
    }
    std::vector<size_t> GetSuccessors(const CFG& cfg, size_t blockId)
    {
        std::vector<size_t> successors;

        for (const auto& edge : cfg.edges)
        {
            if (edge.first == blockId)
                successors.push_back(edge.second);
        }

        return successors;
    }

   
    typedef std::variant<Register::VReg, size_t> Uses;

    struct UseDefResult
    {
        UseDef vreg;
        StackUseDef stack;
    };
    static bool HasSideEffects(Instruction* ins)
    {
        if (!ins) return true;
        return std::holds_alternative<TACCall>(ins->expr) ||
            std::holds_alternative<TACMoveMem>(ins->expr) ||
            std::holds_alternative<TACReturn>(ins->expr) ||
            std::holds_alternative<TACJump>(ins->expr) ||
            std::holds_alternative<TACCJump>(ins->expr) ||
            std::holds_alternative<TACRelationalCJump>(ins->expr);
    }
    static void AddDef(UseDefResult& out, const std::optional<Uses>& item)
    {
        if (!item) return;
        if (auto vreg = std::get_if<Register::VReg>(&*item))
        {
            out.vreg.def.insert(*vreg);
        }
        else if (auto stackId = std::get_if<size_t>(&*item))
        {
            out.stack.def.insert(*stackId);
        }
    }

    static void AddUse(UseDefResult& out, const std::optional<Uses>& item)
    {
        if (!item) return;
        if (auto vreg = std::get_if<Register::VReg>(&*item))
        {
            out.vreg.use.insert(*vreg);
        }
        else if (auto stackId = std::get_if<size_t>(&*item))
        {
            out.stack.use.insert(*stackId);
        }
    }

    std::optional<UseDefResult> Collect(Instruction* ins)
    {
        if (!ins) return {};
        UseDefResult out;

        if (auto move = std::get_if<TACMove>(&ins->expr))
        {
            AddDef(out, CollectUses(move->dst));
            AddUse(out, CollectUses(move->src));
            return out;
        }
        else if (auto move = std::get_if<TACMoveMem>(&ins->expr))
        {
            // Writing to memory reads the destination address/pointer and source value,
            // rather than directly overwriting a single StackObject slot.
            AddUse(out, CollectUses(move->dst));
            AddUse(out, CollectUses(move->src));
            return out;
        }
        else if (auto addressOf = std::get_if<TACAddressOf>(&ins->expr))
        {
            AddDef(out, CollectUses(addressOf->dst));
            // Taking &obj keeps the StackObject alive as a use.
            AddUse(out, CollectUses(addressOf->object));
            return out;
        }
        else if (auto bin = std::get_if<TACBinop>(&ins->expr))
        {
            AddDef(out, CollectUses(bin->dst));
            AddUse(out, CollectUses(bin->left));
            AddUse(out, CollectUses(bin->right));
            return out;
        }
        else if (auto cjump = std::get_if<TACCJump>(&ins->expr))
        {
            AddUse(out, CollectUses(cjump->cond));
            return out;
        }
        else if (auto rcjump = std::get_if<TACRelationalCJump>(&ins->expr))
        {
            AddUse(out, CollectUses(rcjump->left));
            AddUse(out, CollectUses(rcjump->right));
            return out;
        }
        else if (auto ret = std::get_if<TACReturn>(&ins->expr))
        {
            if (ret->value)
                AddUse(out, CollectUses(ret->value));
            return out;
        }
        else if (auto call = std::get_if<TACCall>(&ins->expr))
        {
            if (call->dst)
                AddDef(out, CollectUses(call->dst));
            for (auto arg : call->args)
            {
                if (arg)
                    AddUse(out, CollectUses(arg));
            }
            return out;
        }
        else if (auto load = std::get_if<TACLoad>(&ins->expr))
        {
            AddDef(out, CollectUses(load->dst));
            AddUse(out, CollectUses(load->src));
            return out;
        }

        return {};
    }

    std::optional<Uses> CollectUses(IRExpr* src)
    {
        if (!src) return {};

        if (auto temp = std::get_if<IRExprTemp>(&src->expr))
        {
            return temp->virtualRegister;
        }
        else if (auto mem = std::get_if<IRExprMem>(&src->expr))
        {
            return CollectUses(mem->address);
        }
        else if (auto stack = std::get_if<IRExprStackObject>(&src->expr))
        {
            return stack->id.id;
        }

        return {};
    }
    std::unordered_map<size_t, StackBlockLiveness> info;
};