#include "../lexer/lexer.h"
#include "parser.h"
#include "../AST/ast.h"
#include <complex>

#include "../semantic/semantic.h"

void Parser::parse() {
    if (tokenPos == 0) {
        ast.startProgramTree();
    }

    while (currentToken().type != TokenType::END_OF_FILE) {
        Token cToken = currentToken();
        Token nToken = peekToken();

        bool isImport = cToken.type == TokenType::KEYWORD && cToken.value == "import";
        bool isExternalFunction = cToken.type == TokenType::KEYWORD && cToken.value == "externo";
        bool isFunction = cToken.type == TokenType::KEYWORD && cToken.value == "func";
        bool isPrivateFunction = cToken.type == TokenType::KEYWORD && cToken.value == "privado";

        if (isImport) {
            parseImportStatement();
        } else if (isExternalFunction) {
            parseExternalFunctionDeclaration();
        } else if (isFunction || isPrivateFunction) {
            parseFunctionDeclaration(isPrivateFunction);
        } else if (cToken.type == TokenType::UNKNOWN) {
            expect("Syntax Error: unexpected token '" + cToken.value + "'", cToken.filePath, cToken.line, cToken.column);
        } else {
            expect("Syntax Error: Only function definitions allowed at global scope. Found: '" + cToken.value + "'", cToken.filePath, cToken.line, cToken.column);
        }
    }
}

std::unique_ptr<ASTNode> Parser::parseArrayInitializer() {
    Token token = currentToken();
    auto arrayNode = std::make_unique<ASTNode>(NodeType::ARRAY_LITERAL, "", false, false, false, 
                                               currentToken().line, currentToken().column);
    
    while (currentToken().type != TokenType::RBRACE && currentToken().type != TokenType::END_OF_FILE) {
        arrayNode->children.push_back(parseExpression());
        
        if (currentToken().type == TokenType::COMMA) {
            nextToken();
        } else if (currentToken().type != TokenType::RBRACE) {
            expect("Syntax Error: expected ',' or '}' in array initializer", currentToken().filePath, currentToken().line, currentToken().column);
        }
    }
    
    return arrayNode;
}

std::unique_ptr<ASTNode> Parser::parseArrayDeclaration(const std::string& type) {
    consume(TokenType::LBRACKET, "Syntax Error: expected '[' after type name in array declaration");

    std::unique_ptr<ASTNode> arraySize = parseExpression();

    consume(TokenType::RBRACKET, "Syntax Error: expected ']' after array size in declaration");

    Token idToken = currentToken();
    std::string identifier = idToken.value;
    consume(TokenType::IDENTIFIER, "Syntax Error: expected an identifier after type '" + type + "'");

    consume(TokenType::EQUALS, "Syntax Error: expected '=' to initialize array");

    consume(TokenType::LBRACE, "Syntax Error: expected '{' to start array initializer");

    std::unique_ptr<ASTNode> literals = parseArrayInitializer();

    consume(TokenType::RBRACE, "Syntax Error: expected '}' to close array initialization");
    
    std::unique_ptr<ASTNode> arrayType = ast.makeArrayType(type, std::move(arraySize));
    return ast.addArrayDeclaration(std::move(arrayType), identifier, std::move(literals), idToken.line, idToken.column);
}


void Parser::parseFunctionDeclaration(bool isPrivate) {
    if (isPrivate) {
        nextToken();
        if (currentToken().type != TokenType::KEYWORD || currentToken().value != "func") {
            expect("Syntax Error: expected 'func' after 'privado'", currentToken().filePath,
                   currentToken().line, currentToken().column);
        }
    } else if (currentToken().type != TokenType::KEYWORD || currentToken().value != "func") {
        expect("Syntax Error: expected 'func'", currentToken().filePath, currentToken().line,
               currentToken().column);
    }
    nextToken();
    std::pair<std::string, std::string> funcHeader = parseFunctionHeader();
    std::string returnType = funcHeader.first;
    std::string funcName = funcHeader.second;

    funcName = funcName == "Main" ? "main" : funcName;
    nextToken();

    consume(TokenType::LPAREN, "expected '(' after function name");

    std::vector<std::pair<std::string, std::string>> params = parse_args();

    consume(TokenType::RPAREN, "expected ')' after function arguments");

    consume(TokenType::LBRACE, "expected '{' to start function body");

    auto body = std::make_unique<ASTNode>(NodeType::BLOCK);

    while (currentToken().type != TokenType::RBRACE && currentToken().type != TokenType::END_OF_FILE) {
        parseStatement(body.get());
    }
    consume(TokenType::RBRACE, "expected '}' at the end of function");

    auto paramsNode = std::make_unique<ASTNode>(NodeType::BLOCK);
    for (const auto& [pType, pName] : params) {
        paramsNode->children.push_back(ast.makeParameter(pName, pType));
    }

    ast.addFunctionDefinition(funcName, isPrivate, returnType, std::move(paramsNode), std::move(body));
}

void Parser::parseExternalFunctionDeclaration(bool isPrivate) {
    nextToken();
    if (currentToken().type != TokenType::KEYWORD || currentToken().value != "func") {
        expect("Syntax Error: expected 'func' after 'externo'", currentToken().filePath,
               currentToken().line, currentToken().column);
    }
    nextToken();

    const auto [returnType, funcName] = parseFunctionHeader();
    Token nameToken = currentToken();
    nextToken();

    consume(TokenType::LPAREN, "Syntax Error: expected '(' after external function name");
    const auto params = parse_args();
    consume(TokenType::RPAREN, "Syntax Error: expected ')' after external function arguments");
    consume(TokenType::SEMICOLON, "Syntax Error: expected ';' after external function declaration");

    auto paramsNode = std::make_unique<ASTNode>(NodeType::BLOCK);
    for (const auto& [paramType, paramName] : params) {
        paramsNode->children.push_back(ast.makeParameter(paramName, paramType));
    }

    ast.addExternalFunctionDeclaration(funcName, isPrivate, returnType, std::move(paramsNode),
                                       nameToken.line, nameToken.column);
}



void Parser::parseStatement(ASTNode* parentBlock) {
    Token token = currentToken();

    if (token.type == TokenType::LBRACE) {
        parseBlockStatement(parentBlock);
    } else if (token.type == TokenType::KEYWORD && token.value == "return") {
        parseReturnStatement(parentBlock, token);
    } else if (isTypeStart(token) || (token.type == TokenType::KEYWORD && (token.value == "const" || token.value == "sticky"))) {
        parseDeclarationStatement(parentBlock);
    } else if (token.type == TokenType::MULTIPLY) {
        parsePointerAssignmentStatement(parentBlock);
    } else if (token.type == TokenType::IDENTIFIER) {
        parseIdentifierStatement(parentBlock, token);
    } else if (token.type == TokenType::KEYWORD && token.value == "if") {
        parseIfStatement(parentBlock, token);
    } else if (token.type == TokenType::KEYWORD && token.value == "while") {
        parseWhileStatement(parentBlock, token);
    } else if (token.type == TokenType::KEYWORD && (token.value == "shout" || token.value == "shin")) {
        parseCallStatement(parentBlock);
    } else if (token.type == TokenType::KEYWORD && token.value == "fin") {
        parseBreakStatement(parentBlock, token);
    } else if (token.type == TokenType::KEYWORD && token.value == "sigue") {
        parseContinueStatement(parentBlock, token);
    } else {
        expect("Syntax Error: unknown statement '" + token.value + "'", token.filePath, token.line, token.column);
    }
}

std::unique_ptr<ASTNode> Parser::parseLiteral() {
    Token token = currentToken();

    if (token.type == TokenType::NULO && peekToken().type == TokenType::LPAREN) {
        if (!parsingReturnExpression) {
            expect("Syntax Error: 'nulo()' can only be used as a return value", token.filePath, token.line,
                   token.column);
        }
        nextToken();
        consume(TokenType::LPAREN, "Syntax Error: expected '(' after 'nulo'");
        std::string reason;
        if (currentToken().type != TokenType::RPAREN) {
            if (currentToken().type != TokenType::TOKEN_STRING) {
                expect("Syntax Error: expected a string message or ')' after 'nulo('", currentToken().filePath,
                       currentToken().line, currentToken().column);
            }
            reason = currentToken().value;
            nextToken();
        }
        consume(TokenType::RPAREN, "Syntax Error: expected ')' after nulo message");
        return ast.makeNuloWithReason(reason, token.line, token.column);
    }

    if (token.type == TokenType::IDENTIFIER || token.type == TokenType::KEYWORD) {
        if (peekToken().type == TokenType::LPAREN ||
            (token.value == "alloc" && peekToken().type == TokenType::LESS)) {
            return parseFunctionCall();
        }
        if (token.type == TokenType::KEYWORD) goto error;
        nextToken();
        auto node = ast.makeIdentifier(token.value, token.line, token.column);
        if (currentToken().type == TokenType::LBRACKET) {
            nextToken();
            auto index = parseExpression();
            consume(TokenType::RBRACKET, "Syntax Error: expected ']' after array index");
            node = ast.makeArrayAccess(std::move(node), std::move(index));
        }
        return node;
    }


    nextToken();
    switch (token.type) {
        case TokenType::NUMBER:        return ast.makeNumber(token.value, token.line, token.column);
        case TokenType::NUMBER_DOUBLE: return ast.makeDouble(token.value, token.line, token.column);
        case TokenType::NUMBER_FLOAT:  return ast.makeFloat(token.value, token.line, token.column);
        case TokenType::TOKEN_STRING:  return ast.makeString(token.value, token.line, token.column);
        case TokenType::BOOLEAN_TRUE:
        case TokenType::BOOLEAN_FALSE: return ast.makeBool(token.value, token.line, token.column);
        case TokenType::NULO: return ast.makeNulo(token.value, token.line, token.column);

        case TokenType::LPAREN: {
            auto node = parseExpression();
            if (currentToken().type != TokenType::RPAREN) {
                expect("Syntax Error: expected ')'", currentToken().filePath, currentToken().line, currentToken().column);
            }
            nextToken();
            return node;
        }
        default: break;
    }

error:
    expect("Syntax Error: expected a literal or identifier", token.filePath, token.line, token.column);
    return nullptr;
}

std::unique_ptr<ASTNode> Parser::parseUnary() {
    Token token = currentToken();
    if (token.type == TokenType::AMPERSAND || token.type == TokenType::MULTIPLY) {
        nextToken();
        auto operand = parseUnary();
        return ast.makeUnaryOp(token.type == TokenType::AMPERSAND ? NodeType::ADDRESS_OF : NodeType::DEREFERENCE,
                               std::move(operand), token.line, token.column);
    }

    if (token.type == TokenType::MINUS || token.type == TokenType::NOT || token.type == TokenType::PLUS) {
        nextToken();
        auto operand = parseUnary();
        if (token.type == TokenType::PLUS) return operand;

        bool isMinus = (token.type == TokenType::MINUS);
        auto dummy = isMinus ? ast.makeNumber("0", token.line, token.column)
                             : ast.makeBool("false", token.line, token.column);

        return isMinus ? ast.makeBinaryOp("-", std::move(dummy), std::move(operand), token.line, token.column)
                       : ast.makeBinaryOp("==", std::move(operand), std::move(dummy), token.line, token.column);
    }
    return parseLiteral();
}



std::unique_ptr<ASTNode> Parser::parseExpression() {
    return parseLogicalOr();
}

std::unique_ptr<ASTNode> Parser::parseAddition() {
    auto left = parseMultiplication();

    while (currentToken().type == TokenType::PLUS || currentToken().type == TokenType::MINUS) {
        Token opToken = currentToken();
        nextToken();

        auto right = parseMultiplication();
        left = ast.makeBinaryOp(opToken.value, std::move(left), std::move(right), opToken.line, opToken.column);
    }

    return left;
}

std::unique_ptr<ASTNode> Parser::parseLogicalOr() {
    auto left = parseLogicalAnd();
    while (currentToken().type == TokenType::OR) {
        Token op = currentToken();
        nextToken();
        auto right = parseLogicalAnd();
        left = ast.makeBinaryOp("or", std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::parseLogicalAnd() {
    auto left = parseCoalescing();
    while (currentToken().type == TokenType::AND) {
        Token op = currentToken();
        nextToken();
        auto right = parseComparison();
        left = ast.makeBinaryOp("and", std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::parseComparison() {
    auto left = parseAddition();

    while (currentToken().type == TokenType::EQUALS_EQUALS || currentToken().type == TokenType::NOT_EQUALS ||currentToken().type == TokenType::GREATER ||currentToken().type == TokenType::GREATER_EQUALS ||currentToken().type == TokenType::LESS ||currentToken().type == TokenType::LESS_EQUALS) {
        Token opToken = currentToken();
        nextToken();

        auto right = parseAddition();
        left = ast.makeBinaryOp(opToken.value, std::move(left), std::move(right), opToken.line, opToken.column);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::parseMultiplication() {
    auto left = parseUnary();

    while (currentToken().type == TokenType::MULTIPLY || currentToken().type == TokenType::DIVISION || currentToken().type == TokenType::MOD) {
        Token opToken = currentToken();
        nextToken();

        auto right = parseUnary();
        left = ast.makeBinaryOp(opToken.value, std::move(left), std::move(right), opToken.line, opToken.column);
    }

    return left;
}


std::unique_ptr<ASTNode> Parser::parseAssign() {
    Token idToken = currentToken();
    std::string identifier = idToken.value;

    consume(TokenType::IDENTIFIER, "Syntax Error: expected an identifier before '");

    consume(TokenType::EQUALS, "Syntax Error: expected '=' after identifier '" + identifier + "'");

    auto expr = parseExpression();

    consume(TokenType::SEMICOLON, "Syntax Error: expected ';' after assignment to '" + identifier + "'");

    auto assign = std::make_unique<ASTNode>(NodeType::ASSIGNMENT, "", false, false, false, idToken.line, idToken.column);
    assign->children.push_back(ast.makeIdentifier(identifier, idToken.line, idToken.column));
    assign->children.push_back(std::move(expr));
    return assign;
}

std::unique_ptr<ASTNode> Parser::parseCoalescing() {
    auto left = parseComparison();

    while (currentToken().type == TokenType::COALESCE) {
        Token opToken = currentToken();
        nextToken();

        auto right = parseComparison();
        left = ast.makeBinaryOp("sino", std::move(left), std::move(right), opToken.line, opToken.column);
    }

    return left;
}




std::unique_ptr<ASTNode> Parser::parseDeclaration() {
    bool isConstant = false;
    bool isSticky = false;
    bool stickyUsed = false;
    bool isNullable = false;
    int declLine = currentToken().line;
    int declCol = currentToken().column;

    if (currentToken().type == TokenType::KEYWORD && currentToken().value == "const") {
        isConstant = true;
        nextToken();
    } else if (currentToken().type == TokenType::KEYWORD && currentToken().value == "sticky") {
        isSticky = true;
        nextToken();
    }
    Token typeToken = currentToken();
    std::string type = parseTypeName(isNullable);

    switch (currentToken().type) {
        case TokenType::LBRACKET: {
            auto arrayDecl = parseArrayDeclaration(type);
            if (arrayDecl) {
                consume(TokenType::SEMICOLON, "Syntax Error: expected ';' after array declaration");
                return arrayDecl;
            }
        }
        case TokenType::QUESTION: isNullable = true; nextToken(); break;
    }

    Token idToken = currentToken();
    std::string identifier = idToken.value;
    consume(TokenType::IDENTIFIER, "Syntax Error: expected an identifier after type '" + type + "'");

    std::unique_ptr<ASTNode> expr = nullptr;

    if (currentToken().type == TokenType::EQUALS) {
        nextToken();
        expr = parseExpression();
    } else {
        if (!isNullable) {
            expect("Syntax Error: non-nulo variable '" + identifier + "' of type '" + type + "' must be initialized with '='",
                   currentToken().filePath, currentToken().line, currentToken().column);
        }
        expr = ast.makeNulo("nulo", idToken.line, idToken.column);
    }

    auto decl = std::make_unique<ASTNode>(NodeType::DECLARATION, "", isConstant, isSticky, stickyUsed, isNullable, declLine, declCol);
    decl->children.push_back(ast.makeDeclaration(identifier, isConstant, stickyUsed, isSticky, isNullable, idToken.line, idToken.column));
    decl->children.push_back(ast.makeType(type, typeToken.line, typeToken.column));
    decl->children.push_back(std::move(expr));

    return decl;
}

std::unique_ptr<ASTNode> Parser::parseFunctionCall() {
    Token idToken = currentToken();
    std::string functionName = idToken.value;
    
    if (idToken.type != TokenType::KEYWORD && idToken.type != TokenType::IDENTIFIER) {
        expect("Syntax Error: expected a function name to start a function call", idToken.filePath, idToken.line,
               idToken.column);
    }
    nextToken();

    std::string typeArgumentName;
    if (functionName == "alloc" && currentToken().type == TokenType::LESS) {
        nextToken();
        if (!isTypeStart(currentToken())) {
            expect("Syntax Error: expected an element type inside 'alloc<...>'", currentToken().filePath,
                   currentToken().line, currentToken().column);
        }
        bool typeIsNullable = false;
        typeArgumentName = parseTypeName(typeIsNullable);
        if (typeIsNullable) {
            expect("Syntax Error: alloc element type cannot be nullable", currentToken().filePath,
                   currentToken().line, currentToken().column);
        }
        consume(TokenType::GREATER, "Syntax Error: expected '>' after alloc element type");
    }

    consume(TokenType::LPAREN, "Syntax Error: expected '(' before function arguments");

    std::vector<std::unique_ptr<ASTNode>> args;
    if (currentToken().type != TokenType::RPAREN) {
        bool isEnd = false;
        while (!isEnd) {
            args.push_back(parseExpression());
            switch (currentToken().type) {
                case TokenType::RPAREN: isEnd = true; break;
                case TokenType::COMMA:  nextToken(); break;
                default: expect("Syntax Error: expected ',' or ')' between function arguments", currentToken().filePath, currentToken().line, currentToken().column); break;
            }
        }
    }
    
    consume(TokenType::RPAREN, "Syntax Error: expected ')' after function arguments");


    auto call = std::make_unique<ASTNode>(NodeType::FUNCTION_CALL, functionName, false, false, false, idToken.line, idToken.column);
    call->typeArgumentName = typeArgumentName;
    for (auto &arg : args) {
        call->children.push_back(std::move(arg));
    }
    return call;
}

void Parser::parseArgument() {
    bool isEnd = false;
    while (!isEnd) {
        auto expr = parseExpression();
        ast.addFunctionArgument(std::move(expr));

        if (currentToken().type == TokenType::RPAREN) {
            nextToken();
            isEnd = true;
        } else {
            if (currentToken().type == TokenType::COMMA) {
                nextToken();
            } else {
                expect("Syntax Error: expected ',' or ')' between function arguments", currentToken().filePath,
                       currentToken().line, currentToken().column);
            }
        }
    }

    std::string function = "shout";
    ast.addFunctionCall(function, std::move(ast.args));
}


Token Parser::currentToken() const {
    if (tokenPos >= tokens.size()) {
        throw std::out_of_range("Parser: no more tokens!");
    }

    return tokens[tokenPos];
}

Token Parser::peekToken() const {
    if (tokenPos >= tokens.size()) {
        throw std::out_of_range("Parser: no more tokens!");
    }

    return tokens[tokenPos + 1];
}

Token Parser::nextToken() {
    if (tokenPos >= tokens.size()) {
        throw std::out_of_range("Parser: no more tokens!");
    }

    ++tokenPos;
    return tokens[tokenPos];
}

void Parser::printASTCall() {
    ast.printAST(ast.getRoot()); // FOR DEBUG
    semantic.analyse(ast.getRoot());

    codegen.generateCode(ast.getRoot());
}


void Parser::expect(std::string msg, std::string filePath, int line, int column) {
    std::stringstream stream;
    stream << filePath << " at "  << line << ":" << column << "\n" << msg << std::endl;
    throw ParseError(stream.str());
}
