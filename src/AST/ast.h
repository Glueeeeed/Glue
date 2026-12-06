#ifndef GLUESCRIPTCOMPILER_AST_H
#define GLUESCRIPTCOMPILER_AST_H

#include <memory>
#include <vector>
#include <string>
#include <string_view>


enum class NodeType {
    PROGRAM,
    EXPRESSION,
    ASSIGNMENT,
    DECLARATION,
    FUNCTION_CALL,
    FUNCTION_DECLARATION,
    EXTERNAL_FUNCTION_DECLARATION,
    BLOCK,
    RETURN_STATEMENT,
    IF_STATEMENT,
    PARAMETER,
    WHILE_STATEMENT,
    IMPORT_STATEMENT,
    BREAK_STATEMENT,
    CONTINUE_STATEMENT,
    IDENTIFIER,
    TOKEN_STRING,
    NUMBER,
    NUMBER_BYTE,
    NUMBER_SMALL,
    NUMBER_LONG,
    NUMBER_DOUBLE,
    NUMBER_FLOAT,
    NULO,
    NULO_WITH_REASON,
    ARRAY_TYPE,
    ARRAY_DECLARATION,
    ARRAY_LITERAL,
    ARRAY_ACCESS,
    BOND,
    BOOLEAN,
    TYPE,
    BINARY_OPERATION,
    POINTER,
    ADDRESS_OF,
    DEREFERENCE
};

inline bool isPointerTypeName(std::string_view typeName) {
    return typeName.size() >= 5 && typeName.substr(0, 4) == "Ptr<" && typeName.back() == '>';
}

inline std::string pointerElementTypeName(std::string_view pointerTypeName) {
    if (!isPointerTypeName(pointerTypeName)) return {};
    return std::string(pointerTypeName.substr(4, pointerTypeName.size() - 5));
}

inline bool isSupportedPointerTypeName(std::string_view typeName) {
    if (!isPointerTypeName(typeName)) return false;
    const std::string elementType = pointerElementTypeName(typeName);
    if (isPointerTypeName(elementType)) return isSupportedPointerTypeName(elementType);
    return elementType == "byte" || elementType == "small" || elementType == "int" ||
           elementType == "long" || elementType == "float" || elementType == "double" ||
           elementType == "bool" || elementType == "boolean" || elementType == "string";
}

inline std::string canonicalFunctionType(std::string type) {
    if (!type.empty() && type.back() == '?') {
        type.pop_back();
    }
    if (isPointerTypeName(type)) {
        return "Ptr<" + canonicalFunctionType(pointerElementTypeName(type)) + ">";
    }
    if (type == "bool") {
        return "boolean";
    }
    return type;
}

inline std::string mangleFunctionName(const std::string& name, const std::vector<std::string>& parameterTypes) {
    if (name == "main" || name == "Main") {
        return "main";
    }

    std::string mangled = "__glue_fn_" + std::to_string(name.size()) + "_" + name + "_" +
                          std::to_string(parameterTypes.size());
    for (const std::string& parameterType : parameterTypes) {
        const std::string canonicalType = canonicalFunctionType(parameterType);
        mangled += "_" + std::to_string(canonicalType.size()) + "_" + canonicalType;
    }
    return mangled;
}

struct ASTNode {
    mutable NodeType type;
    std::string value;
    bool isConst;
    bool isSticky;
    bool stickyUsed;
    bool isNullable;
    int line;
    int column;
    std::vector<std::unique_ptr<ASTNode>> children;
    mutable std::string resolvedFunctionName;
    mutable std::string resolvedTypeName;

    explicit ASTNode(NodeType t, std::string v = "", bool isconst = false, bool IsSticky = false, bool StickyUsed = false, bool isNullable = false, int l = 0, int c = 0)
        : type(t), isConst(isconst) , isSticky(IsSticky), stickyUsed(StickyUsed) , isNullable(isNullable), value(std::move(v)), line(l), column(c) {}


};

class AST {
    std::unique_ptr<ASTNode> root;

 public:
    void startProgramTree();
    std::vector<std::unique_ptr<ASTNode>> args;
    std::unique_ptr<ASTNode> makeString(const std::string& value, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeByte(const std::string& value1, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeSmall(const std::string& value1, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeNumber(const std::string& value1, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeLong(const std::string& value1, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeDouble(const std::string& value1, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeFloat(const std::string& value1, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeBool(const std::string& name, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeNulo(const std::string& name, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeArrayType(const std::string& elementType, std::unique_ptr<ASTNode> size);
    std::unique_ptr<ASTNode> makeArrayLiteral(std::vector<std::unique_ptr<ASTNode>> elements);
    std::unique_ptr<ASTNode> makeArrayAccess(std::unique_ptr<ASTNode> array, std::unique_ptr<ASTNode> index);
    std::unique_ptr<ASTNode> makeNuloWithReason(const std::string& reason, int line = 0, int column = 0);


    std::unique_ptr<ASTNode> makeParameter(const std::string& name, const std::string& type);
    std::unique_ptr<ASTNode> makeIdentifier(const std::string& name, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeDeclaration(const std::string& name,  bool isConst, bool stickyUsed, bool isSticky, bool isNullable, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeType(const std::string& name, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeBinaryOp(const std::string& op, std::unique_ptr<ASTNode> left, std::unique_ptr<ASTNode> right, int line = 0, int column = 0);
    std::unique_ptr<ASTNode> makeUnaryOp(NodeType type, std::unique_ptr<ASTNode> operand, int line = 0, int column = 0);
    void addChild(std::unique_ptr<ASTNode> child);
    void addAssignment(const std::string& var, std::unique_ptr<ASTNode> expr, int line = 0, int column = 0);
    void addDeclaration(const std::string& var, std::unique_ptr<ASTNode> expr, std::string type,  bool isConst = false, bool stickyUsed = false, bool isSticky = false, bool isNullable = false, int line = 0, int column = 0);
    void addFunctionDefinition(std::string name, std::string returnType, std::unique_ptr<ASTNode> params, std::unique_ptr<ASTNode> body);
    void addExternalFunctionDeclaration(std::string name, std::string returnType,
                                        std::unique_ptr<ASTNode> params, int line = 0, int column = 0);void addFunctionArgument(std::unique_ptr<ASTNode> arg);
    void addImport(std::string import);
    std::unique_ptr<ASTNode>  addArrayDeclaration(std::unique_ptr<ASTNode> arrayType, const std::string& name, std::unique_ptr<ASTNode> literals, int line = 0, int column = 0);


    void addFunctionCall(std::string &name, std::vector<std::unique_ptr<ASTNode>> args);

    const ASTNode* getRoot() const {
        return root.get();
    }

    void printAST(const ASTNode* node, int indent = 0) const;
    void testAST(const ASTNode* node);


};



#endif //GLUESCRIPTCOMPILER_AST_H