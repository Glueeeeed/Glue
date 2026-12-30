#include "semantic.h"
#include "../parser/parser.h"
#include "scope.h"
#include <algorithm>
#include <sstream>

static bool containsAllocationCall(const ASTNode* node) {
    if (!node) return false;
    if (node->type == NodeType::FUNCTION_CALL && node->value == "alloc") return true;
    for (const auto& child : node->children) {
        if (containsAllocationCall(child.get())) return true;
    }
    return false;
}

namespace {
bool isIntegerType(NodeType type) {
    return type == NodeType::NUMBER_BYTE || type == NodeType::NUMBER_SMALL || type == NodeType::NUMBER ||
           type == NodeType::NUMBER_LONG;
}
}

// Priority order (lowest to highest):
// byte(0) < small(1) < int(2) < long(3) < float(5) < double(6)
int SemanticAnalyzer::getTypePriority(NodeType t) {
    switch (t) {
        case NodeType::NUMBER_BYTE:   return 0;
        case NodeType::NUMBER_SMALL:  return 1;
        case NodeType::NUMBER:        return 2;
        case NodeType::NUMBER_LONG:   return 3;
        case NodeType::NUMBER_FLOAT:  return 5;
        case NodeType::NUMBER_DOUBLE: return 6;
        default:                      return -1;
    }
}

NodeType SemanticAnalyzer::promoteTypes(NodeType left, NodeType right) {
    int leftPri = getTypePriority(left);
    int rightPri = getTypePriority(right);

    if (leftPri < 0 && rightPri < 0) {
        return left;
    }
    if (leftPri < 0) {
        return right;
    }
    if (rightPri < 0) {
        return left;
    }

    if (leftPri >= rightPri) {
        return left;
    } else {
        return right;
    }
}

std::string SemanticAnalyzer::nodeTypeToString(NodeType t) {
    switch (t) {
        case NodeType::NUMBER: return "'int'";
        case NodeType::NUMBER_BYTE: return "'byte'";
        case NodeType::NUMBER_SMALL: return "'small'";
        case NodeType::NUMBER_LONG: return "'long'";
        case NodeType::NUMBER_DOUBLE: return "'double'";
        case NodeType::TOKEN_STRING: return "'string'";
        case NodeType::NUMBER_FLOAT : return "'float'";
        case NodeType::NULO : return "'nulo'";
        case NodeType::BOOLEAN: return "'boolean'";
        case NodeType::POINTER: return "'pointer'";
        case NodeType::ARRAY_DECLARATION: return "'array'";

        default: return "unknown";
    }
}
void SemanticAnalyzer::analyse(const ASTNode *root) {
    if (!root) return;
    if (root->type == NodeType::PROGRAM) {
        registerFunctionSignatures(root);
    }
    analyseRegistered(root, true);
}

void SemanticAnalyzer::analyseRegistered(const ASTNode* root, bool requireMain) {
    if (!root) return;

    const bool previousRequirement = requireMainInProgram;
    requireMainInProgram = requireMain;
    try {
        visit(root);
    } catch (...) {
        requireMainInProgram = previousRequirement;
        throw;
    }
    requireMainInProgram = previousRequirement;
}

void SemanticAnalyzer::visit(const ASTNode* node) {
    if (!node) return;
    switch (node->type) {
        case NodeType::PROGRAM: visitProgram(node); break;
        case NodeType::FUNCTION_DECLARATION: visitFunctionDeclaration(node); break;
        case NodeType::BLOCK: {
            symbolTable.enterScope();
            for (const auto& child : node->children) {
                visit(child.get());
            }
            symbolTable.exitScope();
            break;
        }
        case NodeType::DECLARATION: visitDeclaration(node); break;
        case NodeType::ASSIGNMENT: visitAssignment(node); break;
        case NodeType::FUNCTION_CALL:
            if (node->value == "alloc") {
                expect("Compile Error: store the result of alloc<T> in an OwnedPtr variable so it can be freed",
                       node->line, node->column);
            }
            if (SymbolInfo* result = visitFunctionCall(node);
                node->value != "free" && result && isOwnedPointerTypeName(result->type)) {
                expect("Compile Error: an OwnedPtr result must be stored, passed, or returned; it cannot be discarded",
                       node->line, node->column);
            }
            if (node->value != "free") {
                for (const auto& child : node->children) {
                    inferType(child.get());
                }
            }
            break;
        case NodeType::RETURN_STATEMENT: visitReturn(node); break;
        case NodeType::IF_STATEMENT: visitIf(node); break;
        case NodeType::WHILE_STATEMENT: visitWhile(node); break;
        case NodeType::CONTINUE_STATEMENT: {
            if (loopDepth == 0) {
                expect("Compile Error: '" + node->value + "' statement can only be used inside a loop", node->line, node->column);
            }
            break;
        }
        case NodeType::BREAK_STATEMENT: {
            if (loopDepth == 0) {
                expect("Compile Error: '" + node->value + "' statement can only be used inside a loop", node->line, node->column);
            }
            break;
        }
        case NodeType::ARRAY_DECLARATION:  visitArrayDeclaration(node); break;
        case NodeType::ARRAY_ACCESS: visitArrayAccess(node); break;
        default:
            break;
    }
}

void SemanticAnalyzer::visitDeclaration(const ASTNode* node) {
    const ASTNode* idNode   = node->children[0].get();
    const ASTNode* typeNode = node->children[1].get();
    const ASTNode* valNode  = node->children[2].get();

    std::string varName = idNode->value;
    std::string varTypeFormatted = "'" + typeNode->value + "'";
    std::string varType = typeNode->value;
    const bool directAllocation = valNode->type == NodeType::FUNCTION_CALL && valNode->value == "alloc";
    if (containsAllocationCall(valNode) && !directAllocation) {
        expect("Compile Error: alloc<T> must be used directly to initialize an OwnedPtr variable",
               valNode->line, valNode->column);
    }
    if (directAllocation && !isOwnedPointerTypeName(varType)) {
        expect("Compile Error: alloc<T> must initialize an OwnedPtr variable",
               valNode->line, valNode->column);
    }
    NodeType valueType = inferType(valNode);
    bool valueIsNullable = isExprNullable(valNode);

    if (valNode->type == NodeType::IDENTIFIER) {
        SymbolInfo* sourceInfo = symbolTable.lookup(valNode->value);
        if (sourceInfo && sourceInfo->status == Status::Owned) {
            expect("Compile Error: OwnedPtr cannot be copied. Use the original variable or move ownership",
                   valNode->line, valNode->column);
        }
    }

    if ((isPointerTypeName(varType) || isOwnedPointerTypeName(varType)) &&
        !isSupportedPointerTypeName(varType)) {
        expect("Compile Error: pointers must point to a supported value type",
               typeNode->line, typeNode->column);
    }


    if (varType == "byte") typeNode->type = NodeType::NUMBER_BYTE;
    else if (varType == "small") typeNode->type = NodeType::NUMBER_SMALL;
    else if (varType == "int") typeNode->type = NodeType::NUMBER;
    else if (varType == "long") typeNode->type = NodeType::NUMBER_LONG;
    else if (varType == "float") typeNode->type = NodeType::NUMBER_FLOAT;
    else if (varType == "double") typeNode->type = NodeType::NUMBER_DOUBLE;



    bool compatibleType = isCompatible(varType, valueType);
    if (isPointerTypeName(varType) || isOwnedPointerTypeName(varType) || valueType == NodeType::POINTER) {
        const bool declaredPointerType = isPointerTypeName(varType) || isOwnedPointerTypeName(varType);
        compatibleType = declaredPointerType &&
                         ((valueType == NodeType::POINTER &&
                           canonicalFunctionType(varType) == canonicalFunctionType(inferTypeName(valNode))) ||
                          valNode->type == NodeType::NULO);
    }

    if (!compatibleType) {
        bool isNumericType = (varType == "byte" || varType == "small" || varType == "int" ||
                              varType == "long" || varType == "float" || varType == "double");
        bool isLiteral = (valNode->type == NodeType::NUMBER || valNode->type == NodeType::NUMBER_BYTE ||
                          valNode->type == NodeType::NUMBER_SMALL || valNode->type == NodeType::NUMBER_LONG ||
                          valNode->type == NodeType::NUMBER_FLOAT ||
                          valNode->type == NodeType::NUMBER_DOUBLE);

        if (isNumericType && isLiteral && literalFitsInType(valNode->value, varType)) {
        } else if (isNarrowingConversion(varType, valueType)) {
            warn("Possible loss of precision: implicit narrowing from " + nodeTypeToString(valueType) + " to " + varTypeFormatted + " for variable '" +
    varName + "'", valNode->line, valNode->column);
        } else {
            expect("Compile Error: type mismatch; cannot assign " + nodeTypeToString(valueType) + " to variable '" + varName + "' of type " +
    varTypeFormatted, valNode->line, valNode->column);
        }
    }

    SymbolInfo info;
    info.type = varType;
    info.isConst = idNode->isConst;
    info.isSticky = idNode->isSticky;
    info.stickyUsed = idNode->stickyUsed;
    info.isNullable = idNode->isNullable || isOwnedPointerTypeName(varType);

    if (isOwnedPointerTypeName(varType) || directAllocation) {
        info.status = Status::Owned;
    }

    if (!info.isNullable && valueIsNullable) {
        expect("Compile Error: cannot assign nullable value to non-nullable variable '" + varName + "' of type " + varTypeFormatted, valNode->line, valNode->column);
    }

    if (!symbolTable.declare(varName, info)) {
        expect("Compile Error: variable '" + varName + "' is already declared in this scope", idNode->line, idNode->column);
    }
}


NodeType SemanticAnalyzer::inferType(const ASTNode* node) {
    if (!node) return NodeType::BOND;

    switch (node->type) {
        case NodeType::FUNCTION_CALL: {
            SymbolInfo* functionInfo = visitFunctionCall(node);

            static const std::unordered_map<std::string_view, NodeType> builtins = {
                {"shin", NodeType::TOKEN_STRING},
                {"buffin", NodeType::TOKEN_STRING},
                {"reserve", NodeType::BOOLEAN},
            };

            if (auto it = builtins.find(node->value); it != builtins.end()) {
                return it->second;
            }
            if (node->value == "capacity") {
                return node->resolvedTypeName == "long" ? NodeType::NUMBER_LONG : NodeType::NUMBER;
            }

            if (node->value == "alloc") {
                node->resolvedTypeName = functionInfo->type;
                return NodeType::POINTER;
            }
            if (node->value == "free") {
                return NodeType::BOND;
            }

            if (functionInfo) {
                node->resolvedTypeName = functionInfo->type;
                return mapStringToNodeType(functionInfo->type);
            }

            expect("Compile Error: undefined function '" + node->value + "'", node->line, node->column);
            return NodeType::BOND;
        }

        case NodeType::BINARY_OPERATION: {

            const ASTNode* leftNode = node->children[0].get();
            const ASTNode* rightNode = node->children[1].get();

            NodeType leftType = inferType(leftNode);
            NodeType rightType = inferType(rightNode);

            const bool leftIsPointer = leftType == NodeType::POINTER;
            const bool rightIsPointer = rightType == NodeType::POINTER;
            if (leftIsPointer || rightIsPointer) {
                const std::string leftTypeName = leftIsPointer ? canonicalFunctionType(inferTypeName(leftNode)) : "";
                const std::string rightTypeName = rightIsPointer ? canonicalFunctionType(inferTypeName(rightNode)) : "";
                const bool leftIsOwnedString = isOwnedPointerTypeName(leftTypeName) &&
                                               ownedPointerElementTypeName(leftTypeName) == "string";
                const bool rightIsOwnedString = isOwnedPointerTypeName(rightTypeName) &&
                                                ownedPointerElementTypeName(rightTypeName) == "string";
                if ((leftIsOwnedString || rightIsOwnedString) && node->value != "==" && node->value != "!=") {
                    expect("Compile Error: OwnedPtr<string> does not support pointer arithmetic",
                           node->line, node->column);
                }
                if (node->value == "==" || node->value == "!=") {
                    if (leftIsPointer && rightIsPointer && leftTypeName == rightTypeName) return NodeType::BOOLEAN;
                    if ((leftIsPointer && rightNode->type == NodeType::NULO && isExprNullable(leftNode)) ||
                        (rightIsPointer && leftNode->type == NodeType::NULO && isExprNullable(rightNode))) {
                        return NodeType::BOOLEAN;
                    }
                    expect("Compile Error: pointer equality requires two values with the same pointer type",
                           node->line, node->column);
                }
                if (node->value == "+" && leftIsPointer && isIntegerType(rightType)) {
                    if (isExprNullable(leftNode)) {
                        expect("Compile Error: pointer arithmetic requires a non-nullable pointer; check it against nulo first",
                               node->line, node->column);
                    }
                    node->resolvedTypeName = leftTypeName;
                    return NodeType::POINTER;
                }
                if (node->value == "+" && rightIsPointer && isIntegerType(leftType)) {
                    if (isExprNullable(rightNode)) {
                        expect("Compile Error: pointer arithmetic requires a non-nullable pointer; check it against nulo first",
                               node->line, node->column);
                    }
                    node->resolvedTypeName = rightTypeName;
                    return NodeType::POINTER;
                }
                if (node->value == "-" && leftIsPointer && isIntegerType(rightType)) {
                    if (isExprNullable(leftNode)) {
                        expect("Compile Error: pointer arithmetic requires a non-nullable pointer; check it against nulo first",
                               node->line, node->column);
                    }
                    node->resolvedTypeName = leftTypeName;
                    return NodeType::POINTER;
                }
                if (node->value == "-" && leftIsPointer && rightIsPointer && leftTypeName == rightTypeName) {
                    if (isExprNullable(leftNode) || isExprNullable(rightNode)) {
                        expect("Compile Error: pointer arithmetic requires non-nullable pointers; check them against nulo first",
                               node->line, node->column);
                    }
                    node->resolvedTypeName = "long";
                    return NodeType::NUMBER_LONG;
                }
                expect("Compile Error: invalid operation '" + node->value + "' for pointer operands",
                       node->line, node->column);
            }

            if (node->value != "==" && node->value != "!=" && node->value != "sino") {
                if (isExprNullable(leftNode) || isExprNullable(rightNode)) {
                    expect("Compile Error: arithmetic/logical operator '" + node->value + "' cannot be applied to non-nulo types", node->line, node->column);
                }
            }

            if (leftType == NodeType::TOKEN_STRING || rightType == NodeType::TOKEN_STRING) {
                expect("Compile Error: Operator '" + node->value + "' is not supported for type 'string'", node->line, node->column);
            }

            if (node->value == "/") {
                checkDivisionByZero(node->children[1].get(), node->line, node->column);
            }

            if (node->value == "sino") {
                NodeType leftType = inferType(node->children[0].get());
                NodeType rightType = inferType(node->children[1].get());

                if (leftType != rightType) {
                    expect("Compile Error: type mismatch in 'sino' operator; left and right operands must have compatible base types", node->line, node->column);
                }
                return leftType;
            }

            if (node->value == "==" || node->value == ">" || node->value == "<" || node->value == ">=" || node->value == "<=" || node->value == "!=") return NodeType::BOOLEAN;

            // Use type promotion based on priority
            return promoteTypes(leftType, rightType);
        }

        case NodeType::IDENTIFIER: {
            if (SymbolInfo* info = symbolTable.lookup(node->value)) {
                if (info->status == Status::Released) {
                    expect("Compile Error: allocation handle '" + node->value + "' was used after free",
                           node->line, node->column);
                }
                if (info->status == Status::Moved) {
                    expect("Compile Error: allocation handle '" + node->value + "' was used after move",
                           node->line, node->column);
                }
                node->resolvedTypeName = info->type;
                return mapStringToNodeType(info->type);
            }
            expect("Compile Error: variable '" + node->value + "' is not declared in this scope", node->line, node->column);
            return NodeType::BOND;
        }

        case NodeType::NULO_WITH_REASON:
            return NodeType::NULO;

        case NodeType::ARRAY_ACCESS: {
            visitArrayAccess(node);
            const ASTNode* arrayExpr = node->children[0].get();
            if (arrayExpr->type == NodeType::IDENTIFIER) {
                SymbolInfo* info = symbolTable.lookup(arrayExpr->value);
                if (info && info->isArray) {
                    node->resolvedTypeName = info->elementType;
                    return mapStringToNodeType(info->elementType);
                }
                if (info && !info->isNullable && isSupportedPointerTypeName(info->type)) {
                    node->resolvedTypeName = isOwnedPointerTypeName(info->type)
                                                 ? ownedPointerElementTypeName(info->type)
                                                 : pointerElementTypeName(info->type);
                    return mapStringToNodeType(node->resolvedTypeName);
                }
            }
            return NodeType::BOND;
        }

        case NodeType::ADDRESS_OF: {
            if (node->children.empty()) return NodeType::BOND;
            const ASTNode* operand = node->children[0].get();
            if (operand->type != NodeType::IDENTIFIER && operand->type != NodeType::ARRAY_ACCESS) {
                expect("Compile Error: address-of requires a modifiable l-value", node->line, node->column);
                return NodeType::BOND;
            }

            if (operand->type == NodeType::ARRAY_ACCESS) {
                visitArrayAccess(operand);
            }

            const ASTNode* identifier = operand->type == NodeType::ARRAY_ACCESS
                                            ? operand->children[0].get()
                                            : operand;
            SymbolInfo* info = identifier && identifier->type == NodeType::IDENTIFIER
                                   ? symbolTable.lookup(identifier->value)
                                   : nullptr;
            if (info && info->isConst) {
                expect("Compile Error: cannot take the address of constant '" + identifier->value + "'",
                       node->line, node->column);
            }

            const std::string operandType = inferTypeName(operand);
            if (isExprNullable(operand) || !isSupportedPointerTypeName("Ptr<" + operandType + ">")) {
                expect("Compile Error: address-of requires a mutable l-value of a supported value type",
                       node->line, node->column);
            }
            node->resolvedTypeName = "Ptr<" + canonicalFunctionType(operandType) + ">";
            return NodeType::POINTER;
        }

        case NodeType::DEREFERENCE: {
            if (node->children.empty()) return NodeType::BOND;
            const ASTNode* operand = node->children[0].get();
            const std::string pointerType = inferTypeName(operand);
            if (isExprNullable(operand) || !isSupportedPointerTypeName(pointerType)) {
                expect("Compile Error: dereference requires a non-nullable pointer to a supported value type",
                       node->line, node->column);
                return NodeType::BOND;
            }
            node->resolvedTypeName = pointerElementTypeName(pointerType);
            return mapStringToNodeType(node->resolvedTypeName);
        }

        case NodeType::ARRAY_LITERAL: {
            if (node->children.empty()) {
                return NodeType::BOND;
            }
            return inferType(node->children[0].get());
        }

        default:
            return node->type;
    }
}

std::string SemanticAnalyzer::inferTypeName(const ASTNode* node) {
    if (!node) return "bond";
    const NodeType type = inferType(node);
    if (!node->resolvedTypeName.empty()) {
        return canonicalFunctionType(node->resolvedTypeName);
    }

    switch (type) {
        case NodeType::NUMBER: return "int";
        case NodeType::NUMBER_BYTE: return "byte";
        case NodeType::NUMBER_SMALL: return "small";
        case NodeType::NUMBER_LONG: return "long";
        case NodeType::NUMBER_FLOAT: return "float";
        case NodeType::NUMBER_DOUBLE: return "double";
        case NodeType::TOKEN_STRING: return "string";
        case NodeType::BOOLEAN: return "boolean";
        case NodeType::NULO: return "nulo";
        case NodeType::POINTER: return "pointer";
        case NodeType::ARRAY_DECLARATION: return "array";
        default: return "bond";
    }
}


bool SemanticAnalyzer::isCompatible(const std::string& declaredType, NodeType valueType) {
    if ((isPointerTypeName(declaredType) || isOwnedPointerTypeName(declaredType)) &&
        isSupportedPointerTypeName(declaredType) &&
        valueType == NodeType::POINTER) return true;
    if (declaredType == "byte" && (valueType == NodeType::NUMBER_BYTE || valueType == NodeType::NULO)) return true;
    if (declaredType == "small" && (valueType == NodeType::NUMBER_SMALL || valueType == NodeType::NULO)) return true;
    if (declaredType == "int" && (valueType == NodeType::NUMBER || valueType == NodeType::NULO)) return true;
    if (declaredType == "long" && (valueType == NodeType::NUMBER_LONG || valueType == NodeType::NULO)) return true;
    if (declaredType == "float" && (valueType == NodeType::NUMBER_FLOAT || valueType == NodeType::NULO)) return true;
    if (declaredType == "double" && (valueType == NodeType::NUMBER_DOUBLE || valueType == NodeType::NULO)) return true;
    if (declaredType == "string" && (valueType == NodeType::TOKEN_STRING || valueType == NodeType::NULO)) return true;
    if ((declaredType == "boolean" || declaredType == "bool") && valueType == NodeType::BOOLEAN) return true;
    return false;
}

void SemanticAnalyzer::expect(std::string msg, int line, int column) {
    std::stringstream stream;
    if (!currentFilePath.empty()) {
        stream << currentFilePath;
        if (line > 0) {
            stream << " at " << line << ":" << column << "\n";
        }
    }
    stream << msg;
    if (currentFilePath.empty() && line > 0) {
        stream << " at " << line << ":" << column;
    }
    stream << std::endl;
    throw ParseError(stream.str());
}

void SemanticAnalyzer::warn(std::string msg, int line, int column) {
    std::stringstream stream;
    stream << "Warning: " << msg;
    if (!currentFilePath.empty()) {
        stream << " in " << currentFilePath;
    }
    if (line > 0) {
        stream << " at " << line << ":" << column;
    }
    stream << std::endl;
    std::cerr << stream.str();
}

bool SemanticAnalyzer::isNarrowingConversion(const std::string& declaredType, NodeType valueType) {
    NodeType declaredNodeType;
    if (declaredType == "byte") declaredNodeType = NodeType::NUMBER_BYTE;
    else if (declaredType == "small") declaredNodeType = NodeType::NUMBER_SMALL;
    else if (declaredType == "int") declaredNodeType = NodeType::NUMBER;
    else if (declaredType == "long") declaredNodeType = NodeType::NUMBER_LONG;
    else if (declaredType == "float") declaredNodeType = NodeType::NUMBER_FLOAT;
    else if (declaredType == "double") declaredNodeType = NodeType::NUMBER_DOUBLE;
    else return false;
    int declaredPri = getTypePriority(declaredNodeType);
    int valuePri = getTypePriority(valueType);

    return (declaredPri >= 0 && valuePri >= 0 && valuePri > declaredPri);
}

bool SemanticAnalyzer::literalFitsInType(const std::string& literalValue, const std::string& targetType) {
    if (targetType == "byte") {
        try {
            long long val = std::stoll(literalValue);
            return val >= -128 && val <= 127;
        } catch (...) {
            return false;
        }
    }
    if (targetType == "small") {
        try {
            long long val = std::stoll(literalValue);
            return val >= -32768 && val <= 32767;
        } catch (...) {
            return false;
        }
    }
    if (targetType == "int") {
        try {
            long long val = std::stoll(literalValue);
            return val >= -2147483648LL && val <= 2147483647LL;
        } catch (...) {
            return false;
        }
    }
    return true;
}

void SemanticAnalyzer::declareSymbol(const ASTNode *node, bool isConst, bool stickyUsed, bool isSticky) {
    std::string idNode = node->children[0]->value;
    std::string typeNode = node->children[1]->value;
    SymbolInfo info;
    info.type = typeNode;
    info.isConst = isConst;
    info.isSticky = isSticky;
    info.stickyUsed = stickyUsed;
    symbols[idNode] = info;

}

void SemanticAnalyzer::visitAssignment(const ASTNode* node) {
    const ASTNode* target  = node->children[0].get();
    const ASTNode* value = node->children[1].get();

    if (target->type == NodeType::DEREFERENCE) {
        inferType(target);
        const NodeType valueType = inferType(value);
        const std::string targetType = target->resolvedTypeName;
        const std::string pointerType = inferTypeName(target->children[0].get());
        if (isOwnedPointerTypeName(pointerType) &&
            ownedPointerElementTypeName(pointerType) == "string") {
            expect("Compile Error: cannot assign through OwnedPtr<string>",
                   target->line, target->column);
        }
        if (value->type == NodeType::NULO || isExprNullable(value)) {
            expect("Compile Error: cannot assign a nullable value through '" +
                       inferTypeName(target->children[0].get()) + "'",
                   value->line, value->column);
        }
        bool compatibleType = isCompatible(targetType, valueType);
        if (isPointerTypeName(targetType) || valueType == NodeType::POINTER) {
            compatibleType = isPointerTypeName(targetType) && valueType == NodeType::POINTER &&
                             canonicalFunctionType(targetType) == canonicalFunctionType(inferTypeName(value));
        }
        if (!compatibleType) {
            const bool isNumericTarget = targetType == "byte" || targetType == "small" ||
                                         targetType == "int" || targetType == "long" ||
                                         targetType == "float" || targetType == "double";
            const bool isLiteral = value->type == NodeType::NUMBER || value->type == NodeType::NUMBER_BYTE ||
                                   value->type == NodeType::NUMBER_SMALL || value->type == NodeType::NUMBER_LONG ||
                                   value->type == NodeType::NUMBER_FLOAT || value->type == NodeType::NUMBER_DOUBLE;
            if (isNumericTarget && isLiteral && literalFitsInType(value->value, targetType)) {
            } else if (isNarrowingConversion(targetType, valueType)) {
                warn("Possible loss of precision when assigning through '" +
                         inferTypeName(target->children[0].get()) + "'",
                     value->line, value->column);
            } else {
                expect("Compile Error: cannot assign '" + inferTypeName(value) +
                       "' through '" + inferTypeName(target->children[0].get()) + "'",
                       value->line, value->column);
            }
        }
        return;
    }

    if (target->type == NodeType::ARRAY_ACCESS) {
        visitArrayElementAssignment(target, value);
        return;
    }

    visitVariableAssignment(target, value);
}

SymbolInfo* SemanticAnalyzer::visitFunctionCall(const ASTNode* node) {
    std::string funcName = node->value;
    node->resolvedFunctionName.clear();

    if (funcName == "abortar") {
        if (node->children.size() != 1) {
            expect("Compile Error: function 'abortar' expects only one argument");
        }
        const ASTNode* messageArg = node->children[0].get();
        if (messageArg->type != NodeType::TOKEN_STRING) {
            expect("Compile Error: function 'abortar' accepts only string argument",
                   messageArg->line, messageArg->column);
        }

        return nullptr;
    }

    if (funcName == "getReason" && node->children.size() == 1 &&
        node->children[0]->type == NodeType::IDENTIFIER) {
        SymbolInfo* argument = symbolTable.lookup(node->children[0]->value);
        if (argument && isOwnedPointerTypeName(argument->type)) {
            if (argument->status == Status::Released) {
                expect("Compile Error: allocation handle '" + node->children[0]->value + "' was used after free",
                       node->children[0]->line, node->children[0]->column);
            }
            if (argument->status == Status::Moved) {
                expect("Compile Error: allocation handle '" + node->children[0]->value + "' was used after move",
                       node->children[0]->line, node->children[0]->column);
            }
            node->resolvedFunctionName = "getReasonOwnedPtr";
            builtinAllocationInfo = SymbolInfo{};
            builtinAllocationInfo.type = "string";
            return &builtinAllocationInfo;
        }
    }

    if (funcName == "alloc") {
        if (node->typeArgumentName.empty()) {
            expect("Compile Error: alloc requires an explicit element type, for example alloc<int>(count)",
                   node->line, node->column);
        }

        const std::string& elementType = node->typeArgumentName;
        const bool supportedElementType = elementType == "byte" || elementType == "small" ||
                                          elementType == "int" || elementType == "long" ||
                                          elementType == "float" || elementType == "double" ||
                                          elementType == "bool" || elementType == "boolean";
        if (!supportedElementType) {
            expect("Compile Error: alloc supports only byte, small, int, long, float, double, and bool elements",
                   node->line, node->column);
        }
        if (node->children.size() != 1) {
            expect("Compile Error: alloc<T> expects exactly one element-count argument",
                   node->line, node->column);
        }

        const NodeType countType = inferType(node->children[0].get());
        const bool integerCount = countType == NodeType::NUMBER_BYTE || countType == NodeType::NUMBER_SMALL ||
                                  countType == NodeType::NUMBER || countType == NodeType::NUMBER_LONG;
        if (!integerCount || isExprNullable(node->children[0].get())) {
            expect("Compile Error: alloc element count must be a non-nullable integer",
                   node->children[0]->line, node->children[0]->column);
        }

        node->resolvedTypeName = "OwnedPtr<" + elementType + ">";
        builtinAllocationInfo = SymbolInfo{};
        builtinAllocationInfo.type = node->resolvedTypeName;
        builtinAllocationInfo.isNullable = true;
        return &builtinAllocationInfo;
    }

    if (funcName == "free") {
        if (node->children.size() != 1) {
            expect("Compile Error: free expects exactly one OwnedPtr allocation handle",
                   node->line, node->column);
        }

        const ASTNode* argument = node->children[0].get();
        if (argument->type == NodeType::NULO) {
            return nullptr;
        }
        if (argument->type != NodeType::IDENTIFIER) {
            expect("Compile Error: free accepts only an allocation variable or nulo",
                   argument->line, argument->column);
        }

        SymbolInfo* handle = symbolTable.lookup(argument->value);
        if (!handle) {
            expect("Compile Error: variable '" + argument->value + "' is not declared in this scope",
                   argument->line, argument->column);
        }
        if (!isOwnedPointerTypeName(handle->type) || !isSupportedPointerTypeName(handle->type)) {
            expect("Compile Error: free can only release an OwnedPtr",
                   argument->line, argument->column);
        }
        if (handle->status == Status::Released) {
            expect("Compile Error: allocation handle '" + argument->value + "' was already freed",
                   argument->line, argument->column);
        }
        if (handle->status != Status::Owned) {
            expect("Compile Error: free can only release an OwnedPtr",
                   argument->line, argument->column);
        }

        handle->status = Status::Released;
        if (handle->isNarrowedAlias) {
            if (SymbolInfo* originalHandle = symbolTable.lookupOriginal(argument->value)) {
                originalHandle->status = Status::Released;
            }
        }
        return nullptr;
    }

    if (funcName == "buffin") {
        if (node->children.empty() || node->children.size() > 2) {
            expect("Compile Error: function 'buffin' expects an OwnedPtr<byte> buffer and an optional string prompt",
                   node->line, node->column);
        }

        const ASTNode* bufferNode = node->children[0].get();
        if (bufferNode->type != NodeType::IDENTIFIER) {
            expect("Compile Error: function 'buffin' accepts only an OwnedPtr<byte> variable as its buffer",
                   bufferNode->line, bufferNode->column);
        }

        SymbolInfo* bufferInfo = symbolTable.lookup(bufferNode->value);
        if (!bufferInfo) {
            expect("Compile Error: variable '" + bufferNode->value + "' is not declared in this scope",
                   bufferNode->line, bufferNode->column);
        }
        if (!isOwnedPointerTypeName(bufferInfo->type) ||
            ownedPointerElementTypeName(bufferInfo->type) != "byte") {
            expect("Compile Error: function 'buffin' requires an OwnedPtr<byte> buffer",
                   bufferNode->line, bufferNode->column);
        }
        if (bufferInfo->status == Status::Moved) {
            expect("Compile Error: allocation handle '" + bufferNode->value + "' was used after move",
                   bufferNode->line, bufferNode->column);
        }
        if (bufferInfo->status == Status::Released) {
            expect("Compile Error: allocation handle '" + bufferNode->value + "' was used after free",
                   bufferNode->line, bufferNode->column);
        }

        if (node->children.size() == 2 && node->children[1]->type != NodeType::TOKEN_STRING) {
            expect("Compile Error: function 'buffin' prompt must be a string literal",
                   node->children[1]->line, node->children[1]->column);
        }

        return nullptr;
    }

    if (funcName == "move") {
        if (node->children.size() != 1) {
            expect("Compile Error: move expects exactly one OwnedPtr allocation handle");
            return nullptr;
        }
        const ASTNode* argument = node->children[0].get();

        if (argument->type != NodeType::IDENTIFIER) {
            expect("Compile Error: move accepts only an allocation variable",
                   argument->line, argument->column);
            return nullptr;
        }
        SymbolInfo* handle = symbolTable.lookup(argument->value);

        if (!handle) {
            expect("Compile Error: variable '" + argument->value + "' is not declared in this scope",
                   argument->line, argument->column);
            return nullptr;
        }
        if (!isOwnedPointerTypeName(handle->type) || !isSupportedPointerTypeName(handle->type)) {
            expect("Compile Error: move expects OwnedPtr", argument->line, argument->column);
            return nullptr;
        }
        if (node->ownershipTransferApplied) {
            builtinAllocationInfo = SymbolInfo{};
            builtinAllocationInfo.type = node->resolvedTypeName;
            builtinAllocationInfo.isNullable = true;
            builtinAllocationInfo.status = Status::Owned;
            return &builtinAllocationInfo;
        }
        if (handle->status == Status::Moved) {
            expect("Compile Error: allocation handle '" + argument->value + "' was already moved", argument->line, argument->column);
            return nullptr;
        }
        if (handle->status == Status::Released) {
            expect("Compile Error: allocation handle '" + argument->value + "' was freed", argument->line, argument->column);
            return nullptr;
        }
        if (handle->status != Status::Owned) {
            expect("Compile Error: move expects an active OwnedPtr", argument->line, argument->column);
            return nullptr;
        }

        node->resolvedTypeName = handle->type;
        handle->status = Status::Moved;
        if (handle->isNarrowedAlias) {
            if (SymbolInfo* originalHandle = symbolTable.lookupOriginal(argument->value)) {
                originalHandle->status = Status::Moved;
            }
        }
        node->ownershipTransferApplied = true;
        builtinAllocationInfo = SymbolInfo{};
        builtinAllocationInfo.type = node->resolvedTypeName;
        builtinAllocationInfo.isNullable = true;
        builtinAllocationInfo.status = Status::Owned;
        return &builtinAllocationInfo;

    }

    for (const auto& argument : node->children) {
        if (containsAllocationCall(argument.get())) {
            expect("Compile Error: alloc<T> cannot be nested in a function argument",
                   argument->line, argument->column);
        }
        if (argument->type == NodeType::IDENTIFIER && funcName != "capacity" && funcName != "reserve") {
            if (SymbolInfo* info = symbolTable.lookup(argument->value); info && info->status == Status::Owned) {
                expect("Compile Error: an OwnedPtr cannot be copied or passed to a function without move(owner)",
                       argument->line, argument->column);
            }
        }
    }

    if (funcName == "shout") {
        for (const auto& argument : node->children) {
            if (inferType(argument.get()) == NodeType::POINTER) {
                expect("Compile Error: 'shout' cannot print a pointer value as a string",
                       argument->line, argument->column);
            }
        }
        return nullptr;
    }

    if (funcName == "capacity") {
        if (node->children.size() != 1) {
            expect("Compile Error: function 'capacity' must be called with a single argument");
            return nullptr;
        }

        const ASTNode* argument = node->children[0].get();
        if (argument->type != NodeType::IDENTIFIER) {
            expect("Compile Error: function 'capacity' accepts only array or OwnedPtr arguments",
                   argument->line, argument->column);
            return nullptr;
        }

        SymbolInfo* info = symbolTable.lookup(argument->value);
        if (!info) {
            expect("Compile Error: invalid argument '" + argument->value + "'", argument->line, argument->column);
            return nullptr;
        }
        if (isOwnedPointerTypeName(info->type)) {
            if (info->status == Status::Released) {
                expect("Compile Error: allocation handle '" + argument->value + "' was used after free",
                       argument->line, argument->column);
            } else if (info->status == Status::Moved) {
                expect("Compile Error: allocation handle '" + argument->value + "' was used after move",
                       argument->line, argument->column);
            }
            node->resolvedTypeName = "long";
        } else if (!info->isArray) {
            expect("Compile Error: function 'capacity' accepts only array or OwnedPtr arguments",
                   argument->line, argument->column);
        } else {
            node->resolvedTypeName = "int";
        }
        return nullptr;
    }

    if (funcName == "reserve") {
        if (node->children.size() != 2) {
            expect("Compile Error: reserve expects an OwnedPtr variable and an element capacity",
                   node->line, node->column);
            return nullptr;
        }

        const ASTNode* ownerNode = node->children[0].get();
        if (ownerNode->type != NodeType::IDENTIFIER) {
            expect("Compile Error: reserve accepts only an OwnedPtr variable",
                   ownerNode->line, ownerNode->column);
            return nullptr;
        }

        SymbolInfo* owner = symbolTable.lookup(ownerNode->value);
        if (!owner) {
            expect("Compile Error: variable '" + ownerNode->value + "' is not declared in this scope",
                   ownerNode->line, ownerNode->column);
            return nullptr;
        }
        if (!isOwnedPointerTypeName(owner->type) || !isSupportedPointerTypeName(owner->type) ||
            ownedPointerElementTypeName(owner->type) == "string" ||
            isPointerTypeName(ownedPointerElementTypeName(owner->type)) ||
            isOwnedPointerTypeName(ownedPointerElementTypeName(owner->type))) {
            expect("Compile Error: reserve supports only OwnedPtr of scalar allocation types",
                   ownerNode->line, ownerNode->column);
            return nullptr;
        }
        ownerNode->resolvedTypeName = owner->type;
        if (owner->isConst) {
            expect("Compile Error: cannot reserve a constant allocation handle '" + ownerNode->value + "'",
                   ownerNode->line, ownerNode->column);
        }
        if (owner->status == Status::Released) {
            expect("Compile Error: allocation handle '" + ownerNode->value + "' was used after free",
                   ownerNode->line, ownerNode->column);
        } else if (owner->status == Status::Moved) {
            expect("Compile Error: allocation handle '" + ownerNode->value + "' was used after move",
                   ownerNode->line, ownerNode->column);
        }

        const NodeType countType = inferType(node->children[1].get());
        if (!isIntegerType(countType) || isExprNullable(node->children[1].get())) {
            expect("Compile Error: reserve capacity must be a non-nullable integer",
                   node->children[1]->line, node->children[1]->column);
        }

        node->resolvedTypeName = "bool";
        builtinAllocationInfo = SymbolInfo{};
        builtinAllocationInfo.type = "bool";
        return &builtinAllocationInfo;
    }

    if (funcName == "shin") {
        if (node->children.size() > 1) {
            expect("Compile Error: function 'shin' does not accept more than 1 argument", node->line, node->column);
        }

        for (const auto& argument : node->children) {
            if (argument->type != NodeType::TOKEN_STRING) {
                expect("Compile Error: function 'shin' accepts only string arguments", argument->line, argument->column);
            }
        }

        return nullptr;
    }

    std::vector<SymbolInfo>* overloads = symbolTable.lookupFunctionOverloads(funcName);
    if (!overloads) {
        expect("Compile Error: function '" + funcName + "' is not declared", node->line, node->column);
        return nullptr;
    }


    std::vector<ViableOverload> viableOverloads = findViableOverloads(node, overloads);

    std::vector<ViableOverload> accessible;
    std::vector<ViableOverload> inaccessiblePrivate;

    for (const ViableOverload& candidate : viableOverloads) {
        const SymbolInfo& function = *candidate.info;
        if (isCallableFromCurrentFile(function)) {
            accessible.push_back(candidate);
        } else {
            inaccessiblePrivate.push_back(candidate);
        }
    }

    std::ostringstream argumentTypes;
    for (size_t i = 0; i < node->children.size(); ++i) {
        if (i > 0) argumentTypes << ", ";
        argumentTypes << "'" << inferTypeName(node->children[i].get()) << "'";
    }
    const std::string argumentDescription = "(" + argumentTypes.str() + ")";

    if (accessible.empty() && !inaccessiblePrivate.empty()) {
        expect("\n Compile Error: private function '" + funcName + "' is not accessible from this file  ", node->line, node->column);
    }

    if (accessible.empty() && inaccessiblePrivate.empty()) {
        expect("Compile Error: no matching overload for function '" + funcName +
               "' with argument types " + argumentDescription, node->line, node->column);
        return nullptr;
    }

    const int bestScore = std::min_element(accessible.begin(), accessible.end(),
        [](const ViableOverload& left, const ViableOverload& right) { return left.score < right.score; })->score;
    SymbolInfo* selected = nullptr;
    for (const ViableOverload& candidate : accessible) {
        if (candidate.score != bestScore) continue;
        if (selected) {
            expect("Compile Error: call to overloaded function '" + funcName + "' is ambiguous for argument types " +
                   argumentDescription, node->line, node->column);
            return nullptr;
        }
        selected = candidate.info;
    }

    if (selected->isExternalFunction) {
        for (size_t i = 0; i < node->children.size() && i < selected->args.size(); ++i) {
            const ASTNode* argument = node->children[i].get();
            if (!isOwnedPointerTypeName(selected->args[i]) || argument->type == NodeType::NULO) {
                continue;
            }

            const bool isExplicitMove = argument->type == NodeType::FUNCTION_CALL &&
                                        argument->value == "move" && argument->children.size() == 1 &&
                                        argument->children[0]->type == NodeType::IDENTIFIER;
            if (!isExplicitMove) {
                expect("Compile Error: passing an OwnedPtr to an externo function requires move(owner)",
                       argument->line, argument->column);
            }
        }
    }

    if (selected->isExternalFunction) {
        node->resolvedFunctionName = funcName;
    } else if (selected->isPrivate) {
        node->resolvedFunctionName = manglePrivateFunctionName(
            selected->declarationFilePath, funcName, selected->args);
    } else {
        node->resolvedFunctionName = mangleFunctionName(funcName, selected->args);
    }
    return selected;
}

void SemanticAnalyzer::visitFunctionDeclaration(const ASTNode* node) {
    const std::string& funcName = node->value;
    std::string returnType = node->children[0]->value;

    bool returnIsNullable = false;
    if (!returnType.empty() && returnType.back() == '?') {
        returnIsNullable = true;
        returnType.pop_back();
    }

    currentFunctionName = funcName;
    currentFunctionReturnType = returnType;
    currentFunctionIsNullable = returnIsNullable || isOwnedPointerTypeName(returnType);

    SymbolInfo info;
    info.type = returnType;
    info.isNullable = currentFunctionIsNullable;

    const ASTNode* paramsNode = (node->children.size() > 2) ? node->children[1].get() : nullptr;

    if (paramsNode) {
        for (const auto& paramNode : paramsNode->children) {
            std::string pType = paramNode->children[1]->value;
            bool pNullable = false;
            if (!pType.empty() && pType.back() == '?') {
                pNullable = true;
                pType.pop_back();
            }
            info.args.push_back(pType);
            info.argsNullable.push_back(pNullable || isOwnedPointerTypeName(pType));
        }
    }

    const ASTNode* bodyNode = node->children.back().get();
    validateFunctionReturnRequirements(node, bodyNode,returnIsNullable);

    symbolTable.enterScope();

    if (paramsNode) {
        for (size_t i = 0; i < paramsNode->children.size(); ++i) {
            const auto& param = paramsNode->children[i];
            const std::string& paramName = param->children[0]->value;
            std::string paramType = param->children[1]->value;
            bool isParamNullable = info.argsNullable[i];

            if (!paramType.empty() && paramType.back() == '?') {
                paramType.pop_back();
            }

            SymbolInfo paramInfo;
            paramInfo.type = paramType;
            paramInfo.isNullable = isParamNullable || isOwnedPointerTypeName(paramType);
            if (isOwnedPointerTypeName(paramType)) {
                paramInfo.status = Status::Owned;
            }

            if (!symbolTable.declare(paramName, paramInfo)) {
                expect("Compile Error: redeclaration of parameter '" + paramName + "'", param->line, param->column);
            }
        }
    }

    visit(bodyNode);

    symbolTable.exitScope();
}

void SemanticAnalyzer::visitArrayDeclaration(const ASTNode* node) {


    if (node->children.size() < 2) {
        expect("Compile Error: array declaration is missing type or initializer", node->line, node->column);
        return;
    }

    const ASTNode* arrayTypeNode = node->children[0].get();
    const ASTNode* arrayLiteralNode = node->children[1].get();

    std::string varName = node->value;
    std::string elementType = arrayTypeNode->value;
    std::string arrSizeVal = arrayTypeNode->children[0]->value;

    int arrSize = std::stoi(arrSizeVal);

    if (arrayLiteralNode->children.size() > arrSize) {
        expect("Compile Error: array initializer size exceeds declared size", node->line, node->column);
    }


    bool isNullable = node->isNullable;

    bool validElementType = (elementType == "byte" || elementType == "small" || elementType == "int" ||
                             elementType == "long" || elementType == "float" || elementType == "double" ||
                             elementType == "string" || elementType == "boolean" || elementType == "bool");
    if (!validElementType) {
        expect("Compile Error: invalid array element type '" + elementType + "'", node->line, node->column);
        return;
    }

    int arraySize = 0;
    if (arrayTypeNode->children.size() > 0) {
        const ASTNode* sizeNode = arrayTypeNode->children[0].get();
        if (sizeNode->type == NodeType::NUMBER || sizeNode->type == NodeType::NUMBER_BYTE ||
            sizeNode->type == NodeType::NUMBER_SMALL || sizeNode->type == NodeType::NUMBER_LONG) {
            try {
                arraySize = std::stoi(sizeNode->value);
            } catch (...) {
                expect("Compile Error: invalid array size '" + sizeNode->value + "'", sizeNode->line, sizeNode->column);
                return;
            }
        } else {
            expect("Compile Error: array size must be a numeric literal", sizeNode->line, sizeNode->column);
            return;
        }
    }

    if (arraySize <= 0) {
        expect("Compile Error: array size must be greater than 0", node->line, node->column);
        return;
    }

    for (const auto& elem : arrayLiteralNode->children) {

        NodeType elemType = inferType(elem.get());

        if (elem->type == NodeType::IDENTIFIER) {
            SymbolInfo* identifierNode = symbolTable.lookup(elem->value);
            if (identifierNode->isNullable) {
                expect("Compile Error: cannot assign nulo variable to array element of type '" + elementType + "'", elem->line, elem->column);
            }

            return;
        }

        if (!isNullable && elem->type == NodeType::NULO) {
            expect("Compile Error: cannot assign nulo to array element of type '" + elementType + "'", elem->line, elem->column);
        }

        if (!isCompatible(elementType, elemType)) {
            bool isLiteral = (elem->type == NodeType::NUMBER || elem->type == NodeType::NUMBER_BYTE ||
                              elem->type == NodeType::NUMBER_SMALL || elem->type == NodeType::NUMBER_LONG ||
                              elem->type == NodeType::NUMBER_FLOAT || elem->type == NodeType::NUMBER_DOUBLE );

            if (elem->type != NodeType::TOKEN_STRING && elementType == "string") {
                expect("Compile Error: cannot assign " + nodeTypeToString(elemType) +
                   " to array element of type '" + elementType + "'", elem->line, elem->column);
            }

            if (isLiteral && literalFitsInType(elem->value, elementType)) {
            } else if (isNarrowingConversion(elementType, elemType)) {
                warn("Possible loss of precision: implicit narrowing from " + nodeTypeToString(elemType) +
                     " to '" + elementType + "' in array initializer", elem->line, elem->column);
            } else {
                expect("Compile Error: cannot assign " + nodeTypeToString(elemType) +
                       " to array element of type '" + elementType + "'", elem->line, elem->column);
            }
        }
    }

    SymbolInfo info;
    info.type = elementType + "[]";
    info.isArray = true;
    info.elementType = elementType;
    info.arraySize = arraySize;
    info.isConst = node->isConst;
    info.isSticky = node->isSticky;
    info.stickyUsed = node->stickyUsed;
    info.isNullable = node->isNullable;

    if (!symbolTable.declare(varName, info)) {
        expect("Compile Error: variable '" + varName + "' is already declared in this scope", node->line, node->column);
    }
}

void SemanticAnalyzer::visitArrayAccess(const ASTNode* node) {


    if (node->children.size() < 2) {
        expect("Compile Error: array access requires an array and an index", node->line, node->column);
        return;
    }

    const ASTNode* arrayExpr = node->children[0].get();
    const ASTNode* indexExpr = node->children[1].get();


    std::string arrayName;
    if (arrayExpr->type == NodeType::IDENTIFIER) {
        arrayName = arrayExpr->value;
        SymbolInfo* info = symbolTable.lookup(arrayName);
        if (!info) {
            expect("Compile Error: variable '" + arrayName + "' is not declared in this scope", arrayExpr->line, arrayExpr->column);
            return;
        }
        const bool isPointerArray = isSupportedPointerTypeName(info->type);
        if (isOwnedPointerTypeName(info->type) && ownedPointerElementTypeName(info->type) == "string") {
            expect("Compile Error: OwnedPtr<string> owns one string and cannot be indexed",
                   node->line, node->column);
            return;
        }
        if (!info->isArray && (!isPointerArray || info->isNullable)) {
            expect("Compile Error: variable '" + arrayName + "' is not an array", arrayExpr->line, arrayExpr->column);
            return;
        }
        if (info->status == Status::Moved) {
            expect("Compile Error: Ownership has been moved ", node->line, node->column);
            return;
        }
        arrayExpr->resolvedTypeName = info->type;
        node->resolvedTypeName = info->isArray ? info->elementType : pointerElementTypeName(info->type);
    } else {
        expect("Compile Error: array access requires a variable name", arrayExpr->line, arrayExpr->column);
        return;
    }

    NodeType indexType = inferType(indexExpr);
    bool indexIsNumeric = (indexType == NodeType::NUMBER || indexType == NodeType::NUMBER_BYTE ||
                           indexType == NodeType::NUMBER_SMALL || indexType == NodeType::NUMBER_LONG);

    if (!indexIsNumeric) {
        expect("Compile Error: array index must be a numeric type, got " + nodeTypeToString(indexType),
               indexExpr->line, indexExpr->column);
        return;
    }

    if (indexExpr->type == NodeType::NUMBER || indexExpr->type == NodeType::NUMBER_BYTE ||
        indexExpr->type == NodeType::NUMBER_SMALL || indexExpr->type == NodeType::NUMBER_LONG) {
        try {
            int idx = std::stoi(indexExpr->value);
            SymbolInfo* info = symbolTable.lookup(arrayName);
            if (info && info->isArray && info->arraySize > 0) {
                if (idx < 0 || idx >= info->arraySize) {
                    warn("Array index " + std::to_string(idx) + " is out of bounds for array '" +
                         arrayName + "' of size " + std::to_string(info->arraySize),
                         indexExpr->line, indexExpr->column);
                }
            }
        } catch (...) {
        }
    }
}






