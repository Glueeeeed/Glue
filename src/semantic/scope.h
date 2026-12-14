#ifndef GLUESCRIPTCOMPILER_SCOPE_H
#define GLUESCRIPTCOMPILER_SCOPE_H

#include <string>
#include <vector>
#include <unordered_map>

struct SymbolInfo {
    std::string type;
    std::vector<std::string> args;
    std::vector<bool> argsNullable;
    bool isConst = false;
    bool isSticky = false;
    bool isNullable = false;
    bool isExternalFunction = false;
    bool isPrivate = false;
    std::string value;
    mutable bool stickyUsed = false;
    bool isArray = false;
    bool isAllocationHandle = false;
    bool isAllocationReleased = false;
    bool isNarrowedAlias = false;
    std::string elementType;
    std::string declarationFilePath;
    int arraySize = 0;
};

class Scope {
    std::vector<std::unordered_map<std::string, SymbolInfo>> scopes;
    std::vector<std::unordered_map<std::string, std::vector<SymbolInfo>>> functionScopes;

public:
    Scope();
    void enterScope();
    void exitScope();

    bool declare(const std::string& name, const SymbolInfo& info);
    bool declareFunction(const std::string& name, const SymbolInfo& info);
    SymbolInfo* lookup(const std::string& name);
    std::vector<SymbolInfo>* lookupFunctionOverloads(const std::string& name);
    SymbolInfo* lookupOriginal(const std::string& name);
};

#endif