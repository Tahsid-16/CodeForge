#include "codegen/tac_generator.h"
#include "common/printf_format.h"
#include <sstream>

namespace codeforge {

std::string TACGenerator::newTemp() {
    return "t" + std::to_string(tempCounter_++);
}

std::string TACGenerator::newLabel() {
    return "L" + std::to_string(labelCounter_++);
}

std::string TACGenerator::scopedVarName(const std::string& name, int scopeId) {
    if (scopeId > 0) {
        return name + "#" + std::to_string(scopeId);
    }
    return name;
}

TACOp TACGenerator::mapBinaryOp(Operator op) {
    switch (op) {
        case Operator::ADD: return TACOp::ADD;
        case Operator::SUB: return TACOp::SUB;
        case Operator::MUL: return TACOp::MUL;
        case Operator::DIV: return TACOp::DIV;
        case Operator::MOD: return TACOp::MOD;
        case Operator::EQ:  return TACOp::EQ;
        case Operator::NEQ: return TACOp::NEQ;
        case Operator::LT:  return TACOp::LT;
        case Operator::GT:  return TACOp::GT;
        case Operator::LE:  return TACOp::LE;
        case Operator::GE:  return TACOp::GE;
        default:            return TACOp::ASSIGN;
    }
}

TACOp TACGenerator::mapUnaryOp(Operator op) {
    switch (op) {
        case Operator::NEG: return TACOp::NEG;
        case Operator::POS: return TACOp::POS;
        case Operator::NOT: return TACOp::NOT;
        default:            return TACOp::ASSIGN;
    }
}

std::string TACGenerator::defaultLiteralForType(DataType type) {
    switch (type) {
        case DataType::INT:    return "0";
        case DataType::FLOAT:  return "0.0";
        case DataType::BOOL:   return "false";
        case DataType::STRING: return "";
        default:               return "0";
    }
}

const TACProgram& TACGenerator::generate(ProgramNode& root) {
    program_.clear();
    lastExpr_ = Operand{};
    tempCounter_ = 0;
    labelCounter_ = 0;

    root.accept(*this);
    return program_;
}

const TACProgram& TACGenerator::getProgram() const {
    return program_;
}

// ============================================================================
// Expression Visitors
// ============================================================================

void TACGenerator::visit(IntLiteralNode& node) {
    lastExpr_ = Operand{std::to_string(node.value), false, DataType::INT};
}

void TACGenerator::visit(FloatLiteralNode& node) {
    std::string text = formatDouble(node.value);
    // Preserve decimal point so integer-valued floats (e.g. 5.0) stay float in TAC
    if (text.find('.') == std::string::npos &&
        text.find('e') == std::string::npos &&
        text.find('E') == std::string::npos) {
        text += ".0";
    }
    lastExpr_ = Operand{std::move(text), false, DataType::FLOAT};
}

void TACGenerator::visit(BoolLiteralNode& node) {
    lastExpr_ = Operand{node.value ? "true" : "false", false, DataType::BOOL};
}

void TACGenerator::visit(StringLiteralNode& node) {
    lastExpr_ = Operand{node.value, true, DataType::STRING};
}

void TACGenerator::visit(IdentifierNode& node) {
    lastExpr_ = Operand{scopedVarName(node.name, node.resolvedScopeId), false, node.inferredType};
}

void TACGenerator::visit(BinaryExprNode& node) {
    if (node.op == Operator::AND || node.op == Operator::OR) {
        emitShortCircuit(node);
        return;
    }

    Operand lhs;
    if (node.left) {
        node.left->accept(*this);
        lhs = lastExpr_;
    }

    Operand rhs;
    if (node.right) {
        node.right->accept(*this);
        rhs = lastExpr_;
    }

    std::string temp = newTemp();
    program_.emit(TACInstruction(
        mapBinaryOp(node.op),
        temp,
        lhs.value,
        rhs.value,
        node.line,
        lhs.isString,
        rhs.isString,
        node.inferredType
    ));

    lastExpr_ = Operand{std::move(temp), false, node.inferredType};
}

// Lowers && / || with jumps so the right operand is only evaluated when needed:
//   a && b:  t = a; ifFalse t goto Lend; t = b; Lend:
//   a || b:  t = a; if t goto Lend;      t = b; Lend:
// This is what makes  (d != 0 && 10 / d > 1)  safe when d is 0.
void TACGenerator::emitShortCircuit(BinaryExprNode& node) {
    std::string result = newTemp();
    std::string endLabel = newLabel();

    if (node.left) {
        node.left->accept(*this);
    }
    program_.emit(TACInstruction(
        TACOp::ASSIGN, result, lastExpr_.value, "", node.line, lastExpr_.isString, false, DataType::BOOL
    ));
    program_.emit(TACInstruction(
        node.op == Operator::AND ? TACOp::IF_FALSE : TACOp::IF_TRUE,
        endLabel, result, "", node.line
    ));

    if (node.right) {
        node.right->accept(*this);
    }
    program_.emit(TACInstruction(
        TACOp::ASSIGN, result, lastExpr_.value, "", node.line, lastExpr_.isString, false, DataType::BOOL
    ));
    program_.emit(TACInstruction(TACOp::LABEL, endLabel, "", "", node.line));

    lastExpr_ = Operand{std::move(result), false, DataType::BOOL};
}

void TACGenerator::visit(UnaryExprNode& node) {
    Operand operand;
    if (node.operand) {
        node.operand->accept(*this);
        operand = lastExpr_;
    }

    std::string temp = newTemp();
    program_.emit(TACInstruction(
        mapUnaryOp(node.op),
        temp,
        operand.value,
        "",
        node.line,
        operand.isString,
        false,
        node.inferredType
    ));

    lastExpr_ = Operand{std::move(temp), false, node.inferredType};
}

void TACGenerator::visit(CastNode& node) {
    Operand operand;
    if (node.operand) {
        node.operand->accept(*this);
        operand = lastExpr_;
    }

    std::string temp = newTemp();
    program_.emit(TACInstruction(
        TACOp::CAST, temp, operand.value, "", node.line, operand.isString, false, node.targetType
    ));
    lastExpr_ = Operand{std::move(temp), false, node.targetType};
}

// ============================================================================
// Statement & Root Visitors
// ============================================================================

void TACGenerator::visit(VarDeclNode& node) {
    std::string target = scopedVarName(node.name, node.resolvedScopeId);

    if (node.initializer) {
        node.initializer->accept(*this);
        program_.emit(TACInstruction(
            TACOp::ASSIGN,
            target,
            lastExpr_.value,
            "",
            node.line,
            lastExpr_.isString,
            false,
            node.varType
        ));
    } else {
        program_.emit(TACInstruction(
            TACOp::ASSIGN,
            target,
            defaultLiteralForType(node.varType),
            "",
            node.line,
            node.varType == DataType::STRING,
            false,
            node.varType
        ));
    }
}

void TACGenerator::visit(AssignNode& node) {
    std::string target = scopedVarName(node.name, node.resolvedScopeId);

    if (node.value) {
        node.value->accept(*this);
        program_.emit(TACInstruction(
            TACOp::ASSIGN,
            target,
            lastExpr_.value,
            "",
            node.line,
            lastExpr_.isString,
            false,
            lastExpr_.type
        ));
    }
}

void TACGenerator::visit(PrintNode& node) {
    if (node.isFormatted) {
        // Like C, every value is computed first; then the format is written piece by
        // piece: literal text as-is, each conversion with its value
        std::vector<Operand> values;
        for (const auto& arg : node.args) {
            if (arg) {
                arg->accept(*this);
                values.push_back(lastExpr_);
            }
        }
        std::vector<FormatPiece> pieces;
        std::string error;
        parsePrintfFormat(node.format, pieces, error); // already validated
        size_t next = 0;
        for (const auto& piece : pieces) {
            if (!piece.isConversion) {
                program_.emit(TACInstruction(TACOp::WRITE, "", piece.text, "", node.line, true, false,
                                             DataType::STRING));
            } else if (next < values.size()) {
                const Operand& value = values[next++];
                program_.emit(TACInstruction(TACOp::WRITE, "", value.value, piece.text, node.line,
                                             value.isString, false, value.type));
            }
        }
        return;
    }

    if (node.expression) {
        node.expression->accept(*this);
        program_.emit(TACInstruction(
            TACOp::PRINT,
            "",
            lastExpr_.value,
            "",
            node.line,
            lastExpr_.isString,
            false,
            lastExpr_.type
        ));
    }
}

void TACGenerator::visit(BlockNode& node) {
    for (const auto& stmt : node.statements) {
        if (stmt) {
            stmt->accept(*this);
        }
    }
}

void TACGenerator::visit(IfNode& node) {
    Operand cond;
    if (node.condition) {
        node.condition->accept(*this);
        cond = lastExpr_;
    }

    if (node.elseBranch) {
        std::string elseLabel = newLabel();
        std::string endLabel = newLabel();

        program_.emit(TACInstruction(
            TACOp::IF_FALSE, elseLabel, cond.value, "", node.line, cond.isString, false
        ));

        if (node.thenBranch) {
            node.thenBranch->accept(*this);
        }

        program_.emit(TACInstruction(TACOp::GOTO, endLabel, "", "", node.line));
        program_.emit(TACInstruction(TACOp::LABEL, elseLabel, "", "", node.line));
        node.elseBranch->accept(*this);
        program_.emit(TACInstruction(TACOp::LABEL, endLabel, "", "", node.line));
    } else {
        std::string endLabel = newLabel();

        program_.emit(TACInstruction(
            TACOp::IF_FALSE, endLabel, cond.value, "", node.line, cond.isString, false
        ));

        if (node.thenBranch) {
            node.thenBranch->accept(*this);
        }

        program_.emit(TACInstruction(TACOp::LABEL, endLabel, "", "", node.line));
    }
}

void TACGenerator::visit(WhileNode& node) {
    std::string startLabel = newLabel();
    std::string endLabel = newLabel();

    program_.emit(TACInstruction(TACOp::LABEL, startLabel, "", "", node.line));

    if (node.condition) {
        node.condition->accept(*this);
        program_.emit(TACInstruction(
            TACOp::IF_FALSE, endLabel, lastExpr_.value, "", node.line, lastExpr_.isString, false
        ));
    }

    if (node.body) {
        node.body->accept(*this);
    }

    program_.emit(TACInstruction(TACOp::GOTO, startLabel, "", "", node.line));
    program_.emit(TACInstruction(TACOp::LABEL, endLabel, "", "", node.line));
}

void TACGenerator::visit(ForNode& node) {
    if (node.init) {
        node.init->accept(*this);
    }

    std::string startLabel = newLabel();
    std::string endLabel = newLabel();

    program_.emit(TACInstruction(TACOp::LABEL, startLabel, "", "", node.line));

    if (node.condition) {
        node.condition->accept(*this);
        program_.emit(TACInstruction(
            TACOp::IF_FALSE, endLabel, lastExpr_.value, "", node.line, lastExpr_.isString, false
        ));
    }

    if (node.body) {
        node.body->accept(*this);
    }

    if (node.update) {
        node.update->accept(*this);
    }

    program_.emit(TACInstruction(TACOp::GOTO, startLabel, "", "", node.line));
    program_.emit(TACInstruction(TACOp::LABEL, endLabel, "", "", node.line));
}

void TACGenerator::visit(ReturnNode& node) {
    if (node.value) {
        node.value->accept(*this);
        program_.emit(TACInstruction(
            TACOp::RETURN, "", lastExpr_.value, "", node.line, lastExpr_.isString, false, DataType::INT
        ));
    } else {
        program_.emit(TACInstruction(TACOp::RETURN, "", "", "", node.line));
    }
}

void TACGenerator::visit(InputNode& node) {
    // scanf / cin: one READ per variable, in order
    for (const auto& target : node.targets) {
        program_.emit(TACInstruction(
            TACOp::READ, scopedVarName(target.name, target.resolvedScopeId), "", "",
            node.line, false, false, target.type
        ));
    }
}

void TACGenerator::visit(ScannerDeclNode&) {
    // Creating the Scanner only connects the program to its input; no instruction needed
}

void TACGenerator::visit(ScannerCallNode& node) {
    if (node.method == "close") {
        lastExpr_ = Operand{};
        return;
    }
    std::string temp = newTemp();
    program_.emit(TACInstruction(TACOp::READ, temp, "", "", node.line, false, false, node.inferredType));
    lastExpr_ = Operand{std::move(temp), false, node.inferredType};
}

void TACGenerator::visit(ExprStmtNode& node) {
    if (node.expression) {
        node.expression->accept(*this);
    }
}

void TACGenerator::visit(IncludeNode&) {
    // Header files only make names available to the semantic checks; they emit no code
}

void TACGenerator::visit(MainFunctionNode& node) {
    // Entry label marks where execution starts
    program_.emit(TACInstruction(TACOp::LABEL, "main", "", "", node.line));
    if (node.body) {
        node.body->accept(*this);
    }
}

void TACGenerator::visit(ProgramNode& node) {
    if (node.mainFunction) {
        node.mainFunction->accept(*this);
    }
}

} // namespace codeforge