#ifndef GLUESCRIPTCOMPILER_CODEGEN_H
#define GLUESCRIPTCOMPILER_CODEGEN_H

#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "../AST/ast.h"
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

struct namedValuesStruct {
    llvm::AllocaInst* pointer;
    NodeType nodeType;
    bool isNullable = false;
    bool isOwnedPtr = false;
    int initializedCount = 0;
};


struct LoopContext {
    llvm::BasicBlock* continueTarget;
    llvm::BasicBlock* breakTarget;
    size_t scopeDepth;
};

struct ExternalFunctionABI {
    std::string returnType;
    bool nullableReturn = false;
    bool ownedPointerReturn = false;
    std::vector<std::string> parameterTypes;
    std::vector<bool> nullableParameters;
    std::vector<bool> ownedPointerParameters;
};

class CodeGenerator {

    std::vector<std::unordered_map<std::string, namedValuesStruct>> namedValuesStack;
    std::vector<LoopContext> loopStack;
    size_t functionScopeDepth = 0;

    llvm::LLVMContext &context;
    std::unique_ptr<llvm::Module> module;
    llvm::IRBuilder<> builder;
    llvm::BasicBlock* currentExitBlock;
    llvm::AllocaInst* returnValue = nullptr;
    llvm::Function* printf = nullptr;
    llvm::Function* currentFunction = nullptr;
    bool hasExternalDeclarations = false;
    std::unordered_map<std::string, ExternalFunctionABI> externalFunctionABIs;
    std::string currentFilePath;
    std::filesystem::path runtimeSourcePath_;
    std::string sourcePrefix() const { return currentFilePath.empty() ? "" : currentFilePath + ": "; }
    void enterScope();
    void exitScope(bool cleanupOwnedPointers = true);
    void emitOwnedPointerCleanup(size_t firstScope);
    void emitAbortar(std::string);
    namedValuesStruct* lookupNamedValue(const std::string& name);
    void visit(const ASTNode* node);
    void visitDeclaration(const ASTNode* node);
    void visitAssignment(const ASTNode* node);
    void visitArrayDeclaration(const ASTNode* node);
    llvm::Value* visitArrayAccess(const ASTNode* node);
    llvm::Value* visitArrayElementAddress(const ASTNode* node);
    void visitIfStatement(const ASTNode* node);
    void visitWhileStatement(const ASTNode* node);
    llvm::Value* visitFunction(const ASTNode* node);
    llvm::Value* visitExpression(const ASTNode* node);

    llvm::FunctionType *buildLLVMFunctionType(const ASTNode *node, std::string &outFuncName);
    void declareFunctions(const ASTNode *root);

    void expect(std::string msg);
    static llvm::AllocaInst* createEntryAlloca(llvm::Function* F, llvm::IRBuilder<> &B, llvm::Type* ty, const std::string &name) {
        llvm::IRBuilder<> tmp(&F->getEntryBlock(), F->getEntryBlock().begin());
        return tmp.CreateAlloca(ty, nullptr, name);
    }


    // utils  
    llvm::Value* toBool(llvm::Value* val);
    llvm::Type* getLLVMType(const std::string& typeName, bool isNullable = false, bool isOwnedPtr = false);
    bool isOwnedPointerLLVMType(llvm::Type* type) const;
    llvm::Value* getNullableHasValue(llvm::Value* value);
    llvm::Value* getNullablePayload(llvm::Value* value);
    llvm::Value* makeNullableValue(llvm::Type* nullableType, bool hasValue, llvm::Value* innerValue,
                                   const std::string& reason = "", llvm::Value* capacity = nullptr);
    llvm::StructType* getExternalNullableLLVMType(const std::string& typeName);
    llvm::Value* marshalExternalNullable(const std::string& typeName, llvm::Value* nullableValue);
    llvm::Value* unmarshalExternalNullable(const std::string& typeName, llvm::Value* externalValue);
    NodeType getNodeType(const std::string& typeName);
    void visitParameters(const ASTNode* paramsNode, llvm::Function *func);
    void emitBoundsCheck(llvm::Value* index, llvm::Value* length);
    void emitDivisionByZeroCheck(llvm::Value *divisor);

    void visitArrayElementAssignment(const ASTNode* target, const ASTNode* value);
    void visitAssigmentNuloVariables(namedValuesStruct *var, const ASTNode* value);
    void visitAssigmentVariables(namedValuesStruct *var, llvm::Value *val);

    void visitDeclarationNuloVariables(llvm::Value *rawVal, std::string typeName, llvm::AllocaInst* allocaInst, llvm::Type *varType);

    void indentifierArgumentShout(namedValuesStruct *var, llvm::FunctionCallee printfFunc);
    void nuloValuesShout(llvm::Value *val, llvm::FunctionCallee printfFunc, llvm::Value *fmtNuloShared);
    llvm::Value *binaryExpressionSino(const ASTNode *node );
    llvm::Value *binaryExpressionComparison(const ASTNode *node);




public:

    explicit CodeGenerator(llvm::LLVMContext &ctx, std::filesystem::path runtimeSourcePath = {})
    : context(ctx), builder(context), runtimeSourcePath_(std::move(runtimeSourcePath)) {}
    void generateCode(const ASTNode* node);
    void generateCode(const std::vector<const ASTNode*>& roots);
    void generateCode(const std::vector<const ASTNode*>& roots, const std::vector<std::string>& sourceFiles);
    void generate(const ASTNode* node);
    void debugMode();

    void saveIr(const std::string& filename = "gir.ll");


    void compileAndRun(const std::string& outputBin = "glue_program", bool execute = false,
                       std::string optimization = "-O2", const std::vector<std::string>& linkCFiles = {},
                       const std::vector<std::string>& linkArgs = {});
    void runJit();

    void save();
    void run();
};

#endif //GLUESCRIPTCOMPILER_CODEGEN_H