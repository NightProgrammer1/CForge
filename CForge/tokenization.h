#pragma once
#include <vector>
#include <unordered_map>
#include <optional>
#include "token.h"



class Tokenizer
{
public:
    static std::vector<Token> tokenize(const std::string& content)
    {
        std::vector<Token> tokens;
        int lineCount = 0;
        size_t _currentIndex = 0;
        auto PeekChar = [&content, &_currentIndex](int i = 0) -> std::optional<char> {
            if (_currentIndex + i >= content.length())
            {
                return {};
            }
            return content.at(_currentIndex + i);
            };
        auto GetChar = [&content, &_currentIndex]()  {
            return content.at(_currentIndex++);
            };

        while (PeekChar().has_value())
        {
            char c = PeekChar().value();

            if (isalpha(c) || c == '_')
            {
                std::string identifier;

                while (PeekChar().has_value() &&
                    (isalnum(PeekChar().value()) || PeekChar().value() == '_'))
                {
                    identifier += GetChar();
                }
				auto it = Tokenizer::keywords.find(identifier);
				if (it != Tokenizer::keywords.end()) {
					tokens.emplace_back(it->second, identifier, lineCount);
				}
				else {
					// It's a regular user-defined identifier (variable/function name)
					tokens.emplace_back(TokenType::_identifier, identifier, lineCount);
				}
            }

            else if (isdigit(c))
            {
                std::string number;

                bool floatNum = false;
                while (PeekChar().has_value() && isdigit(PeekChar().value()) || PeekChar().value() == '.')
                {
                    number += GetChar();
                    if (PeekChar().value() == '.') {
                        floatNum = true;
                    }

                }
                if (floatNum) { tokens.emplace_back(TokenType::float_literal, number, lineCount); continue; }
                tokens.emplace_back(TokenType::int_literal, number, lineCount);
            }

            else if (c == '\n')
            {
                _currentIndex++;
                lineCount++;
            }
            else if (isspace(c) || c == '\t' || c == '\r')
            {
                _currentIndex++;
                continue;
            }
            else if (c == ';')
            {
                tokens.emplace_back(TokenType::semicolon, ";", lineCount);
                _currentIndex++;

            }
            else if (c == ',')
            {
                tokens.emplace_back(TokenType::comma, ",", lineCount);
                _currentIndex++;
            }
            else if (c == '.')
            {
                tokens.emplace_back(TokenType::dot, ".", lineCount);
                _currentIndex++;
            }
            else if (c == '(')
            {
                tokens.emplace_back(TokenType::open_paren, "(", lineCount);
                _currentIndex++;
                continue;

            }
            else if (c == ')')
            {
                tokens.emplace_back(TokenType::close_paren, ")", lineCount);
                _currentIndex++;
                continue;
            }
            else if (c == '[')
            {
                tokens.emplace_back(TokenType::open_bracket, "[", lineCount);
                _currentIndex++;
                continue;
            }
            else if (c == ']')
            {
                tokens.emplace_back(TokenType::close_bracket, "]", lineCount);
                _currentIndex++;
                continue;
            }
            else if (c == '=')
            {
                _currentIndex++;
                if(PeekChar().has_value() && PeekChar().value() == '=')
                { 
                    tokens.emplace_back(TokenType::equal_equal, "==", lineCount);
                    _currentIndex++;
                    continue;
                }
                else { tokens.emplace_back(TokenType::equal, "=", lineCount); }
            }

            else if (c == '+')
            {
				_currentIndex++;
				if (PeekChar().has_value() && PeekChar().value() == '+')
				{
					tokens.emplace_back(TokenType::increment, "++", lineCount);
					_currentIndex++;
					continue;
				}
				else if (PeekChar().has_value() && PeekChar().value() == '=')
				{
					tokens.emplace_back(TokenType::plus_equal, "+=", lineCount);
                    _currentIndex++;
                }
                else
                {
                    tokens.emplace_back(TokenType::plus, "+", lineCount);
                }
            }
            else if (c == '*')
            {
                _currentIndex++;

                if (PeekChar().has_value() && PeekChar().value() == '=')
                {
                    tokens.emplace_back(TokenType::star_equal, "*=", lineCount);
                    _currentIndex++;
                    continue;
                }
                else {
                    tokens.emplace_back(TokenType::star, "*", lineCount);
                }
            }
            else if (c == '/')
            {
                _currentIndex++;

                if (PeekChar() && PeekChar().value() == '=')
                {
                    tokens.emplace_back(TokenType::div_equal, "/=", lineCount);
                    _currentIndex++;
                    continue;
                }
                if (PeekChar() && PeekChar().value() == '/')
                {
                    auto next_line = content.find('\n', _currentIndex);

					if (next_line == std::string::npos) {
						next_line = content.length();
					}
                    _currentIndex += (next_line - _currentIndex); // skips the line

                    auto value = content[_currentIndex];


                    continue;
                }
                tokens.emplace_back(TokenType::div, "/", lineCount);
            }
            else if (c == '-')
            {
                _currentIndex++;

                if (PeekChar().has_value() && PeekChar().value() == '>')
                {
                    tokens.emplace_back(TokenType::arrow, "->", lineCount);
                    _currentIndex++;
                    continue;
                }
                if (PeekChar().has_value() && PeekChar().value() == '=')
                {
                    tokens.emplace_back(TokenType::sub_equal, "-=", lineCount);
                    _currentIndex++;
                    continue;
                }
                if (PeekChar().has_value() && PeekChar().value() == '-')
                {
                    tokens.emplace_back(TokenType::decrease, "--", lineCount );
                    _currentIndex++;
                    continue;
                }
                
                tokens.emplace_back(TokenType::sub, "-", lineCount );
            }
            else if (c == '{')
            {
                tokens.emplace_back(TokenType::open_brace, "{", lineCount);
                _currentIndex++;
            }
            else if (c == '}')
            {
                tokens.emplace_back(TokenType::close_brace, "}", lineCount );
                _currentIndex++;
            }
            else if (c == ':') {
                tokens.emplace_back(TokenType::colon, ":", lineCount );
                _currentIndex++;
            }
            else if (c == '<')
            {
                _currentIndex++;
                if (PeekChar().has_value() && PeekChar().value() == '=')
                {
                    tokens.emplace_back(TokenType::less_equal,  "<=", lineCount);
                    _currentIndex++;
                    continue;
                }
                else
                {
                    tokens.emplace_back(TokenType::less, "<", lineCount);
                }
            }
            else if (c == '>')
            {
                _currentIndex++;
                if (PeekChar().has_value() && PeekChar().value() == '=')
                {
                    tokens.emplace_back(TokenType::greater_equal, ">=", lineCount);
                    _currentIndex++;
                    continue;
                }
                tokens.emplace_back(TokenType::greater, ">", lineCount);
            }
            else if (c == '|')
            {
                _currentIndex++;
                if (PeekChar().has_value() && PeekChar().value() == '|') {
                    _currentIndex++;
                    tokens.emplace_back(TokenType::_or, "||", 0);
                }
            }
            else if (c == '&')
            {
                _currentIndex++;
                if (PeekChar().has_value() && PeekChar().value() == '&') {
                    _currentIndex++;
                    tokens.emplace_back(TokenType::_and, "&&", 0);
                }
                else
                {
                    tokens.emplace_back(TokenType::ampersand, "&", 0);

                }
             }
            else if (c == '!')
            {
                _currentIndex++;
                if (PeekChar().has_value() && PeekChar().value() == '=')
                {
                    tokens.emplace_back(TokenType::not_equal, "!=", lineCount);
                    _currentIndex++;
                    continue;
                }
                else { tokens.emplace_back(TokenType::_not, "!", lineCount); }
            }
            else if (c == '?') {
                tokens.emplace_back(TokenType::question_mark, "?", lineCount);
                _currentIndex++;
            }
            else
            {
                std::cerr << "Operator: '" << c << "' not supported" << std::endl;
                exit(EXIT_FAILURE);
            }
        }


        _currentIndex = 0;
        return tokens;
    }
    static std::string ToString(TokenType type)
    {
		switch (type)
		{
		case TokenType::exit: return "exit";
		case TokenType::_return: return "return";
		case TokenType::_identifier: return "identifier";
		case TokenType::comment: return "comment";
		case TokenType::semicolon: return "semicolon";
		case TokenType::comma: return "comma";
		case TokenType::int_literal: return "int_literal";
		case TokenType::open_paren: return "open_paren";
		case TokenType::close_paren: return "close_paren";
		case TokenType::equal: return "equal";
		case TokenType::plus_equal: return "+=";
		case TokenType::sub_equal: return "-=";
		case TokenType::star_equal: return "*=";
		case TokenType::div_equal: return "/=";
		case TokenType::increment: return "++";
		case TokenType::pre_increment: return "++(x)";
		case TokenType::post_increment: return "(x)++";
		case TokenType::decrease: return "--";
		case TokenType::pre_decrement: return "--(x)";
		case TokenType::post_decrement: return "(x)--";
		case TokenType::ampersand: return "&";
		case TokenType::plus: return "+";
		case TokenType::sub: return "-";
		case TokenType::star: return "*";
		case TokenType::div: return "/";
		case TokenType::less: return "<";
		case TokenType::greater: return ">";
		case TokenType::equal_equal: return "==";
		case TokenType::greater_equal: return ">=";
		case TokenType::less_equal: return "<=";
		case TokenType::not_equal: return "!=";
		case TokenType::negate: return "!";
		case TokenType::_or: return "||";
		case TokenType::_and: return "&&";
        case TokenType::_not: return "!";
        case TokenType::open_brace:return "{";
        case TokenType::close_brace:return "}";
        case TokenType::_sizeof: return "sizeof";

		default:
			return "unknown";
		}
    }



    private:
	static inline const std::unordered_map<std::string, TokenType> keywords = {
	{ "exit",     TokenType::exit },
	{ "int",      TokenType::_int },
	{ "short",      TokenType::_short },
	{ "char",      TokenType::_char },
	{ "float",      TokenType::_float },
	{ "double",      TokenType::_double },
	{ "void",     TokenType::_void },
	{ "if",       TokenType::_if },
	{ "else",     TokenType::_else },
	{ "bool",     TokenType::_bool },
	{ "true",     TokenType::true_literal },
	{ "false",    TokenType::false_literal },
	{ "while",    TokenType::_while },
	{ "for",      TokenType::_for },
	{ "return",   TokenType::_return },
	{ "break",    TokenType::_break },
	{ "continue", TokenType::_continue },
	{ "NULL",     TokenType::_NULL },
    {"const", TokenType::_const},
    {"_static", TokenType::_static},
	{ "volatile", TokenType::_volatile },
	{ "signed", TokenType::_signed },
	{ "unsigned", TokenType::_unsigned },
	{ "long", TokenType::_long },
    {"switch", TokenType::_switch},
    { "case", TokenType::_case },
    { "default", TokenType::_default },
    {"typedef", TokenType::_typedef},
    {"sizeof", TokenType::_sizeof},
	{"struct", TokenType::_struct }

	};
};