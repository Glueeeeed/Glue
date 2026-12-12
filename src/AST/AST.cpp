#include "ast.h"
#include <iostream>

void AST::startProgramTree() {
    root = std::make_unique<ASTNode>(NodeType::PROGRAM);
}

std::unique_ptr<ASTNode> AST::makeString(const std::string& value, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::TOKEN_STRING, value, false, false, false, false, false,line, column);
}

std::unique_ptr<ASTNode> AST::makeByte(const std::string& value1, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NUMBER_BYTE, value1, false, false, false, false, false,line, column);
}

std::unique_ptr<ASTNode> AST::makeSmall(const std::string& value1, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NUMBER_SMALL, value1, false, false, false, false, false,line, column);
}

std::unique_ptr<ASTNode> AST::makeNumber(const std::string& value1, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NUMBER, value1, false, false, false, false, false,line, column);
}

std::unique_ptr<ASTNode> AST::makeLong(const std::string& value1, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NUMBER_LONG, value1, false, false, false, false, false,line, column);
}


std::unique_ptr<ASTNode> AST::makeDouble(const std::string& value1, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NUMBER_DOUBLE, value1, false, false, false, false, false,line, column);
}

std::unique_ptr<ASTNode> AST::makeBool(const std::string& value1, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::BOOLEAN, value1, false, false, false, false,false,line, column);
}
std::unique_ptr<ASTNode> AST::makeFloat(const std::string& value1, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NUMBER_FLOAT, value1, false, false, false, false,false,line, column);
}

std::unique_ptr<ASTNode> AST::makeIdentifier(const std::string& name, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::IDENTIFIER, name, false, false, false, false,false,line, column);
}


std::unique_ptr<ASTNode> AST::makeDeclaration(const std::string& name, bool isConst, bool stickyUsed, bool isSticky, bool isNullable, int line, int column ) {
    return std::make_unique<ASTNode>(NodeType::IDENTIFIER, name, isConst, isSticky, stickyUsed, isNullable,false,line, column);
}

std::unique_ptr<ASTNode> AST::makeBinaryOp(const std::string& op, std::unique_ptr<ASTNode> left, std::unique_ptr<ASTNode> right, int line, int column) {
    auto node = std::make_unique<ASTNode>(NodeType::BINARY_OPERATION, op, false, false, false, false,false, line, column);
    node->children.push_back(std::move(left));
    node->children.push_back(std::move(right));
    return node;
}

std::unique_ptr<ASTNode> AST::makeUnaryOp(NodeType type, std::unique_ptr<ASTNode> operand, int line, int column) {
    auto node = std::make_unique<ASTNode>(type, "", false, false, false, false,false, line, column);
    node->children.push_back(std::move(operand));
    return node;
}

std::unique_ptr<ASTNode> AST::makeArrayType(const std::string& elementType, std::unique_ptr<ASTNode> size) {
    auto call = std::make_unique<ASTNode>(NodeType::ARRAY_TYPE, elementType);
    call->children.push_back(std::move(size));
    return call;
}
std::unique_ptr<ASTNode> AST::makeArrayLiteral(std::vector<std::unique_ptr<ASTNode>> elements) {
    auto call = std::make_unique<ASTNode>(NodeType::ARRAY_LITERAL);
    for (auto& element : elements)
        call->children.push_back(std::move(element));
    return call;
}
std::unique_ptr<ASTNode> AST::makeArrayAccess(std::unique_ptr<ASTNode> array, std::unique_ptr<ASTNode> index) {
    auto call = std::make_unique<ASTNode>(NodeType::ARRAY_ACCESS);
    call->children.push_back(std::move(array));
    call->children.push_back(std::move(index));
    return call;
}



std::unique_ptr<ASTNode> AST::makeType(const std::string &name, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::TYPE, name, false, false, false, false,false,line, column);
}

std::unique_ptr<ASTNode> AST::makeNulo(const std::string& name, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NULO, name, false, false, false,  true,false,line, column);
}

std::unique_ptr<ASTNode> AST::makeParameter(const std::string& name, const std::string& type) {
    auto pDecl = std::make_unique<ASTNode>(NodeType::PARAMETER, name);
    pDecl->children.push_back(makeIdentifier(name));
    pDecl->children.push_back(makeType(type));
    return pDecl;
}

std::unique_ptr<ASTNode> AST::makeNuloWithReason( const std::string& reason, int line, int column) {
    return std::make_unique<ASTNode>(NodeType::NULO_WITH_REASON, reason, false, false, false,  true,false,line, column);
}

void AST::addChild(std::unique_ptr<ASTNode> child) {
    root->children.push_back(std::move(child));
}

std::unique_ptr<ASTNode>  AST::addArrayDeclaration(std::unique_ptr<ASTNode> arrayType, const std::string& name, std::unique_ptr<ASTNode> literals, int line, int column) {
    auto arrayDecl = std::make_unique<ASTNode>(NodeType::ARRAY_DECLARATION, name, false, false, false, false, line, column);
    arrayDecl->children.push_back(std::move(arrayType));
    arrayDecl->children.push_back(std::move(literals));
    return arrayDecl;
}

void AST::addAssignment(const std::string& var, std::unique_ptr<ASTNode> expr, int line, int column) {
    auto assign = std::make_unique<ASTNode>(NodeType::ASSIGNMENT, "", false, false, false, false, line, column);
    assign->children.push_back(makeIdentifier(var, line, column));
    assign->children.push_back(std::move(expr));
    addChild(std::move(assign));
}

void AST::addDeclaration(const std::string& var, std::unique_ptr<ASTNode> expr, std::string type, bool isConst, bool stickyUsed, bool isSticky, bool isNullable, int line, int column) {
    auto assign = std::make_unique<ASTNode>(NodeType::DECLARATION, "", false, false, false, isNullable,line, column);
    assign->children.push_back(makeDeclaration(var, isConst,  stickyUsed,  isSticky, line, column));
    assign->children.push_back(makeType(type, line, column));
    assign->children.push_back(std::move(expr));
    addChild(std::move(assign));
}

void AST::addFunctionDefinition(std::string name, bool isPrivate, std::string returnType, std::unique_ptr<ASTNode> params, std::unique_ptr<ASTNode> body) {
    auto func = std::make_unique<ASTNode>(NodeType::FUNCTION_DECLARATION, name,
                                          false, false, false, false, isPrivate);
    func->children.push_back(makeType(returnType));
    func->children.push_back(std::move(params));
    func->children.push_back(std::move(body));
    addChild(std::move(func));
}

void AST::addExternalFunctionDeclaration(std::string name, bool isPrivate, std::string returnType,
                                         std::unique_ptr<ASTNode> params, int line, int column) {
    auto func = std::make_unique<ASTNode>(NodeType::EXTERNAL_FUNCTION_DECLARATION, std::move(name),
                                          false, false, false, false, isPrivate, line, column);
    func->children.push_back(makeType(returnType, line, column));
    func->children.push_back(std::move(params));
    addChild(std::move(func));
}

void AST::addFunctionCall(std::string &name, std::vector<std::unique_ptr<ASTNode>> args) {
    auto call = std::make_unique<ASTNode>(NodeType::FUNCTION_CALL, name);
    for (auto &arg : args) {
        call->children.push_back(std::move(arg));
    }
    addChild(std::move(call));
}

void AST::addImport(std::string import) {
    auto importNode = std::make_unique<ASTNode>(NodeType::IMPORT_STATEMENT, import);
    addChild(std::move(importNode));
}

void AST::addFunctionArgument(std::unique_ptr<ASTNode> arg) {
    args.push_back(std::move(arg));
}


// Supporting method

void AST::printAST(const ASTNode* node, int indent) const {
    for (int i = 0; i < indent; i++) std::cout << "  ";

    std::cout << "[";

    switch (node->type) {
        case NodeType::PROGRAM: std::cout << "PROGRAM"; break;
        case NodeType::EXPRESSION: std::cout << "EXPRESSION"; break;
        case NodeType::ASSIGNMENT: std::cout << "ASSIGNMENT"; break;
        case NodeType::FUNCTION_CALL: std::cout << "FUNCTION_CALL"; break;
        case NodeType::FUNCTION_DECLARATION: std::cout << "FUNCTION_DECLARATION"; break;
        case NodeType::EXTERNAL_FUNCTION_DECLARATION: std::cout << "EXTERNAL_FUNCTION_DECLARATION"; break;
        case NodeType::BLOCK: std::cout << "BLOCK"; break;
        case NodeType::WHILE_STATEMENT: std::cout << "WHILE_STATEMENT"; break;
        case NodeType::RETURN_STATEMENT: std::cout << "RETURN_STATEMENT"; break;
        case NodeType::IDENTIFIER: std::cout << "IDENTIFIER"; break;
        case NodeType::DECLARATION: std::cout << "DECLARATION"; break;
        case NodeType::TOKEN_STRING: std::cout << "STRING"; break;
        case NodeType::TYPE: std::cout << "TYPE"; break;
        case NodeType::NUMBER: std::cout << "NUMBER"; break;
        case NodeType::BOOLEAN: std::cout << "BOOLEAN"; break;
        case NodeType::ARRAY_DECLARATION: std::cout << "ARRAY_DECLARATION"; break;
        case NodeType::ARRAY_TYPE: std::cout << "ARRAY_TYPE"; break;
        case NodeType::ARRAY_LITERAL: std::cout << "ARRAY_LITERALS"; break;
        case NodeType::NUMBER_DOUBLE: std::cout << "NUMBER_DOUBLE"; break;
        case NodeType::NUMBER_FLOAT: std::cout << "NUMBER_FLOAT"; break;
        case NodeType::BINARY_OPERATION: std::cout << "BINARY_OPERATION"; break;
        case NodeType::POINTER: std::cout << "POINTER"; break;
        case NodeType::ADDRESS_OF: std::cout << "ADDRESS_OF"; break;
        case NodeType::DEREFERENCE: std::cout << "DEREFERENCE"; break;
        case NodeType::IF_STATEMENT: std::cout << "IF_STATEMENT"; break;
        case NodeType::BREAK_STATEMENT: std::cout << "BREAK_STATEMENT"; break;
        case NodeType::CONTINUE_STATEMENT: std::cout << "CONTINUE_STATEMENT"; break;
        case NodeType::IMPORT_STATEMENT: std::cout << "IMPORT_STATEMENT"; break;
        case NodeType::NULO: std::cout << "NULO"; break;
        case NodeType::NULO_WITH_REASON: std::cout << "NULO_WITH_REASON"; break;
    }

    if (!node->value.empty())
        std::cout << ": " << node->value;

    std::cout << "]" << std::endl;

    for (const auto& child : node->children) {
        printAST(child.get(), indent + 1);
    }
}


