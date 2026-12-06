#include <string>
#include <vector>
#include "parser.h"



std::vector<std::pair<std::string, std::string>> Parser::parse_args() {
    std::vector<std::pair<std::string, std::string>> params;
    if (currentToken().type != TokenType::RPAREN) {
        while (true) {
            if (!isTypeStart(currentToken())) {
                expect("Syntax Error: expected parameter type", currentToken().filePath, currentToken().line, currentToken().column);
            }
            std::string paramType = parseTypeName();

            if (currentToken().type == TokenType::QUESTION) {
                paramType += "?";
                nextToken();
            }

            if (currentToken().type != TokenType::IDENTIFIER) {
                expect("Syntax Error: expected parameter name", currentToken().filePath, currentToken().line, currentToken().column);
            }
            std::string paramName = currentToken().value;
            nextToken();

            params.push_back({paramType, paramName});

            if (currentToken().type == TokenType::COMMA) {
                nextToken();
            } else if (currentToken().type == TokenType::RPAREN) {
                break;
            } else {
                expect("Syntax Error: expected ',' or ')' in parameter list", currentToken().filePath, currentToken().line, currentToken().column);
            }
        }
    }
    return params;
}

    void Parser::consume(TokenType expectedType, const std::string& errMsg) {
        if (currentToken().type != expectedType) {
            expect( errMsg, currentToken().filePath, currentToken().line, currentToken().column);
        }
        nextToken();
    }

std::pair<std::string, std::string> Parser::parseFunctionHeader() {
    Token typeOrIdToken = currentToken();
    std::string returnType = "void";
    std::string funcName;

    if (isTypeStart(typeOrIdToken)) {
        returnType = parseTypeName();

        if (currentToken().type == TokenType::QUESTION) {
            returnType += "?";
            nextToken();
        }

        Token idToken = currentToken();
        if (idToken.type != TokenType::IDENTIFIER) {
            expect("Syntax Error: expected function name", idToken.filePath, idToken.line, idToken.column);
        }
        funcName = idToken.value;
    } else if (typeOrIdToken.type == TokenType::IDENTIFIER) {
        returnType = "void";
        funcName = typeOrIdToken.value;
    } else {
        expect("Syntax Error: expected return type or function name after 'func'", typeOrIdToken.filePath, typeOrIdToken.line, typeOrIdToken.column);
    }

    return {returnType, funcName};
}

bool Parser::isTypeStart(const Token& token) const {
    return token.type == TokenType::TYPE ||
           (token.type == TokenType::IDENTIFIER && token.value == "Ptr");
}

std::string Parser::parseTypeName() {
    Token typeToken = currentToken();
    if (typeToken.type == TokenType::TYPE) {
        nextToken();
        return typeToken.value;
    }

    if (typeToken.type == TokenType::IDENTIFIER && typeToken.value == "Ptr") {
        nextToken();
        consume(TokenType::LESS, "Syntax Error: expected '<' after 'Ptr'");
        if (!isTypeStart(currentToken())) {
            expect("Syntax Error: expected an element type inside 'Ptr<...>'", currentToken().filePath,
                   currentToken().line, currentToken().column);
        }
        const std::string elementType = parseTypeName();
        consume(TokenType::GREATER, "Syntax Error: expected '>' after pointer element type");
        return "Ptr<" + elementType + ">";
    }

    expect("Syntax Error: expected a type name", typeToken.filePath, typeToken.line, typeToken.column);
    return {};
}
