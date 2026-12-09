#include "common/error_reporter.h"
#include <algorithm>
#include <iostream>
#include <sstream>

namespace codeforge {

void ErrorReporter::report(ErrorPhase phase, int line, int column, const std::string& message) {
    errors_.emplace_back(phase, line, column, message);
}

void ErrorReporter::reportLexical(int line, const std::string& message, int column) {
    report(ErrorPhase::LEXICAL, line, column, message);
}

void ErrorReporter::reportSyntax(int line, const std::string& message, int column) {
    report(ErrorPhase::SYNTAX, line, column, message);
}

void ErrorReporter::reportSemantic(int line, const std::string& message, int column) {
    report(ErrorPhase::SEMANTIC, line, column, message);
}

void ErrorReporter::reportWarning(int line, const std::string& message, int column) {
    // Warnings are tagged SEMANTIC (the phase that finds them) but kept in a separate list,
    // ordered by line so they read top-to-bottom like the source
    DiagnosticError warning(ErrorPhase::SEMANTIC, line, column, message);
    auto pos = std::upper_bound(
        warnings_.begin(), warnings_.end(), warning,
        [](const DiagnosticError& a, const DiagnosticError& b) { return a.line < b.line; });
    warnings_.insert(pos, warning);
}

const std::vector<DiagnosticError>& ErrorReporter::getWarnings() const {
    return warnings_;
}

size_t ErrorReporter::warningCount() const {
    return warnings_.size();
}

bool ErrorReporter::hasErrors() const {
    return !errors_.empty();
}

size_t ErrorReporter::errorCount() const {
    return errors_.size();
}

const std::vector<DiagnosticError>& ErrorReporter::getErrors() const {
    return errors_;
}

void ErrorReporter::clear() {
    errors_.clear();
    warnings_.clear();
}

void ErrorReporter::printToTerminal() const {
    for (const auto& err : errors_) {
        std::cerr << "[" << errorPhaseToString(err.phase) << "] "
                  << "Line " << err.line << ": " << err.message << "\n";
    }
}

void ErrorReporter::printWarningsToTerminal() const {
    for (const auto& warning : warnings_) {
        std::cerr << "[Warning] Line " << warning.line << ": " << warning.message << "\n";
    }
}

std::string ErrorReporter::warningsToJson() const {
    std::ostringstream ss;
    ss << "[";
    for (size_t i = 0; i < warnings_.size(); ++i) {
        const auto& w = warnings_[i];
        ss << (i ? "," : "") << "{"
           << "\"phase\":\"Warning\","
           << "\"line\":" << w.line << ","
           << "\"column\":" << w.column << ","
           << "\"message\":\"" << escapeJson(w.message) << "\""
           << "}";
    }
    ss << "]";
    return ss.str();
}

std::string ErrorReporter::toJson() const {
    std::ostringstream ss;
    ss << "[\n";
    for (size_t i = 0; i < errors_.size(); ++i) {
        const auto& err = errors_[i];
        ss << "    {\n"
           << "      \"phase\": \"" << escapeJson(errorPhaseToString(err.phase)) << "\",\n"
           << "      \"line\": " << err.line << ",\n"
           << "      \"column\": " << err.column << ",\n"
           << "      \"message\": \"" << escapeJson(err.message) << "\"\n"
           << "    }" << (i + 1 < errors_.size() ? "," : "") << "\n";
    }
    ss << "  ]";
    return ss.str();
}

} // namespace codeforge