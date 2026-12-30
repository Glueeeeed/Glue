#include "codegen.h"

#include <sstream>
#include <fstream>
#include <filesystem>
#include <limits>
#include <stdexcept>

#if defined(_WIN32) || defined(_WIN64)
#include <process.h>
#else
#include <cerrno>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include "../parser/parser.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/DataLayout.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"

namespace {
int runProcess(const std::vector<std::string>& arguments) {
    std::vector<char*> argv;
    argv.reserve(arguments.size() + 1);
    for (const std::string& argument : arguments) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }
    argv.push_back(nullptr);

#if defined(_WIN32) || defined(_WIN64)
    return _spawnvp(_P_WAIT, argv[0], argv.data());
#else
    const pid_t child = fork();
    if (child < 0) return -1;
    if (child == 0) {
        execvp(argv[0], argv.data());
        _exit(127);
    }

    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
#endif
}

std::string runtimeSourcePath(const std::filesystem::path& path) {
    std::error_code ec;
    if (path.empty() || !std::filesystem::is_regular_file(path, ec) || ec) {
        throw std::runtime_error("[Glue] Cannot find runtime.c beside the compiler. Install the Glue libraries with the compiler or set GLUE_HOME to the installation directory.");
    }
    return path.string();
}

bool blockIsTerminated(const llvm::BasicBlock* block) {
    return block != nullptr && !block->empty() && block->back().isTerminator();
}
}

void CodeGenerator::generateCode(const ASTNode *node) {
    generateCode(std::vector<const ASTNode*>{node});
}

void CodeGenerator::generateCode(const std::vector<const ASTNode*>& roots) {
    generateCode(roots, std::vector<std::string>(roots.size()));
}

void CodeGenerator::generateCode(const std::vector<const ASTNode*>& roots, const std::vector<std::string>& sourceFiles) {
    module = std::make_unique<llvm::Module>("glue_auto", context);
    module->setTargetTriple(llvm::Triple(llvm::sys::getDefaultTargetTriple()));

    namedValuesStack.clear();
    loopStack.clear();
    externalFunctionABIs.clear();
    hasExternalDeclarations = false;
    for (size_t i = 0; i < roots.size(); ++i) {
        const ASTNode* root = roots[i];
        currentFilePath = i < sourceFiles.size() ? sourceFiles[i] : "";
        if (root) {
            for (const auto& child : root->children) {
                if (child && child->type == NodeType::EXTERNAL_FUNCTION_DECLARATION) {
                    hasExternalDeclarations = true;
                }
            }
        }
        declareFunctions(root);
    }
    for (size_t i = 0; i < roots.size(); ++i) {
        currentFilePath = i < sourceFiles.size() ? sourceFiles[i] : "";
        generate(roots[i]);
    }
    currentFilePath = sourceFiles.empty() ? "" : sourceFiles.front();

    save();
}

llvm::FunctionType *CodeGenerator::buildLLVMFunctionType(const ASTNode *node, std::string &outFuncName) {
    const std::string sourceName = (node->value == "Main") ? "main" : node->value;
    const bool isExternal = node->type == NodeType::EXTERNAL_FUNCTION_DECLARATION;
    if (isExternal) {
        outFuncName = sourceName;
    } else {
        std::vector<std::string> parameterTypeNames;
        const ASTNode *paramsNode = (node->children.size() > 1) ? node->children[1].get() : nullptr;
        if (paramsNode) {
            for (const auto& param : paramsNode->children) {
                parameterTypeNames.push_back(param->children[1]->value);
            }
        }
        outFuncName = node->isPrivate
                          ? manglePrivateFunctionName(currentFilePath, sourceName, parameterTypeNames)
                          : mangleFunctionName(sourceName, parameterTypeNames);
    }

    std::string returnTypeName = (!node->children.empty() && node->children[0]->type == NodeType::TYPE)
                                     ? node->children[0]->value
                                     : "void";

    bool returnIsNullable = false;
    if (!returnTypeName.empty() && returnTypeName.back() == '?') {
        returnIsNullable = true;
        returnTypeName.pop_back();
    }

    std::vector<llvm::Type *> paramTypes;
    const ASTNode *paramsNode = (node->children.size() > 1) ? node->children[1].get() : nullptr;

    if (isExternal) {
        ExternalFunctionABI abi;
        abi.returnType = returnTypeName;
        abi.ownedPointerReturn = isOwnedPointerTypeName(returnTypeName);
        abi.nullableReturn = returnIsNullable && !abi.ownedPointerReturn;
        if (abi.ownedPointerReturn) {
            paramTypes.push_back(builder.getPtrTy());
            paramTypes.push_back(builder.getPtrTy());
            paramTypes.push_back(builder.getPtrTy());
        } else if (abi.nullableReturn) {
            paramTypes.push_back(builder.getPtrTy());
        }

        if (paramsNode) {
            for (const auto &param : paramsNode->children) {
                std::string paramType = param->children[1]->value;
                bool paramNullable = false;
                if (!paramType.empty() && paramType.back() == '?') {
                    paramNullable = true;
                    paramType.pop_back();
                }
                abi.parameterTypes.push_back(paramType);
                abi.nullableParameters.push_back(paramNullable);
                const bool paramIsOwnedPointer = isOwnedPointerTypeName(paramType);
                abi.ownedPointerParameters.push_back(paramIsOwnedPointer);
                if (paramIsOwnedPointer) {
                    // The internal owner aggregate is flattened to data plus element capacity for C.
                    paramTypes.push_back(builder.getPtrTy());
                    paramTypes.push_back(module->getDataLayout().getIntPtrType(context));
                } else {
                    paramTypes.push_back(paramNullable ? builder.getPtrTy() : getLLVMType(paramType));
                }
            }
        }

        externalFunctionABIs[outFuncName] = std::move(abi);
        llvm::Type *externalReturnType = (returnIsNullable || isOwnedPointerTypeName(returnTypeName))
                                             ? builder.getVoidTy()
                                             : getLLVMType(returnTypeName);
        return llvm::FunctionType::get(externalReturnType, paramTypes, false);
    }

    llvm::Type *retType = getLLVMType(returnTypeName, returnIsNullable);
    if (paramsNode) {
        for (const auto &param : paramsNode->children) {
            std::string pType = param->children[1]->value;
            bool pNullable = false;
            if (!pType.empty() && pType.back() == '?') {
                pNullable = true;
                pType.pop_back();
            }
            paramTypes.push_back(getLLVMType(pType, pNullable));
        }
    }

    return llvm::FunctionType::get(retType, paramTypes, false);
}

void CodeGenerator::declareFunctions(const ASTNode *root) {
    if (!root) return;

    for (const auto &child : root->children) {
        if (!child || (child->type != NodeType::FUNCTION_DECLARATION &&
                       child->type != NodeType::EXTERNAL_FUNCTION_DECLARATION)) continue;

        std::string funcName;
        llvm::FunctionType *funcType = buildLLVMFunctionType(child.get(), funcName);

        if (!module->getFunction(funcName)) {
            llvm::Function::Create(
                funcType,
                child->type == NodeType::FUNCTION_DECLARATION && child->isPrivate
                    ? llvm::Function::InternalLinkage
                    : llvm::Function::ExternalLinkage,
                funcName, module.get());
        }
    }
}

void CodeGenerator::enterScope() {
    namedValuesStack.emplace_back();
}


void CodeGenerator::exitScope(bool cleanupOwnedPointers) {
    if (!namedValuesStack.empty()) {
        if (cleanupOwnedPointers && builder.GetInsertBlock() && !blockIsTerminated(builder.GetInsertBlock())) {
            emitOwnedPointerCleanup(namedValuesStack.size() - 1);
        }
        namedValuesStack.pop_back();
    }
}

void CodeGenerator::emitOwnedPointerCleanup(size_t firstScope) {
    if (!builder.GetInsertBlock() || blockIsTerminated(builder.GetInsertBlock())) return;

    llvm::FunctionCallee freeFunction = module->getOrInsertFunction(
        "free", llvm::FunctionType::get(builder.getVoidTy(), {builder.getPtrTy()}, false));

    for (size_t scopeIndex = namedValuesStack.size(); scopeIndex > firstScope; --scopeIndex) {
        for (auto& [name, variable] : namedValuesStack[scopeIndex - 1]) {
            if (!variable.isOwnedPtr || !variable.pointer) continue;

            llvm::Type* ownerType = variable.pointer->getAllocatedType();
            llvm::Value* owner = builder.CreateLoad(ownerType, variable.pointer, name + ".scope.owner");
            llvm::Value* address = builder.CreateExtractValue(owner, 0, name + ".scope.address");
            builder.CreateCall(freeFunction, {address});
            builder.CreateStore(makeNullableValue(ownerType, false, nullptr), variable.pointer);
        }
    }
}

namedValuesStruct *CodeGenerator::lookupNamedValue(const std::string &name) {
    for (auto it = namedValuesStack.rbegin(); it != namedValuesStack.rend(); ++it) {
        auto found = it->find(name);
        if (found != it->end()) {
            return &(found->second);
        }
    }
    return nullptr;
}


void CodeGenerator::generate(const ASTNode *node) {
    if (!node) return;
    if (node->type == NodeType::EXTERNAL_FUNCTION_DECLARATION) return;

    switch (node->type) {
        case NodeType::PROGRAM:
        case NodeType::BLOCK:
            enterScope();
            for (const auto &child: node->children) {
                generate(child.get());
            }
            exitScope();
            break;
        case NodeType::FUNCTION_DECLARATION: {
            std::string funcName = node->value;
            funcName = (funcName == "Main") ? "main" : funcName;


            std::string returnTypeName = (!node->children.empty() && node->children[0]->type == NodeType::TYPE)
                                             ? node->children[0]->value
                                             : "void";

            bool returnIsNullable = false;
            if (!returnTypeName.empty() && returnTypeName.back() == '?') {
                returnIsNullable = true;
                returnTypeName.pop_back();
            }

            llvm::Type *retType = getLLVMType(returnTypeName, returnIsNullable);

            std::vector<llvm::Type *> paramTypes;
            const ASTNode *paramsNode = (node->children.size() > 2) ? node->children[1].get() : nullptr;

            if (paramsNode) {
                for (const auto &param: paramsNode->children) {
                    std::string pType = param->children[1]->value;
                    bool pNullable = false;
                    if (!pType.empty() && pType.back() == '?') {
                        pNullable = true;
                        pType.pop_back();
                    }
                    paramTypes.push_back(getLLVMType(pType, pNullable));
                }
            }


            llvm::FunctionType *funcType = buildLLVMFunctionType(node, funcName);

            llvm::Function *func = module->getFunction(funcName);
            if (!func) {
                func = llvm::Function::Create(
                    funcType, node->isPrivate ? llvm::Function::InternalLinkage : llvm::Function::ExternalLinkage,
                    funcName, module.get());
            }

            currentFunction = func;
            llvm::BasicBlock *entry = llvm::BasicBlock::Create(context, "entry", func);
            builder.SetInsertPoint(entry);

            enterScope();
            functionScopeDepth = namedValuesStack.size() - 1;


            if (paramsNode) {
                visitParameters(paramsNode, func);
            }

            if (funcName == "main") {
                this->currentExitBlock = llvm::BasicBlock::Create(context, "exit", func);
                this->returnValue = createEntryAlloca(func, builder, builder.getInt32Ty(), "returnValue");
                builder.CreateStore(builder.getInt32(0), this->returnValue);
            }
            llvm::BasicBlock *ExitBB = this->currentExitBlock;

            const ASTNode *bodyNode = node->children.back().get();
            generate(bodyNode);

            if (funcName == "main") {
                exitScope(false);
                if (blockIsTerminated(builder.GetInsertBlock())) {
                    auto *existingTerm = &builder.GetInsertBlock()->back();
                    existingTerm->eraseFromParent();
                }

                builder.CreateBr(ExitBB);

                builder.SetInsertPoint(ExitBB);

                auto printfType = llvm::FunctionType::get(
                    builder.getInt32Ty(),
                    {builder.getPtrTy()},
                    true
                );
                auto printfFunc = module->getOrInsertFunction("printf", printfType);

                llvm::Value *retValLoaded = builder.CreateLoad(builder.getInt32Ty(), this->returnValue, "retValLoaded");

                auto exitMsgFormat = builder.CreateGlobalString(
                    "\nProgram completed with exit code %d.\n",
                    "fmt_exit_code"
                );

                builder.CreateCall(printfFunc, {exitMsgFormat, retValLoaded});

                auto fflushFunc = module->getOrInsertFunction("fflush", printfType);
                builder.CreateCall(fflushFunc, {llvm::ConstantPointerNull::get(builder.getPtrTy())});

                llvm::Value *retValFinal = builder.CreateLoad(builder.getInt32Ty(), this->returnValue, "retValFinal");
                builder.CreateRet(retValFinal);
            } else {
                if (!blockIsTerminated(builder.GetInsertBlock())) {
                    emitOwnedPointerCleanup(functionScopeDepth);
                    if (currentFunction->getReturnType()->isVoidTy()) {
                        builder.CreateRetVoid();
                    } else if (currentFunction->getReturnType()->isStructTy()) {
                        builder.CreateRet(makeNullableValue(currentFunction->getReturnType(), false, nullptr));
                    } else if (currentFunction->getReturnType()->isIntegerTy(1)) {
                        builder.CreateRet(builder.getInt1(false));
                    } else if (currentFunction->getReturnType()->isPointerTy()) {
                        builder.CreateRet(llvm::ConstantPointerNull::get(builder.getPtrTy()));
                    } else if (currentFunction->getReturnType()->isDoubleTy()) {
                        builder.CreateRet(llvm::ConstantFP::get(builder.getDoubleTy(), 0.0));
                    } else if (currentFunction->getReturnType()->isFloatTy()) {
                        builder.CreateRet(llvm::ConstantFP::get(builder.getFloatTy(), 0.0f));
                    } else {
                        builder.CreateRet(builder.getInt32(0));
                    }
                }
                exitScope(false);
            }
            break;
        }
        case NodeType::RETURN_STATEMENT:
            if (currentFunction->getName() == "main") {
                if (!node->children.empty()) {
                    const ASTNode *retExpr = node->children[0].get();
                    llvm::Value *retVal = visitExpression(retExpr);
                    if (retVal->getType()->isIntegerTy(1)) {
                        retVal = builder.CreateZExt(retVal, builder.getInt32Ty(), "retbool");
                    } else if (retVal->getType()->isIntegerTy(16)) {
                        retVal = builder.CreateSExt(retVal, builder.getInt32Ty(), "retsmall");
                    } else if (retVal->getType()->isIntegerTy(8)) {
                        retVal = builder.CreateSExt(retVal, builder.getInt32Ty(), "rettiny");
                    } else if (retVal->getType()->isIntegerTy(64)) {
                        retVal = builder.CreateTrunc(retVal, builder.getInt32Ty(), "retlong");
                    } else if (retVal->getType()->isFloatingPointTy()) {
                        retVal = builder.CreateFPToSI(retVal, builder.getInt32Ty(), "retfloat");
                    }
                    builder.CreateStore(retVal, this->returnValue);
                }
                emitOwnedPointerCleanup(functionScopeDepth);
                builder.CreateBr(this->currentExitBlock);
            } else if (!node->children.empty()) {
                const ASTNode *retExpr = node->children[0].get();
                llvm::Type *expectedRetTy = currentFunction->getReturnType();

                if (retExpr->type == NodeType::NULO || retExpr->type == NodeType::NULO_WITH_REASON) {
                    llvm::Value* retVal = nullptr;
                    if (expectedRetTy->isStructTy()) {
                        const std::string reason = retExpr->type == NodeType::NULO_WITH_REASON ? retExpr->value : "";
                        retVal = makeNullableValue(expectedRetTy, false, nullptr, reason);
                    } else {
                        retVal = llvm::Constant::getNullValue(expectedRetTy);
                    }
                    emitOwnedPointerCleanup(functionScopeDepth);
                    builder.CreateRet(retVal);
                } else {
                    llvm::Value *retVal = visitExpression(retExpr);
                    llvm::Type *expectedValueTy = expectedRetTy->isStructTy()
                                                      ? llvm::cast<llvm::StructType>(expectedRetTy)->getElementType(1)
                                                      : expectedRetTy;

                    if (expectedValueTy->isIntegerTy() && retVal->getType()->isIntegerTy()) {
                        retVal = builder.CreateIntCast(retVal, expectedValueTy, true, "ret_cast");
                    } else if (expectedValueTy->isIntegerTy() && retVal->getType()->isFloatingPointTy()) {
                        retVal = builder.CreateFPToSI(retVal, expectedValueTy, "ret_cast");
                    } else if (expectedValueTy->isFloatingPointTy() && retVal->getType()->isIntegerTy()) {
                        retVal = builder.CreateSIToFP(retVal, expectedValueTy, "ret_cast");
                    } else if (expectedValueTy->isFloatingPointTy() && retVal->getType()->isFloatingPointTy() &&
                               expectedValueTy != retVal->getType()) {
                        retVal = expectedValueTy->getPrimitiveSizeInBits() > retVal->getType()->getPrimitiveSizeInBits()
                                     ? builder.CreateFPExt(retVal, expectedValueTy, "ret_cast")
                                     : builder.CreateFPTrunc(retVal, expectedValueTy, "ret_cast");
                    }


                    if (expectedRetTy->isStructTy() && !retVal->getType()->isStructTy()) {
                        retVal = makeNullableValue(expectedRetTy, true, retVal);
                    } else if (!expectedRetTy->isStructTy() && retVal->getType()->isStructTy()) {
                        retVal = builder.CreateExtractValue(retVal, 1, "unboxed_ret");
                    }
                    emitOwnedPointerCleanup(functionScopeDepth);
                    builder.CreateRet(retVal);
                }
            } else {
                emitOwnedPointerCleanup(functionScopeDepth);
                builder.CreateRetVoid();
            }
            break;
        case NodeType::DECLARATION:
            visitDeclaration(node);
            break;
        case NodeType::ASSIGNMENT:
            visitAssignment(node);
            break;
        case NodeType::ARRAY_DECLARATION:
            visitArrayDeclaration(node);
            break;
        case NodeType::FUNCTION_CALL:
            visitFunction(node);
            break;
        case NodeType::IF_STATEMENT:
            visitIfStatement(node);
            break;
        case NodeType::WHILE_STATEMENT:
            visitWhileStatement(node);
            break;
        case NodeType::BREAK_STATEMENT: {
            if (!loopStack.empty()) {
                emitOwnedPointerCleanup(loopStack.back().scopeDepth);
                builder.CreateBr(loopStack.back().breakTarget);
                llvm::Function *func = builder.GetInsertBlock()->getParent();
                llvm::BasicBlock *deadBB = llvm::BasicBlock::Create(context, "after.break", func);
                builder.SetInsertPoint(deadBB);
            }
            break;
        }
        case NodeType::CONTINUE_STATEMENT: {
            if (!loopStack.empty()) {
                emitOwnedPointerCleanup(loopStack.back().scopeDepth);
                builder.CreateBr(loopStack.back().continueTarget);
                llvm::Function *func = builder.GetInsertBlock()->getParent();
                llvm::BasicBlock *deadBB = llvm::BasicBlock::Create(context, "after.continue", func);
                builder.SetInsertPoint(deadBB);
            }
            break;
        }
        default:
            break;
    }
}

void CodeGenerator::visitIfStatement(const ASTNode *node) {
    llvm::Value *condVal = visitExpression(node->children[0].get());
    if (!condVal) return;
    condVal = toBool(condVal);

    llvm::Function *func = builder.GetInsertBlock()->getParent();
    llvm::BasicBlock *thenBB = llvm::BasicBlock::Create(context, "then", func);
    llvm::BasicBlock *elseBB = llvm::BasicBlock::Create(context, "else");
    llvm::BasicBlock *mergeBB = llvm::BasicBlock::Create(context, "ifcont");

    bool hasElse = node->children.size() > 2;

    builder.CreateCondBr(condVal, thenBB, hasElse ? elseBB : mergeBB);

    builder.SetInsertPoint(thenBB);
    generate(node->children[1].get());
    if (!blockIsTerminated(builder.GetInsertBlock())) {
        builder.CreateBr(mergeBB);
    }

    if (hasElse) {
        func->insert(func->end(), elseBB);
        builder.SetInsertPoint(elseBB);
        generate(node->children[2].get());
        if (!blockIsTerminated(builder.GetInsertBlock())) {
            builder.CreateBr(mergeBB);
        }
    }

    func->insert(func->end(), mergeBB);
    builder.SetInsertPoint(mergeBB);
}


void CodeGenerator::visitWhileStatement(const ASTNode *node) {
    llvm::Function *func = builder.GetInsertBlock()->getParent();

    llvm::BasicBlock *condBB = llvm::BasicBlock::Create(context, "while.cond", func);
    llvm::BasicBlock *bodyBB = llvm::BasicBlock::Create(context, "while.body");
    llvm::BasicBlock *endBB = llvm::BasicBlock::Create(context, "while.end");

    builder.CreateBr(condBB);

    builder.SetInsertPoint(condBB);
    llvm::Value *condVal = visitExpression(node->children[0].get());
    if (!condVal) return;
    condVal = toBool(condVal);

    builder.CreateCondBr(condVal, bodyBB, endBB);

    func->insert(func->end(), bodyBB);
    builder.SetInsertPoint(bodyBB);

    const size_t loopScopeDepth = namedValuesStack.size();
    enterScope();
    loopStack.push_back({condBB, endBB, loopScopeDepth});
    generate(node->children[1].get());
    loopStack.pop_back();
    exitScope();

    if (!blockIsTerminated(builder.GetInsertBlock())) {
        builder.CreateBr(condBB);
    }

    func->insert(func->end(), endBB);
    builder.SetInsertPoint(endBB);
}

void CodeGenerator::visitArrayDeclaration(const ASTNode *node) {

    const ASTNode *typeNode = node->children[0].get();
    const ASTNode *literals = node->children[1].get();

    std::string arrName = node->value;
    std::string typeName = typeNode->value;
    std::string size = typeNode->children[0]->value;
    bool isNullable = node->isNullable;


    llvm::Type *arrType = getLLVMType(typeName, isNullable);
    int arrSize = std::stoi(size);

    llvm::ArrayType *arrArrayType = llvm::ArrayType::get(arrType, arrSize);
    auto* allocaInst = builder.CreateAlloca(arrArrayType, nullptr, arrName);

    int i = 0;
    for (const auto& literal : literals->children) {
        auto* value = builder.CreateGEP(arrArrayType, allocaInst,{builder.getInt32(0), builder.getInt32(i)},"arr.gep");
        llvm::Value* literalValue = visitExpression(literal.get());
        builder.CreateStore(literalValue, value);
        i++;
    }

    int initCount = i;

    llvm::Value* defaultValue = llvm::Constant::getNullValue(arrType);
    for (; i < arrSize; i++) {
        auto* value = builder.CreateGEP(arrArrayType, allocaInst, {builder.getInt32(0), builder.getInt32(i)}, "arr.gep");
        builder.CreateStore(defaultValue, value);
    }

    if (!namedValuesStack.empty()) {
        namedValuesStack.back()[arrName] = {allocaInst, getNodeType(typeName), isNullable, false, initCount};
    }


}


void CodeGenerator::visitDeclaration(const ASTNode *node) {
    const ASTNode *idNode = node->children[0].get();
    const ASTNode *typeNode = node->children[1].get();
    const ASTNode *valNode = node->children[2].get();

    std::string varName = idNode->value;
    std::string typeName = typeNode->value;
    const bool isOwnedPtr = isOwnedPointerTypeName(typeName);
    bool isNullable = idNode->isNullable || isOwnedPtr;


    llvm::Type *varType = getLLVMType(typeName, isNullable, isOwnedPtr);
    auto *allocaInst = createEntryAlloca(currentFunction, builder, varType, varName);

    if (valNode->type == NodeType::NULO && isNullable) {
        builder.CreateStore(makeNullableValue(varType, false, nullptr), allocaInst);
    } else if (isNullable) {
        llvm::Value *rawVal = visitExpression(valNode);
        visitDeclarationNuloVariables(rawVal, typeName, allocaInst, varType);
    } else {
        llvm::Value *rawVal = visitExpression(valNode);
        if (rawVal->getType()->isStructTy()) {
            rawVal = builder.CreateExtractValue(rawVal, 1, "unboxed_val");
        }
        if (typeName == "small") {
            llvm::Type* smallTy = builder.getInt16Ty();
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPToSI(rawVal, smallTy, "castsmall");
            } else if (rawVal->getType()->isIntegerTy(32)) {
                rawVal = builder.CreateTrunc(rawVal, smallTy, "castsmall");
            }
        } else if (typeName == "byte") {
            llvm::Type* tinyTy = builder.getInt8Ty();
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPToSI(rawVal, tinyTy, "casttiny");
            } else if (rawVal->getType()->isIntegerTy(32)) {
                rawVal = builder.CreateTrunc(rawVal, tinyTy, "casttiny");
            }
        } else if (typeName == "long") {
            llvm::Type* longTy = builder.getInt64Ty();
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPToSI(rawVal, longTy, "castlong");
            } else if (rawVal->getType()->isIntegerTy(32)) {
                rawVal = builder.CreateSExt(rawVal, longTy, "castlong");
            }
        }
        builder.CreateStore(rawVal, allocaInst);
    }

    if (!namedValuesStack.empty()) {
        namedValuesStack.back()[varName] = {allocaInst, getNodeType(typeName), isNullable, isOwnedPtr};
    }
}

void CodeGenerator::visitAssignment(const ASTNode *node) {
    const ASTNode *idNode = node->children[0].get();
    const ASTNode *valNode = node->children[1].get();

    if (idNode->type == NodeType::DEREFERENCE) {
        llvm::Value* pointer = visitExpression(idNode->children[0].get());
        llvm::Value* value = visitExpression(valNode);
        if (!pointer || !value) return;
        if (pointer->getType()->isStructTy()) {
            pointer = getNullablePayload(pointer);
        }
        namedValuesStruct targetInfo{};
        targetInfo.nodeType = getNodeType(idNode->resolvedTypeName);
        visitAssigmentVariables(&targetInfo, value);
        builder.CreateStore(value, pointer);
        return;
    }

    if (idNode->type == NodeType::ARRAY_ACCESS) {
        visitArrayElementAssignment(idNode, valNode);
        return;
    }

    std::string varName = idNode->value;
    namedValuesStruct *var = lookupNamedValue(varName);
    if (!var) {
        expect("Compile Error: variable '" + varName + "' not found");
        return;
    }

    if (var->isNullable) {
        visitAssigmentNuloVariables(var, valNode);
        return;
    }

    if (valNode->type == NodeType::NULO) {
        llvm::Value *nullVal = llvm::Constant::getNullValue(var->pointer->getAllocatedType());
        builder.CreateStore(nullVal, var->pointer);
        return;
    }

    llvm::Value *val = visitExpression(valNode);

    if (val->getType()->isStructTy()) {
        val = builder.CreateExtractValue(val, 1, "unboxed_val");
    }

    visitAssigmentVariables(var, val);

    builder.CreateStore(val, var->pointer);
}

llvm::Value *CodeGenerator::visitFunction(const ASTNode *node) {
    std::string functionName = node->resolvedFunctionName.empty() ? node->value : node->resolvedFunctionName;

    if (functionName == "getReasonOwnedPtr") {
        llvm::Value* owner = visitExpression(node->children[0].get());
        return builder.CreateExtractValue(owner, 2, "owned.reason");
    }

    if (functionName == "move") {
        const ASTNode* argument = node->children[0].get();
        namedValuesStruct* source = lookupNamedValue(argument->value);
        if (!source) {
            expect("Compile Error: move source '" + argument->value + "' has no runtime storage");
            return nullptr;
        }

        llvm::Type* ownerType = source->pointer->getAllocatedType();
        llvm::Value* ownerValue = builder.CreateLoad(ownerType, source->pointer, "move.owner");
        builder.CreateStore(makeNullableValue(ownerType, false, nullptr), source->pointer);
        return ownerValue;
    }

    if (functionName == "alloc") {
        llvm::Type *ownerType = getLLVMType(node->resolvedTypeName, true, true);
        auto* ownerStruct = llvm::cast<llvm::StructType>(ownerType);
        llvm::Type* capacityType = ownerStruct->getElementType(1);
        llvm::Type *elementType = getLLVMType(node->typeArgumentName);
        const uint64_t elementSize = module->getDataLayout().getTypeAllocSize(elementType).getFixedValue();
        llvm::IntegerType *sizeType = module->getDataLayout().getIntPtrType(context);
        const unsigned sizeBits = sizeType->getBitWidth();
        const uint64_t maxSize = sizeBits >= 64
                                     ? std::numeric_limits<uint64_t>::max()
                                     : (uint64_t{1} << sizeBits) - 1;
        const uint64_t maxCount = maxSize / elementSize;

        llvm::Value *count = visitExpression(node->children[0].get());
        if (count->getType()->getIntegerBitWidth() < 64) {
            count = builder.CreateSExt(count, builder.getInt64Ty(), "alloc.count.ext");
        }
        llvm::Value *isPositive = builder.CreateICmpSGT(count, builder.getInt64(0), "alloc.count.positive");
        llvm::Value *fitsSize = builder.CreateICmpULE(count, builder.getInt64(maxCount), "alloc.size.fits");
        llvm::Value *canAllocate = builder.CreateAnd(isPositive, fitsSize, "alloc.count.valid");

        llvm::Function *currentFunction = builder.GetInsertBlock()->getParent();
        llvm::BasicBlock *allocateBlock = llvm::BasicBlock::Create(context, "alloc.valid", currentFunction);
        llvm::BasicBlock *emptyBlock = llvm::BasicBlock::Create(context, "alloc.invalid", currentFunction);
        llvm::BasicBlock *mergeBlock = llvm::BasicBlock::Create(context, "alloc.result", currentFunction);
        builder.CreateCondBr(canAllocate, allocateBlock, emptyBlock);

        builder.SetInsertPoint(allocateBlock);
        llvm::Value *sizeCount = count;
        if (sizeType->getBitWidth() < 64) {
            sizeCount = builder.CreateTrunc(count, sizeType, "alloc.count.size_t");
        } else if (sizeType->getBitWidth() > 64) {
            sizeCount = builder.CreateZExt(count, sizeType, "alloc.count.size_t");
        }
        llvm::Value *byteCount = builder.CreateMul(
            sizeCount, llvm::ConstantInt::get(sizeType, elementSize), "alloc.byte_count");
        llvm::FunctionCallee mallocFunction = module->getOrInsertFunction(
            "malloc", llvm::FunctionType::get(builder.getPtrTy(), {sizeType}, false));
        llvm::Value *address = builder.CreateCall(mallocFunction, {byteCount}, "alloc.address");
        llvm::Value *hasValue = builder.CreateIsNotNull(address, "alloc.succeeded");
        llvm::Value *ownedAddress = builder.CreateSelect(
            hasValue, address, llvm::ConstantPointerNull::get(builder.getPtrTy()), "alloc.owner.address");
        llvm::Value *ownedCapacity = sizeCount;
        if (ownedCapacity->getType() != capacityType) {
            ownedCapacity = builder.CreateIntCast(ownedCapacity, capacityType, false, "alloc.owner.capacity.cast");
        }
        ownedCapacity = builder.CreateSelect(
            hasValue, ownedCapacity, llvm::ConstantInt::get(capacityType, 0), "alloc.owner.capacity");
        llvm::Value *allocatedValue = llvm::PoisonValue::get(ownerType);
        allocatedValue = builder.CreateInsertValue(allocatedValue, ownedAddress, 0);
        allocatedValue = builder.CreateInsertValue(allocatedValue, ownedCapacity, 1);
        allocatedValue = builder.CreateInsertValue(allocatedValue, builder.CreateGlobalString(""), 2);
        builder.CreateBr(mergeBlock);
        llvm::BasicBlock *allocatedEnd = builder.GetInsertBlock();

        builder.SetInsertPoint(emptyBlock);
        llvm::Value *emptyValue = makeNullableValue(ownerType, false, nullptr);
        builder.CreateBr(mergeBlock);
        llvm::BasicBlock *emptyEnd = builder.GetInsertBlock();

        builder.SetInsertPoint(mergeBlock);
        llvm::PHINode *result = builder.CreatePHI(ownerType, 2, "alloc.result.value");
        result->addIncoming(allocatedValue, allocatedEnd);
        result->addIncoming(emptyValue, emptyEnd);
        return result;
    }

    if (functionName == "reserve") {
        const ASTNode* ownerNode = node->children[0].get();
        namedValuesStruct* variable = lookupNamedValue(ownerNode->value);
        if (!variable) {
            expect("Compile Error: reserve target '" + ownerNode->value + "' has no runtime storage");
            return nullptr;
        }

        llvm::Type* ownerType = variable->pointer->getAllocatedType();
        llvm::Value* owner = builder.CreateLoad(ownerType, variable->pointer, "reserve.owner");
        llvm::Value* address = builder.CreateExtractValue(owner, 0, "reserve.address");
        llvm::Value* oldCapacity = builder.CreateExtractValue(owner, 1, "reserve.old_capacity");
        llvm::Value* requestedCount = visitExpression(node->children[1].get());
        if (!requestedCount) return nullptr;

        const std::string elementTypeName = ownedPointerElementTypeName(ownerNode->resolvedTypeName);
        llvm::Type* elementType = getLLVMType(elementTypeName);
        const uint64_t elementSize = module->getDataLayout().getTypeAllocSize(elementType).getFixedValue();
        llvm::IntegerType* sizeType = module->getDataLayout().getIntPtrType(context);
        const unsigned sizeBits = sizeType->getBitWidth();
        const uint64_t maxSize = sizeBits >= 64
                                     ? std::numeric_limits<uint64_t>::max()
                                     : (uint64_t{1} << sizeBits) - 1;
        const uint64_t maxCount = maxSize / elementSize;

        if (requestedCount->getType()->getIntegerBitWidth() < 64) {
            requestedCount = builder.CreateSExt(requestedCount, builder.getInt64Ty(), "reserve.count.ext");
        }
        llvm::Value* nonNegative = builder.CreateICmpSGE(requestedCount, builder.getInt64(0),
                                                          "reserve.count.nonnegative");
        llvm::Value* fitsSize = builder.CreateICmpULE(requestedCount, builder.getInt64(maxCount),
                                                       "reserve.count.fits");
        llvm::Value* validCount = builder.CreateAnd(nonNegative, fitsSize, "reserve.count.valid");

        llvm::Function* currentFunction = builder.GetInsertBlock()->getParent();
        llvm::BasicBlock* validBlock = llvm::BasicBlock::Create(context, "reserve.valid", currentFunction);
        llvm::BasicBlock* invalidBlock = llvm::BasicBlock::Create(context, "reserve.invalid", currentFunction);
        llvm::BasicBlock* reuseBlock = llvm::BasicBlock::Create(context, "reserve.reuse", currentFunction);
        llvm::BasicBlock* growBlock = llvm::BasicBlock::Create(context, "reserve.grow", currentFunction);
        llvm::BasicBlock* successBlock = llvm::BasicBlock::Create(context, "reserve.success", currentFunction);
        llvm::BasicBlock* failureBlock = llvm::BasicBlock::Create(context, "reserve.failure", currentFunction);
        llvm::BasicBlock* mergeBlock = llvm::BasicBlock::Create(context, "reserve.result", currentFunction);
        builder.CreateCondBr(validCount, validBlock, invalidBlock);

        builder.SetInsertPoint(invalidBlock);
        builder.CreateBr(mergeBlock);
        llvm::BasicBlock* invalidEnd = builder.GetInsertBlock();

        builder.SetInsertPoint(validBlock);
        llvm::Value* requestedSize = requestedCount;
        if (requestedSize->getType() != sizeType) {
            requestedSize = builder.CreateIntCast(requestedSize, sizeType, false, "reserve.count.size_t");
        }
        llvm::Value* mustGrow = builder.CreateICmpUGT(requestedSize, oldCapacity, "reserve.must_grow");
        builder.CreateCondBr(mustGrow, growBlock, reuseBlock);

        builder.SetInsertPoint(reuseBlock);
        builder.CreateBr(mergeBlock);
        llvm::BasicBlock* reuseEnd = builder.GetInsertBlock();

        builder.SetInsertPoint(growBlock);
        llvm::Value* byteCount = builder.CreateMul(
            requestedSize, llvm::ConstantInt::get(sizeType, elementSize), "reserve.byte_count");
        llvm::FunctionCallee reallocFunction = module->getOrInsertFunction(
            "realloc", llvm::FunctionType::get(builder.getPtrTy(), {builder.getPtrTy(), sizeType}, false));
        llvm::Value* newAddress = builder.CreateCall(reallocFunction, {address, byteCount}, "reserve.new_address");
        llvm::Value* allocationSucceeded = builder.CreateIsNotNull(newAddress, "reserve.succeeded");
        builder.CreateCondBr(allocationSucceeded, successBlock, failureBlock);

        builder.SetInsertPoint(successBlock);
        llvm::Value* updatedOwner = builder.CreateInsertValue(owner, newAddress, 0, "reserve.updated_address");
        updatedOwner = builder.CreateInsertValue(updatedOwner, requestedSize, 1, "reserve.updated_capacity");
        updatedOwner = builder.CreateInsertValue(updatedOwner, builder.CreateGlobalString(""), 2,
                                                  "reserve.updated_reason");
        builder.CreateStore(updatedOwner, variable->pointer);
        builder.CreateBr(mergeBlock);
        llvm::BasicBlock* successEnd = builder.GetInsertBlock();

        builder.SetInsertPoint(failureBlock);
        builder.CreateBr(mergeBlock);
        llvm::BasicBlock* failureEnd = builder.GetInsertBlock();

        builder.SetInsertPoint(mergeBlock);
        llvm::PHINode* result = builder.CreatePHI(builder.getInt1Ty(), 4, "reserve.result.value");
        result->addIncoming(builder.getInt1(false), invalidEnd);
        result->addIncoming(builder.getInt1(true), reuseEnd);
        result->addIncoming(builder.getInt1(true), successEnd);
        result->addIncoming(builder.getInt1(false), failureEnd);
        return result;
    }

    if (functionName == "free") {
        const ASTNode *argument = node->children[0].get();
        if (argument->type == NodeType::NULO) return nullptr;

        namedValuesStruct *variable = lookupNamedValue(argument->value);
        if (!variable) {
            expect("Compile Error: free target '" + argument->value + "' has no runtime storage");
        }

        llvm::Value *ownerValue = builder.CreateLoad(
            variable->pointer->getAllocatedType(), variable->pointer, "free.owner");
        llvm::Value *hasValue = getNullableHasValue(ownerValue);
        llvm::Value *address = getNullablePayload(ownerValue);
        llvm::Function *currentFunction = builder.GetInsertBlock()->getParent();
        llvm::BasicBlock *releaseBlock = llvm::BasicBlock::Create(context, "free.present", currentFunction);
        llvm::BasicBlock *mergeBlock = llvm::BasicBlock::Create(context, "free.done", currentFunction);
        builder.CreateCondBr(hasValue, releaseBlock, mergeBlock);

        builder.SetInsertPoint(releaseBlock);
        llvm::FunctionCallee freeFunction = module->getOrInsertFunction(
            "free", llvm::FunctionType::get(builder.getVoidTy(), {builder.getPtrTy()}, false));
        builder.CreateCall(freeFunction, {address});
        builder.CreateBr(mergeBlock);

        builder.SetInsertPoint(mergeBlock);
        builder.CreateStore(makeNullableValue(variable->pointer->getAllocatedType(), false, nullptr),
                            variable->pointer);
        return nullptr;
    }

    if (functionName == "buffin") {
        const ASTNode* bufferNode = node->children[0].get();
        namedValuesStruct* variable = lookupNamedValue(bufferNode->value);
        if (!variable) {
            expect("Compile Error: buffin buffer '" + bufferNode->value + "' has no runtime storage");
            return nullptr;
        }

        llvm::Value* ownerValue = builder.CreateLoad(
            variable->pointer->getAllocatedType(), variable->pointer, "buffin.owner");
        llvm::Value* buffer = builder.CreateExtractValue(ownerValue, 0, "buffin.buffer");
        llvm::Value* capacity = builder.CreateExtractValue(ownerValue, 1, "buffin.capacity");

        if (node->children.size() == 2) {
            llvm::FunctionCallee printfFunc = module->getOrInsertFunction(
                "printf", llvm::FunctionType::get(builder.getInt32Ty(), {builder.getPtrTy()}, true));
            llvm::Value* format = builder.CreateGlobalString("%s");
            llvm::Value* prompt = builder.CreateGlobalString(node->children[1]->value);
            builder.CreateCall(printfFunc, {format, prompt});
        }

        llvm::IntegerType* sizeType = module->getDataLayout().getIntPtrType(context);
        if (capacity->getType() != sizeType) {
            capacity = builder.CreateIntCast(capacity, sizeType, false, "buffin.capacity.cast");
        }
        llvm::FunctionType* shinLineType = llvm::FunctionType::get(
            builder.getPtrTy(), {builder.getPtrTy(), sizeType}, false);
        llvm::FunctionCallee shinLineFunc = module->getOrInsertFunction("glue_shin_line", shinLineType);
        return builder.CreateCall(shinLineFunc, {buffer, capacity}, "buffin.result");
    }

     if (functionName == "shin") {

         if (node->children.size() == 1) {
             auto printfFunc = module->getOrInsertFunction(
    "printf", llvm::FunctionType::get(builder.getInt32Ty(), {builder.getPtrTy()}, true));
             llvm::Value *text = builder.CreateGlobalString(node->children[0]->value + "\n");
             builder.CreateCall(printfFunc, text);
         }

        llvm::LLVMContext &ctx = module->getContext();

        auto mallocType = llvm::FunctionType::get(
            builder.getPtrTy(), {builder.getInt64Ty()}, false);
        llvm::FunctionCallee mallocFunc = module->getOrInsertFunction("malloc", mallocType);
        llvm::Value *buffer = builder.CreateCall(mallocFunc, {builder.getInt64(1024)});

        auto registerType = llvm::FunctionType::get(
            builder.getInt32Ty(), {builder.getPtrTy()}, false);
        llvm::FunctionCallee shinBufferFunc =
            module->getOrInsertFunction("glue_register_shin_buffer", registerType);
        llvm::Value *registered = builder.CreateCall(shinBufferFunc, {buffer});

        llvm::Function *parentFunc = builder.GetInsertBlock()->getParent();
        llvm::BasicBlock *okBB = llvm::BasicBlock::Create(ctx, "shin.ok", parentFunc);
        llvm::BasicBlock *failBB = llvm::BasicBlock::Create(ctx, "shin.fail", parentFunc);
        llvm::Value *ok = builder.CreateICmpNE(registered, builder.getInt32(0));
        builder.CreateCondBr(ok, okBB, failBB);

        builder.SetInsertPoint(failBB);
        auto freeType = llvm::FunctionType::get(
            builder.getVoidTy(), {builder.getPtrTy()}, false);
        llvm::FunctionCallee freeFunc = module->getOrInsertFunction("free", freeType);
        builder.CreateCall(freeFunc, {buffer});
        emitAbortar("Failed to register shin buffer");
         builder.CreateUnreachable();
        builder.SetInsertPoint(okBB);
        auto shinLineType = llvm::FunctionType::get(
            builder.getPtrTy(), {builder.getPtrTy(), builder.getInt64Ty()}, false);
        llvm::FunctionCallee shinLineFunc =
            module->getOrInsertFunction("glue_shin_line", shinLineType);
        builder.CreateCall(shinLineFunc, {buffer, builder.getInt64(1024)});

        return buffer;
    }

    if (functionName == "abortar") {
        emitAbortar(node->children[0]->value + "\n");
        return nullptr;
    }


    if (functionName == "shout") {
        auto printfFunc = module->getOrInsertFunction(
            "printf", llvm::FunctionType::get(builder.getInt32Ty(), {builder.getPtrTy()}, true));
        std::string format;
        std::vector<llvm::Value *> args;

        llvm::Value *fmtNuloShared = builder.CreateGlobalString("nulo");
        llvm::Value *fmtStrShared = builder.CreateGlobalString("%s");

        for (size_t i = 0; i < node->children.size(); ++i) {
            const ASTNode *arg = node->children[i].get();
            if (!arg) continue;

            if (arg->type == NodeType::IDENTIFIER) {
                namedValuesStruct *var = lookupNamedValue(arg->value);
                if (var && var->pointer->getAllocatedType()->isArrayTy()) {
                    indentifierArgumentShout(var, printfFunc);
                    continue;
                }
            }

            llvm::Value *val = visitExpression(arg);
            if (!val) continue;

            llvm::Type *type = val->getType();

            if (type->isStructTy()) {
                nuloValuesShout(val, printfFunc, fmtNuloShared);
                continue;
            }

            if (type->isPointerTy()) {
                llvm::Value *isNull = builder.CreateIsNull(val, "is_null");

                llvm::Function *func = builder.GetInsertBlock()->getParent();
                llvm::BasicBlock *strBB = llvm::BasicBlock::Create(context, "shout.str", func);
                llvm::BasicBlock *nuloBB = llvm::BasicBlock::Create(context, "shout.nulo", func);
                llvm::BasicBlock *mergeBB = llvm::BasicBlock::Create(context, "shout.merge", func);

                builder.CreateCondBr(isNull, nuloBB, strBB);

                builder.SetInsertPoint(strBB);
                builder.CreateCall(printfFunc, {fmtStrShared, val});
                builder.CreateBr(mergeBB);

                builder.SetInsertPoint(nuloBB);
                builder.CreateCall(printfFunc, {fmtNuloShared});
                builder.CreateBr(mergeBB);

                builder.SetInsertPoint(mergeBB);
                continue;
            }

            if (type->isIntegerTy(1)) {
                format += "%d";
                args.push_back(builder.CreateZExt(val, builder.getInt32Ty()));
            } else if (type->isIntegerTy(64)) {
                format += "%lld";
                args.push_back(val);
            } else if (type->isIntegerTy()) {
                format += "%d";
                if (type->isIntegerTy(8) || type->isIntegerTy(16)) {
                    args.push_back(builder.CreateSExt(val, builder.getInt32Ty(), "shout_ext"));
                } else {
                    args.push_back(val);
                }
            } else if (type->isDoubleTy()) {
                format += "%g";
                args.push_back(val);
            } else if (type->isFloatTy()) {
                format += "%g";
                args.push_back(builder.CreateFPExt(val, builder.getDoubleTy()));
            } else if (type->isPointerTy()) {
                format += "%s";
                args.push_back(val);
            }
        }

        format += "\n";
        llvm::Value *fmt = builder.CreateGlobalString(format);
        args.insert(args.begin(), fmt);
        return builder.CreateCall(printfFunc, args);
    }


    if (functionName == "capacity") {
        const ASTNode* argument = node->children[0].get();
        namedValuesStruct* var = lookupNamedValue(argument->value);
        llvm::Type *allocType = var->pointer->getAllocatedType();
        if (allocType->isArrayTy()) {
            auto *arrayType = llvm::cast<llvm::ArrayType>(allocType);
            return builder.getInt32(arrayType->getNumElements());
        }
        if (var->isOwnedPtr) {
            llvm::Value* owner = builder.CreateLoad(allocType, var->pointer, "capacity.owner");
            llvm::Value* capacity = builder.CreateExtractValue(owner, 1, "capacity.elements");
            if (capacity->getType() != builder.getInt64Ty()) {
                capacity = builder.CreateIntCast(capacity, builder.getInt64Ty(), false, "capacity.long");
            }
            return capacity;
        }
    }


    llvm::Function *callee = module->getFunction(functionName);
    if (!callee) {
        expect("Compile Error: function '" + functionName + "' not found");
        return nullptr;
    }

    std::vector<llvm::Value *> args;
    llvm::FunctionType *calleeType = callee->getFunctionType();
    auto castIntegerArgument = [&](llvm::Value* value, llvm::Type* targetType) {
        if (value && targetType && value->getType()->isIntegerTy() && targetType->isIntegerTy() &&
            value->getType()->getIntegerBitWidth() != targetType->getIntegerBitWidth()) {
            return builder.CreateIntCast(value, targetType, true, "arg_cast");
        }
        return value;
    };

    auto externalABI = externalFunctionABIs.find(functionName);
    if (externalABI != externalFunctionABIs.end()) {
        const ExternalFunctionABI& abi = externalABI->second;
        llvm::AllocaInst* externalReturnStorage = nullptr;
        llvm::AllocaInst* externalOwnerAddressStorage = nullptr;
        llvm::AllocaInst* externalOwnerCapacityStorage = nullptr;
        llvm::AllocaInst* externalOwnerReasonStorage = nullptr;
        llvm::IntegerType* externalOwnerCapacityType = nullptr;
        if (abi.ownedPointerReturn) {
            externalOwnerCapacityType = module->getDataLayout().getIntPtrType(context);
            externalOwnerAddressStorage = builder.CreateAlloca(builder.getPtrTy(), nullptr,
                                                                 "external_owner_address");
            externalOwnerCapacityStorage = builder.CreateAlloca(externalOwnerCapacityType, nullptr,
                                                                  "external_owner_capacity");
            externalOwnerReasonStorage = builder.CreateAlloca(builder.getPtrTy(), nullptr,
                                                                "external_owner_reason");
            builder.CreateStore(llvm::ConstantPointerNull::get(builder.getPtrTy()),
                                externalOwnerAddressStorage);
            builder.CreateStore(llvm::ConstantInt::get(externalOwnerCapacityType, 0),
                                externalOwnerCapacityStorage);
            builder.CreateStore(llvm::ConstantPointerNull::get(builder.getPtrTy()),
                                externalOwnerReasonStorage);
            args.push_back(externalOwnerAddressStorage);
            args.push_back(externalOwnerCapacityStorage);
            args.push_back(externalOwnerReasonStorage);
        } else if (abi.nullableReturn) {
            llvm::StructType* externalReturnType = getExternalNullableLLVMType(abi.returnType);
            externalReturnStorage = builder.CreateAlloca(externalReturnType, nullptr, "external_return");
            llvm::Value* emptyNullable = makeNullableValue(getLLVMType(abi.returnType, true), false, nullptr);
            builder.CreateStore(marshalExternalNullable(abi.returnType, emptyNullable), externalReturnStorage);
            args.push_back(externalReturnStorage);
        }

        for (size_t i = 0; i < node->children.size(); ++i) {
            const ASTNode* argNode = node->children[i].get();
            if (!argNode) continue;

            const bool isNullable = i < abi.nullableParameters.size() && abi.nullableParameters[i];
            const bool isOwnedPointer = i < abi.ownedPointerParameters.size() && abi.ownedPointerParameters[i];
            llvm::Type* expectedParamType = calleeType->getParamType(args.size());
            llvm::Value* argVal = visitExpression(argNode);

            if (isOwnedPointer) {
                if (argNode->type == NodeType::NULO) {
                    argVal = makeNullableValue(getLLVMType(abi.parameterTypes[i], true, true), false, nullptr);
                }

                if (!argVal || !isOwnedPointerLLVMType(argVal->getType())) {
                    expect("Compile Error: externo OwnedPtr argument must be transferred as an owner");
                }

                llvm::Value* address = builder.CreateExtractValue(argVal, 0, "external_owner_argument_address");
                llvm::Value* capacity = builder.CreateExtractValue(argVal, 1, "external_owner_argument_capacity");
                llvm::Type* expectedCapacityType = calleeType->getParamType(args.size() + 1);
                llvm::Value* hasAddress = builder.CreateIsNotNull(address, "external_owner_argument_present");
                capacity = castIntegerArgument(capacity, expectedCapacityType);
                capacity = builder.CreateSelect(
                    hasAddress, capacity, llvm::ConstantInt::get(expectedCapacityType, 0),
                    "external_owner_argument_normalized_capacity");
                args.push_back(address);
                args.push_back(capacity);
                continue;
            }

            if (isNullable) {
                if (argNode->type == NodeType::NULO) {
                    argVal = makeNullableValue(getLLVMType(abi.parameterTypes[i], true), false, nullptr);
                } else if (argVal && !argVal->getType()->isStructTy()) {
                    llvm::Type* innerType = getLLVMType(abi.parameterTypes[i]);
                    argVal = castIntegerArgument(argVal, innerType);
                    argVal = makeNullableValue(getLLVMType(abi.parameterTypes[i], true), true, argVal);
                }

                llvm::StructType* externalType = getExternalNullableLLVMType(abi.parameterTypes[i]);
                llvm::AllocaInst* externalStorage = builder.CreateAlloca(externalType, nullptr, "external_argument");
                builder.CreateStore(marshalExternalNullable(abi.parameterTypes[i], argVal), externalStorage);
                args.push_back(externalStorage);
                continue;
            }

            if (argVal && argVal->getType()->isStructTy()) {
                argVal = builder.CreateExtractValue(argVal, 1, "unboxed_arg");
            }
            argVal = castIntegerArgument(argVal, expectedParamType);
            args.push_back(argVal);
        }

        llvm::CallInst* call = builder.CreateCall(callee, args);
        if (abi.ownedPointerReturn) {
            llvm::Value* address = builder.CreateLoad(builder.getPtrTy(), externalOwnerAddressStorage,
                                                       "external_owner_address_value");
            llvm::Value* capacity = builder.CreateLoad(externalOwnerCapacityType, externalOwnerCapacityStorage,
                                                        "external_owner_capacity_value");
            llvm::Value* reason = builder.CreateLoad(builder.getPtrTy(), externalOwnerReasonStorage,
                                                      "external_owner_reason_value");
            llvm::Value* hasAddress = builder.CreateIsNotNull(address, "external_owner_present");
            capacity = builder.CreateSelect(
                hasAddress, capacity, llvm::ConstantInt::get(externalOwnerCapacityType, 0),
                "external_owner_normalized_capacity");
            llvm::Value* nullReason = llvm::ConstantPointerNull::get(builder.getPtrTy());
            llvm::Value* reasonIsNull = builder.CreateICmpEQ(reason, nullReason, "external_owner_reason_is_null");
            reason = builder.CreateSelect(reasonIsNull, builder.CreateGlobalString(""), reason,
                                          "external_owner_reason_default");

            llvm::Type* ownerType = getLLVMType(abi.returnType, true, true);
            llvm::Value* owner = llvm::PoisonValue::get(ownerType);
            owner = builder.CreateInsertValue(owner, address, 0);
            owner = builder.CreateInsertValue(owner, capacity, 1);
            owner = builder.CreateInsertValue(owner, reason, 2);
            return owner;
        }
        if (abi.nullableReturn) {
            llvm::Value* externalResult = builder.CreateLoad(
                getExternalNullableLLVMType(abi.returnType), externalReturnStorage, "external_result");
            return unmarshalExternalNullable(abi.returnType, externalResult);
        }
        return call;
    }

    for (size_t i = 0; i < node->children.size(); ++i) {
        const ASTNode *argNode = node->children[i].get();
        if (!argNode) continue;

        llvm::Type *expectedParamType = (i < calleeType->getNumParams())
                                            ? calleeType->getParamType(i)
                                            : nullptr;

        llvm::Value *argVal = nullptr;

        if (expectedParamType && expectedParamType->isStructTy()) {
            if (argNode->type == NodeType::NULO) {
                argVal = makeNullableValue(expectedParamType, false, nullptr);
            } else {
                argVal = visitExpression(argNode);
                if (argVal && !argVal->getType()->isStructTy()) {
                    auto *nullableType = llvm::cast<llvm::StructType>(expectedParamType);
                    argVal = castIntegerArgument(argVal, nullableType->getElementType(1));
                    argVal = makeNullableValue(expectedParamType, true, argVal);
                }
            }
        } else {
            argVal = visitExpression(argNode);
            if (argVal && expectedParamType && !expectedParamType->isStructTy() && argVal->getType()->isStructTy()) {
                argVal = builder.CreateExtractValue(argVal, 1, "unboxed_arg");
            }
            argVal = castIntegerArgument(argVal, expectedParamType);
        }

        if (argVal) {
            args.push_back(argVal);
        }
    }

    return builder.CreateCall(callee, args);
}

llvm::Value *CodeGenerator::visitExpression(const ASTNode *node) {
    if (!node) return nullptr;

    switch (node->type) {
        case NodeType::NUMBER_BYTE:
            return builder.getInt8(std::stoi(node->value));
        case NodeType::NUMBER_SMALL:
            return builder.getInt16(std::stoi(node->value));
        case NodeType::NUMBER: {
            try {
                int32_t val32 = std::stoi(node->value);
                return builder.getInt32(val32);
            } catch (const std::out_of_range&) {
                try {
                    int64_t val64 = std::stoll(node->value);
                    return builder.getInt64(val64);
                } catch (const std::out_of_range&) {
                    expect("Compile Error: number too large, use 'long' type");
                    return builder.getInt32(0);
                }
            }
        }
        case NodeType::NUMBER_LONG:
            return builder.getInt64(std::stoll(node->value));
        case NodeType::NUMBER_DOUBLE:
            return llvm::ConstantFP::get(context, llvm::APFloat(std::stod(node->value)));
        case NodeType::NUMBER_FLOAT:
            return llvm::ConstantFP::get(context, llvm::APFloat(std::stof(node->value)));
        case NodeType::TOKEN_STRING:
            return builder.CreateGlobalString(node->value);
        case NodeType::IDENTIFIER: {
            namedValuesStruct *var = lookupNamedValue(node->value);
            if (var) {
                return builder.CreateLoad(var->pointer->getAllocatedType(), var->pointer, node->value);
            }
            expect("Compile Error: variable '" + node->value + "' not found");
        }
        case NodeType::ADDRESS_OF: {
            const ASTNode* operand = node->children[0].get();
            if (operand->type == NodeType::ARRAY_ACCESS) {
                return visitArrayElementAddress(operand);
            }
            namedValuesStruct* var = lookupNamedValue(operand->value);
            if (!var) {
                expect("Compile Error: variable '" + operand->value + "' not found");
                return nullptr;
            }
            return var->pointer;
        }
        case NodeType::DEREFERENCE: {
            llvm::Value* pointer = visitExpression(node->children[0].get());
            if (!pointer) return nullptr;
            if (pointer->getType()->isStructTy()) {
                pointer = getNullablePayload(pointer);
            }
            const std::string pointerType = node->children[0]->resolvedTypeName;
            if (isOwnedPointerTypeName(pointerType) &&
                ownedPointerElementTypeName(pointerType) == "string") {
                return pointer;
            }
            llvm::Type* elementType = getLLVMType(pointerElementTypeName(pointerType));
            return builder.CreateLoad(elementType, pointer, "ptr.deref");
        }
        case NodeType::BINARY_OPERATION: {
            const ASTNode *leftNode = node->children[0].get();
            const ASTNode *rightNode = node->children[1].get();

            if (node->value == "sino" || node->value == "??") {
                return binaryExpressionSino(node);
            }

            if (node->value == "==" || node->value == "!=" || node->value == "<" ||
                node->value == ">" || node->value == "<=" || node->value == ">=") {
                return binaryExpressionComparison(node);
            }

            llvm::Value *L = visitExpression(leftNode);
            llvm::Value *R = visitExpression(rightNode);
            if (!L || !R) return nullptr;

            if (L->getType()->isStructTy() &&
                (isPointerTypeName(leftNode->resolvedTypeName) || isOwnedPointerTypeName(leftNode->resolvedTypeName))) {
                L = getNullablePayload(L);
            }
            if (R->getType()->isStructTy() &&
                (isPointerTypeName(rightNode->resolvedTypeName) || isOwnedPointerTypeName(rightNode->resolvedTypeName))) {
                R = getNullablePayload(R);
            }

            if (L->getType()->isPointerTy() || R->getType()->isPointerTy()) {
                if (node->value == "-" && L->getType()->isPointerTy() && R->getType()->isPointerTy()) {
                    llvm::Value* leftAddress = builder.CreatePtrToInt(L, builder.getInt64Ty(), "ptr.left.int");
                    llvm::Value* rightAddress = builder.CreatePtrToInt(R, builder.getInt64Ty(), "ptr.right.int");
                    llvm::Value* byteDifference = builder.CreateSub(leftAddress, rightAddress, "ptr.byte.diff");
                    const std::string pointerType = leftNode->resolvedTypeName;
                    llvm::Type* elementType = getLLVMType(pointerElementTypeName(pointerType));
                    const uint64_t elementSize = module->getDataLayout()
                                                     .getTypeAllocSize(elementType).getFixedValue();
                    return builder.CreateSDiv(byteDifference, builder.getInt64(elementSize), "ptr.element.diff");
                }

                llvm::Value* pointer = nullptr;
                llvm::Value* offset = nullptr;
                if (L->getType()->isPointerTy() && R->getType()->isIntegerTy()) {
                    pointer = L;
                    offset = builder.CreateIntCast(R, builder.getInt64Ty(), true, "ptr.offset.cast");
                    if (node->value == "-") offset = builder.CreateNeg(offset, "ptr.offset.neg");
                } else if (node->value == "+" && R->getType()->isPointerTy() && L->getType()->isIntegerTy()) {
                    pointer = R;
                    offset = builder.CreateIntCast(L, builder.getInt64Ty(), true, "ptr.offset.cast");
                }
                if (pointer && offset) {
                    const ASTNode* pointerNode = L->getType()->isPointerTy() ? leftNode : rightNode;
                    llvm::Type* elementType = getLLVMType(pointerElementTypeName(pointerNode->resolvedTypeName));
                    return builder.CreateGEP(elementType, pointer, offset, "ptr.offset");
                }
                return nullptr;
            }

            if (node->value == "and") {
                return builder.CreateAnd(toBool(L), toBool(R), "andtmp");
            } else if (node->value == "or") {
                return builder.CreateOr(toBool(L), toBool(R), "ortmp");
            }

            if (L->getType()->isStructTy()) {
                L = builder.CreateExtractValue(L, 1, "unboxed_l");
            }
            if (R->getType()->isStructTy()) {
                R = builder.CreateExtractValue(R, 1, "unboxed_r");
            }

            bool isLFP = L->getType()->isFloatingPointTy();
            bool isRFP = R->getType()->isFloatingPointTy();

            // Promote integer types to the wider type
            if (!isLFP && !isRFP && L->getType()->isIntegerTy() && R->getType()->isIntegerTy()) {
                unsigned lBits = L->getType()->getIntegerBitWidth();
                unsigned rBits = R->getType()->getIntegerBitWidth();

                if (lBits != rBits) {
                    if (lBits < rBits) {
                        // Promote L to R's width
                        if (lBits == 1) {
                            L = builder.CreateZExt(L, R->getType(), "promotel");
                        } else {
                            L = builder.CreateSExt(L, R->getType(), "promotel");
                        }
                    } else {
                        // Promote R to L's width
                        if (rBits == 1) {
                            R = builder.CreateZExt(R, L->getType(), "promoter");
                        } else {
                            R = builder.CreateSExt(R, L->getType(), "promoter");
                        }
                    }
                }
            }

            if (isLFP && !isRFP) {
                R = builder.CreateSIToFP(R, L->getType(), "promoter");
            } else if (!isLFP && isRFP) {
                L = builder.CreateSIToFP(L, R->getType(), "promotel");
            } else if (isLFP && isRFP) {
                if (L->getType()->isDoubleTy() && R->getType()->isFloatTy()) {
                    R = builder.CreateFPExt(R, builder.getDoubleTy(), "promoter");
                } else if (L->getType()->isFloatTy() && R->getType()->isDoubleTy()) {
                    L = builder.CreateFPExt(L, builder.getDoubleTy(), "promotel");
                }
            }

            bool isFP = L->getType()->isFloatingPointTy() || R->getType()->isFloatingPointTy();

            if (node->value == "+") {
                return isFP ? builder.CreateFAdd(L, R, "addtmp") : builder.CreateAdd(L, R, "addtmp");
            } else if (node->value == "-") {
                return isFP ? builder.CreateFSub(L, R, "subtmp") : builder.CreateSub(L, R, "subtmp");
            } else if (node->value == "*") {
                return isFP ? builder.CreateFMul(L, R, "multmp") : builder.CreateMul(L, R, "multmp");
            } else if (node->value == "/") {
                if (!isFP) {
                    emitDivisionByZeroCheck(R);

                }
                return isFP ? builder.CreateFDiv(L, R, "divtmp") : builder.CreateSDiv(L, R, "divtmp");
            } else if (node->value == "%") {
                emitDivisionByZeroCheck(R);
                return builder.CreateSRem(L, R, "modtmp");
            }


            return nullptr;
        }
        case NodeType::NULO:
            return llvm::ConstantPointerNull::get(builder.getPtrTy());
        case NodeType::BOOLEAN:
            return builder.getInt1(node->value == "true");
        case NodeType::FUNCTION_CALL: {
            return visitFunction(node);
        }
        case NodeType::ARRAY_ACCESS: {
            return visitArrayAccess(node);
        }
        default:
            return nullptr;
    }
}

llvm::Value *CodeGenerator::visitArrayElementAddress(const ASTNode *node) {
    const ASTNode *arrayNode = node->children[0].get();
    const ASTNode *indexNode = node->children[1].get();

    std::string arrayName = arrayNode->value;
    namedValuesStruct *var = lookupNamedValue(arrayName);
    if (!var) {
        expect("Compile Error: array '" + arrayName + "' not found");
        return nullptr;
    }

    llvm::Value *indexVal = visitExpression(indexNode);
    if (!indexVal) return nullptr;

    llvm::Type *allocType = var->pointer->getAllocatedType();
    if (allocType->isArrayTy()) {
        auto *arrayType = llvm::cast<llvm::ArrayType>(allocType);
        emitBoundsCheck(indexVal, builder.getInt64(arrayType->getNumElements()));
        return builder.CreateGEP(allocType, var->pointer, {builder.getInt32(0), indexVal}, "arr.gep");
    }

    const std::string pointerType = arrayNode->resolvedTypeName;
    if (!isPointerTypeName(pointerType) && !isOwnedPointerTypeName(pointerType)) {
        expect("Compile Error: indexed value is not an array or pointer");
        return nullptr;
    }
    llvm::Type *elementType = getLLVMType(pointerElementTypeName(pointerType));
    llvm::Value *pointerValue = builder.CreateLoad(allocType, var->pointer, arrayName + ".data");
    if (isOwnedPointerTypeName(pointerType)) {
        llvm::Value *capacity = builder.CreateExtractValue(pointerValue, 1, "owner.capacity");
        emitBoundsCheck(indexVal, capacity);
    }
    llvm::Value *basePointer = getNullablePayload(pointerValue);

    return builder.CreateGEP(elementType, basePointer, indexVal, "ptr.arr.gep");
}

llvm::Value *CodeGenerator::visitArrayAccess(const ASTNode *node) {
    llvm::Value *gepPtr = visitArrayElementAddress(node);
    if (!gepPtr) return nullptr;
    llvm::Type *allocType = lookupNamedValue(node->children[0]->value)->pointer->getAllocatedType();
    llvm::Type *elementType = allocType->isArrayTy()
                                  ? llvm::cast<llvm::ArrayType>(allocType)->getElementType()
                                  : getLLVMType(node->resolvedTypeName);
    llvm::Value *loadedVal = builder.CreateLoad(elementType, gepPtr, "arr.load");

    return loadedVal;
}

void CodeGenerator::saveIr(const std::string& filename) {
    std::error_code EC;
    if (EC) {
        std::cerr << sourcePrefix() << "Error: failed to open '" << filename << "'\n";
        return;
    }
    llvm::raw_fd_ostream out(filename, EC);
    module->print(out, nullptr);
}

void CodeGenerator::compileAndRun(const std::string& outputBin, bool execute, std::string optimization,
                                  const std::vector<std::string>& linkCFiles,
                                  const std::vector<std::string>& linkArgs) {
    const std::string runtimePath = runtimeSourcePath(runtimeSourcePath_);
    saveIr("gir.ll");
#if defined(_WIN32) || defined(_WIN64)
    const std::string executable = outputBin + ".exe";
#else
    const std::string executable = outputBin;
#endif

    std::vector<std::string> compileArgs = {"clang", optimization, "gir.ll", runtimePath};
    compileArgs.insert(compileArgs.end(), linkCFiles.begin(), linkCFiles.end());
    compileArgs.insert(compileArgs.end(), linkArgs.begin(), linkArgs.end());
#if defined(__unix__) && !defined(__APPLE__)
    compileArgs.push_back("-lm");
#endif
    compileArgs.push_back("-o");
    compileArgs.push_back(executable);
#if defined(_WIN32) || defined(_WIN64)
    compileArgs.push_back("-llegacy_stdio_definitions");
#endif
    const int result = runProcess(compileArgs);

    if (result != 0) {
        std::error_code ec;
        std::filesystem::remove("gir.ll", ec);
        throw std::runtime_error("[Glue] Compilation/linking failed with code " + std::to_string(result));
    }

    if (!execute) {
        std::cout << "[Glue] Successfully compiled to: " << outputBin << "\n";
    }
    if (execute) {
        std::string runPath = executable;
#if !defined(_WIN32) && !defined(_WIN64)
        if (std::filesystem::path(runPath).is_relative() && !std::filesystem::path(runPath).has_parent_path()) {
            runPath = "./" + runPath;
        }
#endif
        runProcess({runPath});
    }

    std::error_code ec;
    std::filesystem::remove("gir.ll", ec);
}

void CodeGenerator::runJit() {
    const std::string runtimePath = runtimeSourcePath(runtimeSourcePath_);
    if (hasExternalDeclarations) {
        throw std::runtime_error("[Glue] JIT does not support programs with externo declarations; use native compilation with C sources beside imported Glue modules");
    }
    llvm::InitializeNativeTarget();
    llvm::InitializeNativeTargetAsmPrinter();
    llvm::InitializeNativeTargetAsmParser();

    auto jitResult = llvm::orc::LLJITBuilder().create();
    if (!jitResult) {
        std::cerr << sourcePrefix() << "[Glue] Error: failed to create JIT!\n";
        llvm::consumeError(jitResult.takeError());
        return;
    }
    auto &jit = *jitResult;

    std::string runtimeObj = "runtime.o";
    if (runProcess({"clang", "-c", "-fPIC", runtimePath, "-o", runtimeObj}) != 0) {
        std::cerr << sourcePrefix() << "[Glue] JIT Error: failed to compile runtime.c!\n";
        return;
    }

    {
        std::error_code EC;
        auto runtimeBuffer = llvm::MemoryBuffer::getFile(runtimeObj);
        if (EC) {
            std::cerr << sourcePrefix() << "[Glue] JIT Error: failed to load " << runtimeObj << ": " << EC.message() << "\n";
            std::string delCmd = "rm -f " + runtimeObj;
            system(delCmd.c_str());
            return;
        }
        if (auto err = jit->addObjectFile(std::move(*runtimeBuffer))) {
            std::cerr << sourcePrefix() << "[Glue] JIT Error: failed to load runtime object file!\n";
            llvm::consumeError(std::move(err));
            std::string delCmd = "rm -f " + runtimeObj;
            system(delCmd.c_str());
            return;
        }
    }

    auto jitContext = std::make_unique<llvm::LLVMContext>();

    std::string irStr;
    {
        llvm::raw_string_ostream ros(irStr);
        module->print(ros, nullptr);
    }

    auto buffer = llvm::MemoryBuffer::getMemBufferCopy(irStr, "jit_module");
    llvm::SMDiagnostic diag;
    auto jitModule = llvm::parseIR(buffer->getMemBufferRef(), diag, *jitContext);
    if (!jitModule) {
        std::cerr << sourcePrefix() << "[Glue] JIT Error: failed to parse IR for JIT context: " << diag.getMessage().str() << "\n";
        std::string delCmd = "rm -f " + runtimeObj;
        system(delCmd.c_str());
        return;
    }
    jitModule->setDataLayout(module->getDataLayoutStr());
    jitModule->setTargetTriple(module->getTargetTriple());

    llvm::orc::ThreadSafeModule tsModule(std::move(jitModule), std::move(jitContext));

    if (auto err = jit->addIRModule(std::move(tsModule))) {
        std::cerr << sourcePrefix() << "[Glue] JIT Error: failed to load module!\n";
        llvm::consumeError(std::move(err));
        std::string delCmd = "rm -f " + runtimeObj;
        system(delCmd.c_str());
        return;
    }

    auto mainAddrResult = jit->lookup("main");
    if (auto err = mainAddrResult.takeError()) {
        std::cerr << sourcePrefix() << "[Glue] JIT Error: failed to find main function!\n";
        llvm::consumeError(std::move(err));
        std::string delCmd = "rm -f " + runtimeObj;
        system(delCmd.c_str());
        return;
    }

    auto mainFunc = mainAddrResult->toPtr<int ()>();
    mainFunc();

    std::string delCmd = "rm -f " + runtimeObj;
    system(delCmd.c_str());
}



void CodeGenerator::save() {
    saveIr("gir.ll");
}

void CodeGenerator::debugMode() {
    saveIr("debug.ll");
}

void CodeGenerator::run() {
    compileAndRun("glue_program", true);
}

void CodeGenerator::expect(std::string msg) {
    std::stringstream stream;
    if (!currentFilePath.empty()) {
        stream << currentFilePath << ": ";
    }
    stream << msg << std::endl;
    throw ParseError(stream.str());
}
