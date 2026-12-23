#pragma once
#include <memory_resource>
#include "ASTTypes.h"
#include <unordered_map>
class Parser
{
public:
	Parser(const std::vector<Token>& tokens, std::pmr::polymorphic_allocator<char>& allocator) : _tokens(tokens), _allocator(&allocator)
	{

	}
   
	std::optional<NodeProg> ParseProgram();


private:
    // Parses primary expressions such as literals and identifiers.
    NodeExpr* ParsePrimary();
    // Parses postfix expressions such as x++ and array subscripts arr[].
    NodeExpr* ParsePostfix();
    // Parses prefix unary expressions such as ++x and !x.
    NodeExpr* ParsePrefix();
    // Parses multiplicative expressions (* and /).
    NodeExpr* ParseTerm();
    // Parses additive expressions (+ and -).
    NodeExpr* ParseExpr();
    // Parses relational and equality comparisons (<, >, <=, >=, ==, !=).
    NodeExpr* ParseComparison();
    // Parses logical AND (&&) expressions.
    NodeExpr* ParseLogicalAnd();

    NodeExpr* ParseTernaryOp();
    // Parses logical OR (||) expressions.
    NodeExpr* ParseLogicalOr();
    // Entry point for boolean expressions, starting at logical OR precedence.
    NodeExpr* ParseExprEntry();
    NodeExpr* ParseCompoundAssign();
    NodeExpr* ParseExpression();

    NodeBlock ParseBlock();
    NodeStruct ParseStruct();
    std::vector<NodeStatement*> ParseStat();
   
    NodeStatement* ParseAssignmentOrExprStatement();
    NodeStatement* ParseSwitch();
    NodeFunction* ParseFunctions();
   
    NodeStatement* ParseIf();
    NodeStatement* ParseWhileLoop();
    /**
    * @brief Parses a `for` loop statement (`for (expr) stmt`). The for loop is broken down into a while statement
    * @return Allocated `NodeStatement` containing the loop condition and body,
    *         or `nullptr` if parsing fails.
    */
    NodeStatement* ParseForLoop();
    std::vector<NodeStatement*> ParseVariableDeclaration();
    NodeExpr* ParseInitializerList();
    std::vector<Parameter> ParseParameter();


	bool IsTypeSpecifier(std::optional<Token> tok);
    // Verify if we have a function declaration
    bool IsFunctionDeclaration() const;
    bool IsStructDeclOrDef() const;
    bool Advance();
    //Try matching a specific token returns true if matches and advances the index
    bool Match(TokenType type, int peak = 0);
    //Try matching a specific token returns true if matches 
    bool Check(TokenType type, int peak = 0);
    //If matches, consume
    std::optional<Token> TryConsume(TokenType type);
    std::optional<Token> PeekToken(size_t i = 0) const;
    std::optional<Token> Expect(TokenType type);
    Token GetToken();

    template <typename T, typename... Tokens>
    void SynchronizeTo(T first, Tokens... others) {
        while (auto c = PeekToken()) {
            if (c->type == first || ((c->type == others) || ...)) {
                break;
            }
            Advance();
        }
    }
    void EnterScope() {
        typedefScopes.emplace_back();
    }
    void ReportError(const std::string& error);
    void ExitScope() {
        if (typedefScopes.size() > 1) {
            typedefScopes.pop_back();
        }
    }


    NodeStatementVar* CreateVariableDecl(const QualifiedType& type, const Declarator& decl, const std::string& name, NodeExpr* init);
    void RegisterTypedef(const std::string& name, const QualifiedType& type) {
        if (typedefScopes.empty()) {
            typedefScopes.emplace_back();
        }

        auto& currentScope = typedefScopes.back();
        if (currentScope.find(name) != currentScope.end()) {
            std::cerr << "Error: redefinition of typedef '" << name << "'" << std::endl;
            exit(EXIT_FAILURE);
        }

        currentScope[name] = type;
    }

    std::optional<QualifiedType> LookupTypedef(const std::string& name) const {
        // Search from innermost scope outward so inner typedefs shadow outer ones
        for (auto it = typedefScopes.rbegin(); it != typedefScopes.rend(); ++it) {
            auto found = it->find(name);
            if (found != it->end()) {
                return found->second;
            }
        }
        return std::nullopt;
    }

    void WrapModifier(std::unique_ptr<DeclaratorModifier>& existing_root,
        std::unique_ptr<DeclaratorModifier> new_outer);
    std::optional<QualifiedType> ParseType();


    Declarator ParseDeclarator();
    Declarator ParseDirectDeclarator();
    std::vector<Declarator> ParseDeclaratorList()
    {
        std::vector<Declarator> declarators;

        do
        {
            Declarator decl = ParseDeclarator();

            auto p = PeekToken();
            declarators.push_back(std::move(decl));
        } while (Match(TokenType::comma));

        return declarators;
    }
    QualifiedType BuildType(
        const QualifiedType& base_type,
        const DeclaratorModifier* mod);
    NodeProg prog;
    std::vector<std::unordered_map<std::string, QualifiedType>> typedefScopes;
	std::vector<Token> _tokens;
    std::pmr::polymorphic_allocator<char>* _allocator;
    size_t _currentIndex = 0;
    bool _hadSyntaxError = false;

};