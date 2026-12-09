#include "semantic/semantic_analyzer.h"
#include "common/printf_format.h"
#include <cctype>
#include <string>
#include <vector>

namespace codeforge {

SemanticAnalyzer::SemanticAnalyzer(SymbolTable& symbolTable,
                                   ErrorReporter& errorReporter,
                                   SourceLanguage language)
    : symbolTable_(symbolTable),
      errorReporter_(errorReporter),
      targetLanguage_(language) {}

bool SemanticAnalyzer::analyze(ProgramNode& root) {
    symbolTable_.clear();
    includedHeaders_.clear();
    javaImports_.clear();
    usingNamespaceStd_ = false;
    reportedMissingHeaders_.clear();
    size_t errorsBefore = errorReporter_.errorCount();
    root.accept(*this);
    // After a syntax error some statements are missing from the tree, so
    // "unused variable" warnings would be wrong: only check a complete program
    if (errorsBefore == 0) {
        reportUnusedVariables();
    }
    return errorReporter_.errorCount() == errorsBefore;
}

void SemanticAnalyzer::setTargetLanguage(SourceLanguage language) {
    targetLanguage_ = language;
}

SourceLanguage SemanticAnalyzer::getTargetLanguage() const {
    return targetLanguage_;
}

// ============================================================================
// Helpers
// ============================================================================

bool SemanticAnalyzer::isNumeric(DataType type) {
    return type == DataType::INT || type == DataType::FLOAT;
}

bool SemanticAnalyzer::isAssignable(DataType target, DataType source) {
    if (target == source) {
        return true;
    }
    // Allow safe widening conversion: int -> float
    if (target == DataType::FLOAT && source == DataType::INT) {
        return true;
    }
    return false;
}

bool SemanticAnalyzer::convertForAssignment(std::unique_ptr<ExprNode>& expr, DataType target,
                                            const std::string& context, int line, int column) {
    if (!expr || expr->hasTypeError()) {
        return true; // already reported
    }
    DataType source = expr->inferredType;
    if (isAssignable(target, source)) {
        return true;
    }
    if (target == DataType::INT && source == DataType::FLOAT) {
        if (targetLanguage_ == SourceLanguage::JAVA) {
            errorReporter_.reportSemantic(line,
                "Possible lossy conversion from 'float' to 'int' in " + context +
                    "; write an explicit cast '(int)'.",
                column);
            return true; // reported here, so the caller adds no second 'type mismatch' error
        }
        errorReporter_.reportWarning(line,
            "Implicit conversion from 'float' to 'int' in " + context +
                " drops the fractional part; write '(int)' to make it explicit.",
            column);
        int exprLine = expr->line;
        auto* cast = new CastNode(TypeKeyword::KW_INT, DataType::INT, expr.release(), exprLine, true);
        cast->inferredType = DataType::INT;
        expr.reset(cast);
        return true;
    }
    return false;
}

bool SemanticAnalyzer::isZeroLiteral(const ExprNode* expr) {
    if (!expr) {
        return false;
    }
    if (const auto* intLit = dynamic_cast<const IntLiteralNode*>(expr)) {
        return intLit->value == 0;
    }
    if (const auto* floatLit = dynamic_cast<const FloatLiteralNode*>(expr)) {
        return floatLit->value == 0.0;
    }
    return false;
}

void SemanticAnalyzer::validateTypeKeyword(TypeKeyword keyword, int line, int column) {
    if (targetLanguage_ == SourceLanguage::AUTO) {
        return;
    }

    if (targetLanguage_ == SourceLanguage::JAVA && keyword == TypeKeyword::KW_BOOL) {
        errorReporter_.reportSemantic(
            line,
            "Strict Java mode error: use 'boolean' instead of 'bool'.",
            column
        );
    } else if ((targetLanguage_ == SourceLanguage::C || targetLanguage_ == SourceLanguage::CPP) &&
               keyword == TypeKeyword::KW_BOOLEAN) {
        errorReporter_.reportSemantic(
            line,
            "Strict " + sourceLanguageToString(targetLanguage_) +
                " mode error: use 'bool' instead of 'boolean'.",
            column
        );
    }
}

void SemanticAnalyzer::validatePrintFlavor(PrintFlavor flavor, int line, int column) {
    if (targetLanguage_ == SourceLanguage::AUTO || flavor == PrintFlavor::GENERIC_PRINT) {
        return;
    }

    switch (targetLanguage_) {
        case SourceLanguage::C:
            if (flavor != PrintFlavor::C_PRINTF) {
                errorReporter_.reportSemantic(
                    line,
                    "Strict C mode error: '" + printFlavorToString(flavor) +
                        "' is not valid in C; use printf() or print().",
                    column
                );
            }
            break;

        case SourceLanguage::CPP:
            if (flavor == PrintFlavor::JAVA_SYSOUT) {
                errorReporter_.reportSemantic(
                    line,
                    "Strict C++ mode error: 'System.out.println' is Java syntax; use cout or printf().",
                    column
                );
            }
            break;

        case SourceLanguage::JAVA:
            if (flavor != PrintFlavor::JAVA_SYSOUT) {
                errorReporter_.reportSemantic(
                    line,
                    "Strict Java mode error: '" + printFlavorToString(flavor) +
                        "' is not valid in Java; use System.out.println() or print().",
                    column
                );
            }
            break;

        case SourceLanguage::AUTO:
            break;
    }
}

void SemanticAnalyzer::checkBooleanCondition(const ExprNode* condition,
                                             const std::string& context,
                                             int fallbackLine,
                                             int fallbackCol) {
    if (!condition || condition->hasTypeError()) {
        return;
    }
    if (condition->inferredType != DataType::BOOL) {
        int ln = condition->line > 0 ? condition->line : fallbackLine;
        int col = condition->column > 0 ? condition->column : fallbackCol;
        errorReporter_.reportSemantic(
            ln,
            "Condition in '" + context + "' must have type 'bool', got '" +
                dataTypeToString(condition->inferredType) + "'.",
            col
        );
    }
}

// ============================================================================
// Warnings
// ============================================================================

// True when a statement ends main on every path (so code after it can never run)
bool SemanticAnalyzer::alwaysReturns(const StmtNode* stmt) {
    if (!stmt) {
        return false;
    }
    if (dynamic_cast<const ReturnNode*>(stmt)) {
        return true;
    }
    if (const auto* block = dynamic_cast<const BlockNode*>(stmt)) {
        for (const auto& child : block->statements) {
            if (alwaysReturns(child.get())) {
                return true;
            }
        }
        return false;
    }
    if (const auto* ifNode = dynamic_cast<const IfNode*>(stmt)) {
        return ifNode->elseBranch && alwaysReturns(ifNode->thenBranch.get()) &&
               alwaysReturns(ifNode->elseBranch.get());
    }
    return false; // a loop body may run zero times
}

// Visits a statement list and warns once about statements after a 'return'
void SemanticAnalyzer::visitStatements(std::vector<std::unique_ptr<StmtNode>>& statements) {
    bool returned = false;
    bool warned = false;
    for (const auto& stmt : statements) {
        if (!stmt) {
            continue;
        }
        if (returned && !warned) {
            errorReporter_.reportWarning(
                stmt->line,
                "Unreachable code: the 'return' above always ends main, so this never runs.",
                stmt->column
            );
            warned = true;
        }
        stmt->accept(*this);
        if (alwaysReturns(stmt.get())) {
            returned = true;
        }
    }
}

void SemanticAnalyzer::reportUnusedVariables() {
    for (const auto& sym : symbolTable_.getAllSymbols()) {
        if (sym.isUsed) {
            continue;
        }
        errorReporter_.reportWarning(
            sym.lineDeclared,
            sym.isInitialized
                ? "Variable '" + sym.name + "' is set but its value is never used."
                : "Unused variable '" + sym.name + "'.",
            1
        );
    }
}

// ============================================================================
// Header Files
// ============================================================================

namespace {

// Standard headers CodeForge recognises. Headers are checked, not expanded:
// each one makes certain library names (printf, cout, ...) available.
const std::set<std::string>& cHeaders() {
    static const std::set<std::string> headers = {
        "stdio.h", "stdlib.h", "stdbool.h", "math.h", "string.h", "ctype.h", "limits.h", "conio.h"
    };
    return headers;
}

const std::set<std::string>& cppHeaders() {
    static const std::set<std::string> headers = {
        "iostream", "cstdio", "cstdlib", "cmath", "string", "cstring", "climits", "bits/stdc++.h"
    };
    return headers;
}

const std::set<std::string>& javaPackages() {
    static const std::set<std::string> packages = {
        "java.util.Scanner", "java.util.*", "java.lang.*", "java.io.*"
    };
    return packages;
}

} // namespace

bool SemanticAnalyzer::hasHeader(const std::string& name) const {
    return includedHeaders_.count(name) > 0 || includedHeaders_.count("bits/stdc++.h") > 0;
}

bool SemanticAnalyzer::hasJavaImport(const std::string& className) const {
    return javaImports_.count("java.util." + className) > 0 || javaImports_.count("java.util.*") > 0;
}

void SemanticAnalyzer::requireHeader(bool present, const std::string& key,
                                     const std::string& message, int line, int column) {
    if (present || reportedMissingHeaders_.count(key) > 0) {
        return;
    }
    reportedMissingHeaders_.insert(key);
    errorReporter_.reportSemantic(line, message, column);
}

void SemanticAnalyzer::checkPrintHeaders(const PrintNode& node) {
    // Strict-mode flavor errors already cover printf/cout in Java, so skip them there
    if (targetLanguage_ == SourceLanguage::JAVA) {
        return;
    }

    if (node.flavor == PrintFlavor::C_PRINTF) {
        requireHeader(hasHeader("stdio.h") || hasHeader("cstdio"), "printf",
                      "'printf' is declared in <stdio.h>; add '#include <stdio.h>' before main.",
                      node.line, node.column);
    } else if (node.flavor == PrintFlavor::CPP_COUT && targetLanguage_ != SourceLanguage::C) {
        requireHeader(hasHeader("iostream"), "iostream",
                      "'cout' is declared in <iostream>; add '#include <iostream>' before main.",
                      node.line, node.column);
        if (!node.stdQualified) {
            requireHeader(usingNamespaceStd_, "using-std",
                          "'cout' was not declared in this scope; write 'std::cout' or add 'using namespace std;' before main.",
                          node.line, node.column);
        }
    }
}

void SemanticAnalyzer::visit(IncludeNode& node) {
    const std::string lang = sourceLanguageToString(targetLanguage_);

    switch (node.kind) {
        case DirectiveKind::INCLUDE: {
            if (targetLanguage_ == SourceLanguage::JAVA) {
                errorReporter_.reportSemantic(node.line,
                    "Strict Java mode error: Java has no #include; use 'import java.util.Scanner;' style imports.",
                    node.column);
                return;
            }
            bool isC = cHeaders().count(node.name) > 0;
            bool isCpp = cppHeaders().count(node.name) > 0;
            if (!node.systemHeader) {
                errorReporter_.reportSemantic(node.line,
                    "Cannot open \"" + node.name + "\": CodeForge compiles a single file, so only standard <...> headers are supported.",
                    node.column);
                return;
            }
            if (!isC && !isCpp) {
                errorReporter_.reportSemantic(node.line,
                    "Header <" + node.name + "> not found. Supported: stdio.h, stdlib.h, stdbool.h, math.h, "
                    "string.h, iostream, cstdio, cmath, string, bits/stdc++.h.",
                    node.column);
                return;
            }
            if (targetLanguage_ == SourceLanguage::C && isCpp) {
                errorReporter_.reportSemantic(node.line,
                    "Strict C mode error: <" + node.name + "> is a C++ header; C uses headers like <stdio.h>.",
                    node.column);
                return;
            }
            includedHeaders_.insert(node.name);
            return;
        }

        case DirectiveKind::USING_NAMESPACE:
            if (targetLanguage_ == SourceLanguage::C || targetLanguage_ == SourceLanguage::JAVA) {
                errorReporter_.reportSemantic(node.line,
                    "Strict " + lang + " mode error: 'using namespace std;' is C++ only.",
                    node.column);
                return;
            }
            usingNamespaceStd_ = true;
            return;

        case DirectiveKind::IMPORT:
            if (targetLanguage_ == SourceLanguage::C || targetLanguage_ == SourceLanguage::CPP) {
                errorReporter_.reportSemantic(node.line,
                    "Strict " + lang + " mode error: 'import' is Java syntax; use '#include <...>'.",
                    node.column);
                return;
            }
            if (javaPackages().count(node.name) == 0) {
                errorReporter_.reportSemantic(node.line,
                    "Cannot find '" + node.name + "' to import. Supported: java.util.Scanner, java.util.*.",
                    node.column);
                return;
            }
            javaImports_.insert(node.name);
            return;
    }
}

// ============================================================================
// Expression Visitors
// ============================================================================

void SemanticAnalyzer::visit(IntLiteralNode& node) {
    node.inferredType = DataType::INT;
}

void SemanticAnalyzer::visit(FloatLiteralNode& node) {
    node.inferredType = DataType::FLOAT;
}

void SemanticAnalyzer::visit(BoolLiteralNode& node) {
    node.inferredType = DataType::BOOL;
}

void SemanticAnalyzer::visit(StringLiteralNode& node) {
    node.inferredType = DataType::STRING;
}

void SemanticAnalyzer::visit(IdentifierNode& node) {
    Symbol* sym = symbolTable_.lookup(node.name);
    if (!sym) {
        errorReporter_.reportSemantic(
            node.line,
            "Undeclared variable '" + node.name + "'.",
            node.column
        );
        node.inferredType = DataType::ERROR;
        node.resolvedScopeId = -1;
        return;
    }

    sym->isUsed = true;
    node.inferredType = sym->type;
    node.resolvedScopeId = sym->scopeId;

    if (!sym->isInitialized && !sym->warnedUninitialized) {
        sym->warnedUninitialized = true;
        errorReporter_.reportWarning(
            node.line,
            "Variable '" + node.name + "' is used before it is given a value (it will read as 0).",
            node.column
        );
    }
}

void SemanticAnalyzer::visit(UnaryExprNode& node) {
    if (!node.operand) {
        node.inferredType = DataType::ERROR;
        return;
    }

    node.operand->accept(*this);
    if (node.operand->hasTypeError()) {
        node.inferredType = DataType::ERROR;
        return;
    }

    DataType opType = node.operand->inferredType;

    if (node.op == Operator::NOT) {
        if (opType != DataType::BOOL) {
            errorReporter_.reportSemantic(
                node.line,
                "Unary operator '!' requires 'bool' operand, got '" +
                    dataTypeToString(opType) + "'.",
                node.column
            );
            node.inferredType = DataType::ERROR;
            return;
        }
        node.inferredType = DataType::BOOL;
        return;
    }

    if (node.op == Operator::NEG || node.op == Operator::POS) {
        if (!isNumeric(opType)) {
            errorReporter_.reportSemantic(
                node.line,
                "Unary operator '" + operatorToString(node.op) +
                    "' requires numeric operand, got '" + dataTypeToString(opType) + "'.",
                node.column
            );
            node.inferredType = DataType::ERROR;
            return;
        }
        node.inferredType = opType;
        return;
    }

    errorReporter_.reportSemantic(
        node.line,
        "Unsupported unary operator '" + operatorToString(node.op) + "'.",
        node.column
    );
    node.inferredType = DataType::ERROR;
}

void SemanticAnalyzer::visit(CastNode& node) {
    validateTypeKeyword(node.rawKeyword, node.line, node.column);

    if (!node.operand) {
        node.inferredType = DataType::ERROR;
        return;
    }
    node.operand->accept(*this);
    if (node.operand->hasTypeError()) {
        node.inferredType = DataType::ERROR;
        return;
    }

    DataType from = node.operand->inferredType;
    DataType to = node.targetType;
    bool fromNumeric = isNumeric(from);
    bool toNumeric = isNumeric(to);
    bool allowed = false;

    if (fromNumeric && toNumeric) {
        allowed = true;                         // (int) 3.7, (float) n
    } else if (from == to) {
        allowed = true;                         // (bool) flag
    } else if ((from == DataType::BOOL && to == DataType::INT) ||
               (fromNumeric && to == DataType::BOOL)) {
        allowed = (targetLanguage_ != SourceLanguage::JAVA); // C/C++: true -> 1, 5 -> true
    }

    if (!allowed) {
        errorReporter_.reportSemantic(
            node.line,
            "Cannot cast '" + dataTypeToString(from) + "' to '" + dataTypeToString(to) + "'" +
                (targetLanguage_ == SourceLanguage::JAVA && (from == DataType::BOOL || to == DataType::BOOL)
                     ? " (Java does not convert between boolean and numbers)."
                     : "."),
            node.column
        );
        node.inferredType = DataType::ERROR;
        return;
    }
    node.inferredType = to;
}

void SemanticAnalyzer::visit(BinaryExprNode& node) {
    if (!node.left || !node.right) {
        node.inferredType = DataType::ERROR;
        return;
    }

    node.left->accept(*this);
    node.right->accept(*this);

    if (node.left->hasTypeError() || node.right->hasTypeError()) {
        node.inferredType = DataType::ERROR;
        return;
    }

    DataType lhs = node.left->inferredType;
    DataType rhs = node.right->inferredType;

    // Arithmetic: +, -, *, /, %
    if (isArithmeticOp(node.op)) {
        if (node.op == Operator::MOD) {
            if (lhs != DataType::INT || rhs != DataType::INT) {
                errorReporter_.reportSemantic(
                    node.line,
                    "Operator '%' requires 'int' operands, got '" +
                        dataTypeToString(lhs) + "' and '" + dataTypeToString(rhs) + "'.",
                    node.column
                );
                node.inferredType = DataType::ERROR;
                return;
            }
            if (isZeroLiteral(node.right.get())) {
                errorReporter_.reportSemantic(
                    node.line,
                    "Modulo by zero in expression.",
                    node.column
                );
                node.inferredType = DataType::ERROR;
                return;
            }
            node.inferredType = DataType::INT;
            return;
        }

        if (!isNumeric(lhs) || !isNumeric(rhs)) {
            errorReporter_.reportSemantic(
                node.line,
                "Operator '" + operatorToString(node.op) +
                    "' requires numeric operands, got '" +
                    dataTypeToString(lhs) + "' and '" + dataTypeToString(rhs) + "'.",
                node.column
            );
            node.inferredType = DataType::ERROR;
            return;
        }

        if (node.op == Operator::DIV && isZeroLiteral(node.right.get())) {
            errorReporter_.reportSemantic(
                node.line,
                "Division by zero in expression.",
                node.column
            );
            node.inferredType = DataType::ERROR;
            return;
        }

        node.inferredType = (lhs == DataType::FLOAT || rhs == DataType::FLOAT)
                                ? DataType::FLOAT
                                : DataType::INT;
        return;
    }

    // Relational: <, >, <=, >=
    if (isRelationalOp(node.op)) {
        if (!isNumeric(lhs) || !isNumeric(rhs)) {
            errorReporter_.reportSemantic(
                node.line,
                "Relational operator '" + operatorToString(node.op) +
                    "' requires numeric operands, got '" +
                    dataTypeToString(lhs) + "' and '" + dataTypeToString(rhs) + "'.",
                node.column
            );
            node.inferredType = DataType::ERROR;
            return;
        }
        node.inferredType = DataType::BOOL;
        return;
    }

    // Equality: ==, !=
    if (isEqualityOp(node.op)) {
        bool validComparison = (isNumeric(lhs) && isNumeric(rhs)) ||
                               (lhs == DataType::BOOL && rhs == DataType::BOOL) ||
                               (lhs == DataType::STRING && rhs == DataType::STRING);
        if (!validComparison) {
            errorReporter_.reportSemantic(
                node.line,
                "Equality operator '" + operatorToString(node.op) +
                    "' cannot compare '" + dataTypeToString(lhs) +
                    "' and '" + dataTypeToString(rhs) + "'.",
                node.column
            );
            node.inferredType = DataType::ERROR;
            return;
        }
        node.inferredType = DataType::BOOL;
        return;
    }

    // Logical: &&, ||
    if (isLogicalOp(node.op)) {
        if (lhs != DataType::BOOL || rhs != DataType::BOOL) {
            errorReporter_.reportSemantic(
                node.line,
                "Logical operator '" + operatorToString(node.op) +
                    "' requires 'bool' operands, got '" +
                    dataTypeToString(lhs) + "' and '" + dataTypeToString(rhs) + "'.",
                node.column
            );
            node.inferredType = DataType::ERROR;
            return;
        }
        node.inferredType = DataType::BOOL;
        return;
    }

    errorReporter_.reportSemantic(
        node.line,
        "Unsupported binary operator '" + operatorToString(node.op) + "'.",
        node.column
    );
    node.inferredType = DataType::ERROR;
}

// ============================================================================
// Statement & Root Visitors
// ============================================================================

void SemanticAnalyzer::visit(VarDeclNode& node) {
    validateTypeKeyword(node.rawKeyword, node.line, node.column);

    // In C (unlike C++), 'bool' comes from <stdbool.h>
    if (targetLanguage_ == SourceLanguage::C && node.rawKeyword == TypeKeyword::KW_BOOL) {
        requireHeader(hasHeader("stdbool.h"), "stdbool",
                      "'bool' needs '#include <stdbool.h>' in C.", node.line, node.column);
    }

    bool hasInitializer = (node.initializer != nullptr);
    if (hasInitializer) {
        // Evaluate initializer before declaring so outer-scope shadowing works cleanly
        // and self-referencing undeclared variables are caught.
        node.initializer->accept(*this);
        if (!convertForAssignment(node.initializer, node.varType,
                                  "initialization of '" + node.name + "'", node.line, node.column)) {
            errorReporter_.reportSemantic(
                node.line,
                "Type mismatch in initialization of '" + node.name +
                    "': cannot assign '" + dataTypeToString(node.initializer->inferredType) +
                    "' to '" + dataTypeToString(node.varType) + "'.",
                node.column
            );
        }
    }

    if (!symbolTable_.declare(node.name, node.varType, node.line, hasInitializer)) {
        const Symbol* existing = symbolTable_.lookupCurrentScope(node.name);
        std::string extra = existing
                                ? " (previously declared at line " +
                                      std::to_string(existing->lineDeclared) + ")"
                                : "";
        errorReporter_.reportSemantic(
            node.line,
            "Redeclaration of variable '" + node.name + "' in the same scope" + extra + ".",
            node.column
        );
    }

    node.resolvedScopeId = symbolTable_.getCurrentScopeId();
}

void SemanticAnalyzer::visit(AssignNode& node) {
    if (node.value) {
        node.value->accept(*this);
    }

    Symbol* sym = symbolTable_.lookup(node.name);
    if (!sym) {
        errorReporter_.reportSemantic(
            node.line,
            "Assignment to undeclared variable '" + node.name + "'.",
            node.column
        );
        node.resolvedScopeId = -1;
        return;
    }

    node.resolvedScopeId = sym->scopeId;
    sym->isInitialized = true;

    if (node.value &&
        !convertForAssignment(node.value, sym->type, "assignment to '" + node.name + "'",
                              node.line, node.column)) {
        errorReporter_.reportSemantic(
            node.line,
            "Type mismatch in assignment to '" + node.name +
                "': cannot assign '" + dataTypeToString(node.value->inferredType) +
                "' to '" + dataTypeToString(sym->type) + "'.",
            node.column
        );
    }
}

// ============================================================================
// User Input (scanf / cin / Scanner)
// ============================================================================

namespace {

// Reads the conversions of a scanf format: "%d %f" -> {"%d", "%f"} ("%%" is a literal '%')
std::vector<std::string> scanfConversions(const std::string& format) {
    std::vector<std::string> specs;
    for (size_t i = 0; i < format.size(); ++i) {
        if (format[i] != '%') {
            continue;
        }
        if (i + 1 < format.size() && format[i + 1] == '%') {
            ++i;
            continue;
        }
        size_t j = i + 1;
        while (j < format.size() && std::isalpha(static_cast<unsigned char>(format[j])) == 0) {
            ++j; // skip width digits like %5d
        }
        size_t end = j;
        if (j < format.size() && format[j] == 'l') {
            ++end; // %lf
        }
        specs.push_back("%" + format.substr(j, end - j + 1));
        i = end;
    }
    return specs;
}

} // namespace

void SemanticAnalyzer::checkInputTarget(InputTarget& target, InputFlavor flavor,
                                        DataType expected, bool hasExpected) {
    Symbol* sym = symbolTable_.lookup(target.name);
    if (!sym) {
        errorReporter_.reportSemantic(target.line,
            "Cannot read into undeclared variable '" + target.name + "'.", 1);
        target.type = DataType::ERROR;
        return;
    }

    target.resolvedScopeId = sym->scopeId;
    target.type = sym->type;
    sym->isInitialized = true;

    if (flavor == InputFlavor::C_SCANF && !target.hasAddressOf) {
        errorReporter_.reportSemantic(target.line,
            "scanf needs the address of '" + target.name + "': write '&" + target.name + "'.", 1);
    }

    if (sym->type != DataType::INT && sym->type != DataType::FLOAT && sym->type != DataType::BOOL) {
        errorReporter_.reportSemantic(target.line,
            "Cannot read input into '" + target.name + "' of type '" + dataTypeToString(sym->type) + "'.", 1);
        return;
    }

    if (hasExpected && sym->type != expected) {
        errorReporter_.reportSemantic(target.line,
            "scanf format expects '" + dataTypeToString(expected) + "' for '" + target.name +
                "', but it is declared '" + dataTypeToString(sym->type) + "'.", 1);
    }
}

void SemanticAnalyzer::visit(InputNode& node) {
    if (node.flavor == InputFlavor::C_SCANF) {
        if (targetLanguage_ == SourceLanguage::JAVA) {
            errorReporter_.reportSemantic(node.line,
                "Strict Java mode error: 'scanf' is C; use 'Scanner sc = new Scanner(System.in);'.", node.column);
        } else {
            requireHeader(hasHeader("stdio.h") || hasHeader("cstdio"), "scanf",
                          "'scanf' is declared in <stdio.h>; add '#include <stdio.h>' before main.",
                          node.line, node.column);
        }

        std::vector<std::string> specs = scanfConversions(node.format);
        if (specs.size() != node.targets.size()) {
            errorReporter_.reportSemantic(node.line,
                "scanf format \"" + node.format + "\" has " + std::to_string(specs.size()) +
                    " conversion(s) but " + std::to_string(node.targets.size()) + " variable(s) were given.",
                node.column);
        }

        for (size_t i = 0; i < node.targets.size(); ++i) {
            bool hasExpected = false;
            DataType expected = DataType::UNKNOWN;
            if (i < specs.size()) {
                const std::string& spec = specs[i];
                if (spec == "%d" || spec == "%i") {
                    expected = DataType::INT;
                    hasExpected = true;
                } else if (spec == "%f" || spec == "%lf" || spec == "%g" || spec == "%e") {
                    expected = DataType::FLOAT;
                    hasExpected = true;
                } else {
                    errorReporter_.reportSemantic(node.line,
                        "Unsupported scanf conversion '" + spec + "' (CodeForge supports %d and %f).",
                        node.column);
                }
            }
            checkInputTarget(node.targets[i], node.flavor, expected, hasExpected);
        }
        return;
    }

    // cin >> a >> b;
    if (targetLanguage_ == SourceLanguage::C || targetLanguage_ == SourceLanguage::JAVA) {
        errorReporter_.reportSemantic(node.line,
            "Strict " + sourceLanguageToString(targetLanguage_) + " mode error: 'cin' is C++ syntax; use " +
                (targetLanguage_ == SourceLanguage::C ? "scanf()." : "a Scanner."),
            node.column);
    } else {
        requireHeader(hasHeader("iostream"), "iostream",
                      "'cin' is declared in <iostream>; add '#include <iostream>' before main.",
                      node.line, node.column);
        if (!node.stdQualified) {
            requireHeader(usingNamespaceStd_, "using-std-cin",
                          "'cin' was not declared in this scope; write 'std::cin' or add 'using namespace std;' before main.",
                          node.line, node.column);
        }
    }
    for (auto& target : node.targets) {
        checkInputTarget(target, node.flavor, DataType::UNKNOWN, false);
    }
}

void SemanticAnalyzer::visit(ScannerDeclNode& node) {
    if (targetLanguage_ == SourceLanguage::C || targetLanguage_ == SourceLanguage::CPP) {
        errorReporter_.reportSemantic(node.line,
            "Strict " + sourceLanguageToString(targetLanguage_) + " mode error: 'Scanner' is Java; use " +
                (targetLanguage_ == SourceLanguage::C ? "scanf()." : "cin."),
            node.column);
    } else {
        requireHeader(hasJavaImport("Scanner"), "scanner",
                      "Cannot find class 'Scanner': add 'import java.util.Scanner;' at the top of the file.",
                      node.line, node.column);
    }
    if (node.source != "System.in") {
        errorReporter_.reportSemantic(node.line,
            "A Scanner must read from 'System.in', not '" + node.source + "'.", node.column);
    }

    if (!symbolTable_.declare(node.name, DataType::SCANNER, node.line, true)) {
        errorReporter_.reportSemantic(node.line,
            "Redeclaration of variable '" + node.name + "' in the same scope.", node.column);
    }
    node.resolvedScopeId = symbolTable_.getCurrentScopeId();
}

void SemanticAnalyzer::visit(ScannerCallNode& node) {
    Symbol* sym = symbolTable_.lookup(node.scannerName);
    if (!sym) {
        errorReporter_.reportSemantic(node.line,
            "Undeclared variable '" + node.scannerName + "'.", node.column);
        node.inferredType = DataType::ERROR;
        return;
    }
    sym->isUsed = true;
    node.resolvedScopeId = sym->scopeId;

    if (sym->type != DataType::SCANNER) {
        errorReporter_.reportSemantic(node.line,
            "'" + node.scannerName + "' is a '" + dataTypeToString(sym->type) +
                "', not a Scanner, so it has no method '" + node.method + "()'.",
            node.column);
        node.inferredType = DataType::ERROR;
        return;
    }

    if (node.method == "nextInt") {
        node.inferredType = DataType::INT;
    } else if (node.method == "nextFloat") {
        node.inferredType = DataType::FLOAT;
    } else if (node.method == "nextBoolean") {
        node.inferredType = DataType::BOOL;
    } else if (node.method == "close") {
        node.inferredType = DataType::VOID;
    } else {
        errorReporter_.reportSemantic(node.line,
            "Scanner method '" + node.method + "()' is not supported (use nextInt, nextFloat, nextBoolean or close).",
            node.column);
        node.inferredType = DataType::ERROR;
    }
}

void SemanticAnalyzer::visit(ExprStmtNode& node) {
    if (node.expression) {
        node.expression->accept(*this);
    }
}

void SemanticAnalyzer::visit(PrintNode& node) {
    validatePrintFlavor(node.flavor, node.line, node.column);
    checkPrintHeaders(node);

    if (node.isFormatted) {
        checkPrintfFormat(node);
        return;
    }

    if (!node.args.empty()) {
        errorReporter_.reportSemantic(
            node.line,
            "The first argument of printf must be a format string, for example printf(\"%d\\n\", x);",
            node.column
        );
        for (auto& arg : node.args) {
            if (arg) {
                arg->accept(*this);
            }
        }
    }

    if (!node.expression) {
        return;
    }

    node.expression->accept(*this);
    if (!node.expression->hasTypeError() &&
        (node.expression->inferredType == DataType::VOID || node.expression->inferredType == DataType::SCANNER)) {
        errorReporter_.reportSemantic(
            node.line,
            "Cannot print an expression of type '" + dataTypeToString(node.expression->inferredType) + "'.",
            node.column
        );
    }
}

// printf("format", args...): the conversions must match the values in number and type
void SemanticAnalyzer::checkPrintfFormat(PrintNode& node) {
    for (auto& arg : node.args) {
        if (arg) {
            arg->accept(*this);
        }
    }

    std::vector<FormatPiece> pieces;
    std::string error;
    if (!parsePrintfFormat(node.format, pieces, error)) {
        errorReporter_.reportSemantic(node.line, "printf format: " + error, node.column);
        return;
    }

    std::vector<const FormatPiece*> conversions;
    for (const auto& piece : pieces) {
        if (piece.isConversion) {
            conversions.push_back(&piece);
        }
    }
    if (conversions.size() != node.args.size()) {
        errorReporter_.reportSemantic(
            node.line,
            "printf format has " + std::to_string(conversions.size()) +
                (conversions.size() == 1 ? " conversion" : " conversions") + " but " +
                std::to_string(node.args.size()) +
                (node.args.size() == 1 ? " value was" : " values were") + " given.",
            node.column
        );
        return;
    }

    for (size_t i = 0; i < conversions.size(); ++i) {
        ExprNode* arg = node.args[i].get();
        if (!arg || arg->hasTypeError()) {
            continue;
        }
        DataType type = arg->inferredType;
        const FormatPiece& spec = *conversions[i];
        std::string where = "Value " + std::to_string(i + 1) + " for '" + spec.text + "'";
        std::string problem;
        if (spec.conversion == 'd' && type != DataType::INT && type != DataType::BOOL) {
            problem = where + " must be an int, but it is " + dataTypeToString(type) +
                      (type == DataType::FLOAT ? "; use %f, or write (int) before it." : ".");
        } else if (spec.conversion == 'f' && type != DataType::FLOAT) {
            problem = where + " must be a float, but it is " + dataTypeToString(type) +
                      (type == DataType::INT ? "; use %d, or write (float) before it." : ".");
        } else if (spec.conversion == 's' && type != DataType::STRING) {
            problem = where + " must be a string, but it is " + dataTypeToString(type) + ".";
        }
        if (!problem.empty()) {
            errorReporter_.reportSemantic(arg->line > 0 ? arg->line : node.line, problem, node.column);
        }
    }
}

void SemanticAnalyzer::visit(BlockNode& node) {
    node.scopeId = symbolTable_.enterScope("block");
    visitStatements(node.statements);
    symbolTable_.exitScope();
}

void SemanticAnalyzer::visit(IfNode& node) {
    if (node.condition) {
        node.condition->accept(*this);
        checkBooleanCondition(node.condition.get(), "if", node.line, node.column);
    }
    if (node.thenBranch) {
        node.thenBranch->accept(*this);
    }
    if (node.elseBranch) {
        node.elseBranch->accept(*this);
    }
}

void SemanticAnalyzer::visit(WhileNode& node) {
    if (node.condition) {
        node.condition->accept(*this);
        checkBooleanCondition(node.condition.get(), "while", node.line, node.column);
    }
    if (node.body) {
        node.body->accept(*this);
    }
}

void SemanticAnalyzer::visit(ForNode& node) {
    node.scopeId = symbolTable_.enterScope("for");

    if (node.init) {
        node.init->accept(*this);
    }
    if (node.condition) {
        node.condition->accept(*this);
        checkBooleanCondition(node.condition.get(), "for", node.line, node.column);
    }
    if (node.update) {
        node.update->accept(*this);
    }
    if (node.body) {
        node.body->accept(*this);
    }

    symbolTable_.exitScope();
}

void SemanticAnalyzer::visit(ReturnNode& node) {
    if (node.value) {
        node.value->accept(*this);
    }

    if (mainReturnType_ == DataType::VOID) {
        if (node.value) {
            errorReporter_.reportSemantic(
                node.line,
                "'main' is declared 'void', so 'return' cannot return a value.",
                node.column
            );
        }
        return;
    }

    // int main
    if (!node.value) {
        errorReporter_.reportSemantic(
            node.line,
            "'int main' must return an int value (for example 'return 0;').",
            node.column
        );
        return;
    }
    if (!convertForAssignment(node.value, DataType::INT, "'return'", node.line, node.column)) {
        errorReporter_.reportSemantic(
            node.line,
            "'main' must return 'int', got '" + dataTypeToString(node.value->inferredType) + "'.",
            node.column
        );
    }
}

void SemanticAnalyzer::visit(MainFunctionNode& node) {
    // Strict mode: each language has its own way of writing the entry point
    bool javaStyle = (node.style == MainStyle::JAVA_CLASS);
    if (targetLanguage_ == SourceLanguage::JAVA && !javaStyle) {
        errorReporter_.reportSemantic(
            node.line,
            "Strict Java mode error: Java needs 'public class Name { public static void main(String[] args) { ... } }'.",
            node.column
        );
    } else if ((targetLanguage_ == SourceLanguage::C || targetLanguage_ == SourceLanguage::CPP) && javaStyle) {
        errorReporter_.reportSemantic(
            node.line,
            "Strict " + sourceLanguageToString(targetLanguage_) +
                " mode error: 'class ... static void main' is Java syntax; use 'int main() { ... }'.",
            node.column
        );
    } else if (targetLanguage_ == SourceLanguage::CPP && node.returnType == DataType::VOID) {
        errorReporter_.reportSemantic(
            node.line,
            "Strict C++ mode error: 'main' must return 'int' in C++; use 'int main()'.",
            node.column
        );
    }

    // C compilers accept 'void main' but the C standard expects 'int main'
    if (!javaStyle && node.returnType == DataType::VOID &&
        (targetLanguage_ == SourceLanguage::C || targetLanguage_ == SourceLanguage::AUTO)) {
        errorReporter_.reportWarning(
            node.line,
            "Return type of 'main' should be 'int': prefer 'int main() { ... return 0; }'.",
            node.column
        );
    }

    mainReturnType_ = node.returnType;

    // The body of main is the program's outermost local scope
    if (node.body) {
        node.body->scopeId = symbolTable_.enterScope("main");
        visitStatements(node.body->statements);
        symbolTable_.exitScope();
    }
}

void SemanticAnalyzer::visit(ProgramNode& node) {
    for (const auto& directive : node.includes) {
        directive->accept(*this);
    }
    if (node.mainFunction) {
        node.mainFunction->accept(*this);
    }
}

} // namespace codeforge