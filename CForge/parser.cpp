#include "parser.h"

#include "tokenization.h"
#include "include/fmt/format.h"


NodeExpr* Parser::ParsePrimary()
{
	auto p = PeekToken();

	if (p && p->type == TokenType::int_literal)
	{
		return _allocator->new_object<NodeExpr>(NodeExprLiteral{std::stoi(GetToken().value)},
		                                        QualifiedType{Type::MakeInt()});
	}
	if (p && p->type == TokenType::float_literal)
	{
		return _allocator->new_object<NodeExpr>(NodeExprLiteral{std::stof(GetToken().value)},
		                                        QualifiedType{Type::MakeFloat()});
	}
	if (p && p->type == TokenType::_char_literal)
	{
		return _allocator->new_object<NodeExpr>(NodeExprLiteral{std::stoi(GetToken().value)},
		                                        QualifiedType{Type::MakeChar()});
	}
	if (Match(TokenType::false_literal))
	{
		return _allocator->new_object<NodeExpr>(NodeExprLiteral{.value = false}, QualifiedType{Type::MakeBool()});
	}

	if (Match(TokenType::true_literal))
	{
		return _allocator->new_object<NodeExpr>(NodeExprLiteral{.value = true}, QualifiedType{Type::MakeBool()});
	}
	if (p && p->type == TokenType::_identifier)
	{
		std::string identifier = GetToken().value;
		auto identExpr = _allocator->new_object<NodeExpr>();
		identExpr->var = NodeExprIdent{identifier};
		return identExpr;
	}
	if (Match(TokenType::open_paren))
	{
		auto expr = ParseExprEntry();
		Expect(TokenType::close_paren);
		return expr;
	}
	if (p && p->type == TokenType::open_brace)
	{
		return ParseInitializerList();
	}
	if (Match(TokenType::_NULL))
	{
		return _allocator->new_object<NodeExpr>(
			NodeExprLiteral{0},
			QualifiedType::MakePointer(QualifiedType{Type::MakeVoid()}, Modifier{})
		);
	}
	return nullptr;
}

NodeExpr* Parser::ParsePostfix()
{
	// 1. First parse the base primary expression
	auto expr = ParsePrimary();
	if (!expr) return nullptr;

	// 2. Loop continuously to Expect any attached postfix operators
	while (true)
	{
		// Function Call: expr(...)
		if (Match(TokenType::open_paren))
		{
			NodeExprCall funcCall;
			// Extract the function name if expr is an identifier
			if (auto* ident = std::get_if<NodeExprIdent>(&expr->var))
			{
				funcCall.name = ident->name;
			}

			if (!Match(TokenType::close_paren))
			{
				while (true)
				{
					if (auto arg = ParseExprEntry())
					{
						funcCall.args.push_back(std::move(arg));
					}
					else
					{
						ReportError("Invalid expression in function call");
					}

					if (Match(TokenType::comma)) continue;
					break;
				}
				Expect(TokenType::close_paren);
			}

			auto callExpr = _allocator->new_object<NodeExpr>();
			callExpr->var = std::move(funcCall);
			expr = callExpr; // Update expr to allow chaining! (e.g. func()++)
		}
		// Postfix Increment: expr++
		else if (Match(TokenType::increment))
		{
			auto unary = _allocator->new_object<NodeExpr>();
			unary->var = NodeExprUnary{TokenType::post_increment, expr};
			expr = unary;
		}
		// Postfix Decrement: expr--
		else if (Match(TokenType::decrease))
		{
			auto unary = _allocator->new_object<NodeExpr>();
			unary->var = NodeExprUnary{TokenType::post_decrement, expr};
			expr = unary;
		}
		// Array Subscript: expr[i]
		else if (Check(TokenType::open_bracket))
		{
			NodeExprArrayAccess access{expr};
			while (Match(TokenType::open_bracket))
			{
				while (PeekToken() && PeekToken()->type != TokenType::close_bracket)
				{
					if (auto indexExpr = ParseExprEntry())
					{
						access.indices.push_back(indexExpr);
					}
					else
					{
						ReportError("Invalid array access expression");
					}
				}
				Expect(TokenType::close_bracket);
			}

			auto accessExpr = _allocator->new_object<NodeExpr>();
			accessExpr->var = std::move(access);
			expr = accessExpr;
		}
		else if (Match(TokenType::dot))
		{
			if (auto field = Expect(TokenType::_identifier))
			{
				NodeMemberAccess access;
				access.base = expr;
				access.member = field->value;
				expr = _allocator->new_object<NodeExpr>(access);
			}
		}
		else if (Match(TokenType::arrow))
		{
			if (auto field = Expect(TokenType::_identifier))
			{
				NodeMemberAccess access;
				access.base = expr;
				access.member = field->value;
				access.isArrow = true;
				expr = _allocator->new_object<NodeExpr>(access);
			}
		}
		else
		{
			break; // No more postfix operators
		}
	}

	return expr;
}

NodeExpr* Parser::ParsePrefix()
{
	// Prefix Unary Operators
	if (Match(TokenType::_sizeof))
	{
		if (Match(TokenType::open_paren))
		{
			if (auto type = ParseType())
			{
				auto expr = _allocator->new_object<NodeExpr>(NodeExprLiteral{}, *type);
				auto unary = _allocator->new_object<NodeExpr>();
				unary->var = NodeExprUnary{TokenType::_sizeof, expr};
				unary->type = QualifiedType{Type::MakeInt()};
				Expect(TokenType::close_paren);
				return unary;
			}

			auto expr = ParseExprEntry();
			Expect(TokenType::close_paren);
			auto unary = _allocator->new_object<NodeExpr>();
			unary->var = NodeExprUnary{TokenType::_sizeof, expr};
			unary->type = QualifiedType{Type::MakeInt()};
			return unary;
		}

		auto expr = ParseExprEntry();
		auto unary = _allocator->new_object<NodeExpr>();
		unary->var = NodeExprUnary{TokenType::_sizeof, expr};
		unary->type = QualifiedType{Type::MakeInt()};
		return unary;
	}
	if (Match(TokenType::sub))
	{
		auto operand = ParsePrefix();

		auto unary = _allocator->new_object<NodeExpr>();
		unary->var = NodeExprUnary{
			TokenType::negate,
			std::move(operand)
		};
		return unary;
	}
	if (Match(TokenType::plus))
	{
		return ParsePrefix();
	}
	if (Match(TokenType::_not))
	{
		auto sub = ParsePrefix();
		auto unary = _allocator->new_object<NodeExpr>();
		unary->var = NodeExprUnary{TokenType::_not, sub};
		return unary;
	}
	if (Match(TokenType::increment))
	{
		// Prefix ++x
		auto sub = ParsePrefix();
		auto unary = _allocator->new_object<NodeExpr>();
		unary->var = NodeExprUnary{TokenType::pre_increment, sub};
		return unary;
	}
	if (Match(TokenType::decrease))
	{
		// Prefix --x
		auto sub = ParsePrefix();
		auto unary = _allocator->new_object<NodeExpr>();
		unary->var = NodeExprUnary{TokenType::pre_decrement, sub};
		return unary;
	}
	if (Match(TokenType::ampersand))
	{
		// &x
		auto sub = ParsePrefix();
		auto unary = _allocator->new_object<NodeExpr>();
		unary->var = NodeExprUnary{TokenType::ampersand, sub};
		return unary;
	}
	if (Match(TokenType::star))
	{
		// *x
		auto sub = ParsePrefix();
		auto unary = _allocator->new_object<NodeExpr>();
		unary->var = NodeExprUnary{TokenType::star, sub};
		return unary;
	}

	// Fallthrough to Postfix and Primary expressions
	return ParsePostfix();
}

NodeExpr* Parser::ParseTerm()
{
	auto left = ParsePrefix();

	auto p = PeekToken();
	while (p && (p->type == TokenType::star || p->type == TokenType::div))
	{
		Token op = GetToken();
		if (auto right = ParsePrefix())
		{
			auto binary = _allocator->new_object<NodeExpr>();

			binary->var = NodeExprBinary{
				op.type,
				std::move(left),
				std::move(right)
			};
			left = std::move(binary);
		}
		else
		{
			ReportError("Failed to parse right operand in binary expression");
		}
		p = PeekToken();
	}

	return left;
}

NodeExpr* Parser::ParseExpr()
{
	auto left = ParseTerm();

	auto p = PeekToken();
	while (p && (p->type == TokenType::plus || p->type == TokenType::sub))
	{
		Token op = GetToken();
		if (auto right = ParseTerm())
		{
			auto binary = _allocator->new_object<NodeExpr>();

			binary->var = NodeExprBinary{
				op.type,
				std::move(left),
				std::move(right)
			};
			left = std::move(binary);
		}
		else
		{
			ReportError("Failed to parse right operand in binary expression");
		}
		p = PeekToken();
	}


	return left;
}

NodeExpr* Parser::ParseComparison()
{
	auto left = ParseExpr();


	while (PeekToken() &&
		(PeekToken()->type == TokenType::less ||
			PeekToken()->type == TokenType::greater ||
			PeekToken()->type == TokenType::equal_equal ||
			PeekToken()->type == TokenType::less_equal ||
			PeekToken()->type == TokenType::greater_equal ||
			PeekToken()->type == TokenType::not_equal))
	{
		Token op = GetToken();
		auto right = ParseExpr();
		auto binary = _allocator->new_object<NodeExpr>();

		binary->var = NodeExprCompare{
			op.type,
			left,
			right
		};

		left = std::move(binary);
	}

	return left;
}


NodeExpr* Parser::ParseLogicalAnd()
{
	auto left = ParseComparison();


	auto p = PeekToken();


	while (PeekToken() &&
		(PeekToken()->type == TokenType::_and))
	{
		Token op = GetToken();
		auto right = ParseComparison();
		auto binary = _allocator->new_object<NodeExpr>();

		binary->var = NodeExprCompare{
			op.type,
			std::move(left),
			std::move(right)
		};

		left = std::move(binary);
		p = PeekToken();
	}

	return left;
}

NodeExpr* Parser::ParseTernaryOp()
{
	auto cond = ParseLogicalOr();

	if (Match(TokenType::question_mark))
	{
		auto thenExpr = ParseLogicalOr();
		if (!thenExpr)
		{
			ReportError("Parser Error: Expected expression before colon");
		}

		Expect(TokenType::colon);

		auto elseExpr = ParseTernaryOp();
		if (!elseExpr)
		{
			ReportError("Parser Error: Expected expression after colon");
		}

		auto ternary = _allocator->new_object<NodeExpr>();
		ternary->var = NodeExprTernary{
			cond,
			thenExpr,
			elseExpr
		};
		return ternary;
	}

	return cond;
}

NodeExpr* Parser::ParseExprEntry() //Entry point
{
	return ParseTernaryOp();
}


NodeExpr* Parser::ParseLogicalOr()
{
	auto left = ParseLogicalAnd();


	auto p = PeekToken();


	while (PeekToken() &&
		(PeekToken()->type == TokenType::_or))
	{
		Token op = GetToken();
		auto right = ParseLogicalAnd();
		auto binary = _allocator->new_object<NodeExpr>();

		binary->var = NodeExprCompare{
			op.type,
			left,
			right
		};

		left = std::move(binary);
		p = PeekToken();
	}

	return left;
}

NodeExpr* Parser::ParseCompoundAssign()
{
	auto left = ParseLogicalOr();


	auto p = PeekToken();


	while (PeekToken() &&
		(PeekToken()->type == TokenType::plus_equal))
	{
		Token op = GetToken();
		auto right = ParseLogicalOr();
		auto binary = _allocator->new_object<NodeExpr>();

		binary->var = NodeExprBinary{TokenType::plus, left, right};

		auto assign = _allocator->new_object<NodeExpr>();
		assign->var = NodeExprAssignment{left, binary};

		left = std::move(assign);
		p = PeekToken();
	}

	return left;
}

NodeStatement* Parser::ParseWhileLoop()
{
	EnterScope();
	NodeStatementWhile _while;

	if (auto node_expr = ParseExpression())
	{
		_while.condition = node_expr;
	}
	else
	{
		ReportError("Invalid (while) expression");
	}
	Expect(TokenType::open_brace);
	_while.body = _allocator->new_object<NodeStatement>(ParseBlock());


	ExitScope();
	return _allocator->new_object<NodeStatement>(_while);
}

NodeStatement* Parser::ParseForLoop()
{
	EnterScope();
	NodeExpr* updateExpr = nullptr;
	NodeBlock block;
	NodeStatementWhile _while;
	Expect(TokenType::open_paren);
	//initialization
	if (PeekToken() && PeekToken()->type != TokenType::semicolon)
	{
		auto stat = ParseStat();
		if (!stat.empty())
		{
			for (auto statement : stat)
			{
				if (std::holds_alternative<NodeStatementVar>(statement->stat) ||
					std::holds_alternative<NodeStatementAssignment>(statement->stat))
				{
					block.statements.push_back(statement);
				}
				else
				{
					ReportError("Expected expression or declaration in for loop initialization");
				}
			}
		}
		else if (auto expr = ParseExprEntry())
		{
			auto exprStat = _allocator->new_object<NodeStatement>(NodeStatementExpr{expr});
			block.statements.push_back(exprStat);
		}
	}
	else
	{
		Expect(TokenType::semicolon);
	}

	//condition
	if (PeekToken() && PeekToken()->type != TokenType::semicolon)
	{
		if (auto expr = ParseExprEntry())
		{
			_while.condition = expr;
		}
	}
	else
	{
		// Default to true
		_while.condition = _allocator->new_object<NodeExpr>(NodeExprLiteral{true}, QualifiedType{Type::MakeBool()});
	}
	Expect(TokenType::semicolon);
	//update
	if (PeekToken() && PeekToken()->type != TokenType::close_paren)
	{
		if (auto expr = ParseExpression())
		{
			updateExpr = expr;
		}
	}
	Expect(TokenType::close_paren);
	//body
	Expect(TokenType::open_brace);

	_while.body = _allocator->new_object<NodeStatement>(NodeBlock{ParseBlock()});

	if (updateExpr)
	{
		_while.update = updateExpr;
	}

	block.statements.push_back(_allocator->new_object<NodeStatement>(_while));

	ExitScope();
	return _allocator->new_object<NodeStatement>(block);
}

std::vector<NodeStatement*> Parser::ParseVariableDeclaration()
{
	std::vector<NodeStatement*> statements;
	auto parsed = ParseType();
	if (!parsed)
		return statements;

	std::vector<Declarator> decls = ParseDeclaratorList();


	NodeExpr* initializer = nullptr;

	if (Match(TokenType::equal))
	{
		if (TypeInfo::IsArray(*parsed))
		{
			initializer = ParseInitializerList();
		}
		else
		{
			initializer = ParseExprEntry();
		}
	}
	Expect(TokenType::semicolon);

	for (auto& decl : decls)
	{
		QualifiedType fullType = BuildType(*parsed, decl.modifier.get());
		const std::string& name = decl.name;


		// Always create a single NodeStatementVar
		NodeStatementVar var;
		var.name = name;
		var.type = fullType;
		var.initializer = initializer;

		statements.push_back(_allocator->new_object<NodeStatement>(var));
	}
	return statements;
}

NodeExpr* Parser::ParseInitializerList()
{
	NodeExprInitList list;
	while (Match(TokenType::open_brace))
	{
		while (PeekToken() && PeekToken()->type != TokenType::close_brace)
		{
			if (auto expr = ParseExprEntry())
			{
				list.values.push_back(expr);
			}
			else if (auto l = ParseInitializerList())
			{
				list.values.push_back(_allocator->new_object<NodeExpr>(*l));
			}
			else
			{
				ReportError("Parser Error: Invalid expression in initializer list");

			}

			if (!TryConsume(TokenType::comma))
			{
				break;
			}
		}

		Expect(TokenType::close_brace);
	}
	return _allocator->new_object<NodeExpr>(list);
}

std::vector<Parameter> Parser::ParseParameter()
{
	std::vector<Parameter> parameters;

	if (PeekToken() && PeekToken()->type == TokenType::close_paren)
	{
		return parameters; // empty `()` (or handle `void` separately)
	}
	do
	{
		auto paramType = ParseType(); // parses `int` for `int c`
		Declarator decl = ParseDeclarator(); // parses `c` (or `*c`, `c[]`)
		QualifiedType fullType = BuildType(*paramType, decl.modifier.get());
		parameters.push_back(Parameter{decl.name, fullType});
	}
	while (Match(TokenType::comma));

	return parameters;
}

bool Parser::IsFunctionDeclaration() const
{
	if (PeekToken() && PeekToken()->type == TokenType::_typedef) { return false; }
	if (PeekToken() && PeekToken()->type == TokenType::_struct) { return false; }
	size_t offset = 0;

	// Skip leading storage/type qualifiers (const, static, volatile)
	while (auto token = PeekToken(offset))
	{
		if (token->type == TokenType::_const ||
			token->type == TokenType::_static ||
			token->type == TokenType::_volatile)
		{
			offset++;
		}
		else
		{
			break;
		}
	}

	size_t type_start_offset = offset;
	bool has_builtin = false;
	int int_count = 0, bool_count = 0, void_count = 0, char_count = 0;
	int short_count = 0, long_count = 0, signed_count = 0, unsigned_count = 0;
	int float_count = 0, double_count = 0; // Added float and double counters

	while (auto token = PeekToken(offset))
	{
		bool matched = true;
		if (token->type == TokenType::_int) { int_count++; }
		else if (token->type == TokenType::_bool) { bool_count++; }
		else if (token->type == TokenType::_void) { void_count++; }
		else if (token->type == TokenType::_char) { char_count++; }
		else if (token->type == TokenType::_short) { short_count++; }
		else if (token->type == TokenType::_long) { long_count++; }
		else if (token->type == TokenType::_signed) { signed_count++; }
		else if (token->type == TokenType::_unsigned) { unsigned_count++; }
		else if (token->type == TokenType::_float) { float_count++; }
		else if (token->type == TokenType::_double) { double_count++; }
		else
		{
			matched = false;
		}

		if (matched)
		{
			has_builtin = true;
			offset++;
		}
		else
		{
			break;
		}
	}

	// If no built-in keywords were found, check for a single custom type identifier
	if (!has_builtin)
	{
		auto token = PeekToken(offset);
		if (token && token->type == TokenType::_identifier)
		{
			size_t temp_offset = offset + 1;
			while (auto pt = PeekToken(temp_offset))
			{
				if (pt->type == TokenType::star || pt->type == TokenType::_const)
				{
					temp_offset++;
				}
				else
				{
					break;
				}
			}
			auto next_id = PeekToken(temp_offset);
			auto after_next = PeekToken(temp_offset + 1);

			if (next_id && next_id->type == TokenType::_identifier &&
				after_next && after_next->type == TokenType::open_paren)
			{
				// It's a valid custom return type. Expect the type identifier.
				offset++;
			}
			else
			{
				return false;
			}
		}
		else
		{
			//"Invalid or missing return type in function declaration"
			return false;
		}
	}
	else
	{
		// Validate built-in type duplicate rules and illegal combinations
		if (int_count > 1 || bool_count > 1 || void_count > 1 || char_count > 1 ||
			short_count > 1 || long_count > 2 || signed_count > 1 || unsigned_count > 1 ||
			float_count > 1 || double_count > 1)
		{
			std::cerr << "Malformed type specifier (duplicate types)" << std::endl;
			return false;
		}
		if ((void_count > 0 || bool_count > 0 || float_count > 0) && (offset - type_start_offset > 1))
		{
			std::cerr << "Invalid compound type combination" << std::endl;
			return false;
		}

		// Specific validations for float and double rules
		if (float_count > 0)
		{
			if (double_count > 0 || long_count > 0 || signed_count > 0 || unsigned_count > 0 ||
				int_count > 0 || char_count > 0 || short_count > 0)
			{
				std::cerr << "Invalid compound type combination with float" << std::endl;
				return false;
			}
		}

		if (double_count > 0)
		{
			if (float_count > 0 || signed_count > 0 || unsigned_count > 0 ||
				int_count > 0 || char_count > 0 || short_count > 0)
			{
				std::cerr << "Invalid compound type combination with double" << std::endl;
				return false;
			}
			// 'long double' is legal (long_count == 1), but 'long long double' is not.
			if (long_count > 1)
			{
				std::cerr << "Invalid long double specifier" << std::endl;
				return false;
			}
		}
	}

	while (auto token = PeekToken(offset))
	{
		if (token->type == TokenType::star || token->type == TokenType::_const)
		{
			offset++;
		}
		else
		{
			break;
		}
	}

	auto funcName = PeekToken(offset);
	if (!funcName || funcName->type != TokenType::_identifier)
	{
		return false;
	}
	offset++;

	auto openParen = PeekToken(offset);
	return openParen && openParen->type == TokenType::open_paren;
}

bool Parser::IsStructDeclOrDef() const
{
	size_t offset = 0;

	while (auto tok = PeekToken(offset)) {
		if (tok->type == TokenType::_const) {
			offset++;
		}
		else {
			break;
		}
	}

	auto structTok = PeekToken(offset);
	if (!structTok || structTok->type != TokenType::_struct) {
		return false;
	}
	offset++;

	if (auto tag = PeekToken(offset); tag && tag->type == TokenType::_identifier) {
		offset++;
	}

	auto last = PeekToken(offset);
	return last && (last->type == TokenType::open_brace || last->type == TokenType::semicolon);
}


std::optional<Token> Parser::TryConsume(TokenType type)
{
	if (!PeekToken() || PeekToken()->type != type)
	{
		return {};
	}

	return Expect(type);
}

std::optional<Token> Parser::PeekToken(size_t i) const
{
	if (_currentIndex + i >= _tokens.size())
	{
		return {};
	}
	return _tokens.at(_currentIndex + i);
}


std::optional<Token> Parser::Expect(TokenType type)
{
	auto current = PeekToken();
	if (!current.has_value()) { return {}; }
	
	if (current->type != type)
	{
		auto str = Tokenizer::ToString(type);
		auto error = "Expected: " + str + " at line: " + std::to_string(PeekToken()->line) + "  Got: " + PeekToken()->value;
		ReportError(error);
		return std::nullopt;
	}
	
	Advance();
	return current;
}

Token Parser::GetToken()
{
	if (_currentIndex < _tokens.size())
	{
		return _tokens.at(_currentIndex++);
	}

	return Token{};
}

inline void Parser::ReportError(const std::string& error)
{
	fmt::println("{}", error);
	_hadSyntaxError = true;

	SynchronizeTo(TokenType::semicolon, TokenType::close_brace);
}

NodeStatementVar* Parser::CreateVariableDecl(const QualifiedType& type, const Declarator& decl, const std::string& name, NodeExpr* init)
{
	NodeStatementVar var;

	auto fullType = BuildType(type, decl.modifier.get());
	var.name = name;
	var.type = std::move(fullType);
	var.initializer = init;

	return _allocator->new_object<NodeStatementVar>(var);
}

void Parser::WrapModifier(std::unique_ptr<DeclaratorModifier>& existing_root,
                          std::unique_ptr<DeclaratorModifier> new_outer)
{
	new_outer->child = std::move(existing_root);
	existing_root = std::move(new_outer);
}

std::optional<QualifiedType> Parser::ParseType()
{
	QualifiedType base;
	bool type_found = false;
	bool is_unsigned = false;
	bool sign_specified = false;


	while (PeekToken())
	{
		if (Match(TokenType::_int))
		{
			if (type_found)
			{
				if (base.base_type->kind == Type::Kind::Short)
				{
					continue;
				}
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Int;
			type_found = true;
		}
		if (Match(TokenType::_long))
		{
			if (type_found)
			{
				if (base.base_type->kind == Type::Kind::Long)
				{
					continue;
				}
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Long;
			type_found = true;
		}
		else if (Match(TokenType::_short))
		{
			if (type_found)
			{
				if (base.base_type && base.base_type->kind == Type::Kind::Int)
				{
					// Allows "int short" (normalizes to short)
					base.base_type->kind = Type::Kind::Short;
					continue;
				}
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Short;
			type_found = true;
		}
		else if (Match(TokenType::_char))
		{
			if (type_found)
			{
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Char;

			type_found = true;
		}
		else if (Match(TokenType::_bool))
		{
			if (type_found)
			{
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Bool;

			type_found = true;
		}
		else if (Match(TokenType::_float))
		{
			if (type_found)
			{
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Float;

			type_found = true;
		}
		else if (Match(TokenType::_double))
		{
			if (type_found)
			{
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Double;

			type_found = true;
		}
		else if (Match(TokenType::_void))
		{
			if (type_found)
			{
				ReportError(" Error: two or more data types in declaration specifiers");
			}
			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Void;
			type_found = true;
		}
		else if (Match(TokenType::_const))
		{
			base.mod.is_const = true;
		}
		else if (Match(TokenType::_volatile))
		{
			base.mod.is_volatile = true;
		}
		else if (Match(TokenType::_signed))
		{
			if (sign_specified && is_unsigned)
			{
				ReportError(" Error: both 'signed' and 'unsigned' specified");
			}
			is_unsigned = false;
			sign_specified = true;
		}
		else if (Match(TokenType::_unsigned))
		{
			if (sign_specified && !is_unsigned)
			{
				ReportError(" Error: both 'signed' and 'unsigned' specified");
			}
			is_unsigned = true;
			sign_specified = true;
		}
		else if (Match(TokenType::_struct))
		{
			if (type_found)
			{
				ReportError(" Error: two or more data types in declaration specifiers");
			}

			base.base_type = std::make_shared<Type>();
			base.base_type->kind = Type::Kind::Struct;
			type_found = true;

			if (auto ident = Expect(TokenType::_identifier))
			{
				base.base_type->struct_decl = _allocator->new_object<NodeStruct>(ident->value);
			}
		}
		else if (!type_found && PeekToken() && PeekToken()->type == TokenType::_identifier)
		{
			const std::string& name = PeekToken()->value;
			auto aliasType = LookupTypedef(name);
			if (!aliasType)
			{
				// Not a typedef name: leave token alone and finish parsing type specifiers
				break;
			}

			Advance(); // Expect the typedef identifier
			bool prevConst = base.mod.is_const;
			bool prevVolatile = base.mod.is_volatile;
			base = *aliasType;
			base.mod.is_const = base.mod.is_const || prevConst;
			base.mod.is_volatile = base.mod.is_volatile || prevVolatile;
			type_found = true;
		}
		else if (type_found && PeekToken() && PeekToken()->type == TokenType::_identifier)
		{
			// A type is already established; this identifier is the declarator name (or non-specifier token)
			break;
		}
		else
		{
			break;
		}
	}
	if (!type_found && sign_specified)
	{
		base.base_type = std::make_shared<Type>();
		base.base_type->kind = Type::Kind::Int;
		type_found = true;
	}
	if (!type_found || !base.base_type)
	{
		return std::nullopt;
	}

	base.base_type->is_signed = !is_unsigned;

	return base;
}

Declarator Parser::ParseDeclarator()
{
	Declarator decl;

	// Count prefix pointers
	struct PointerInfo
	{
		bool is_const = false;
		bool is_volatile = false;
	};
	std::vector<PointerInfo> pointers;

	while (Match(TokenType::star))
	{
		PointerInfo ptr_info;
		// Check for qualifiers right after the '*' ("* const" or "* volatile")
		while (true)
		{
			if (Match(TokenType::_const))
			{
				ptr_info.is_const = true;
			}
			else if (Match(TokenType::_volatile))
			{
				ptr_info.is_volatile = true;
			}
			else
			{
				break;
			}
		}
		pointers.push_back(ptr_info);
	}

	// Parse identifier/group and postfix suffixes
	decl = ParseDirectDeclarator();

	// Wrap prefix pointers around the direct declarator modifier chain
	for (const auto& ptr_info : pointers)
	{
		auto ptr = std::make_unique<DeclaratorModifier>();
		ptr->kind = DeclaratorModifier::Kind::Pointer;
		ptr->is_const = ptr_info.is_const;
		ptr->is_volatile = ptr_info.is_volatile;

		WrapModifier(decl.modifier, std::move(ptr));
	}

	return decl;
}

Declarator Parser::ParseDirectDeclarator()
{
	Declarator decl;

	// A. Primary: Identifier OR Parenthesized Group
	if (PeekToken() && PeekToken()->type == TokenType::_identifier)
	{
		decl.name = GetToken().value;
	}
	else if (Match(TokenType::open_paren))
	{
		decl = ParseDeclarator();
		Expect(TokenType::close_paren);
	}
	else
	{
		return decl;
		throw std::runtime_error("Expected identifier or '('");
	}

	while (Match(TokenType::open_bracket))
	{
		size_t size = 0;
		if (PeekToken() && PeekToken()->type == TokenType::int_literal)
		{
			size = std::stoull(GetToken().value);
		}
		Expect(TokenType::close_bracket);

		// Add Array suffix: Postfix modifiers wrap OVER current direct modifiers
		auto arr = std::make_unique<DeclaratorModifier>();
		arr->kind = DeclaratorModifier::Kind::Array;
		arr->array_size = size;

		WrapModifier(decl.modifier, std::move(arr));
	}

	return decl;
}

QualifiedType Parser::BuildType(const QualifiedType& base_type, const DeclaratorModifier* mod)
{
	if (!mod) return base_type;

	switch (mod->kind)
	{
	case DeclaratorModifier::Kind::Pointer:
		return BuildType(QualifiedType::MakePointer(base_type, Modifier{mod->is_const, mod->is_volatile}),
		                 mod->child.get());

	case DeclaratorModifier::Kind::Array:

		auto type = QualifiedType::MakeArray(base_type, mod->array_size);
		if (TypeInfo::IsStruct(base_type))
		{
			type.base_type->struct_decl = base_type.base_type->struct_decl;
		}
		return BuildType(type, mod->child.get());
	}

	return base_type;
}

std::optional<NodeProg> Parser::ParseProgram()
{
	EnterScope();
	while (auto value = PeekToken())
	{
		size_t beforePos = _currentIndex;
		if (IsFunctionDeclaration())
		{
			prog.items.emplace_back(ParseFunctions());
		}
		else if (Match(TokenType::_typedef))
		{
			//typedefs
			std::optional<QualifiedType> baseSpec;
			NodeStruct* _struct = nullptr;
			if (IsStructDeclOrDef())
			{
				bool constant = false;
				while (Match(TokenType::_const))
				{
					constant = true;
				}
				_struct = _allocator->new_object<NodeStruct>(ParseStruct());
				
				auto type = Type::MakeStruct();
				type->struct_decl = _struct;
				baseSpec = { type, Modifier{ constant } };
			}
			else {
				baseSpec = ParseType();
			}

			if (!Check(TokenType::semicolon)) {
				std::vector<Declarator> decls = ParseDeclaratorList();
				for (auto& decl : decls)
				{
					QualifiedType fullType = BuildType(*baseSpec, decl.modifier.get());

					if (fullType.base_type && fullType.base_type->struct_decl)
					{
						fullType.base_type->struct_decl->name = decl.name;
					}
					RegisterTypedef(decl.name, fullType);

					auto typedefNode = _allocator->new_object<NodeTypedef>(NodeTypedef{
						decl.name,
						fullType
						});
					prog.items.push_back(NodeTopLevel{ typedefNode });
				}
			}

			if (_struct)
			{
				prog.items.emplace_back(_struct);
			}
			Expect(TokenType::semicolon);

		}
		
		else if (IsStructDeclOrDef()) // struct
		{
			bool constant = false;
			while (Match(TokenType::_const))
			{
				constant = true;
			}
			auto _struct = _allocator->new_object<NodeStruct>(ParseStruct());
			auto type = Type::MakeStruct();
			type->struct_decl = _struct;
			QualifiedType nestedQual{ type, Modifier{constant} };

			prog.items.emplace_back(_struct);
			if (!Check(TokenType::semicolon)) {
				auto decls = ParseDeclaratorList();
				for (const auto& decl : decls) {
					prog.items.emplace_back(CreateVariableDecl(nestedQual, decl, decl.name, nullptr));
				}
			}

			Expect(TokenType::semicolon);
		}
		
		else
		{
			// Global variables
			auto statement = ParseStat();
			if (!statement.empty())
			{
				// Only variable declarations are allowed in global space
				if (statement.size() == 1)
				{
					if (auto stat = std::get_if<NodeStatementVar>(&statement.front()->stat))
					{
						prog.items.emplace_back(stat);
					}
					else
					{
						ReportError("Compile-Time Error: Only variable declarations are allowed in global scope.");
					}
				}
				else
				{
					ReportError("Compile-Time Error: Only variable declarations are allowed in global scope.");
				}
			}
		}

		if (_currentIndex == beforePos)
		{
			Advance();
		}
	}

	ExitScope();

	if (_hadSyntaxError)
	{
		// return std::nullopt;
	}
	return prog;
}

NodeBlock Parser::ParseBlock()
{
	EnterScope();
	auto block = NodeBlock{};


	while (PeekToken().has_value() && PeekToken()->type != TokenType::close_brace)
	{

		size_t beforePos = _currentIndex;
		auto statement = ParseStat();
		if (!statement.empty())
		{
			block.statements.insert(block.statements.end(), statement.begin(), statement.end());
		}
		else if (Match(TokenType::_typedef))
		{
			auto baseSpec = ParseType();
			std::vector<Declarator> decls = ParseDeclaratorList();
			Expect(TokenType::semicolon);

			for (auto& decl : decls)
			{
				QualifiedType fullType = BuildType(*baseSpec, decl.modifier.get());
				RegisterTypedef(decl.name, fullType);

				auto typedefNode = _allocator->new_object<NodeTypedef>(NodeTypedef{
					decl.name,
					fullType
				});
				prog.items.push_back(NodeTopLevel{typedefNode});
			}
		}
		else if (IsStructDeclOrDef())
		{
			bool constant = false;
			while (Match(TokenType::_const))
			{
				constant = true;
			}
			auto _struct = _allocator->new_object<NodeStruct>(ParseStruct());
			block.statements.emplace_back(_struct);

			auto type = Type::MakeStruct();
			type->struct_decl = _struct;
			QualifiedType nestedQual{ type, Modifier{constant} };

			if (!Check(TokenType::semicolon)) {
				auto decls = ParseDeclaratorList();
				for (const auto& decl : decls) {

					auto stmt = _allocator->new_object<NodeStatement>(*CreateVariableDecl(nestedQual, decl, decl.name, nullptr));
					block.statements.emplace_back(stmt);
				}
			}

			Expect(TokenType::semicolon);
		}
		else
		{
			ReportError("Invalid statement in block");
		}

		if (beforePos == _currentIndex)
		{
			Advance();
		}
	}

	Expect(TokenType::close_brace);

	ExitScope();
	return block;
}

NodeStruct Parser::ParseStruct()
{
	NodeStruct _struct;
	if (!Expect(TokenType::_struct))
	{
		return _struct;
	}
	if (Check(TokenType::_identifier)) {
		_struct.name = GetToken().value;
		
	}
	// Struct Definition
	if (Match(TokenType::open_brace))
	{
		while (!Match(TokenType::close_brace))
		{
			_struct.isComplete = true;
			if (IsStructDeclOrDef())
			{
				bool constant = false;
				if (Match(TokenType::_const))
				{
					constant = true;
				}
				NodeStruct nested = ParseStruct();
				auto* nestedDecl = _allocator->new_object<NodeStruct>(nested);

				// Register nested tag if named 
				auto nestedType = Type::MakeStruct();
				nestedType->struct_decl = nestedDecl;
				nestedType->size = nested.size;
				QualifiedType nestedQual{ nestedType, Modifier{ constant} };

				if (!Check(TokenType::semicolon)) {
					auto decls = ParseDeclaratorList();
					for (const auto& decl : decls) {
						auto fullType = BuildType(nestedQual, decl.modifier.get());
						_struct.fields.emplace_back(decl.name, fullType);
					}
				}

				Expect(TokenType::semicolon);
				prog.items.emplace_back(_allocator->new_object<NodeStruct>(nested));
			}
			else if (IsTypeSpecifier(PeekToken()))
			{
				auto parsedType = ParseType();
				auto decls = ParseDeclaratorList();

				for (const auto& decl : decls)
				{
					auto type = BuildType(*parsedType, decl.modifier.get());
					_struct.fields.emplace_back(decl.name, type);
				}
				Expect(TokenType::semicolon);
			}
			else {
				ReportError("Expected member declaration in struct");
				Advance();
			}
		}



	}

	return _struct;
}

std::vector<NodeStatement*> Parser::ParseStat()
{
	// Control Flow & Keywords
	if (Match(TokenType::exit))
	{
		NodeStatementExit exit_node;
		if (auto node_expr = ParseExprEntry())
		{
			exit_node.expr = node_expr;
		}
		else
		{
			ReportError("Invalid (exit) expression");
		}
		Expect(TokenType::semicolon);
		return {_allocator->new_object<NodeStatement>(exit_node)};
	}
	if (Match(TokenType::_if)) return {ParseIf()};
	if (Match(TokenType::_while)) return {ParseWhileLoop()};
	if (Match(TokenType::_for)) return {ParseForLoop()};
	if (Match(TokenType::_switch)) return {ParseSwitch()};
	if (Match(TokenType::open_brace)) return {_allocator->new_object<NodeStatement>(ParseBlock())};
	
	if (Match(TokenType::_return))
	{
		NodeStatementReturn ret;
		if (Match(TokenType::semicolon))
		{
			ret.expr = _allocator->new_object<NodeExpr>(NodeExprVoid{});
			return {_allocator->new_object<NodeStatement>(ret)};
		}

		if (auto expr = ParseExprEntry())
		{
			ret.expr = expr;
		}
		else
		{
			ReportError("Invalid return expression");
		}
		Expect(TokenType::semicolon);
		return {_allocator->new_object<NodeStatement>(ret)};
	}

	if (Match(TokenType::_break))
	{
		Expect(TokenType::semicolon);
		return {_allocator->new_object<NodeStatement>(NodeStatementBreak{})};
	}
	if (Match(TokenType::_continue))
	{
		Expect(TokenType::semicolon);
		return {_allocator->new_object<NodeStatement>(NodeStatementContinue{})};
	}

	//Variable Declarations (Types: int, int*, bool, int[2])
	if (IsTypeSpecifier(PeekToken()) && !IsStructDeclOrDef())
	{
		return ParseVariableDeclaration();
	}

	// Assignments & Expression Statements
	if (auto stmt = ParseAssignmentOrExprStatement())
	{
		return {stmt};
	}

	return {};
}


NodeExpr* Parser::ParseExpression()
{
	auto lhs = ParsePrefix();
	if (!lhs) return nullptr;

	if (Match(TokenType::equal))
	{
		NodeExprAssignment assign;
		assign.target = lhs;

		if (Match(TokenType::open_brace))
		{
			//  assign.expr = ParseInitializerList();
		}
		else
		{
			assign.expr = ParseExprEntry();
		}

		return _allocator->new_object<NodeExpr>(assign);
	}

	if (Match(TokenType::plus_equal))
	{
		auto rhs = ParseExprEntry();

		auto binary = _allocator->new_object<NodeExpr>();
		binary->var = NodeExprBinary{
			TokenType::plus,
			lhs,
			rhs
		};

		NodeExprAssignment assign;
		assign.target = lhs;
		assign.expr = binary;
		return _allocator->new_object<NodeExpr>(assign);
	}


	return lhs;
}

NodeStatement* Parser::ParseAssignmentOrExprStatement()
{
	auto expr = ParseExpression();
	if (!expr) return nullptr;

	Expect(TokenType::semicolon);

	if (std::holds_alternative<NodeExprAssignment>(expr->var))
	{
		auto& assignExpr = std::get<NodeExprAssignment>(expr->var);

		NodeStatementAssignment stmtAssign;
		stmtAssign.target = assignExpr.target;
		stmtAssign.expr = assignExpr.expr;

		return _allocator->new_object<NodeStatement>(stmtAssign);
	}

	NodeStatementExpr expr_stmt{expr};
	return _allocator->new_object<NodeStatement>(expr_stmt);
}

NodeStatement* Parser::ParseSwitch()
{
	NodeStamentSwitch _switch;
	NodeBlock _default;
	bool hasDefault = false;

	Expect(TokenType::open_paren);
	if (auto condExpr = ParseExpression())
	{
		_switch.condition = condExpr;
	}
	else
	{
		ReportError("Invalid expression in switch statement");
	}
	Expect(TokenType::close_paren);
	Expect(TokenType::open_brace);

	while (PeekToken() && (PeekToken()->type == TokenType::_case || PeekToken()->type == TokenType::_default))
	{
		if (Match(TokenType::_default))
		{
			NodeStamentSwitch::CaseClause clause;
			Expect(TokenType::colon);

			EnterScope();
			while (PeekToken() &&
				!Check(TokenType::close_brace) &&
				!Check(TokenType::_case) &&
				!Check(TokenType::_default))
			{
				auto stat = ParseStat();
				if (!stat.empty())
				{
					clause.statements.insert(clause.statements.end(), stat.begin(), stat.end());
				}
				else
				{
					ReportError("Invalid statement in switch default");
				}
			}
			_switch.cases.push_back(std::move(clause));

			ExitScope();
		}
		else if (Match(TokenType::_case))
		{
			NodeStamentSwitch::CaseClause clause;

			if (auto caseExpr = ParseExpression())
			{
				clause.integerExpr = caseExpr;
			}
			else
			{
				ReportError("Invalid expression in case");
			}

			Expect(TokenType::colon);
			EnterScope();
			while (PeekToken() &&
				!Check(TokenType::close_brace) &&
				!Check(TokenType::_case) &&
				!Check(TokenType::_default))
			{
				auto stat = ParseStat();
				if (!stat.empty())
				{
					clause.statements.insert(clause.statements.end(), stat.begin(), stat.end());
				}
				else
				{
					ReportError("Invalid statement in switch case");
				}
			}

			_switch.cases.push_back(std::move(clause));
			ExitScope();
		}
		else
		{
			ReportError("Expecting case or default in switch");
		}
	}

	Expect(TokenType::close_brace);

	return _allocator->new_object<NodeStatement>(_switch);
}

NodeFunction* Parser::ParseFunctions()
{
	EnterScope();
	NodeFunction func;
	auto baseSpec = ParseType();
	std::vector<Declarator> decls = ParseDeclaratorList();

	assert(baseSpec && "Missing type");
	assert(!decls.empty() && "Missing declarators");

	QualifiedType fullType = BuildType(*baseSpec, decls.front().modifier.get());

	func.retType = fullType;

	func.name = decls.front().name;

	if (Match(TokenType::open_paren))
	{
		do
		{
			auto parameters = ParseParameter();
			func.parameters.insert(func.parameters.end(), parameters.begin(), parameters.end());
		}
		while (Match(TokenType::comma));


		auto currentToken = PeekToken();
		Expect(TokenType::close_paren);
	}


	auto p = PeekToken();
	if (Match(TokenType::semicolon))
	{
		//forward declaration

		func.body = std::nullopt;
	}
	else if (Match(TokenType::open_brace))
	{
		auto block = ParseBlock();

		func.body = std::move(block);
	}
	else
	{
		ReportError("Expected ';' or '{' after function signature.");
	}

	ExitScope();
	return _allocator->new_object<NodeFunction>(func);
}

NodeStatement* Parser::ParseIf()
{
	NodeStatementIf _if;
	if (auto node_expr = ParseExprEntry())
	{
		_if.condition = node_expr;
	}
	else
	{
		ReportError("Invalid (if) expression");
	}


	_if.thenBody = ParseStat().front();
	if (Match(TokenType::_else))
	{
		_if.elseBody = ParseStat().front();
	}


	return _allocator->new_object<NodeStatement>(_if);
}

bool Parser::Advance()
{
	if (_currentIndex < _tokens.size())
	{
		_currentIndex++;
		return true;
	}
	return false;
}

bool Parser::Match(TokenType type, int peak)
{
	if (PeekToken(peak) && PeekToken(peak)->type == type)
	{
		Advance();
		return true;
	}

	return false;
}

bool Parser::Check(TokenType type, int peak)
{
	if (PeekToken(peak) && PeekToken(peak)->type == type)
	{
		return true;
	}

	return false;
}

bool Parser::IsTypeSpecifier(std::optional<Token> tok)
{
	if (!tok.has_value()) return false;


	for (auto item : prog.items)
	{
		if (auto value = std::get_if<NodeTypedef*>(&(item.decl)))
		{
			if ((*value)->alias == tok->value)
			{
				return true;
			}
		}
	}

	TokenType t = tok->type;
	return t == TokenType::_int ||
		t == TokenType::_char ||
		t == TokenType::_float ||
		t == TokenType::_double ||
		t == TokenType::_short ||
		t == TokenType::_bool ||
		t == TokenType::_void ||
		t == TokenType::_unsigned ||
		t == TokenType::_signed ||
		t == TokenType::_long ||
		t == TokenType::_const ||
		t == TokenType::_volatile || 
		t == TokenType::_struct

	;
}
