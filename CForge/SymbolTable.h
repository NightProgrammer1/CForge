#pragma once
#include <string>
#include <vector>
#include <optional>
#include <unordered_map>
#include "ASTTypes.h"


struct Symbol {
    std::string name;
    QualifiedType type;
    size_t id = 0;
    size_t stackOffset = 0;
    bool isAddressTaken = false;
    bool isGlobal = false;

};

struct FunctionSymbol {
    QualifiedType returnType;
    std::vector<QualifiedType> paramTypes;
    bool hasBody = false;
    bool hasReturn = false;

    
};

class SymbolTable
{
public:

    void EnterScope() {

        scopes.emplace_back();
        structScopes.emplace_back();
    }

    void ExitScope() {
        if (!scopes.empty()) scopes.pop_back();
        if (!structScopes.empty()) structScopes.pop_back();
    }

    void SetFunctionHasReturn(const std::string& name, bool value) {
        if (functions.contains(name)) {
            functions[name].hasReturn = value;
        }
    }
	
	
	
	//--------------------------------------------------------------------------------------------------------------//
    //                                                                                                              //
	//                                                Variables			                                            //
	//                                                                                                              //
	//--------------------------------------------------------------------------------------------------------------//
    bool DeclareParameter(const std::string& name, const QualifiedType& type_info, const size_t& id)
    {
        if (scopes.empty()) return false;

        if (scopes.back().contains(name)) {
            return false;
        }
        auto symbol = Symbol{ name, type_info, id , 0 };// add more than 6 param stack logic

        scopes.back()[name] = std::make_shared<Symbol>(symbol);
        return true;
    }
    bool DeclareVariable(const std::string& name, const QualifiedType& type_info, const size_t& id, bool globalVar = false) {
        if (scopes.empty()) return false;

        // Prevent redeclaration in the CURRENT scope
        if (scopes.back().contains(name)) {
            return false;
        }
        if (globalVar)
        {
			auto symbol = Symbol{ .name = name, .type = type_info, .id = id , .stackOffset = 0, .isAddressTaken = false, .isGlobal = true};
			scopes.back()[name] = std::make_shared<Symbol>(symbol);

            return true;
        }


        stackOffset += AlignUp(type_info.Size(), TypeInfo::GetTypeAlignment(type_info));
		auto symbol = Symbol{ name, type_info, id , stackOffset };

		scopes.back()[name] = std::make_shared<Symbol>(symbol);
        return true;
    }
    bool DeclareVariable(std::shared_ptr<Symbol>& symbol) {

        if (!symbol || !symbol->type.base_type) { return false; }
        if (scopes.empty()) return false;

        // Prevent redeclaration in the CURRENT scope
        if (scopes.back().contains(symbol->name)) {
            return false;
        }

        if (symbol->isGlobal)
        {
			scopes.back()[symbol->name] = symbol;
            return true;
        }
        stackOffset += symbol->stackOffset;

        symbol->stackOffset = stackOffset;
        scopes.back()[symbol->name] = symbol;
        return true;
    }

    void ModifyVariableSymbol(const Symbol& symbol)
    {
        for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
            auto found = it->find(symbol.name);
            if (found != it->end()) {
                *found->second = symbol;
                break;
            }
        }
    }

    //--------------------------------------------------------------------------------------------------------------//
    //                                                                                                              //
    //                                                Structs			                                            //
    //                                                                                                              //
    //--------------------------------------------------------------------------------------------------------------//

    enum class StructDeclStatus : std::uint8_t {
        Ok,
        DuplicateDefinition,
        NoActiveScope
    };

    StructDeclStatus DeclareStruct(NodeStruct* structNode) {
        if (!structNode || structScopes.empty()) {
            return StructDeclStatus::NoActiveScope;
        }

        auto& current = structScopes.back();
        auto it = current.find(structNode->name);

        if (it != current.end()) {
            NodeStruct* existing = it->second;
            // Two forward declarations in the same scope are fine.
            if (!existing->isComplete && !structNode->isComplete) {
                return StructDeclStatus::Ok;
            }
            // Forward decl followed by definition in same scope: promote/update.
            if (!existing->isComplete && structNode->isComplete) {
                current[structNode->name] = structNode;
                return StructDeclStatus::Ok;
            }
            // Definition after a definition in the same scope is an error.
            if (existing->isComplete && structNode->isComplete) {
                return StructDeclStatus::DuplicateDefinition;
            }
            // Already complete; a later forward decl in same scope doesn't erase it.
            return StructDeclStatus::Ok;
        }

        current[structNode->name] = structNode;
        return StructDeclStatus::Ok;
    }

    NodeStruct* LookupStruct(const std::string& name) const {
        for (auto it = structScopes.rbegin(); it != structScopes.rend(); ++it) {
            auto found = it->find(name);
            if (found != it->end()) {
                return found->second;
            }
        }
        return nullptr;
    }
    size_t GetCurrentStackSize() const
    {
		return stackOffset;
    }
    bool DeclareFunction(const std::string& name, QualifiedType& returnType, const std::vector<QualifiedType>& paramTypes, bool hasBody) {
        if (functions.contains(name)) {
            auto& existing = functions.at(name);
            if (existing.paramTypes != paramTypes || existing.returnType != returnType) {
                return false; // Signature mismatch
            }
            if (existing.hasBody && hasBody) {
                return false; 
            }
            if (hasBody) {
                existing.hasBody = true; 
            }
            return true;
        }

        functions[name] = FunctionSymbol{ returnType, paramTypes, hasBody };


        return true;
    }
    std::shared_ptr<Symbol> LookupVariable(const std::string& name) const {
        // Search from innermost scope outwards
        for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
            auto found = it->find(name);
            if (found != it->end()) {
                return found->second;
            }
        }
        return nullptr;
    }

    std::optional<FunctionSymbol> LookupFunction(const std::string& name)
    {
        if (functions.contains(name)) {
            return functions.at(name);
        }
        return std::nullopt;
    }

    size_t stackOffset = 0; //variable offsets relative to rbp
private:

    size_t AlignUp(size_t value, size_t alignment)
    {
        if (alignment == 0) return value;
        return (value + alignment - 1) & ~(alignment - 1);
    }

    struct StructScopeEntry {
        NodeStruct* node = nullptr; // Points into AST / NodeProg registry
    };

    std::unordered_map<std::string, FunctionSymbol> functions;
    std::vector<std::unordered_map<std::string, std::shared_ptr<Symbol>>> scopes;

    std::vector<std::unordered_map<std::string, NodeStruct*>> structScopes;
};