#ifndef CODEFORGE_AST_AST_H
#define CODEFORGE_AST_AST_H

#include <string>
#include <vector>
#include <memory>
#include <utility>
#include "common/types.h"

namespace codeforge {

// Forward declarations of concrete AST nodes
class IntLiteralNode;
class FloatLiteralNode;
class BoolLiteralNode;
class StringLiteralNode;
class IdentifierNode;
class BinaryExprNode;
class UnaryExprNode;
class CastNode;
class VarDeclNode;
class AssignNode;
class PrintNode;
class BlockNode;
class IfNode;
class WhileNode;
class ForNode;
class ReturnNode;
class InputNode;
class ScannerDeclNode;
class ScannerCallNode;
class ExprStmtNode;
class IncludeNode;
class MainFunctionNode;
class ProgramNode;

// ============================================================================
// AST Visitor Interface
// Implemented by:
//   - SemanticAnalyzer (Track 2)
//   - ASTPrinter / ASTJsonSerializer (Track 2)
//   - TACGenerator (Track 3)
// ============================================================================
class ASTVisitor {
public:
    virtual ~ASTVisitor() = default;

    // Expressions
    virtual void visit(IntLiteralNode& node) = 0;
    virtual void visit(FloatLiteralNode& node) = 0;
    virtual void visit(BoolLiteralNode& node) = 0;
    virtual void visit(StringLiteralNode& node) = 0;
    virtual void visit(IdentifierNode& node) = 0;
    virtual void visit(BinaryExprNode& node) = 0;
    virtual void visit(UnaryExprNode& node) = 0;
    virtual void visit(CastNode& node) = 0;
    virtual void visit(ScannerCallNode& node) = 0;

    // Statements & Root
    virtual void visit(VarDeclNode& node) = 0;
    virtual void visit(AssignNode& node) = 0;
    virtual void visit(PrintNode& node) = 0;
    virtual void visit(BlockNode& node) = 0;
    virtual void visit(IfNode& node) = 0;
    virtual void visit(WhileNode& node) = 0;
    virtual void visit(ForNode& node) = 0;
    virtual void visit(ReturnNode& node) = 0;
    virtual void visit(InputNode& node) = 0;
    virtual void visit(ScannerDeclNode& node) = 0;
    virtual void visit(ExprStmtNode& node) = 0;
    virtual void visit(IncludeNode& node) = 0;
    virtual void visit(MainFunctionNode& node) = 0;
    virtual void visit(ProgramNode& node) = 0;
};

// ============================================================================
// Abstract Base Nodes
// ============================================================================
class ASTNode {
public:
    int line;
    int column;

    explicit ASTNode(int ln = 0, int col = 1) : line(ln), column(col) {}
    virtual ~ASTNode() = default;

    virtual void accept(ASTVisitor& visitor) = 0;
};

class ExprNode : public ASTNode {
public:
    DataType inferredType = DataType::UNKNOWN;

    explicit ExprNode(int ln = 0, int col = 1) : ASTNode(ln, col) {}

    bool hasTypeError() const {
        return inferredType == DataType::ERROR;
    }
};

class StmtNode : public ASTNode {
public:
    explicit StmtNode(int ln = 0, int col = 1) : ASTNode(ln, col) {}
};

// ============================================================================
// Expression Nodes
// ============================================================================
class IntLiteralNode : public ExprNode {
public:
    int value;

    explicit IntLiteralNode(int val, int ln = 0)
        : ExprNode(ln), value(val) {
        inferredType = DataType::INT;
    }

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class FloatLiteralNode : public ExprNode {
public:
    double value;

    explicit FloatLiteralNode(double val, int ln = 0)
        : ExprNode(ln), value(val) {
        inferredType = DataType::FLOAT;
    }

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class BoolLiteralNode : public ExprNode {
public:
    bool value;

    explicit BoolLiteralNode(bool val, int ln = 0)
        : ExprNode(ln), value(val) {
        inferredType = DataType::BOOL;
    }

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class StringLiteralNode : public ExprNode {
public:
    std::string value;

    explicit StringLiteralNode(std::string val, int ln = 0)
        : ExprNode(ln), value(std::move(val)) {
        inferredType = DataType::STRING;
    }

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class IdentifierNode : public ExprNode {
public:
    std::string name;
    int resolvedScopeId = -1; // Set by SemanticAnalyzer to disambiguate shadowed vars

    explicit IdentifierNode(std::string idName, int ln = 0)
        : ExprNode(ln), name(std::move(idName)) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class BinaryExprNode : public ExprNode {
public:
    Operator op;
    std::unique_ptr<ExprNode> left;
    std::unique_ptr<ExprNode> right;

    BinaryExprNode(Operator oper, ExprNode* lhs, ExprNode* rhs, int ln = 0)
        : ExprNode(ln), op(oper), left(lhs), right(rhs) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class UnaryExprNode : public ExprNode {
public:
    Operator op;
    std::unique_ptr<ExprNode> operand;

    UnaryExprNode(Operator oper, ExprNode* expr, int ln = 0)
        : ExprNode(ln), op(oper), operand(expr) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// (int) x   (float) n   -- also inserted by the semantic analyzer for an
// implicit float -> int conversion in C / C++ (isImplicit = true)
class CastNode : public ExprNode {
public:
    DataType targetType;
    TypeKeyword rawKeyword;
    std::unique_ptr<ExprNode> operand;
    bool isImplicit;

    CastNode(TypeKeyword kw, DataType target, ExprNode* expr, int ln = 0, bool implicitCast = false)
        : ExprNode(ln), targetType(target), rawKeyword(kw), operand(expr), isImplicit(implicitCast) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// ============================================================================
// Statement Nodes
// ============================================================================
class VarDeclNode : public StmtNode {
public:
    DataType varType;
    TypeKeyword rawKeyword;
    std::string name;
    std::unique_ptr<ExprNode> initializer; // nullptr if declared without initialization
    int resolvedScopeId = -1;              // Scope ID where this variable lives

    VarDeclNode(DataType type, TypeKeyword kw, std::string varName, ExprNode* init = nullptr, int ln = 0)
        : StmtNode(ln), varType(type), rawKeyword(kw), name(std::move(varName)), initializer(init) {}

    // Convenience overload defaulting rawKeyword from DataType
    VarDeclNode(DataType type, std::string varName, ExprNode* init = nullptr, int ln = 0)
        : StmtNode(ln),
          varType(type),
          rawKeyword(type == DataType::BOOL ? TypeKeyword::KW_BOOL :
                     type == DataType::FLOAT ? TypeKeyword::KW_FLOAT : TypeKeyword::KW_INT),
          name(std::move(varName)),
          initializer(init) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class AssignNode : public StmtNode {
public:
    std::string name;
    std::unique_ptr<ExprNode> value;
    int resolvedScopeId = -1; // Scope ID of the target variable

    AssignNode(std::string varName, ExprNode* valExpr, int ln = 0)
        : StmtNode(ln), name(std::move(varName)), value(valExpr) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// Convergent output node for print(), printf(), cout <<, and System.out.println()
class PrintNode : public StmtNode {
public:
    std::unique_ptr<ExprNode> expression;
    PrintFlavor flavor;
    bool stdQualified = false; // true for 'std::cout', false for plain 'cout' (needs 'using namespace std;')

    // printf("format", args...): the format string and its values (expression is null).
    // Output only breaks lines where the format has '\n', like real C.
    bool isFormatted = false;
    std::string format;
    std::vector<std::unique_ptr<ExprNode>> args;

    // Constructor 1: Standard (defaults to GENERIC_PRINT)
    PrintNode(ExprNode* expr, int ln = 0)
        : StmtNode(ln), expression(expr), flavor(PrintFlavor::GENERIC_PRINT) {}

    // Constructor 2: Language-flavor aware (for C / C++ / Java distinction in AST UI)
    PrintNode(ExprNode* expr, PrintFlavor flv, int ln = 0)
        : StmtNode(ln), expression(expr), flavor(flv) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class BlockNode : public StmtNode {
public:
    std::vector<std::unique_ptr<StmtNode>> statements;
    int scopeId = -1; // Assigned by SymbolTable when entering block scope

    explicit BlockNode(int ln = 0) : StmtNode(ln) {}

    void addStatement(StmtNode* stmt) {
        if (stmt) {
            statements.emplace_back(stmt);
        }
    }

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class IfNode : public StmtNode {
public:
    std::unique_ptr<ExprNode> condition;
    std::unique_ptr<StmtNode> thenBranch;
    std::unique_ptr<StmtNode> elseBranch; // nullptr if there is no else branch

    IfNode(ExprNode* cond, StmtNode* thenStmt, StmtNode* elseStmt = nullptr, int ln = 0)
        : StmtNode(ln), condition(cond), thenBranch(thenStmt), elseBranch(elseStmt) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class WhileNode : public StmtNode {
public:
    std::unique_ptr<ExprNode> condition;
    std::unique_ptr<StmtNode> body;

    WhileNode(ExprNode* cond, StmtNode* loopBody, int ln = 0)
        : StmtNode(ln), condition(cond), body(loopBody) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

class ForNode : public StmtNode {
public:
    std::unique_ptr<StmtNode> init;      // VarDeclNode or AssignNode (nullable)
    std::unique_ptr<ExprNode> condition; // Loop termination condition (nullable)
    std::unique_ptr<StmtNode> update;    // AssignNode step (nullable)
    std::unique_ptr<StmtNode> body;
    int scopeId = -1;                    // Scope wrapping the loop header (e.g., for(int i=0;...))

    ForNode(StmtNode* initStmt, ExprNode* condExpr, StmtNode* updateStmt, StmtNode* loopBody, int ln = 0)
        : StmtNode(ln), init(initStmt), condition(condExpr), update(updateStmt), body(loopBody) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// ============================================================================
// User Input
// ============================================================================

// One variable that input is read into
struct InputTarget {
    std::string name;
    bool hasAddressOf;          // scanf: was it written as &x ?
    int line;
    int resolvedScopeId = -1;   // set by SemanticAnalyzer
    DataType type = DataType::UNKNOWN;

    InputTarget(std::string varName, bool addressOf, int ln)
        : name(std::move(varName)), hasAddressOf(addressOf), line(ln) {}
};

// scanf("%d %f", &a, &b);   cin >> a >> b;
class InputNode : public StmtNode {
public:
    InputFlavor flavor;
    std::string format;               // scanf format string ("" for cin)
    std::vector<InputTarget> targets;
    bool stdQualified = false;        // std::cin (true) vs cin (false)

    InputNode(InputFlavor flv, std::string fmt, int ln = 0)
        : StmtNode(ln), flavor(flv), format(std::move(fmt)) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// Java: Scanner sc = new Scanner(System.in);
class ScannerDeclNode : public StmtNode {
public:
    std::string name;
    std::string source;        // must be "System.in"
    int resolvedScopeId = -1;

    ScannerDeclNode(std::string varName, std::string src, int ln = 0)
        : StmtNode(ln), name(std::move(varName)), source(std::move(src)) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// Java: sc.nextInt()  sc.nextFloat()  sc.nextBoolean()  sc.close()
class ScannerCallNode : public ExprNode {
public:
    std::string scannerName;
    std::string method;
    int resolvedScopeId = -1;

    ScannerCallNode(std::string scanner, std::string methodName, int ln = 0)
        : ExprNode(ln), scannerName(std::move(scanner)), method(std::move(methodName)) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// A call used as a whole statement:  sc.close();  sc.nextInt();
class ExprStmtNode : public StmtNode {
public:
    std::unique_ptr<ExprNode> expression;

    explicit ExprStmtNode(ExprNode* expr, int ln = 0)
        : StmtNode(ln), expression(expr) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// return expr;  /  return;   (only valid inside main)
class ReturnNode : public StmtNode {
public:
    std::unique_ptr<ExprNode> value; // nullptr for a bare 'return;'

    explicit ReturnNode(ExprNode* val = nullptr, int ln = 0)
        : StmtNode(ln), value(val) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// ============================================================================
// Header Files: #include <...>, using namespace std;, import java.util.*;
// ============================================================================
class IncludeNode : public ASTNode {
public:
    DirectiveKind kind;
    std::string name;     // "stdio.h", "std", "java.util.Scanner"
    bool systemHeader;    // #include <...> (true) vs #include "..." (false)

    IncludeNode(DirectiveKind directiveKind, std::string target, int ln = 0, bool isSystem = true)
        : ASTNode(ln), kind(directiveKind), name(std::move(target)), systemHeader(isSystem) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// ============================================================================
// Entry Point: 'main' is a reserved keyword in CodeForge
// ============================================================================
class MainFunctionNode : public ASTNode {
public:
    DataType returnType;             // INT (int main) or VOID (void main / Java)
    MainStyle style;
    std::string className;           // Java only: the enclosing public class
    std::unique_ptr<BlockNode> body;

    MainFunctionNode(DataType retType, MainStyle mainStyle, BlockNode* mainBody,
                     int ln = 0, std::string javaClass = "")
        : ASTNode(ln),
          returnType(retType),
          style(mainStyle),
          className(std::move(javaClass)),
          body(mainBody) {}

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

// ============================================================================
// Root Compilation Unit
// ============================================================================
class ProgramNode : public ASTNode {
public:
    std::vector<std::unique_ptr<IncludeNode>> includes; // directives before main, in source order
    std::unique_ptr<MainFunctionNode> mainFunction;

    explicit ProgramNode(MainFunctionNode* mainFn = nullptr, int ln = 1)
        : ASTNode(ln), mainFunction(mainFn) {}

    void addInclude(IncludeNode* directive) {
        if (directive) {
            includes.emplace_back(directive);
        }
    }

    void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
};

} // namespace codeforge

#endif // CODEFORGE_AST_AST_H