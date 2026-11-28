#include "semantic.h"

#include <algorithm>


NodeType SemanticAnalyzer::mapStringToNodeType(std::string_view typeStr) const {
    static const std::unordered_map<std::string_view, NodeType> typeMap = {
        {"byte", NodeType::NUMBER_BYTE},
        {"small", NodeType::NUMBER_SMALL},
        {"int", NodeType::NUMBER},
        {"long", NodeType::NUMBER_LONG},
        {"float", NodeType::NUMBER_FLOAT},
        {"double", NodeType::NUMBER_DOUBLE},
        {"string", NodeType::STRING},
        {"bond", NodeType::BOND},
        {"bool", NodeType::BOOLEAN},
        {"boolean", NodeType::BOOLEAN},
        {"int[]", NodeType::ARRAY_DECLARATION}
    };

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
    info.isNullable = returnIsNullable;
    info.isExternalFunction = node->type == NodeType::EXTERNAL_FUNCTION_DECLARATION;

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
            info.argsNullable.push_back(pNullable);
        }
    }
    return info;
}

void SemanticAnalyzer::registerFunctionSignatures(const ASTNode* programNode) {
    if (!programNode) return;
    for (const auto& child : programNode->children) {
        if (!child || (child->type != NodeType::FUNCTION_DECLARATION &&
                       child->type != NodeType::EXTERNAL_FUNCTION_DECLARATION)) continue;

        if (child->type == NodeType::EXTERNAL_FUNCTION_DECLARATION) {
            const ASTNode* returnTypeNode = child->children[0].get();
            const bool isNullable = returnTypeNode->isNullable ||
                                    (!returnTypeNode->value.empty() && returnTypeNode->value.back() == '?');
            if (isNullable) {
                expect("Compile Error: externo function '" + child->value +
                       "' must return non-nullable type", child->line, child->column);
            }
            if (child->value == "main" || child->value == "Main") {
                expect("Compile Error: externo cannot declare the program entry function 'main'",
                       child->line, child->column);
            }

            const ASTNode* paramsNode = child->children[1].get();
            for (const auto& param : paramsNode->children) {
                const ASTNode* paramTypeNode = param->children[1].get();
                const bool isNullable = paramTypeNode->isNullable ||
                                        (!paramTypeNode->value.empty() && paramTypeNode->value.back() == '?');
                if (isNullable) {
                    expect("Compile Error: externo function '" + child->value +
                           "' parameters cannot be nullable", child->line, child->column);
                }
            }
        }

        const std::string& funcName = child->value;
        SymbolInfo info = buildFunctionSymbol(child.get());

        std::vector<SymbolInfo>* overloads = symbolTable.lookupFunctionOverloads(funcName);
        if (overloads) {
            if (funcName == "main" || funcName == "Main") {
                expect("Compile Error: function 'main' cannot be overloaded", child->line, child->column);
            }
            if (info.isExternalFunction || std::any_of(overloads->begin(), overloads->end(),
                                                       [](const SymbolInfo& overload) { return overload.isExternalFunction; })) {
                expect("Compile Error: externo function '" + funcName + "' cannot be overloaded",
                       child->line, child->column);
            }
            for (const SymbolInfo& overload : *overloads) {
                if (overload.args == info.args) {
                    expect("Compile Error: function '" + funcName + "' is already declared with the same parameter types",
                           child->line, child->column);
                }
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
            return true;

        case NodeType::IDENTIFIER: {
            SymbolInfo* info = symbolTable.lookup(node->value);
            if (info) {
                return info->isNullable;
            }
            return false;
        }

        case NodeType::FUNCTION_CALL: {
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
            NodeType retType = inferType(exprNode);
            bool retIsNullable = isExprNullable(exprNode);

            bool expectedIsInt = (currentFunctionReturnType == "byte" || currentFunctionReturnType == "small" ||
                                  currentFunctionReturnType == "int" || currentFunctionReturnType == "long");
            bool inferredIsInt = (retType == NodeType::NUMBER_BYTE || retType == NodeType::NUMBER_SMALL ||
                                  retType == NodeType::NUMBER || retType == NodeType::NUMBER_LONG);

            if (!expectedIsInt || !inferredIsInt) {
                if (!isCompatible(currentFunctionReturnType, retType)) {
                    expect("Compile Error: Function '" + currentFunctionName + "' with return type '" + currentFunctionReturnType + "' cannot return value of type " + nodeTypeToString(retType), node->line, node->column);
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

