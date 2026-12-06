#ifndef GLUE_COMPILER_LEXER_H
#define GLUE_COMPILER_LEXER_H
#include <string>
#include <unordered_map>
#include <vector>

enum struct TokenType {
    TYPE,KEYWORD,IDENTIFIER,

    EQUALS, EQUALS_EQUALS, GREATER, GREATER_EQUALS, LESS, LESS_EQUALS, NEGATIVE, NEGATIVE_EQUALS,
    NOT_EQUALS, NOT, AND, OR, MOD,

    LPAREN, RPAREN, LBRACE, RBRACE,LBRACKET, RBRACKET,

    DOT,SEMICOLON, COMMA, COLON, QUESTION,COALESCE,

    TOKEN_STRING, NUMBER, NUMBER_FLOAT, NUMBER_DOUBLE, BOOLEAN_TRUE, BOOLEAN_FALSE, NULO,

    PLUS, MINUS, MULTIPLY,DIVISION, AMPERSAND,

    END_OF_FILE,
    UNKNOWN
};



struct Token {
    TokenType type;
    std::string value;
    std::string filePath;
    int line;
    int column;
};




std::vector<Token> lexer(const char* input);

static const std::unordered_map<std::string, TokenType> KEYWORDS = {
    {"fin", TokenType::KEYWORD},
    {"sigue", TokenType::KEYWORD},
    {"and", TokenType::AND},
    {"or", TokenType::OR},
    {"shout", TokenType::KEYWORD},
    {"shin", TokenType::KEYWORD},
    {"func", TokenType::KEYWORD},
    {"externo", TokenType::KEYWORD},
    {"const", TokenType::KEYWORD},
    {"sticky", TokenType::KEYWORD},
    {"if", TokenType::KEYWORD},
    {"else", TokenType::KEYWORD},
    {"while", TokenType::KEYWORD},
    {"break", TokenType::KEYWORD},
    {"import", TokenType::KEYWORD},
    {"continue", TokenType::KEYWORD},
    {"return", TokenType::KEYWORD},
    {"true", TokenType::BOOLEAN_TRUE},
    {"nulo", TokenType::NULO},
    {"sino", TokenType::COALESCE},
    {"false", TokenType::BOOLEAN_FALSE},
    {"string", TokenType::TYPE},
    {"bool", TokenType::TYPE},
    {"boolean", TokenType::TYPE},
    {"float", TokenType::TYPE},
    {"double", TokenType::TYPE},
    {"byte", TokenType::TYPE},
    {"small", TokenType::TYPE},
     {"int", TokenType::TYPE},
     {"long", TokenType::TYPE},
};

#endif