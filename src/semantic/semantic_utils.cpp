#include "semantic.h"

#include <algorithm>

static bool containsNuloWithReason(const ASTNode* node) {
    if (!node) return false;
    if (node->type == NodeType::NULO_WITH_REASON) return true;
    for (const auto& child : node->children) {
        if (containsNuloWithReason(child.get())) return true;
    }
    return false;
}

static bool containsAllocationCall(const ASTNode* node) {
    if (!node) return false;
    if (node->type == NodeType::FUNCTION_CALL && node->value == "alloc") return true;
    for (const auto& child : node->children) {
        if (containsAllocationCall(child.get())) return true;
    }
    return false;
}


NodeType SemanticAnalyzer::mapStringToNodeType(std::string_view typeStr) const {
    static const std::unordered_map<std::string_view, NodeType> typeMap = {
        {"byte", NodeType::NUMBER_BYTE},
        {"small", NodeType::NUMBER_SMALL},
        {"int", NodeType::NUMBER},
        {"long", NodeType::NUMBER_LONG},
        {"float", NodeType::NUMBER_FLOAT},
        {"double", NodeType::NUMBER_DOUBLE},
        {"string", NodeType::TOKEN_STRING},
        {"bond", NodeType::BOND},
        {"bool", NodeType::BOOLEAN},
        {"boolean", NodeType::BOOLEAN},
        {"long[]", NodeType::ARRAY_DECLARATION},
        {"int[]", NodeType::ARRAY_DECLARATION},
        {"small[]", NodeType::ARRAY_DECLARATION},
        {"byte[]", NodeType::ARRAY_DECLARATION},
        {"float[]", NodeType::ARRAY_DECLARATION},
        {"double[]", NodeType::ARRAY_DECLARATION},
        {"string[]", NodeType::ARRAY_DECLARATION},
    };

    if (isSupportedPointerTypeName(typeStr)) {
        return NodeType::POINTER;
    }

    if (auto it = typeMap.find(typeStr); it != typeMap.end()) {
        return it->second;
    }
    return NodeType::BOND;
}

SymbolInfo SemanticAnalyzer::buildFunctionSymbol(const ASTNode* node) {
    std::string returnType = node->children[0]->value;
    bool returnIsNullable = false;
    if (!returnType.empty() && returnType.back() == '?') {
        returnIsNullable = true;
        returnType.pop_back();
    }

    SymbolInfo info;
    info.type = returnType;
    info.isNullable = returnIsNullable || isOwnedPointerTypeName(returnType);
    info.isExternalFunction = node->type == NodeType::EXTERNAL_FUNCTION_DECLARATION;
    info.isPrivate = node->isPrivate;
    info.declarationFilePath = currentFilePath;

    const ASTNode* paramsNode = (node->children.size() > 1) ? node->children[1].get() : nullptr;
    if (paramsNode) {
        for (const auto& paramNode : paramsNode->children) {
            std::string pType = paramNode->children[1]->value;
            bool pNullable = false;
            if (!pType.empty() && pType.back() == '?') {
                pNullable = true;
                pType.pop_back();
            }
            info.args.push_back(canonicalFunctionType(pType));
            info.argsNullable.push_back(pNullable || isOwnedPointerTypeName(pType));
        }
    }
    return info;
}

bool SemanticAnalyzer::isCallableFromCurrentFile(const SymbolInfo& function) const {
    return !function.isPrivate || function.declarationFilePath == currentFilePath;
}

void SemanticAnalyzer::registerFunctionSignatures(const ASTNode* programNode) {
    if (!programNode) return;
    for (const auto& child : programNode->children) {
        if (!child || (child->type != NodeType::FUNCTION_DECLARATION &&
                       child->type != NodeType::EXTERNAL_FUNCTION_DECLARATION)) continue;

        if (child->type == NodeType::EXTERNAL_FUNCTION_DECLARATION) {
            if (child->value == "main" || child->value == "Main") {
                expect("Compile Error: externo cannot declare the program entry function 'main'",
                       child->line, child->column);
            }
        }

        auto validatePointerType = [&](const std::string& declaredType, int line, int column) {
            std::string baseType = declaredType;
            if (!baseType.empty() && baseType.back() == '?') baseType.pop_back();
            if ((isPointerTypeName(baseType) || isOwnedPointerTypeName(baseType)) &&
                !isSupportedPointerTypeName(baseType)) {
                expect("Compile Error: pointers must point to a supported value type",
                       line, column);
            }
        };

        validatePointerType(child->children[0]->value, child->line, child->column);
        const ASTNode* paramsNode = child->children.size() > 1 ? child->children[1].get() : nullptr;
        if (paramsNode) {
            for (const auto& paramNode : paramsNode->children) {
                validatePointerType(paramNode->children[1]->value, paramNode->line, paramNode->column);
            }
        }

        const std::string& funcName = child->value;
        SymbolInfo info = buildFunctionSymbol(child.get());

        if (info.isPrivate && (funcName == "main" || funcName == "Main")) {
            expect("Compile Error: program entry function 'main' cannot be private",
                   child->line, child->column);
        }

        std::vector<SymbolInfo>* overloads = symbolTable.lookupFunctionOverloads(funcName);
        if (overloads) {
            if (funcName == "main" || funcName == "Main") {
                expect("Compile Error: function 'main' cannot be overloaded", child->line, child->column);
            }
            if (info.isExternalFunction || std::any_of(overloads->begin(), overloads->end(),[](const SymbolInfo& overload) { return overload.isExternalFunction; })) {
                expect("Compile Error: externo function '" + funcName + "' cannot be overloaded",
                       child->line, child->column);
            }
            for (const SymbolInfo& overload : *overloads) {
                if (overload.args != info.args) {
                    continue;
                }

                const bool sameSignaturePrivateFunctionsInDifferentFiles =
                    info.isPrivate && overload.isPrivate &&
                    info.declarationFilePath != overload.declarationFilePath;

                if (sameSignaturePrivateFunctionsInDifferentFiles) {
                    continue;
                }

                expect("Compile Error: function '" + funcName +
                           "' is already declared with the same parameter types",
                       child->line, child->column);
            }
        }

        if (!symbolTable.declareFunction(funcName, info)) {
            expect("Compile Error: function '" + funcName + "' conflicts with an existing declaration",
                   child->line, child->column);
        }
    }
}


std::string SemanticAnalyzer::extractNotNullVar(const ASTNode* cond) {
    if (!cond) return "";

    if (cond->type == NodeType::IDENTIFIER) {
        SymbolInfo* info = symbolTable.lookup(cond->value);
        if (info && info->isNullable) {
            return cond->value;
        }
        return "";
    }

    if (cond->type == NodeType::BINARY_OPERATION && cond->value == "!=") {
        const ASTNode* left = cond->children[0].get();
        const ASTNode* right = cond->children[1].get();

        if (left->type == NodeType::IDENTIFIER && right->type == NodeType::NULO) {
            return left->value;
        }
        if (left->type == NodeType::NULO && right->type == NodeType::IDENTIFIER) {
            return right->value;
        }
    }

    return "";
}


std::string SemanticAnalyzer::extractNullVar(const ASTNode* cond) {
    if (!cond || cond->type != NodeType::BINARY_OPERATION) return "";

    if (cond->value == "==") {
        const ASTNode* left = cond->children[0].get();
        const ASTNode* right = cond->children[1].get();

        if (left->type == NodeType::IDENTIFIER && right->type == NodeType::NULO) {
            return left->value;
        }
        if (left->type == NodeType::NULO && right->type == NodeType::IDENTIFIER) {
            return right->value;
        }

        if (left->type == NodeType::IDENTIFIER && right->type == NodeType::BOOLEAN && right->value == "false") {
            SymbolInfo* info = symbolTable.lookup(left->value);
            if (info && info->isNullable) {
                return left->value;
            }
        }
    }


    return "";
}

bool SemanticAnalyzer::isExprNullable(const ASTNode* node) {
    if (!node) return false;

    switch (node->type) {
        case NodeType::NULO:
        case NodeType::NULO_WITH_REASON:
            return true;

        case NodeType::IDENTIFIER: {
            SymbolInfo* info = symbolTable.lookup(node->value);
            if (info) {
                if (info->status == Status::Released) {
                    expect("Compile Error: allocation handle '" + node->value + "' was used after free",
                           node->line, node->column);
                }
                if (info->status == Status::Moved) {
                    expect("Compile Error: allocation handle '" + node->value + "' was used after move",
                           node->line, node->column);
                }
                return info->isNullable;
            }
            return false;
        }

        case NodeType::FUNCTION_CALL: {
            if (node->value == "alloc") return true;
            SymbolInfo* info = visitFunctionCall(node);
            return info && info->isNullable;
        }

        case NodeType::BINARY_OPERATION: {
            if (node->value == "sino") {
                return isExprNullable(node->children[1].get());
            }
            return false;
        }

        default:
            return false;
    }
}


void SemanticAnalyzer::checkDivisionByZero(const ASTNode* rightChild, int line, int column) {
    if (!rightChild) return;

    bool isNumericLiteral = (rightChild->type == NodeType::NUMBER ||
                             rightChild->type == NodeType::NUMBER_BYTE ||
                             rightChild->type == NodeType::NUMBER_SMALL ||
                             rightChild->type == NodeType::NUMBER_LONG ||
                             rightChild->type == NodeType::NUMBER_DOUBLE ||
                             rightChild->type == NodeType::NUMBER_FLOAT);

    if (isNumericLiteral && std::stod(rightChild->value) == 0.0) {
        expect("Compile Error: Division by zero", line, column);
    }
}

void SemanticAnalyzer::visitProgram(const ASTNode* node) {
    bool hasMain = false;
    for (const auto& child : node->children) {
        if (child->type == NodeType::FUNCTION_DECLARATION && (child->value == "main" || child->value == "Main")) {
            hasMain = true;
        }
        visit(child.get());
    }
    if (requireMainInProgram && !hasMain) {
        expect("Compile Error: Program must contain a 'main' function");
    }
}

void SemanticAnalyzer::visitReturn(const ASTNode* node) {
    if (currentFunctionReturnType == "void") {
        if (!node->children.empty()) {
            expect("Compile Error: Function '" + currentFunctionName + "' with return type 'void' cannot return a value", node->line, node->column);
        }
    } else {
        if (node->children.empty()) {
            expect("Compile Error: Function '" + currentFunctionName + "' with return type '" + currentFunctionReturnType + "' must return a value", node->line, node->column);
        } else {
            const ASTNode* exprNode = node->children[0].get();
            if (containsAllocationCall(exprNode)) {
                expect("Compile Error: alloc<T> must first be stored in an OwnedPtr before it can be returned",
                       exprNode->line, exprNode->column);
            }
            if (exprNode->type == NodeType::IDENTIFIER) {
                SymbolInfo* returnedInfo = symbolTable.lookup(exprNode->value);
                if (returnedInfo && returnedInfo->status == Status::Owned) {
                    expect("Compile Error: returning an OwnedPtr requires explicit move(variable)",
                           exprNode->line, exprNode->column);
                }
            }
            if (containsNuloWithReason(exprNode) && exprNode->type != NodeType::NULO_WITH_REASON) {
                expect("Compile Error: 'nulo()' can only be used directly as a return value", exprNode->line,
                       exprNode->column);
            }
            NodeType retType = inferType(exprNode);
            bool retIsNullable = isExprNullable(exprNode);
            const bool returningNuloPointer = exprNode->type == NodeType::NULO &&
                                               (isPointerTypeName(currentFunctionReturnType) ||
                                                isOwnedPointerTypeName(currentFunctionReturnType)) &&
                                               currentFunctionIsNullable;

            bool expectedIsInt = (currentFunctionReturnType == "byte" || currentFunctionReturnType == "small" ||
                                  currentFunctionReturnType == "int" || currentFunctionReturnType == "long");
            bool inferredIsInt = (retType == NodeType::NUMBER_BYTE || retType == NodeType::NUMBER_SMALL ||
                                  retType == NodeType::NUMBER || retType == NodeType::NUMBER_LONG);

            if (!expectedIsInt || !inferredIsInt) {
                const bool expectedPointerType = isPointerTypeName(currentFunctionReturnType) ||
                                                 isOwnedPointerTypeName(currentFunctionReturnType);
                const std::string returnedTypeName = inferTypeName(exprNode);
                const bool returnedPointerType = isPointerTypeName(returnedTypeName) ||
                                                 isOwnedPointerTypeName(returnedTypeName);
                if (!returningNuloPointer && expectedPointerType &&
                    (!returnedPointerType ||
                     canonicalFunctionType(currentFunctionReturnType) != canonicalFunctionType(inferTypeName(exprNode)))) {
                    expect("Compile Error: Function '" + currentFunctionName + "' with return type '" +
                           currentFunctionReturnType + "' cannot return value of type '" +
                           inferTypeName(exprNode) + "'", node->line, node->column);
                }
                if (!returningNuloPointer && !isCompatible(currentFunctionReturnType, retType)) {
                    expect("Compile Error: Function '" + currentFunctionName + "' with return type '" + currentFunctionReturnType + "' cannot return value of type '" + inferTypeName(exprNode) + "'", node->line, node->column);
                }
            } else if (expectedIsInt && inferredIsInt) {
                bool isLiteral = (exprNode->type == NodeType::NUMBER || exprNode->type == NodeType::NUMBER_BYTE ||
                                  exprNode->type == NodeType::NUMBER_SMALL || exprNode->type == NodeType::NUMBER_LONG);
                if (isLiteral) {
                    if (!literalFitsInType(exprNode->value, currentFunctionReturnType)) {
                        expect("Compile Error: literal value '" + exprNode->value + "' does not fit in return type '" + currentFunctionReturnType + "'", exprNode->line, exprNode->column);
                    }
                } else {
                    NodeType expectedNodeType;
                    if (currentFunctionReturnType == "byte") expectedNodeType = NodeType::NUMBER_BYTE;
                    else if (currentFunctionReturnType == "small") expectedNodeType = NodeType::NUMBER_SMALL;
                    else if (currentFunctionReturnType == "int") expectedNodeType = NodeType::NUMBER;
                    else expectedNodeType = NodeType::NUMBER_LONG;

                    if (getTypePriority(retType) > getTypePriority(expectedNodeType)) {
                        expect("Compile Error: Function '" + currentFunctionName + "' with return type '" + currentFunctionReturnType + "' cannot return value of type " + nodeTypeToString(retType) + " (narrowing conversion not allowed for non-literals)", node->line, node->column);
                    }
                }
            }

            if (!currentFunctionIsNullable && retIsNullable) {
                expect("Compile Error: cannot return nullable value from function '" + currentFunctionName + "' with non-nullable return type '" + currentFunctionReturnType + "'", node->line, node->column);
            }
        }
    }
}

void SemanticAnalyzer::visitIf(const ASTNode* node) {
    const ASTNode* condNode = node->children[0].get();
    const ASTNode* thenNode = node->children[1].get();
    const ASTNode* elseNode = (node->children.size() > 2) ? node->children[2].get() : nullptr;

    NodeType condType = inferType(condNode);
    if (condType != NodeType::BOOLEAN && condType != NodeType::NUMBER &&
        condType != NodeType::NUMBER_BYTE && condType != NodeType::NUMBER_SMALL &&
        condType != NodeType::NUMBER_LONG &&
        condType != NodeType::NUMBER_DOUBLE && condType != NodeType::NUMBER_FLOAT) {
        expect("Compile Error: If statement condition must be of type boolean or number", node->line, node->column);
    }

    std::string notNullVar = extractNotNullVar(condNode); // x != nulo
    std::string nullVar    = extractNullVar(condNode);    // x == nulo

    symbolTable.enterScope();

    if (!notNullVar.empty()) {
        SymbolInfo* outerInfo = symbolTable.lookup(notNullVar);
        if (outerInfo && outerInfo->isNullable) {
            SymbolInfo narrowedInfo = *outerInfo;
            narrowedInfo.isNullable = false;
            narrowedInfo.isNarrowedAlias = true;
            symbolTable.declare(notNullVar, narrowedInfo);
        }
    }

    if (thenNode->type == NodeType::BLOCK) {
        for (const auto& child : thenNode->children) {
            visit(child.get());
        }
    } else {
        visit(thenNode);
    }

    symbolTable.exitScope();

    if (elseNode) {
        symbolTable.enterScope();

        if (!nullVar.empty()) {
            SymbolInfo* outerInfo = symbolTable.lookup(nullVar);
            if (outerInfo && outerInfo->isNullable) {
                SymbolInfo narrowedInfo = *outerInfo;
                narrowedInfo.isNullable = false;
                symbolTable.declare(nullVar, narrowedInfo);
            }
        }

        if (elseNode->type == NodeType::BLOCK) {
            for (const auto& child : elseNode->children) {
                visit(child.get());
            }
        } else {
            visit(elseNode);
        }

        symbolTable.exitScope();
    }


    if (!nullVar.empty() && hasEndingReturn(thenNode)) {
        SymbolInfo* currentInfo = symbolTable.lookup(nullVar);
        if (currentInfo && currentInfo->isNullable) {
            currentInfo->isNullable = false;
        }
    }
}

void SemanticAnalyzer::visitWhile(const ASTNode* node) {
    isWhile = 1;
    const ASTNode* condNode = node->children[0].get();
    const ASTNode* bodyNode = node->children[1].get();

    NodeType condType = inferType(condNode);
    bool isCondNullable = isExprNullable(condNode);

    if (!isCondNullable && condType != NodeType::BOOLEAN && condType != NodeType::NUMBER &&
        condType != NodeType::NUMBER_BYTE && condType != NodeType::NUMBER_SMALL &&
        condType != NodeType::NUMBER_LONG &&
        condType != NodeType::NUMBER_DOUBLE && condType != NodeType::NUMBER_FLOAT) {
        expect("Compile Error: While loop condition must be of boolean, numeric, or nullable type", node->line, node->column);
        }

    std::string notNullVar = extractNotNullVar(condNode);

    symbolTable.enterScope();

    if (!notNullVar.empty()) {
        SymbolInfo* outerInfo = symbolTable.lookup(notNullVar);
        if (outerInfo && outerInfo->isNullable) {
            SymbolInfo narrowedInfo = *outerInfo;
            narrowedInfo.isNullable = false;
            narrowedInfo.isNarrowedAlias = true;
            symbolTable.declare(notNullVar, narrowedInfo);
        }
    }

    loopDepth++;
    if (bodyNode->type == NodeType::BLOCK) {
        for (const auto& child : bodyNode->children) {
            visit(child.get());
        }
    } else {
        visit(bodyNode);
    }
    loopDepth--;

    symbolTable.exitScope();
    isWhile = 0;
}

bool SemanticAnalyzer::hasEndingReturn(const ASTNode* bodyNode) const {
    if (!bodyNode) return false;
    if (bodyNode->type == NodeType::RETURN_STATEMENT) return true;
    if (bodyNode->type == NodeType::BLOCK && !bodyNode->children.empty()) {
        return hasEndingReturn(bodyNode->children.back().get());
    }
    if (bodyNode->type == NodeType::IF_STATEMENT) {
        const ASTNode* thenNode = bodyNode->children[1].get();
        const ASTNode* elseNode = (bodyNode->children.size() > 2) ? bodyNode->children[2].get() : nullptr;
        if (elseNode && hasEndingReturn(thenNode) && hasEndingReturn(elseNode)) {
            return true;
        }
    }
    return false;
}

std::vector<ViableOverload> SemanticAnalyzer::findViableOverloads(const ASTNode* node, std::vector<SymbolInfo>* candidates) {
    std::vector<ViableOverload> viableOverloads;
     for (SymbolInfo& overload : *candidates) {
        if (node->children.size() != overload.args.size()) {
            continue;
        }

        bool matches = true;
        int score = 0;
        for (size_t i = 0; i < node->children.size(); ++i) {
            const ASTNode* argNode = node->children[i].get();
            const NodeType inferredType = inferType(argNode);
            const bool argIsNullable = isExprNullable(argNode);
            const std::string& expectedType = overload.args[i];
            const NodeType expectedNodeType = mapStringToNodeType(expectedType);
            const bool expectedNullable = i < overload.argsNullable.size() && overload.argsNullable[i];

            const bool expectedPointerType = isPointerTypeName(expectedType) ||
                                             isOwnedPointerTypeName(expectedType);
            if (expectedPointerType || inferredType == NodeType::POINTER) {
                if (argNode->type == NodeType::NULO) {
                    if (expectedPointerType && expectedNullable) continue;
                    matches = false;
                    break;
                }
                if (!expectedPointerType || inferredType != NodeType::POINTER ||
                    canonicalFunctionType(expectedType) != canonicalFunctionType(inferTypeName(argNode)) ||
                    (expectedNullable != argIsNullable)) {
                    matches = false;
                    break;
                }
                continue;
            }

            if (overload.isExternalFunction) {
                if (argNode->type == NodeType::NULO) {
                    if (expectedNullable) {
                        continue;
                    }
                    matches = false;
                    break;
                }
                if (expectedNodeType != inferredType || (!expectedNullable && argIsNullable) ||
                    (expectedType == "int" && argNode->type == NodeType::NUMBER &&
                     !literalFitsInType(argNode->value, "int"))) {
                    matches = false;
                    break;
                }
                continue;
            }

            if (argNode->type == NodeType::NULO) {
                if (expectedNullable) {
                    continue;
                }
                matches = false;
                break;
            }

            if (!expectedNullable && argIsNullable) {
                matches = false;
                break;
            }

            if (expectedNullable && !argIsNullable && argNode->type == NodeType::IDENTIFIER) {
                matches = false;
                break;
            }

            if (expectedNodeType == inferredType) {
                continue;
            }

            const bool expectedIsInt = expectedType == "byte" || expectedType == "small" ||
                                       expectedType == "int" || expectedType == "long";
            const bool inferredIsInt = inferredType == NodeType::NUMBER_BYTE ||
                                       inferredType == NodeType::NUMBER_SMALL ||
                                       inferredType == NodeType::NUMBER ||
                                       inferredType == NodeType::NUMBER_LONG;
            if (!expectedIsInt || !inferredIsInt) {
                matches = false;
                break;
            }

            NodeType expectedIntegerType = NodeType::NUMBER;
            if (expectedType == "byte") expectedIntegerType = NodeType::NUMBER_BYTE;
            else if (expectedType == "small") expectedIntegerType = NodeType::NUMBER_SMALL;
            else if (expectedType == "long") expectedIntegerType = NodeType::NUMBER_LONG;

            const bool isLiteral = argNode->type == NodeType::NUMBER ||
                                   argNode->type == NodeType::NUMBER_BYTE ||
                                   argNode->type == NodeType::NUMBER_SMALL ||
                                   argNode->type == NodeType::NUMBER_LONG;
            const int expectedPriority = getTypePriority(expectedIntegerType);
            const int inferredPriority = getTypePriority(inferredType);
            if (isLiteral) {
                if (!literalFitsInType(argNode->value, expectedType)) {
                    matches = false;
                    break;
                }
                score += 1 + std::abs(expectedPriority - inferredPriority);
            } else if (inferredPriority <= expectedPriority) {
                score += 1 + expectedPriority - inferredPriority;
            } else {
                matches = false;
                break;
            }
        }

        if (matches) {
            viableOverloads.push_back({&overload, score});
        }
    }

    return viableOverloads;
}


void SemanticAnalyzer::visitArrayElementAssignment(const ASTNode* target, const ASTNode* value) {
    const ASTNode* arrayExpr = target->children[0].get();
    const ASTNode* indexExpr = target->children[1].get();

    if (arrayExpr->type == NodeType::IDENTIFIER) {
        std::string arrayName = arrayExpr->value;
        SymbolInfo* info = symbolTable.lookup(arrayName);
        if (!info) {
            expect("Compile Error: variable '" + arrayName + "' is not declared in this scope", arrayExpr->line, arrayExpr->column);
            return;
        }
        const bool isPointerArray = isSupportedPointerTypeName(info->type);
        if (!info->isArray && (!isPointerArray || info->isNullable)) {
            expect("Compile Error: variable '" + arrayName + "' is not an array", arrayExpr->line, arrayExpr->column);
            return;
        }
        if (info->isArray && info->isConst) {
            expect("Compile Error: cannot assign to array '" + arrayName + "' because it is a constant", value->line, value->column);
            return;
        }
        arrayExpr->resolvedTypeName = info->type;
        const std::string elementType = info->isArray ? info->elementType : pointerElementTypeName(info->type);
        target->resolvedTypeName = elementType;
        NodeType indexType = inferType(indexExpr);
        bool indexIsNumeric = (indexType == NodeType::NUMBER || indexType == NodeType::NUMBER_BYTE ||
                               indexType == NodeType::NUMBER_SMALL || indexType == NodeType::NUMBER_LONG);
        if (!indexIsNumeric) {
            expect("Compile Error: array index must be an integer", indexExpr->line, indexExpr->column);
            return;
        }
        NodeType valueType = inferType(value);
        if (!isCompatible(elementType, valueType)) {
            expect("Compile Error: cannot assign " + nodeTypeToString(valueType) +
                   " to array element of type '" + elementType + "'", value->line, value->column);
        }
    }
}

void SemanticAnalyzer::visitVariableAssignment(const ASTNode *target, const ASTNode *value) {
     std::string varName = target->value;
    const bool assigningAllocation = value->type == NodeType::FUNCTION_CALL && value->value == "alloc";
    if (containsAllocationCall(value) && !assigningAllocation) {
        expect("Compile Error: alloc<T> must be assigned directly to an OwnedPtr variable",
               value->line, value->column);
    }
    if (assigningAllocation && !isOwnedPointerTypeName(target->resolvedTypeName)) {
        SymbolInfo* targetInfo = symbolTable.lookup(varName);
        if (!targetInfo || !isOwnedPointerTypeName(targetInfo->type)) {
            expect("Compile Error: alloc<T> must be assigned to an OwnedPtr variable",
                   value->line, value->column);
        }
    }
    NodeType valueType = inferType(value);
    bool valueIsNullable = isExprNullable(value);


    SymbolInfo* info = symbolTable.lookup(varName);
    if (!info) {
        expect("Compile Error: variable '" + varName + "' is not declared in this scope", target->line, target->column);
    }

    if (info->isConst) {
        expect("Compile Error: cannot assign to variable '" + varName + "' because it is a constant", target->line, target->column);
    }

    if (value->type == NodeType::IDENTIFIER) {
        SymbolInfo* sourceInfo = symbolTable.lookup(value->value);
        if (sourceInfo && sourceInfo->status == Status::Owned) {
            expect("Compile Error: allocation handles cannot be copied; use the original variable",
                   value->line, value->column);
        }
    }
    const bool assigningOwnedValue = isOwnedPointerTypeName(info->type) &&
        (value->type == NodeType::NULO ||
         (valueType == NodeType::POINTER &&
          canonicalFunctionType(info->type) == canonicalFunctionType(inferTypeName(value))));
    if (info->status == Status::Owned) {
        expect("Compile Error: an allocation handle must be freed before it can be replaced",
               target->line, target->column);
    }
    if (info->status == Status::Released && !assigningOwnedValue) {
        expect("Compile Error: a released OwnedPtr can only be reinitialized with another OwnedPtr value",
               target->line, target->column);
    }
    if (info->status == Status::Moved && !assigningOwnedValue) {
        expect("Compile Error: a moved OwnedPtr can only be reinitialized with another OwnedPtr value",
               target->line, target->column);
    }

    if (info->isSticky) {

        if (isWhile) {
            expect("Compile Error: cannot use 'sticky' variable in while statement", target->line, target->column);
        }

        if (info->stickyUsed) {
            expect("Compile Error: variable '" + varName + "' is 'sticky' and has already been reassigned once", target->line, target->column);
        } else {
            info->stickyUsed = true;
        }
    }

    bool compatibleType = isCompatible(info->type, valueType);
    if (isPointerTypeName(info->type) || isOwnedPointerTypeName(info->type) ||
        valueType == NodeType::POINTER) {
        const bool declaredPointerType = isPointerTypeName(info->type) || isOwnedPointerTypeName(info->type);
        compatibleType = declaredPointerType &&
                         ((valueType == NodeType::POINTER &&
                           canonicalFunctionType(info->type) == canonicalFunctionType(inferTypeName(value))) ||
                          value->type == NodeType::NULO);
    }

    if (!compatibleType) {
        bool isNumericType = (info->type == "byte" || info->type == "small" || info->type == "int" ||
                              info->type == "long" || info->type == "float" || info->type == "double");
        bool isLiteral = (value->type == NodeType::NUMBER || value->type == NodeType::NUMBER_BYTE ||
                          value->type == NodeType::NUMBER_SMALL || value->type == NodeType::NUMBER_LONG ||
                          value->type == NodeType::NUMBER_FLOAT ||
                          value->type == NodeType::NUMBER_DOUBLE);

        if (isNumericType && isLiteral && literalFitsInType(value->value, info->type)) {
        } else if (isNarrowingConversion(info->type, valueType)) {
            warn("Possible loss of precision: implicit narrowing from " + nodeTypeToString(valueType) + " to '" + info->type + "' for variable '" +
            varName + "'", value->line, value->column);
        }  else {
            expect("Compile Error: type mismatch; cannot assign " + nodeTypeToString(valueType) + " to variable '" + varName + "' of type '" + info->type
    + "'", value->line, value->column);
        }
    }


    if (!info->isNullable && valueIsNullable) {
        SymbolInfo* originalInfo = symbolTable.lookupOriginal(varName);
        if (originalInfo && originalInfo->isNullable) {
            info->isNullable = true;
        } else {
            expect("Compile Error: cannot assign nulo to non-nulo variable '" + varName + "'", value->line, value->column);
        }
    }

    if (assigningOwnedValue) {
        info->status = Status::Owned;
        if (info->isNarrowedAlias) {
            if (SymbolInfo* originalInfo = symbolTable.lookupOriginal(varName)) {
                originalInfo->status = Status::Owned;
            }
        }
    }
}

void SemanticAnalyzer::validateFunctionReturnRequirements(const ASTNode *node, const ASTNode* bodyNode, bool returnIsNullable) {
    const std::string& funcName = node->value;
    std::string returnType = node->children[0]->value;
    bool isMain = (funcName == "main" || funcName == "Main");
    bool hasReturnAtEnd = hasEndingReturn(bodyNode);

    if (isMain) {
        if (returnType != "int" || returnIsNullable) {
            expect("Compile Error: 'main' function must return type 'int' (non-nullable)", node->line, node->column);
        }
        if (!hasReturnAtEnd) {
            expect("Compile Error: Function 'main' must end with a return statement", node->line, node->column);
        }
    } else if (returnType != "void" && !hasReturnAtEnd) {
        expect("Compile Error: Function '" + funcName + "' with return type '" + returnType + "' must return a value", node->line, node->column);
    }
}

