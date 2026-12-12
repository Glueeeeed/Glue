#ifndef PARSER_H
#define PARSER_H
#include <iostream>
#include <ostream>
#include <string>
#include <vector>
#include "../lexer/lexer.h"
#include "../AST/ast.h"
#include "../codegen/codegen.h"
#include "../semantic/semantic.h"
#include <memory>

class ParseError : public std::runtime_error {
public:
    ParseError(const std::string& msg) : std::runtime_error(msg) {}
};

class Parser {
    std::vector<Token> tokens;
        std::vector<std::string> types = {"int", "string", "float", "double", "bool", "small", "byte", "long"};
        int tokenPos = 0;
        bool parsingReturnExpression = false;
        AST ast;
        SemanticAnalyzer semantic;
        CodeGenerator codegen;
    public:
       Parser(const std::vector<Token> & tokens_,llvm::LLVMContext &context ) : codegen(context) {
       this->tokens = tokens_;
    }

        Token currentToken() const;
        Token peekToken() const;
        Token nextToken();
        std::unique_ptr<ASTNode>  parseAssign();
        std::unique_ptr<ASTNode>  parseDeclaration();
        void parseArgument();
        void parseFunctionDeclaration(bool isPrivate = false);
        void parseExternalFunctionDeclaration(bool isPrivate = false);
        void parseBreakStatement(ASTNode* parentBlock, const Token& token);
        void parseContinueStatement(ASTNode* parentBlock, const Token& token);
        void parseImportStatement();
        void parseStatement(ASTNode* parentBlock) ;
        std::unique_ptr<ASTNode>  parseExpression();
        std::unique_ptr<ASTNode>  parseComparison();
        std::unique_ptr<ASTNode>  parseLogicalOr();
        std::unique_ptr<ASTNode>  parseLogicalAnd();
        std::unique_ptr<ASTNode>  parseAddition();
        std::unique_ptr<ASTNode> parseCoalescing();
        std::unique_ptr<ASTNode>  parseMultiplication();
        std::unique_ptr<ASTNode> parseUnary();
        std::unique_ptr<ASTNode> parseLiteral();
        std::unique_ptr<ASTNode>  parseFunctionCall();
        std::unique_ptr<ASTNode> parseArrayDeclaration(const std::string& type);
        std::unique_ptr<ASTNode> parseArrayInitializer();
        void parse();

        // STATEMENTS

        void parseBlockStatement(ASTNode* parentBlock);
        void parseReturnStatement(ASTNode* parentBlock, const Token& token);
        void parseDeclarationStatement(ASTNode* parentBlock);
        void parseIdentifierStatement(ASTNode* parentBlock, const Token& token);
        void parseIfStatement(ASTNode* parentBlock, const Token& token);
        void parseWhileStatement(ASTNode* parentBlock, const Token& token);
        void parseCallStatement(ASTNode* parentBlock);










        // UTILS

        std::vector<std::pair<std::string, std::string>>  parse_args();
        void consume(TokenType expectedType, const std::string& errMsg);
        std::pair<std::string, std::string> parseFunctionHeader();
        bool isTypeStart(const Token& token) const;
        std::string parseTypeName(bool& isNullable);
        void parsePointerAssignmentStatement(ASTNode* parentBlock);
        static void expect(std::string msg, std::string filePath, int line, int column);
        void printASTCall();
        AST getAST() { return std::move(ast); }
        void runSemanticAnalysis() { semantic.analyse(ast.getRoot()); }

};

#endif