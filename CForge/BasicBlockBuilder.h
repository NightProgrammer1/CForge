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
			graph = CFG{};
			currentBlock = BasicBlock{};
			labelToBlock.clear();
			block_counter = 0;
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

			std::unordered_map<std::string, size_t> funcLabels;
			funcLabels.reserve(function.blocks.size());
			for (const auto& block : function.blocks) {
				if (!block.label.empty()) {
					funcLabels[block.label] = block.id;
				}
			}

			const auto& blocks = function.blocks;
			for (size_t i = 0; i < blocks.size(); i++)
			{
				const auto& block = blocks[i];
				if (block.ins.empty()) { continue; }
				auto* last = block.ins.back();

				if (auto rcjump = std::get_if<TACRelationalCJump>(&last->expr))
				{
					auto it = funcLabels.find(rcjump->labelFalse);
					if (it == funcLabels.end())
					{
						std::cerr << "Error: Label '" << rcjump->labelFalse << "' not found in function '" << function.name << "'\n";
						exit(EXIT_FAILURE);
					}
					AddEdge(&function, block.id, it->second);
					if (i + 1 < blocks.size())
						AddEdge(&function, block.id, blocks[i + 1].id);
				}
				else if (auto cjump = std::get_if<TACCJump>(&last->expr))
				{
					auto it = funcLabels.find(cjump->labelFalse);
					if (it == funcLabels.end())
					{
						std::cerr << "Error: Label '" << cjump->labelFalse << "' not found in function '" << function.name << "'\n";
						exit(EXIT_FAILURE);
					}
					AddEdge(&function, block.id, it->second);
					if (i + 1 < blocks.size())
						AddEdge(&function, block.id, blocks[i + 1].id);
				}
				else if (auto jump = std::get_if<TACJump>(&last->expr))
				{
					auto it = funcLabels.find(jump->label);
					if (it == funcLabels.end())
					{
						std::cerr << "Error: Label '" << jump->label << "' not found in function '" << function.name << "'\n";
						exit(EXIT_FAILURE);
					}
					if (i + 1 < blocks.size() && jump->label == blocks[i + 1].label) {
						function.blocks[i].ins.pop_back();
						AddEdge(&function, block.id, blocks[i + 1].id);
					}
					else {
						AddEdge(&function, block.id, it->second);
					}
				}
				else if (!std::holds_alternative<TACReturn>(last->expr))
				{
					if (i + 1 < blocks.size())
						AddEdge(&function, block.id, blocks[i + 1].id);
				}
			}
			// ... BFS & prune unreachable blocks ...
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
