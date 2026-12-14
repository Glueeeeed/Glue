#ifndef SEMANTIC_H
#define SEMANTIC_H

#include <string>
#include <unordered_map>
#include "scope.h"
#include "../AST/ast.h"

struct ViableOverload {
    SymbolInfo* info;
    int score;
};

class SemanticAnalyzer {
    Scope symbolTable;
    std::unordered_map<std::string, SymbolInfo> symbols;
    SymbolInfo builtinAllocationInfo;
    std::string currentFunctionReturnType;
    bool currentFunctionIsNullable;
    std::string currentFunctionName;
    std::string currentFilePath;
    int loopDepth = 0;
    int isWhile = 0;
    bool requireMainInProgram = true;


public:
    void analyse(const ASTNode* node);
    void analyseRegistered(const ASTNode* node, bool requireMain);
    void visit(const ASTNode* node);
    void visitDeclaration(const ASTNode* node);
    void visitAssignment(const ASTNode* node);
    void visitFunctionDeclaration(const ASTNode* node);
    SymbolInfo* visitFunctionCall(const ASTNode* node);
    NodeType inferType(const ASTNode* node);
    std::string inferTypeName(const ASTNode* node);
    bool isCompatible(const std::string& declaredType, NodeType valueType);
    void declareSymbol(const ASTNode* node, bool isConst, bool stickyUsed, bool isSticky);
    void expect(std::string msg, int line = 0, int column = 0);
    void setCurrentFilePath(const std::string& filePath) { currentFilePath = filePath; }

    static int getTypePriority(NodeType t);
    static NodeType promoteTypes(NodeType left, NodeType right);
    bool isNarrowingConversion(const std::string& declaredType, NodeType valueType);

    // utils

    bool isCallableFromCurrentFile(const SymbolInfo& function) const;
    std::string nodeTypeToString(NodeType t);
    NodeType mapStringToNodeType(std::string_view typeStr) const;
    bool isExprNullable(const ASTNode* node);
    std::string extractNotNullVar(const ASTNode* cond);
    std::string extractNullVar(const ASTNode* cond);
    bool hasEndingReturn(const ASTNode* bodyNode) const;
    void checkDivisionByZero(const ASTNode* rightChild, int line, int column);
    void visitProgram(const ASTNode* node);
    void visitReturn(const ASTNode* node);
    void visitIf(const ASTNode* node);
    void visitWhile(const ASTNode* node);
    void visitArrayDeclaration(const ASTNode* node);
    void visitArrayAccess(const ASTNode* node);
    void warn(std::string msg, int line, int column);
    static bool literalFitsInType(const std::string& literalValue, const std::string& targetType);
    SymbolInfo buildFunctionSymbol(const ASTNode* node);
    void registerFunctionSignatures(const ASTNode* programNode);
    std::vector<ViableOverload> findViableOverloads(const ASTNode* node, std::vector<SymbolInfo>* candidates);
    void visitArrayElementAssignment(const ASTNode* target, const ASTNode* value);
    void visitVariableAssignment(const ASTNode* target, const ASTNode* value);
    void validateFunctionReturnRequirements(const ASTNode* node, const ASTNode* bodyNode,  bool returnIsNullable);

};

#endif // SEMANTIC_H