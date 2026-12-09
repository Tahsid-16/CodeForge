#ifndef CODEFORGE_SEMANTIC_SEMANTIC_ANALYZER_H
#define CODEFORGE_SEMANTIC_SEMANTIC_ANALYZER_H

#include <set>
#include <string>
#include "ast/ast.h"
#include "common/error_reporter.h"
#include "common/types.h"
#include "symbol_table/symbol_table.h"

namespace codeforge {

class SemanticAnalyzer : public ASTVisitor {
private:
    SymbolTable& symbolTable_;
    ErrorReporter& errorReporter_;
    SourceLanguage targetLanguage_;
    DataType mainReturnType_ = DataType::VOID; // Return type of the enclosing 'main'

    // Header files seen before main (#include / using namespace std / import)
    std::set<std::string> includedHeaders_;
    std::set<std::string> javaImports_;
    bool usingNamespaceStd_ = false;
    std::set<std::string> reportedMissingHeaders_; // report each missing header only once

    bool hasHeader(const std::string& name) const;
    bool hasJavaImport(const std::string& className) const;
    void requireHeader(bool present, const std::string& key, const std::string& message, int line, int column);
    void checkPrintHeaders(const PrintNode& node);
    void checkInputTarget(InputTarget& target, InputFlavor flavor, DataType expected, bool hasExpected);

    // Warnings (reported, but compilation continues)
    static bool alwaysReturns(const StmtNode* stmt);
    void visitStatements(std::vector<std::unique_ptr<StmtNode>>& statements);
    void reportUnusedVariables();

    // Type system & strict-mode helpers
    static bool isNumeric(DataType type);
    static bool isAssignable(DataType target, DataType source);

    // float -> int: an error in Java; allowed in C / C++ with a warning and an
    // implicit (int) cast inserted into the tree. Returns false if not convertible.
    bool convertForAssignment(std::unique_ptr<ExprNode>& expr, DataType target,
                              const std::string& context, int line, int column);
    static bool isZeroLiteral(const ExprNode* expr);

    void validateTypeKeyword(TypeKeyword keyword, int line, int column);
    void validatePrintFlavor(PrintFlavor flavor, int line, int column);
    void checkBooleanCondition(const ExprNode* condition, const std::string& context, int fallbackLine, int fallbackCol);

public:
    SemanticAnalyzer(SymbolTable& symbolTable,
                     ErrorReporter& errorReporter,
                     SourceLanguage language = SourceLanguage::AUTO);

    // Runs full semantic analysis on the AST; returns true if no new semantic errors were reported
    bool analyze(ProgramNode& root);

    void setTargetLanguage(SourceLanguage language);
    SourceLanguage getTargetLanguage() const;

    // Expression visitors
    void visit(IntLiteralNode& node) override;
    void visit(FloatLiteralNode& node) override;
    void visit(BoolLiteralNode& node) override;
    void visit(StringLiteralNode& node) override;
    void visit(IdentifierNode& node) override;
    void visit(BinaryExprNode& node) override;
    void visit(UnaryExprNode& node) override;
    void visit(CastNode& node) override;
    void visit(ScannerCallNode& node) override;

    // Statement & root visitors
    void visit(VarDeclNode& node) override;
    void visit(AssignNode& node) override;
    void visit(PrintNode& node) override;
    void checkPrintfFormat(PrintNode& node);
    void visit(BlockNode& node) override;
    void visit(IfNode& node) override;
    void visit(WhileNode& node) override;
    void visit(ForNode& node) override;
    void visit(ReturnNode& node) override;
    void visit(InputNode& node) override;
    void visit(ScannerDeclNode& node) override;
    void visit(ExprStmtNode& node) override;
    void visit(IncludeNode& node) override;
    void visit(MainFunctionNode& node) override;
    void visit(ProgramNode& node) override;
};

} // namespace codeforge

#endif // CODEFORGE_SEMANTIC_SEMANTIC_ANALYZER_H