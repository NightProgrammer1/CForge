#pragma once
#include "IRTypes.h"
#include <memory_resource>
#include <unordered_set>
#include <unordered_map>

class BasicBlockBuilder
{
	
public:
	 BasicBlockBuilder(const TACProgram& program, std::pmr::monotonic_buffer_resource& arena) : alloc(&arena), instructions(program) {

	}
	CFGProgram Create()
	{
		CFGProgram program;

		program.globals = std::move(instructions.globals);
		for (const auto& tac : instructions.functions)
		{
			
			for (const auto& ins : tac.instructions)
			{
				AnalyseInstruction(ins);
			}
			FinishBlock();
			graph.name = tac.name;
			graph.parameters = tac.parameters;
			graph.stackSize = tac.stackSize;
			program.functions.push_back(std::move(graph));
		}


		std::unordered_set<size_t> visited;
		//Create edges based on the last instruction of each block
		for (auto& function : program.functions)
		{
			if (function.blocks.empty()) { continue; }
			auto blocks = function.blocks;
			for (size_t i = 0; i < blocks.size(); i++)
			{
				auto block = blocks[i];

				if (block.ins.empty()) { continue; };
				auto* last = block.ins.back();
				if (auto rcjump = std::get_if<TACRelationalCJump>(&last->expr))
				{
					if (labelToBlock.find(rcjump->labelFalse) == labelToBlock.end())
					{
						std::cerr << "Error: Label '" << rcjump->labelFalse << "' not found in function '" << function.name << "'\n";
						exit(EXIT_FAILURE);
					}

					AddEdge(&function, block.id, labelToBlock[rcjump->labelFalse]);
					if (i + 1 < blocks.size())// the next block is the true branch
						AddEdge(&function, block.id, blocks[i + 1].id);
				}
				else if (auto cjump = std::get_if<TACCJump>(&last->expr))
				{
					if (labelToBlock.find(cjump->labelFalse) == labelToBlock.end())
					{
						std::cerr << "Error: Label '" << cjump->labelFalse << "' not found in function '" << function.name << "'\n";
						exit(EXIT_FAILURE);
					}

					AddEdge(&function, block.id, labelToBlock[cjump->labelFalse]);
					if (i + 1 < blocks.size())// the next block is the true branch
						AddEdge(&function, block.id, blocks[i + 1].id);
				}
				else if (auto jump = std::get_if<TACJump>(&last->expr))
				{
					if (labelToBlock.find(jump->label) == labelToBlock.end())
					{
						std::cerr << "Error: Label '" << jump->label << "' not found in function '" << function.name << "'\n";
						exit(EXIT_FAILURE);
					}
					if (i + 1 < blocks.size() && jump->label == blocks[i + 1].label) {
						function.blocks[i].ins.pop_back();
						AddEdge(&function, block.id, blocks[i + 1].id);
					}
					else {
						AddEdge(&function, block.id, labelToBlock[jump->label]);
					}
					
				}
				else if (std::holds_alternative<TACReturn>(last->expr))
				{
					// No edges for return statements
				}
				else
				{
					if (i + 1 < blocks.size())// the next block is the true branch
						AddEdge(&function, block.id, blocks[i + 1].id);
				}

			}

			std::unordered_set<size_t> visited;
			std::vector<size_t> worklist;

			size_t entryId = function.blocks.front().id;
			visited.insert(entryId);
			worklist.push_back(entryId);

			while (!worklist.empty())
			{
				size_t currId = worklist.back();
				worklist.pop_back();

				for (const auto& [fromId, toId] : function.edges)
				{
					if (fromId == currId && visited.insert(toId).second)
					{
						worklist.push_back(toId);
					}
				}
			}

			// Remove unreachable blocks
			std::erase_if(function.blocks, [&](const BasicBlock& b) {
				return visited.find(b.id) == visited.end();
				});

			// Remove edges touching any pruned block
			std::erase_if(function.edges, [&](const auto& edge) {
				return visited.find(edge.first) == visited.end() ||
					visited.find(edge.second) == visited.end();
				});

		}
		return program;
	}
private:


	void AddEdge(CFG* func, size_t id, size_t to)
	{
		func->edges.emplace_back(id, to);
	}
	void AnalyseInstruction(Instruction* ins)
	{
		if (std::holds_alternative<TACCJump>(ins->expr) || std::holds_alternative<TACJump>(ins->expr) || std::holds_alternative<TACRelationalCJump>(ins->expr))
		{
			currentBlock.ins.push_back(ins);
			if (currentBlock.label.empty()) {
				currentBlock.label = "B" + std::to_string(block_counter++);
			}
			FinishBlock();
		}
		else if (auto label = std::get_if<TACLabel>(&ins->expr))
		{
			FinishBlock();
			currentBlock.ins.push_back(ins);
			currentBlock.label = label->label;
		}
		else
		{
			currentBlock.ins.push_back(ins);

		}

	}

	void FinishBlock()
	{
		if (currentBlock.ins.empty() && currentBlock.label.empty())
			return;

		currentBlock.id = block_counter++;

		if (!currentBlock.label.empty())
			labelToBlock[currentBlock.label] = currentBlock.id;

		graph.blocks.push_back(std::move(currentBlock));
		currentBlock = BasicBlock{};
	}
	std::pmr::polymorphic_allocator<Instruction> alloc;
	BasicBlock currentBlock = {};
	int block_counter = 0;

	const TACProgram& instructions;
	std::unordered_map<std::string, size_t> labelToBlock;

	CFG graph;
};
