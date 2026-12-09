#include "ast/ast_printer.h"
#include <cstddef>

namespace codeforge {

// ============================================================================
// ASTPrinter (ASCII Tree Output for Terminal)
// ============================================================================

void ASTPrinter::writeHeader(const std::string& text) {
    if (!isRoot_) {
        out_ << currentPrefix_ << (isLastChild_ ? "`-- " : "|-- ");
    }
    if (!pendingLabel_.empty()) {
        out_ << pendingLabel_ << ": ";
        pendingLabel_.clear();
    }
    out_ << text << "\n";
}

std::string ASTPrinter::childPrefix() const {
    if (isRoot_) {
        return "";
    }
    return currentPrefix_ + (isLastChild_ ? "    " : "|   ");
}

void ASTPrinter::visitChild(ASTNode* node, const std::string& label, bool isLast) {
    std::string savedPrefix = currentPrefix_;
    bool savedIsLast = isLastChild_;
    bool savedIsRoot = isRoot_;
    std::string savedLabel = pendingLabel_;

    currentPrefix_ = childPrefix();
    isLastChild_ = isLast;
    isRoot_ = false;
    pendingLabel_ = label;

    if (node) {
        node->accept(*this);
    } else {
        writeHeader("<null>");
    }

    currentPrefix_ = savedPrefix;
    isLastChild_ = savedIsLast;
    isRoot_ = savedIsRoot;
    pendingLabel_ = savedLabel;
}

std::string ASTPrinter::toString(ProgramNode& root) {
    out_.str("");
    out_.clear();
    currentPrefix_.clear();
    pendingLabel_.clear();
    isLastChild_ = true;
    isRoot_ = true;

    root.accept(*this);
    return out_.str();
}

void ASTPrinter::print(ProgramNode& root, std::ostream& os) {
    os << "=== Abstract Syntax Tree ===\n";
    os << toString(root);
}

void ASTPrinter::visit(IntLiteralNode& node) {
    writeHeader("IntLiteral(" + std::to_string(node.value) + ") : " +
                dataTypeToString(node.inferredType) + " [line " +
                std::to_string(node.line) + "]");
}

void ASTPrinter::visit(FloatLiteralNode& node) {
    writeHeader("FloatLiteral(" + formatDouble(node.value) + ") : " +
                dataTypeToString(node.inferredType) + " [line " +
                std::to_string(node.line) + "]");
}

void ASTPrinter::visit(BoolLiteralNode& node) {
    writeHeader(std::string("BoolLiteral(") + (node.value ? "true" : "false") +
                ") : " + dataTypeToString(node.inferredType) + " [line " +
                std::to_string(node.line) + "]");
}

void ASTPrinter::visit(StringLiteralNode& node) {
    writeHeader("StringLiteral(\"" + escapeJson(node.value) + "\") : " +
                dataTypeToString(node.inferredType) + " [line " +
                std::to_string(node.line) + "]");
}

void ASTPrinter::visit(IdentifierNode& node) {
    std::string scopeInfo = node.resolvedScopeId >= 0
                                ? ", scope#" + std::to_string(node.resolvedScopeId)
                                : "";
    writeHeader("Identifier(" + node.name + scopeInfo + ") : " +
                dataTypeToString(node.inferredType) + " [line " +
                std::to_string(node.line) + "]");
}

void ASTPrinter::visit(BinaryExprNode& node) {
    writeHeader("BinaryExpr('" + operatorToString(node.op) + "') : " +
                dataTypeToString(node.inferredType) + " [line " +
                std::to_string(node.line) + "]");
    visitChild(node.left.get(), "left", false);
    visitChild(node.right.get(), "right", true);
}

void ASTPrinter::visit(UnaryExprNode& node) {
    writeHeader("UnaryExpr('" + operatorToString(node.op) + "') : " +
                dataTypeToString(node.inferredType) + " [line " +
                std::to_string(node.line) + "]");
    visitChild(node.operand.get(), "operand", true);
}

void ASTPrinter::visit(CastNode& node) {
    writeHeader(std::string(node.isImplicit ? "ImplicitCast(" : "Cast(") +
                dataTypeToString(node.targetType) + ") : " +
                dataTypeToString(node.inferredType) + " [line " + std::to_string(node.line) + "]");
    visitChild(node.operand.get(), "operand", true);
}

void ASTPrinter::visit(VarDeclNode& node) {
    std::string scopeInfo = node.resolvedScopeId >= 0
                                ? ", scope#" + std::to_string(node.resolvedScopeId)
                                : "";
    writeHeader("VarDecl(" + dataTypeToString(node.varType) + " " + node.name +
                scopeInfo + ") [line " + std::to_string(node.line) + "]");
    if (node.initializer) {
        visitChild(node.initializer.get(), "init", true);
    }
}

void ASTPrinter::visit(AssignNode& node) {
    std::string scopeInfo = node.resolvedScopeId >= 0
                                ? ", scope#" + std::to_string(node.resolvedScopeId)
                                : "";
    writeHeader("Assign(" + node.name + scopeInfo + ") [line " +
                std::to_string(node.line) + "]");
    visitChild(node.value.get(), "value", true);
}

void ASTPrinter::visit(PrintNode& node) {
    if (node.isFormatted) {
        writeHeader("Print(" + printFlavorToString(node.flavor) + ") format=\"" +
                    escapeJson(node.format) + "\" [line " + std::to_string(node.line) + "]");
        for (size_t i = 0; i < node.args.size(); ++i) {
            visitChild(node.args[i].get(), "arg" + std::to_string(i + 1), i + 1 == node.args.size());
        }
        return;
    }
    writeHeader("Print(" + printFlavorToString(node.flavor) + ") [line " +
                std::to_string(node.line) + "]");
    visitChild(node.expression.get(), "expr", true);
}

void ASTPrinter::visit(BlockNode& node) {
    std::string scopeInfo = node.scopeId >= 0
                                ? " (scope#" + std::to_string(node.scopeId) + ")"
                                : "";
    writeHeader("Block" + scopeInfo + " [line " + std::to_string(node.line) + "]");
    for (size_t i = 0; i < node.statements.size(); ++i) {
        visitChild(node.statements[i].get(), "", i + 1 == node.statements.size());
    }
}

void ASTPrinter::visit(IfNode& node) {
    writeHeader("If [line " + std::to_string(node.line) + "]");
    bool hasElse = (node.elseBranch != nullptr);
    visitChild(node.condition.get(), "cond", false);
    visitChild(node.thenBranch.get(), "then", !hasElse);
    if (hasElse) {
        visitChild(node.elseBranch.get(), "else", true);
    }
}

void ASTPrinter::visit(WhileNode& node) {
    writeHeader("While [line " + std::to_string(node.line) + "]");
    visitChild(node.condition.get(), "cond", false);
    visitChild(node.body.get(), "body", true);
}

void ASTPrinter::visit(ForNode& node) {
    std::string scopeInfo = node.scopeId >= 0
                                ? " (scope#" + std::to_string(node.scopeId) + ")"
                                : "";
    writeHeader("For" + scopeInfo + " [line " + std::to_string(node.line) + "]");
    visitChild(node.init.get(), "init", false);
    visitChild(node.condition.get(), "cond", false);
    visitChild(node.update.get(), "update", false);
    visitChild(node.body.get(), "body", true);
}

void ASTPrinter::visit(ReturnNode& node) {
    writeHeader("Return [line " + std::to_string(node.line) + "]");
    if (node.value) {
        visitChild(node.value.get(), "value", true);
    }
}

void ASTPrinter::visit(ScannerCallNode& node) {
    writeHeader("ScannerCall(" + node.scannerName + "." + node.method + "()) : " +
                dataTypeToString(node.inferredType) + " [line " + std::to_string(node.line) + "]");
}

void ASTPrinter::visit(InputNode& node) {
    std::string targets;
    for (size_t i = 0; i < node.targets.size(); ++i) {
        const auto& t = node.targets[i];
        targets += (i ? ", " : "") + std::string(t.hasAddressOf ? "&" : "") + t.name;
        if (t.resolvedScopeId >= 0) {
            targets += " scope#" + std::to_string(t.resolvedScopeId);
        }
    }
    std::string format = node.flavor == InputFlavor::C_SCANF ? "\"" + escapeJson(node.format) + "\", " : "";
    writeHeader("Input(" + inputFlavorToString(node.flavor) + ": " + format + targets +
                ") [line " + std::to_string(node.line) + "]");
}

void ASTPrinter::visit(ScannerDeclNode& node) {
    std::string scopeInfo = node.resolvedScopeId >= 0
                                ? ", scope#" + std::to_string(node.resolvedScopeId)
                                : "";
    writeHeader("ScannerDecl(" + node.name + " = new Scanner(" + node.source + ")" + scopeInfo +
                ") [line " + std::to_string(node.line) + "]");
}

void ASTPrinter::visit(ExprStmtNode& node) {
    writeHeader("ExprStmt [line " + std::to_string(node.line) + "]");
    visitChild(node.expression.get(), "expr", true);
}

void ASTPrinter::visit(IncludeNode& node) {
    std::string text;
    switch (node.kind) {
        case DirectiveKind::INCLUDE:
            text = node.systemHeader ? "#include <" + node.name + ">" : "#include \"" + node.name + "\"";
            break;
        case DirectiveKind::USING_NAMESPACE:
            text = "using namespace " + node.name;
            break;
        case DirectiveKind::IMPORT:
            text = "import " + node.name;
            break;
    }
    writeHeader("Directive(" + text + ") [line " + std::to_string(node.line) + "]");
}

void ASTPrinter::visit(MainFunctionNode& node) {
    std::string header = node.style == MainStyle::JAVA_CLASS
                             ? "MainFunction(class " + node.className + ", static void main)"
                             : "MainFunction(" + dataTypeToString(node.returnType) + " main)";
    writeHeader(header + " [line " + std::to_string(node.line) + "]");
    visitChild(node.body.get(), "body", true);
}

void ASTPrinter::visit(ProgramNode& node) {
    writeHeader("Program [line " + std::to_string(node.line) + "]");
    for (const auto& directive : node.includes) {
        visitChild(directive.get(), "header", false);
    }
    visitChild(node.mainFunction.get(), "main", true);
}

// ============================================================================
// ASTJsonSerializer (JSON Output for --json / Web UI)
// ============================================================================

void ASTJsonSerializer::visitOrNull(ASTNode* node) {
    if (node) {
        node->accept(*this);
    } else {
        out_ << "null";
    }
}

std::string ASTJsonSerializer::toJson(ProgramNode& root) {
    out_.str("");
    out_.clear();
    root.accept(*this);
    return out_.str();
}

void ASTJsonSerializer::visit(IntLiteralNode& node) {
    out_ << "{"
         << "\"nodeType\":\"IntLiteral\","
         << "\"line\":" << node.line << ","
         << "\"value\":" << node.value << ","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\""
         << "}";
}

void ASTJsonSerializer::visit(FloatLiteralNode& node) {
    out_ << "{"
         << "\"nodeType\":\"FloatLiteral\","
         << "\"line\":" << node.line << ","
         << "\"value\":" << formatDouble(node.value) << ","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\""
         << "}";
}

void ASTJsonSerializer::visit(BoolLiteralNode& node) {
    out_ << "{"
         << "\"nodeType\":\"BoolLiteral\","
         << "\"line\":" << node.line << ","
         << "\"value\":" << (node.value ? "true" : "false") << ","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\""
         << "}";
}

void ASTJsonSerializer::visit(StringLiteralNode& node) {
    out_ << "{"
         << "\"nodeType\":\"StringLiteral\","
         << "\"line\":" << node.line << ","
         << "\"value\":\"" << escapeJson(node.value) << "\","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\""
         << "}";
}

void ASTJsonSerializer::visit(IdentifierNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Identifier\","
         << "\"line\":" << node.line << ","
         << "\"name\":\"" << escapeJson(node.name) << "\","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\","
         << "\"resolvedScopeId\":" << node.resolvedScopeId
         << "}";
}

void ASTJsonSerializer::visit(BinaryExprNode& node) {
    out_ << "{"
         << "\"nodeType\":\"BinaryExpr\","
         << "\"line\":" << node.line << ","
         << "\"op\":\"" << escapeJson(operatorToString(node.op)) << "\","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\","
         << "\"left\":";
    visitOrNull(node.left.get());
    out_ << ",\"right\":";
    visitOrNull(node.right.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(UnaryExprNode& node) {
    out_ << "{"
         << "\"nodeType\":\"UnaryExpr\","
         << "\"line\":" << node.line << ","
         << "\"op\":\"" << escapeJson(operatorToString(node.op)) << "\","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\","
         << "\"operand\":";
    visitOrNull(node.operand.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(CastNode& node) {
    out_ << "{"
         << "\"nodeType\":\"" << (node.isImplicit ? "ImplicitCast" : "Cast") << "\","
         << "\"line\":" << node.line << ","
         << "\"targetType\":\"" << escapeJson(dataTypeToString(node.targetType)) << "\","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\","
         << "\"operand\":";
    visitOrNull(node.operand.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(VarDeclNode& node) {
    out_ << "{"
         << "\"nodeType\":\"VarDecl\","
         << "\"line\":" << node.line << ","
         << "\"varType\":\"" << escapeJson(dataTypeToString(node.varType)) << "\","
         << "\"name\":\"" << escapeJson(node.name) << "\","
         << "\"resolvedScopeId\":" << node.resolvedScopeId << ","
         << "\"initializer\":";
    visitOrNull(node.initializer.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(AssignNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Assign\","
         << "\"line\":" << node.line << ","
         << "\"name\":\"" << escapeJson(node.name) << "\","
         << "\"resolvedScopeId\":" << node.resolvedScopeId << ","
         << "\"value\":";
    visitOrNull(node.value.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(PrintNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Print\","
         << "\"line\":" << node.line << ","
         << "\"flavor\":\"" << escapeJson(printFlavorToString(node.flavor)) << "\",";
    if (node.isFormatted) {
        out_ << "\"format\":\"" << escapeJson(node.format) << "\",";
    }
    out_ << "\"expression\":";
    visitOrNull(node.expression.get());
    out_ << ",\"args\":[";
    for (size_t i = 0; i < node.args.size(); ++i) {
        if (i > 0) {
            out_ << ",";
        }
        visitOrNull(node.args[i].get());
    }
    out_ << "]}";
}

void ASTJsonSerializer::visit(BlockNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Block\","
         << "\"line\":" << node.line << ","
         << "\"scopeId\":" << node.scopeId << ","
         << "\"statements\":[";
    for (size_t i = 0; i < node.statements.size(); ++i) {
        if (i > 0) {
            out_ << ",";
        }
        visitOrNull(node.statements[i].get());
    }
    out_ << "]}";
}

void ASTJsonSerializer::visit(IfNode& node) {
    out_ << "{"
         << "\"nodeType\":\"If\","
         << "\"line\":" << node.line << ","
         << "\"condition\":";
    visitOrNull(node.condition.get());
    out_ << ",\"thenBranch\":";
    visitOrNull(node.thenBranch.get());
    out_ << ",\"elseBranch\":";
    visitOrNull(node.elseBranch.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(WhileNode& node) {
    out_ << "{"
         << "\"nodeType\":\"While\","
         << "\"line\":" << node.line << ","
         << "\"condition\":";
    visitOrNull(node.condition.get());
    out_ << ",\"body\":";
    visitOrNull(node.body.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(ForNode& node) {
    out_ << "{"
         << "\"nodeType\":\"For\","
         << "\"line\":" << node.line << ","
         << "\"scopeId\":" << node.scopeId << ","
         << "\"init\":";
    visitOrNull(node.init.get());
    out_ << ",\"condition\":";
    visitOrNull(node.condition.get());
    out_ << ",\"update\":";
    visitOrNull(node.update.get());
    out_ << ",\"body\":";
    visitOrNull(node.body.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(ReturnNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Return\","
         << "\"line\":" << node.line << ","
         << "\"value\":";
    visitOrNull(node.value.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(ScannerCallNode& node) {
    out_ << "{"
         << "\"nodeType\":\"ScannerCall\","
         << "\"line\":" << node.line << ","
         << "\"name\":\"" << escapeJson(node.scannerName + "." + node.method + "()") << "\","
         << "\"inferredType\":\"" << escapeJson(dataTypeToString(node.inferredType)) << "\","
         << "\"resolvedScopeId\":" << node.resolvedScopeId
         << "}";
}

void ASTJsonSerializer::visit(InputNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Input\","
         << "\"line\":" << node.line << ","
         << "\"flavor\":\"" << escapeJson(inputFlavorToString(node.flavor)) << "\","
         << "\"format\":\"" << escapeJson(node.format) << "\","
         << "\"targets\":[";
    for (size_t i = 0; i < node.targets.size(); ++i) {
        const auto& t = node.targets[i];
        out_ << (i ? "," : "") << "{"
             << "\"nodeType\":\"InputTarget\","
             << "\"line\":" << t.line << ","
             << "\"name\":\"" << escapeJson(t.name) << "\","
             << "\"inferredType\":\"" << escapeJson(dataTypeToString(t.type)) << "\","
             << "\"resolvedScopeId\":" << t.resolvedScopeId
             << "}";
    }
    out_ << "]}";
}

void ASTJsonSerializer::visit(ScannerDeclNode& node) {
    out_ << "{"
         << "\"nodeType\":\"ScannerDecl\","
         << "\"line\":" << node.line << ","
         << "\"name\":\"" << escapeJson(node.name) << "\","
         << "\"varType\":\"Scanner\","
         << "\"resolvedScopeId\":" << node.resolvedScopeId
         << "}";
}

void ASTJsonSerializer::visit(ExprStmtNode& node) {
    out_ << "{"
         << "\"nodeType\":\"ExprStmt\","
         << "\"line\":" << node.line << ","
         << "\"expression\":";
    visitOrNull(node.expression.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(IncludeNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Directive\","
         << "\"line\":" << node.line << ","
         << "\"kind\":\"" << escapeJson(directiveKindToString(node.kind)) << "\","
         << "\"name\":\"" << escapeJson(node.name) << "\""
         << "}";
}

void ASTJsonSerializer::visit(MainFunctionNode& node) {
    out_ << "{"
         << "\"nodeType\":\"MainFunction\","
         << "\"line\":" << node.line << ","
         << "\"name\":\"main\","
         << "\"returnType\":\"" << escapeJson(dataTypeToString(node.returnType)) << "\","
         << "\"style\":\"" << (node.style == MainStyle::JAVA_CLASS ? "java-class" : "c-style") << "\","
         << "\"className\":\"" << escapeJson(node.className) << "\","
         << "\"body\":";
    visitOrNull(node.body.get());
    out_ << "}";
}

void ASTJsonSerializer::visit(ProgramNode& node) {
    out_ << "{"
         << "\"nodeType\":\"Program\","
         << "\"line\":" << node.line << ","
         << "\"includes\":[";
    for (size_t i = 0; i < node.includes.size(); ++i) {
        if (i > 0) {
            out_ << ",";
        }
        visitOrNull(node.includes[i].get());
    }
    out_ << "],"
         << "\"mainFunction\":";
    visitOrNull(node.mainFunction.get());
    out_ << "}";
}

} // namespace codeforge