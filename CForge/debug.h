#include "include/fmt/format.h"
#include <chrono>
#include <bits/fs_fwd.h>

class ScopedTimer {
public:
	ScopedTimer(const std::string& name, bool enabled)
		: name_(name), enabled_(enabled), start_(std::chrono::high_resolution_clock::now()) {
	}

	~ScopedTimer() {
		if (!enabled_) return;

		auto end = std::chrono::high_resolution_clock::now();
		auto duration_us = std::chrono::duration_cast<std::chrono::microseconds>(end - start_).count();
		double duration_ms = static_cast<double>(duration_us) / 1000.0;

		
		fmt::print("[Profile] {}: {:.3f} ms ({} µs)\n", name_, duration_ms, duration_us);
	}

private:
	std::string name_;
	bool enabled_;
	std::chrono::time_point<std::chrono::high_resolution_clock> start_;
};



//                                                                                                                                            //
//                                                                                                                                            //
//                                                                                                                                            //
//  -------------------------------------------------------------------PRINTER--------------------------------------------------------------  //
//                                                                                                                                            //
//                                                                                                                                            //
//                                                                                                                                            //

void PrintIndent(int indent) {
    for (int i = 0; i < indent; ++i) {
        fmt::print("  ");
    }
}
// --- ANSI Color Constants ---
constexpr const char* COL_RESET = "\033[0m";
constexpr const char* COL_TREE = "\033[90m"; 
constexpr const char* COL_EXPR = "\x1b[38;5;14m"; 
constexpr const char* COL_STMT = "\x1b[38;5;9m"; 
constexpr const char* COL_LIT = "\033[32m"; 
constexpr const char* COL_OP = "\033[33m"; 
constexpr const char* COL_TYPE = "\033[35m"; 
constexpr const char* COL_FIELD = "\x1b[38;5;33m";
void PrintBranch(const std::string& prefix, bool is_last, const std::string& text) {
    std::string branch = is_last ? "└── " : "├── ";
    fmt::print("{}{}{}{}{}\n", COL_TREE, prefix, branch, COL_RESET, text);
}

void PrintNode(const NodeExpr* expr, const std::string& prefix, bool is_last);
void PrintNode(const NodeExpr* expr, const std::string& prefix, bool is_last) {
    if (!expr) return;

    std::string type_suffix = "";
    if (expr->type) {
        type_suffix = fmt::format(" {}[{}{}{}]", COL_TYPE, COL_LIT, expr->type.ToString(), COL_RESET);
    }

    struct Visitor {
        std::string prefix;
        bool is_last;
        std::string type_suffix;

		void operator()(const NodeExprLiteral& lit) const {
			std::string val_str = std::visit([](auto&& v) {
				return fmt::format("{}", v);
				}, lit.value);

			std::string text = fmt::format("{}Literal{}: {}{}{}{}", COL_EXPR, COL_RESET, COL_LIT, val_str, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);
		}
        void operator()(const NodeExprIdent& ident) const {
            std::string text = fmt::format("{}Identifier{}({}{}{}){}", COL_EXPR, COL_RESET, COL_LIT, ident.name, COL_RESET, type_suffix);
            PrintBranch(prefix, is_last, text);
        }
        void operator()(const NodeExprBinary& bin) const {
            std::string text = fmt::format("{}BinaryExpr{} ({}{}{}){}", COL_EXPR, COL_RESET, COL_OP, Tokenizer::ToString(bin.op), COL_RESET, type_suffix);
            PrintBranch(prefix, is_last, text);

            std::string next_prefix = prefix + (is_last ? "     " : "│    ");
            PrintNode(bin.left, next_prefix, false);
            PrintNode(bin.right, next_prefix, true);
        }
        void operator()(const NodeExprCompare& comp) const {
            std::string text = fmt::format("{}CompareExpr{} ({}{}{}){}", COL_EXPR, COL_RESET, COL_OP, Tokenizer::ToString(comp.op), COL_RESET, type_suffix);
            PrintBranch(prefix, is_last, text);

            std::string next_prefix = prefix + (is_last ? "     " : "│    ");
            PrintNode(comp.left, next_prefix, false);
            PrintNode(comp.right, next_prefix, true);
        }
        void operator()(const NodeExprVoid&) const {
            PrintBranch(prefix, is_last, fmt::format("{}VoidExpr{}{}", COL_EXPR, COL_RESET, type_suffix));
        }
        void operator()(const NodeExprUnary& unary) const {
            std::string text = fmt::format("{}UnaryExpr{} ({}{}{}){}", COL_EXPR, COL_RESET, COL_OP, Tokenizer::ToString(unary.op), COL_RESET, type_suffix);
            PrintBranch(prefix, is_last, text);

            std::string next_prefix = prefix + (is_last ? "     " : "│    ");
            PrintNode(unary.expr, next_prefix, true);
        }
		

		void operator()(const NodeMemberAccess& access) const {
			auto dot = access.isArrow ? "->" : ".";
			std::string member = access.resolvedField ? access.resolvedField->name : "<unresolved>";
			std::string text = fmt::format(
				"{}Access{} ({}{}{}{}) {}",
				COL_EXPR, COL_RESET, COL_OP, dot, COL_RESET, member, type_suffix
			);
			PrintBranch(prefix, is_last, text);

			if (access.base) {
				std::string next_prefix = prefix + (is_last ? "     " : "│    ");
				PrintNode(access.base, next_prefix, true);
			}
		}
		void operator()(const NodeExprTernary& tenary) {
			std::string text = fmt::format("{}TenaryExpr{}{}", COL_EXPR, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			PrintNode(tenary.condition, next_prefix, false);
			PrintNode(tenary.left, next_prefix, false);
			PrintNode(tenary.right, next_prefix, true);

		}
        void operator()(const NodeExprCall& call) const {
            std::string text = fmt::format("{}CallExpr{}{}", COL_EXPR, COL_RESET, type_suffix);
            PrintBranch(prefix, is_last, text);

            std::string next_prefix = prefix + (is_last ? "     " : "│    ");
            for (size_t i = 0; i < call.args.size(); ++i) {
                PrintNode(call.args[i], next_prefix, i == call.args.size() - 1);
            }
        }
        void operator()(const NodeExprAssignment& assign) const {
            PrintBranch(prefix, is_last, fmt::format("{}AssignmentExpr{}{}", COL_EXPR, COL_RESET, type_suffix));
            std::string next_prefix = prefix + (is_last ? "     " : "│    ");

            PrintNode(assign.target, next_prefix, false);
            PrintNode(assign.expr, next_prefix, true);
        }
        void operator()(const NodeExprInitList& list) const {
            PrintBranch(prefix, is_last, fmt::format("{}InitListExpr{}{}", COL_EXPR, COL_RESET, type_suffix));
            std::string next_prefix = prefix + (is_last ? "     " : "│    ");

            for (size_t i = 0; i < list.values.size(); i++) {
                PrintNode(list.values[i], next_prefix, i == list.values.size() - 1);
            }
        }
		void operator()(const NodeExprArrayAccess& access) const {
			std::string target_label;
			bool print_base_as_child = false;

			if (!access.array) {
				target_label = "<null>";
			}
			else if (auto ident = std::get_if<NodeExprIdent>(&access.array->var)) {
				target_label = ident->name;
			}
			else if (auto member = std::get_if<NodeMemberAccess>(&access.array->var)) {
				target_label = member->isArrow ? "->" : ".";
				if (member->resolvedField) {
					target_label += member->resolvedField->name;
				}
				print_base_as_child = true;
			}
			else {
				target_label = "<expr>";
				print_base_as_child = true;
			}

			std::string text = fmt::format(
				"{}ArrayAccessExpr{}({}{}{}){}",
				COL_EXPR, COL_RESET, COL_LIT, target_label, COL_RESET, type_suffix
			);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			const size_t child_count = access.indices.size() + (print_base_as_child ? 1 : 0);
			size_t child_idx = 0;

			if (print_base_as_child && access.array) {
				PrintNode(access.array, next_prefix, ++child_idx == child_count);
			}

			for (const auto& idx : access.indices) {
				PrintNode(idx, next_prefix, ++child_idx == child_count);
			}
		}
        
    } visitor{ prefix, is_last, type_suffix };

    std::visit(visitor, expr->var);
}
void PrintFunction(const NodeFunction& func, bool is_last_func)
{
	std::string func_text = fmt::format("{}FunctionDecl{}: {}{} (returns: {}{}{})",
		COL_RESET, COL_RESET, COL_LIT, func.name, COL_TYPE, TypeInfo::TypeToString(func.retType), COL_RESET);

	PrintBranch("", is_last_func, func_text);

	std::string func_prefix = is_last_func ? "     " : "│    ";
	const auto& statements = func.body->statements;

	for (size_t j = 0; j < statements.size(); ++j) {
		bool is_last_stmt = (j == statements.size() - 1);

		if (auto stat = std::get_if<NodeStatement*>(&statements[j])) {
			struct StmtVisitor {
				std::string prefix;
				bool is_last;

				void operator()(const NodeStatementExit&) const {
					PrintBranch(prefix, is_last, fmt::format("{}StatementExit{}", COL_STMT, COL_RESET));
				}
				void operator()(const NodeStatementVar& var) const {
					std::string type_str = "";
					std::string size_str = "";

					if (var.type) {
						type_str = fmt::format(" elem: {}{}{}", COL_TYPE, var.type.ToString(), COL_RESET);

						auto baseType = TypeInfo::GetBaseType(var.type);
						if (baseType && baseType.Size() > 0) {
							size_str = fmt::format(" size: {}{}{}", COL_LIT, var.type.Size(), COL_RESET);
						}
					}

					// Dynamically label as array or scalar variable
					std::string label = TypeInfo::IsArray(var.type) ? "StatementArray" : "StatementVar";

					std::string text = fmt::format("{}{}{}: {}{}{}{}{}",
						COL_STMT, label, COL_RESET,
						COL_LIT, var.name, COL_RESET,
						type_str, size_str);

					PrintBranch(prefix, is_last, text);

					if (var.initializer) {
						std::string next_prefix = prefix + (is_last ? "     " : "│    ");
						PrintNode(var.initializer, next_prefix, true);
					}
				}
				void operator()(const NodeBlock& block) const {
					PrintBranch(prefix, is_last, fmt::format("{}CompoundStmt{}", COL_STMT, COL_RESET));
					for (size_t k = 0; k < block.statements.size(); ++k) {
						std::string next_prefix = prefix + (is_last ? "     " : "│    ");

						if (auto stat = std::get_if<NodeStatement*>(&block.statements[k])) {
							if (!*stat) continue;

							std::visit(StmtVisitor{ next_prefix, k == block.statements.size() - 1 }, (*stat)->stat);
						}
						else if (auto struct_ = std::get_if<NodeStruct*>(&block.statements[k])) {
							if (!*struct_) continue;
							std::string struc = fmt::format(
								"{}Struct{}: {}{}{}",
								COL_TYPE, COL_RESET, COL_LIT, (*struct_)->name, COL_RESET
							);
							PrintBranch(next_prefix, k == block.statements.size() - 1, struc);

							for (size_t i = 0; i < (*struct_)->fields.size(); i++) {
								const auto& field = (*struct_)->fields[i];
								const bool last = (i == (*struct_)->fields.size() - 1);
								std::string field_def = fmt::format(
									"{}Field{}: {}{} ({}){}",
									COL_FIELD, COL_RESET, COL_LIT, field.name, field.type.ToString(), COL_RESET
								);
								PrintBranch(next_prefix, last, field_def);
							}
						}
					}
				}
				void operator()(const NodeStatementIf& _if) const {
					PrintBranch(prefix, is_last, fmt::format("{}IfStmt{}", COL_STMT, COL_RESET));
					std::string next_prefix = prefix + (is_last ? "     " : "│    ");

					// Print condition first
					PrintNode(_if.condition, next_prefix, _if.thenBody == nullptr && _if.elseBody == nullptr);

					if (_if.thenBody) {
						std::visit(StmtVisitor{ next_prefix, _if.elseBody == nullptr }, _if.thenBody->stat);
					}
					if (_if.elseBody) {
						std::visit(StmtVisitor{ next_prefix, true }, _if.elseBody->stat);
					}
				}
				void operator()(const NodeStatementWhile& _while) const {
					PrintBranch(prefix, is_last, fmt::format("{}WhileStmt{}", COL_STMT, COL_RESET));
					std::string next_prefix = prefix + (is_last ? "     " : "│    ");

					PrintNode(_while.condition, next_prefix, false);

					if (_while.body) {
						std::visit(StmtVisitor{ next_prefix, _while.update == nullptr }, _while.body->stat);
					}
					if (_while.update) {
						PrintNode(_while.update, next_prefix, true);
					}
				}
				void operator()(const NodeStatementBreak&) const {
					PrintBranch(prefix, is_last, fmt::format("{}StatementBreak{}", COL_STMT, COL_RESET));
				}
				void operator()(const NodeStatementContinue&) const {
					PrintBranch(prefix, is_last, fmt::format("{}StatementContinue{}", COL_STMT, COL_RESET));
				}
				void operator()(const NodeStatementExpr& expr) const {
					PrintBranch(prefix, is_last, fmt::format("{}StatementExpr{}", COL_STMT, COL_RESET));
					std::string next_prefix = prefix + (is_last ? "     " : "│    ");
					PrintNode(expr.expr, next_prefix, true);
				}
				void operator()(const NodeStatementReturn& ret) const {
					PrintBranch(prefix, is_last, fmt::format("{}ReturnStmt{}", COL_STMT, COL_RESET));
					if (ret.expr) {
						std::string next_prefix = prefix + (is_last ? "     " : "│    ");
						PrintNode(ret.expr, next_prefix, true);
					}
				}
				void operator()(const NodeStatementAssignment& assign) const {
					PrintBranch(prefix, is_last, fmt::format("{}StatementAssignment{}", COL_STMT, COL_RESET));
					std::string next_prefix = prefix + (is_last ? "     " : "│    ");

					PrintNode(assign.target, next_prefix, false);
					PrintNode(assign.expr, next_prefix, true);
				}
				void operator()(const NodeStamentSwitch& _switch) const {

				}
			} stmt_visitor{ func_prefix, is_last_stmt };
			std::visit(stmt_visitor, (*stat)->stat);
		}

			else if (auto struct_ = std::get_if<NodeStruct*>(&statements[j])) {
				if (!*struct_) continue;
				std::string struc = fmt::format(
					"{}Struct{}: {}{}{}",
					COL_TYPE, COL_RESET, COL_LIT, (*struct_)->name, COL_RESET
				);
				PrintBranch(func_prefix, is_last_stmt, struc);

				for (size_t i = 0; i < (*struct_)->fields.size(); i++) {
					const auto& field = (*struct_)->fields[i];
					const bool last = (i == (*struct_)->fields.size() - 1);
					std::string field_def = fmt::format(
						"{}Field{}: {}{} ({}){}",
						COL_FIELD, COL_RESET, COL_LIT, field.name, field.type.ToString(), COL_RESET
					);
					PrintBranch(func_prefix, last, field_def);
				}
			}
	}
}

void PrintAST(const NodeProg& prog) {
	fmt::print("{}[TranslationUnit]{}\n", COL_EXPR, COL_RESET);

	std::string base_prefix = "";
	std::string child_prefix = base_prefix + "    ";

	for (size_t i = 0; i < prog.items.size(); ++i) {
		bool last_item = (i == prog.items.size() - 1);
		const auto& item = prog.items[i];

		bool print_global_space = false;
		if (std::holds_alternative<NodeStatementVar*>(item.decl)) {
			if (i == 0 || std::holds_alternative<NodeFunction*>(prog.items[i - 1].decl)) {
				print_global_space = true;
			}
		}
		if (std::holds_alternative<NodeTypedef*>(item.decl)) {
			if (i == 0 || std::holds_alternative<NodeFunction*>(prog.items[i - 1].decl)) {
				print_global_space = true;
			}
		}
		if (std::holds_alternative<NodeStruct*>(item.decl)) {
			if (i == 0 || std::holds_alternative<NodeFunction*>(prog.items[i - 1].decl)) {
				print_global_space = true;
			}
		}
		if (print_global_space) {
			bool global_space_is_last = true;
			for (size_t j = i + 1; j < prog.items.size(); ++j) {
				if (std::holds_alternative<NodeFunction*>(prog.items[j].decl)) {
					global_space_is_last = false;
					break;
				}
			}
			PrintBranch(base_prefix, global_space_is_last, fmt::format("{0}GlobalSpace{0}", COL_RESET));
		}

		std::visit([&](auto* node) {
			using T = std::decay_t<decltype(*node)>;

			if constexpr (std::is_same_v<T, NodeFunction>) {
				bool is_last_func = true;
				for (size_t j = i + 1; j < prog.items.size(); ++j) {
					if (std::holds_alternative<NodeFunction*>(prog.items[j].decl)) {
						is_last_func = false;
						break;
					}
				}
				PrintFunction(*node, is_last_func);
			}
			else if constexpr (std::is_same_v<T, NodeStruct>) {
				bool is_last_struct = last_item;
				if (!last_item && std::holds_alternative<NodeFunction*>(prog.items[i + 1].decl)) {
					is_last_struct = true;
				}
				std::string struct_ = fmt::format(
					"{}Struct{}: {}{}{}",
					COL_TYPE, COL_RESET, COL_LIT, node->name, COL_RESET
				);
				PrintBranch(child_prefix, is_last_struct, struct_);

				std::string next_prefix = child_prefix + (is_last_struct ? "     " : "│    ");
				for (size_t i = 0; i < node->fields.size(); i++) {
					const auto& field = node->fields[i];
					const bool last = (i == node->fields.size() - 1);
					std::string field_def = fmt::format(
						"{}Field{}: {}{} ({}){}",
						COL_FIELD, COL_RESET, COL_LIT, field.name, field.type.ToString(), COL_RESET
					);
					PrintBranch(next_prefix, last, field_def);
				}
			}
			else if constexpr (std::is_same_v<T, NodeTypedef>) {

				bool is_last = last_item;
				if (!last_item && std::holds_alternative<NodeFunction*>(prog.items[i + 1].decl)) {
					is_last = true;
				}
				std::string type_def = fmt::format("{}TypeDef{}: {}{} (type: {}{}{})",
					COL_RESET, COL_RESET, COL_LIT, node->alias, COL_TYPE, node->targetType.ToString(), COL_RESET);


				PrintBranch(child_prefix, is_last, type_def);

			}
			else if constexpr (std::is_same_v<T, NodeStatementVar>) {
				bool is_last_var = last_item;
				if (!last_item && std::holds_alternative<NodeFunction*>(prog.items[i + 1].decl)) {
					is_last_var = true;
				}

				std::string type_str = "";
				std::string size_str = "";

				if (node->type) {
					type_str = fmt::format(" elem: {}{}{}", COL_TYPE, node->type.ToString(), COL_RESET);

					auto baseType = TypeInfo::GetBaseType(node->type);
					if (baseType && baseType.Size() > 0) {
						size_str = fmt::format(" size: {}{}{}", COL_LIT, baseType.Size(), COL_RESET);
					}
				}

				std::string label = TypeInfo::IsArray(node->type) ? "StatementArray" : "StatementVar";

				std::string text = fmt::format("{}{}{}: {}{}{}{}{}",
					COL_STMT, label, COL_RESET,
					COL_LIT, node->name, COL_RESET,
					type_str, size_str);

				PrintBranch(child_prefix, is_last_var, text);

				if (node->initializer) {
					std::string next_prefix = child_prefix + (is_last_var ? "     " : "│    ");
					PrintNode(node->initializer, next_prefix, true);
				}
			}
			}, item.decl);
	}

	
}


//--------------------------------------------------------------------------------------------------------------//
//                                                                                                              //
//                                                IR			                                                //
//                                                                                                              //
//--------------------------------------------------------------------------------------------------------------//
void PrintIRNode(const IRExpr* expr, const std::string& prefix, bool is_last) {
	if (!expr) return;
	std::string type_suffix = "";
	if (expr->type) {
		type_suffix = fmt::format(" {}[{}{}{}]", COL_TYPE, COL_LIT, expr->type.ToString(), COL_RESET);
	}
	struct Visitor {
		std::string prefix;
		bool is_last;
		std::string type_suffix;

		void operator()(const IRExprConst& c) const {
			std::string val_str = std::visit([](auto&& v) {
				return fmt::format("{}", v);
				}, c.data);
			std::string text = fmt::format("{}IRExprConst{}: {}{}{}{}", COL_EXPR, COL_RESET, COL_LIT, val_str, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);
		}
		
		void operator()(const IRExprTemp& t) const {
			std::string text = fmt::format("{}IRExprTemp{}: t{}{}{}{}", COL_EXPR, COL_RESET, COL_LIT, t.virtualRegister.id, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);
		}
		void operator()(const IRExprBinop& binop) const {
			std::string op_str = "";
			std::string text = fmt::format("{}IRExprBinop{} ({}{}{}){}", COL_EXPR, COL_RESET, COL_OP, op_str, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			PrintIRNode(binop.left, next_prefix, false);
			PrintIRNode(binop.right, next_prefix, true);
		}
		void operator()(const IRExprMem& mem) const {
			std::string text = fmt::format("{}IRExprMem{}{}", COL_EXPR, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);
			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			PrintIRNode(mem.address, next_prefix, true);
		}
		void operator()(const IRExprCall& call) const {
			std::string text = fmt::format("{}IRExprCall{}{}", COL_EXPR, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);
			std::string next_prefix = prefix + (is_last ? "     " : "│    ");

			std::string text2 = fmt::format("{}Function{}: {}{}{}{}", COL_EXPR, COL_RESET, COL_LIT, call.func_name, COL_RESET, type_suffix);
			PrintBranch(next_prefix, is_last, text2);
			for (size_t i = 0; i < call.args.size(); ++i) {
				PrintIRNode(call.args[i], next_prefix, i == call.args.size() - 1);
			}
		}
		void operator()(const IRExprAddressOf& addr) const {
			std::string text = fmt::format("{}IRExprAddressOf{}{}", COL_EXPR, COL_RESET, type_suffix);
			PrintBranch(prefix, is_last, text);
			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			PrintIRNode(addr.object, next_prefix, true);
		}
		void operator()(const IRAddress& global) const {
			//std::string text = fmt::format("{}IRExprGlobal{}: {}{}{}{}", COL_EXPR, COL_RESET, COL_LIT, global.name, COL_RESET, type_suffix);
			//PrintBranch(prefix, is_last, text);
		}

	} visitor{ prefix, is_last, type_suffix };

	std::visit(visitor, expr->expr);
}

void PrintInstruction(const Instruction& ins, const std::string& prefix, bool is_last) {
	struct Visitor {
		std::string prefix;
		bool is_last;
		void operator()(const TACBinop& binop) const {
			std::string op_str = BinaryOpToString(binop.op);
			std::string text = fmt::format("{}TACBinop{} ({}{}{})", COL_STMT, COL_RESET, COL_OP, op_str, COL_RESET);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");

			PrintBranch(next_prefix, false, fmt::format("{}dest:{}", COL_TYPE, COL_RESET));
			std::string dest_prefix = next_prefix + "    ";
			PrintIRNode(binop.dst, dest_prefix, true);

			PrintBranch(next_prefix, false, fmt::format("{}left:{}", COL_TYPE, COL_RESET));
			std::string left_prefix = next_prefix + "    ";
			PrintIRNode(binop.left, left_prefix, true);

			PrintBranch(next_prefix, true, fmt::format("{}right:{}", COL_TYPE, COL_RESET));
			std::string right_prefix = next_prefix + "    ";
			PrintIRNode(binop.right, right_prefix, true);
		}
		void operator()(const TACMove& move) const {
			std::string text = fmt::format("{}TACMove{}", COL_STMT, COL_RESET);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");

			PrintBranch(next_prefix, false, fmt::format("{}dst:{}", COL_TYPE, COL_RESET));
			std::string dst_prefix = next_prefix + "    ";
			PrintIRNode(move.dst, dst_prefix, true);

			PrintBranch(next_prefix, true, fmt::format("{}src:{}", COL_TYPE, COL_RESET));
			std::string src_prefix = next_prefix + "    ";
			PrintIRNode(move.src, src_prefix, true);
		}
		void operator()(const TACAddressOf& addr) const {
			std::string text = fmt::format("{}TACAddressOf{}", COL_STMT, COL_RESET);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");

			PrintBranch(next_prefix, false, fmt::format("{}dst:{}", COL_TYPE, COL_RESET));
			std::string dst_prefix = next_prefix + "    ";
			PrintIRNode(addr.dst, dst_prefix, true);

			PrintBranch(next_prefix, true, fmt::format("{}object:{}", COL_TYPE, COL_RESET));
			std::string obj_prefix = next_prefix + "    ";
			PrintIRNode(addr.object, obj_prefix, true);
		}
		void operator()(const TACRelationalCJump& relCJump) const {
			std::string op_str = RelationalOpToString(relCJump.op);
			std::string text = fmt::format("{}TACRelationalCJump{} ({}{}{})", COL_STMT, COL_RESET, COL_OP, op_str, COL_RESET);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			PrintIRNode(relCJump.left, next_prefix, false);
			PrintIRNode(relCJump.right, next_prefix, false);
			PrintBranch(next_prefix, true, fmt::format("false: {}", relCJump.labelFalse));
		}
		void operator()(const TACCJump& cjump) const {
			std::string text = fmt::format("{}TACCJump{} (target: {}{}{})", COL_STMT, COL_RESET, COL_LIT, cjump.labelFalse, COL_RESET);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			PrintIRNode(cjump.cond, next_prefix, true);
		}
		void operator()(const TACJump& jump) const {
			std::string text = fmt::format("{}TACJump{} (target: {}{}{})", COL_STMT, COL_RESET, COL_LIT, jump.label, COL_RESET);
			PrintBranch(prefix, is_last, text);
		}

		void operator()(const TACLabel& label) const {
			std::string text = fmt::format("{}TACLabel{}: {}{}{}", COL_STMT, COL_RESET, COL_LIT, label.label, COL_RESET);
			PrintBranch(prefix, is_last, text);
		}
		void operator()(const TACCall& call) const {
			std::string text = fmt::format("{}TACCall{}", COL_STMT, COL_RESET);
			PrintBranch(prefix, is_last, text);

			std::string next_prefix = prefix + (is_last ? "     " : "│    ");
			if (call.dst) {
				PrintIRNode(call.dst, next_prefix, false);
			}
			PrintIRNode(call.dst, next_prefix, call.args.empty());
			for (size_t i = 0; i < call.args.size(); ++i) {
				PrintIRNode(call.args[i], next_prefix, i == call.args.size() - 1);
			}
		}
		void operator()(const TACReturn& ret) const {
			std::string text = fmt::format("{}TACReturn{}", COL_STMT, COL_RESET);
			PrintBranch(prefix, is_last, text);
			std::string next_prefix = prefix + (is_last ? "     " : "│    ");

			PrintBranch(next_prefix, false, fmt::format("{}dst:{}", COL_TYPE, COL_RESET));
			std::string dst_prefix = next_prefix + "    ";
			if (ret.value) {
				PrintIRNode(ret.value, dst_prefix, true);
			}
		}
	} visitor{ prefix, is_last };

	std::visit(visitor, ins.expr);
}

void PrintFunctionTAC(const TAC& tac, bool is_last_func) {
	std::string func_text = fmt::format("{}FunctionTAC{}: {}{}",
		COL_RESET, COL_RESET, COL_LIT, tac.name);

	PrintBranch("", is_last_func, func_text);

	std::string func_prefix = is_last_func ? "     " : "│    ";
	const auto& instructions = tac.instructions;

	for (size_t j = 0; j < instructions.size(); ++j) {
		bool is_last_inst = (j == instructions.size() - 1);
		PrintInstruction(*instructions[j], func_prefix, is_last_inst);
	}
}

void PrintProgramTAC(const TACProgram& program) {
	fmt::print("{}[Three Address Code (TAC)]{}\n", COL_EXPR, COL_RESET);
	for (size_t i = 0; i < program.functions.size(); ++i) {
		bool last_func = (i == program.functions.size() - 1);
		PrintFunctionTAC(program.functions[i], last_func);
	}
}

//--------------------------------------------------------------------------------------------------------------//
//                                                                                                              //
//                                                   CFG			                                            //
//                                                                                                              //
//--------------------------------------------------------------------------------------------------------------//



void DumpIRExpr(IRExpr* expr, std::stringstream& _output) {
	if (!expr) {
		_output << "<null>";
		return;
	}

	struct Visitor {
		std::stringstream& _output;

		void operator()(const IRExprConst& value) {
			std::visit([this](const auto& v) { _output << v; }, value.data);
		}


		void operator()(const IRExprTemp& temp) {
			_output << "t" << temp.virtualRegister.id;
		}

		void operator()(const IRAddress& stackObj) {
			
		}

		void operator()(const IRExprBinop& binop) {
			_output << "(";
			DumpIRExpr(binop.left, _output);
			if (auto op = std::get_if<BinaryOp>(&binop.op)) {
				_output << " " << BinaryOpToString(*op) << " ";
			}
			else if (auto op = std::get_if<RelationalOp>(&binop.op)) {
				_output << " " << RelationalOpToString(*op) << " ";
			}
			DumpIRExpr(binop.right, _output);
			_output << ")";
		}

		void operator()(const IRExprMem& mem) {
			_output << "[";

			bool isStack = false;
			int64_t totalOffset = mem.disp;

			if (mem.address) {
				if (auto addr = std::get_if<IRAddress>(&mem.address->expr)) {
					if (auto obj = std::get_if<Register::StackObject>(&addr->addr)) {
						isStack = true;
						totalOffset = static_cast<int64_t>(obj->offset) -  totalOffset;
					}
				}
			}

			if (isStack) {
				if (totalOffset >= 0) {
					_output << "rbp - " << totalOffset;
				}
				else {
					_output << "rbp + " << -totalOffset;
				}
			}
			else if (mem.address) {
				if (auto addr = std::get_if<IRAddress>(&mem.address->expr)) {
					if (auto vreg = std::get_if<Register::VReg>(&addr->addr)) {
						_output << "t" << vreg->id;
					}
					else if (auto sym = std::get_if<std::string>(&addr->addr)) {
						_output << *sym;
					}
					else {
						DumpIRExpr(mem.address, _output);
					}
				}
				else {
					DumpIRExpr(mem.address, _output);
				}
			}

			if (mem.index) {
				_output << " + ";
				DumpIRExpr(mem.index, _output);
				if (mem.scale > 1) {
					_output << " * " << static_cast<unsigned>(mem.scale);
				}
			}

			if (!isStack && mem.disp != 0) {
				if (mem.disp > 0) {
					_output << " + " << mem.disp;
				}
				else {
					_output << " - " << -mem.disp;
				}
			}

			_output << "]";
		}

		void operator()(const IRExprAddressOf& addr) {
			_output << "&(";
			DumpIRExpr(addr.object, _output);
			_output << ")";
		}

		void operator()(const IRExprCall& call) {
			if (call.dst) {
				DumpIRExpr(call.dst, _output);
				_output << " = ";
			}

			_output << call.func_name;

			_output << "(";
			for (size_t i = 0; i < call.args.size(); ++i) {
				if (i > 0) {
					_output << ", ";
				}
				DumpIRExpr(call.args[i], _output);
			}
			_output << ")";
		}


	} visitor{ _output };

	std::visit(visitor, expr->expr);
}
// Escape characters that break DOT string/label literals.
inline std::string EscapeDot(const std::string& s) {
	std::string out;
	out.reserve(s.size());
	for (char c : s) {
		switch (c) {
		case '"':  out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\l";  break; // left-align lines in DOT labels
		default:   out += c;      break;
		}
	}
	return out;
}

void DumpInstructions(const std::vector<Instruction*>& ins, std::stringstream& out) {
	struct OpVisitor {
		std::stringstream& out;

		void operator()(BinaryOp op) const {
			switch (op) {
			case BinaryOp::Add: out << "+"; break;
			case BinaryOp::Sub: out << "-"; break;
			case BinaryOp::Mul: out << "*"; break;
			case BinaryOp::Div: out << "/"; break;
			case BinaryOp::Mod: out << "%"; break;
			case BinaryOp::Shl: out << "<<"; break;
			case BinaryOp::Shr: out << ">>"; break;
			}
		}

		void operator()(RelationalOp op) const {
			switch (op) {
			case RelationalOp::Equal:        out << "=="; break;
			case RelationalOp::NotEqual:     out << "!="; break;
			case RelationalOp::Less:         out << "<";  break;
			case RelationalOp::LessEqual:    out << "<="; break;
			case RelationalOp::Greater:      out << ">";  break;
			case RelationalOp::GreaterEqual: out << ">="; break;
			}
		}
	};

	struct Visitor {
		std::stringstream& out;

		void operator()(const TACBinop& binop) const {
			DumpIRExpr(binop.dst, out);
			out << " = ";
			DumpIRExpr(binop.left, out);
			out << " ";
			std::visit(OpVisitor{ out }, binop.op);
			out << " ";
			DumpIRExpr(binop.right, out);
		}

		void operator()(const TACMove& mov) const {
			out << "mov ";
			DumpIRExpr(mov.dst, out);
			out << ", ";
			DumpIRExpr(mov.src, out);
		}

		void operator()(const TACAddressOf& addr) const {
			out << "lea ";
			DumpIRExpr(addr.dst, out);
			out << ", &(";
			DumpIRExpr(addr.object, out);
			out << ")";
		}

		void operator()(const TACRelationalCJump& cj) const {
			out << "cmp ";
			DumpIRExpr(cj.left, out);
			out << ", ";
			DumpIRExpr(cj.right, out);
			out << "\n";
			switch (cj.op) {
			case RelationalOp::Equal:        out << "je ";  break;
			case RelationalOp::NotEqual:     out << "jne "; break;
			case RelationalOp::Less:         out << "jl ";  break;
			case RelationalOp::LessEqual:    out << "jle "; break;
			case RelationalOp::Greater:      out << "jg ";  break;
			case RelationalOp::GreaterEqual: out << "jge "; break;
			}
			out << cj.labelFalse;
		}

		void operator()(const TACCJump& cj) const {
			out << "jz ";
			DumpIRExpr(cj.cond, out);
			out << ", " << cj.labelFalse;
		}
		void operator()(const TACJump& jmp) const {
			out << "jmp " << jmp.label;
		}

		void operator()(const TACLabel& lbl) const {
		}

		void operator()(const TACCall& call) const {
			if (call.dst) {
				DumpIRExpr(call.dst, out);
				out << " = ";
			}
			out << "call " << call.function << "(";
			for (size_t i = 0; i < call.args.size(); ++i) {
				if (i > 0) out << ", ";
				DumpIRExpr(call.args[i], out);
			}
			out << ")";
		}

		void operator()(const TACReturn& ret) const {
			if (ret.value) {
				out << "mov eax, ";
				DumpIRExpr(ret.value, out);
				out << "\n";
			}
		}
	};

	for (const auto* instruction : ins) {
		if (!instruction) continue;
		std::stringstream line;
		std::visit(Visitor{ line }, instruction->expr);
		std::string text = line.str();

		if (!text.empty()) {
			out << EscapeDot(text) << "\\l";
		}
	}
}


std::string DumpCFGBody(const CFG& cfg, const std::string& prefix) {
	std::stringstream out;

	// 1. Emit basic blocks as nodes (prefix IDs so functions never collide)
	for (size_t i = 0; i < cfg.blocks.size(); ++i) {
		const auto& block = cfg.blocks[i];
		if (block.ins.empty()) continue;
		std::string safeLabel = EscapeDot(block.label);
		std::string nodeId = prefix + "_BB" + std::to_string(i);

		std::stringstream body;
		body << safeLabel << ":\\l";
		DumpInstructions(block.ins, body);

		if (!cfg.blocks.empty() && i == cfg.blocks.size() - 1) {
			body << "mov rsp, rbp\\l";
			body << "pop rbp\\l";
			body << "ret\\l";
		}

		out << "    \"" << EscapeDot(nodeId) << "\" [label=\""
			<< body.str() << "\"];\n";
	}
	out << "\n";

	// 2. Count outgoing edges per source block id
	std::unordered_map<size_t, size_t> outDegree;
	for (const auto& [from, to] : cfg.edges) {
		outDegree[from]++;
	}

	std::unordered_map<size_t, size_t> seenOutEdge;

	// 3. Emit edges
	for (const auto& [from, to] : cfg.edges) {
		auto srcIt = std::find_if(cfg.blocks.begin(), cfg.blocks.end(),
			[&](const BasicBlock& b) { return b.id == from; });
		auto dstIt = std::find_if(cfg.blocks.begin(), cfg.blocks.end(),
			[&](const BasicBlock& b) { return b.id == to; });

		if (srcIt == cfg.blocks.end() || dstIt == cfg.blocks.end()) {
			continue;
		}

		size_t srcIdx = static_cast<size_t>(std::distance(cfg.blocks.begin(), srcIt));
		size_t dstIdx = static_cast<size_t>(std::distance(cfg.blocks.begin(), dstIt));

		std::string srcId = prefix + "_BB" + std::to_string(srcIdx);
		std::string dstId = prefix + "_BB" + std::to_string(dstIdx);

		size_t edgeIdx = seenOutEdge[from]++;
		const char* color = "#6e7681";
		if (outDegree[from] == 2) {
			color = (edgeIdx == 0) ? "#2ea043" : "#f85149";
		}

		out << "    \"" << EscapeDot(srcId) << "\" -> \""
			<< EscapeDot(dstId) << "\" [color=\"" << color << "\"];\n";
	}

	return out.str();
}

std::string DumpProgramDot(const CFGProgram& program) {
	std::stringstream out;
	out << "digraph ProgramCFG {\n"
		<< "  bgcolor=\"#f5f5f5\";\n"
		<< "  compound=true;\n"
		<< "  node [\n"
		<< "    shape=box,\n"
		<< "    style=\"filled\",\n"
		<< "    fillcolor=\"#ffffff\",\n"
		<< "    color=\"#30363d\",\n"
		<< "    fontcolor=\"#111111\",\n"
		<< "    fontname=\"monospace\",\n"
		<< "    fontsize=10\n"
		<< "  ];\n"
		<< "  edge [\n"
		<< "    fontname=\"monospace\",\n"
		<< "    fontsize=9,\n"
		<< "    fontcolor=\"#333333\"\n"
		<< "  ];\n\n";

	for (size_t i = 0; i < program.functions.size(); ++i) {
		const auto& func = program.functions[i];
		std::string baseName = func.name.empty() ? "func" : func.name;
		std::string prefix = "f" + std::to_string(i) + "_" + baseName;

		out << "  subgraph \"cluster_" << EscapeDot(prefix) << "\" {\n"
			<< "    label=\"" << EscapeDot(baseName) << "\";\n"
			<< "    style=\"rounded,filled\";\n"
			<< "    fillcolor=\"#ebebeb\";\n"
			<< "    color=\"#8c959f\";\n"
			<< "    fontname=\"monospace\";\n"
			<< "    fontsize=11;\n\n";

		out << DumpCFGBody(func, prefix);
		out << "  }\n\n";
	}

	out << "}\n";
	return out.str();
}