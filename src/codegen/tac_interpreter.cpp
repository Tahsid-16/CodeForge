#include "codegen/tac_interpreter.h"
#include "common/printf_format.h"
#include <cstdio>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <iomanip>
#include <sstream>

namespace codeforge
{

    namespace
    {
        // 32-bit two's-complement wrap-around (like a real int), computed without
        // signed-overflow undefined behaviour in the host C++ program
        int wrapInt(long long v)
        {
            return static_cast<int>(static_cast<std::int32_t>(static_cast<std::uint32_t>(v)));
        }
    } // namespace

    // (int) truncates toward zero like C; out-of-range floats are clamped to the int range
    RuntimeValue castValue(const RuntimeValue &val, DataType target)
    {
        switch (target)
        {
        case DataType::INT:
        {
            if (val.type == DataType::FLOAT)
            {
                double d = std::trunc(val.floatVal);
                if (std::isnan(d))
                    return RuntimeValue::makeInt(0);
                if (d >= 2147483647.0)
                    return RuntimeValue::makeInt(2147483647);
                if (d <= -2147483648.0)
                    return RuntimeValue::makeInt(-2147483647 - 1);
                return RuntimeValue::makeInt(static_cast<int>(d));
            }
            if (val.type == DataType::BOOL)
                return RuntimeValue::makeInt(val.boolVal ? 1 : 0);
            return RuntimeValue::makeInt(val.intVal);
        }
        case DataType::FLOAT:
            return RuntimeValue::makeFloat(val.asDouble());
        case DataType::BOOL:
            return RuntimeValue::makeBool(val.asBool());
        default:
            return val;
        }
    }

    // ============================================================================
    // RuntimeValue
    // ============================================================================

    RuntimeValue RuntimeValue::makeInt(int v)
    {
        RuntimeValue val;
        val.type = DataType::INT;
        val.intVal = v;
        return val;
    }

    RuntimeValue RuntimeValue::makeFloat(double v)
    {
        RuntimeValue val;
        val.type = DataType::FLOAT;
        val.floatVal = (v == 0.0) ? 0.0 : v; // Normalize -0.0 to 0.0
        return val;
    }

    RuntimeValue RuntimeValue::makeBool(bool v)
    {
        RuntimeValue val;
        val.type = DataType::BOOL;
        val.boolVal = v;
        return val;
    }

    RuntimeValue RuntimeValue::makeString(std::string v)
    {
        RuntimeValue val;
        val.type = DataType::STRING;
        val.strVal = std::move(v);
        return val;
    }

    double RuntimeValue::asDouble() const
    {
        if (type == DataType::FLOAT)
        {
            return floatVal;
        }
        if (type == DataType::INT)
        {
            return static_cast<double>(intVal);
        }
        if (type == DataType::BOOL)
        {
            return boolVal ? 1.0 : 0.0;
        }
        return 0.0;
    }

    bool RuntimeValue::asBool() const
    {
        if (type == DataType::BOOL)
        {
            return boolVal;
        }
        if (type == DataType::INT)
        {
            return intVal != 0;
        }
        if (type == DataType::FLOAT)
        {
            return floatVal != 0.0;
        }
        return !strVal.empty();
    }

    std::string RuntimeValue::toDisplayString() const
    {
        switch (type)
        {
        case DataType::INT:
            return std::to_string(intVal);
        case DataType::FLOAT:
        {
            std::ostringstream ss;
            ss << std::setprecision(12) << floatVal;
            return ss.str();
        }
        case DataType::BOOL:
            return boolVal ? "true" : "false";
        case DataType::STRING:
            return strVal;
        default:
            return "";
        }
    }

    // ============================================================================
    // TACInterpreter
    // ============================================================================

    TACInterpreter::TACInterpreter(size_t maxSteps) : maxSteps_(maxSteps) {}

    void TACInterpreter::reset()
    {
        stepsExecuted_ = 0;
        env_.clear();
        outputs_.clear();
        hasRuntimeError_ = false;
        runtimeError_.clear();
        exitCode_ = 0;
        inputsRead_.clear();
        pendingWords_.clear();
        terminal_.clear();
        stdoutLine_.clear();
        terminalLine_.clear();
        endedMidLine_ = false;
        waitingForInput_ = false;
        waitingLine_ = 0;
    }

    void TACInterpreter::setInput(std::istream *input)
    {
        input_ = input;
    }

    const std::vector<std::string> &TACInterpreter::getInputsRead() const
    {
        return inputsRead_;
    }

    void TACInterpreter::setLiveOutput(std::ostream *out)
    {
        liveOutput_ = out;
    }

    void TACInterpreter::setPauseAtEndOfInput(bool pause)
    {
        pauseAtEndOfInput_ = pause;
    }

    bool TACInterpreter::isWaitingForInput() const
    {
        return waitingForInput_;
    }

    const std::vector<TerminalLine> &TACInterpreter::getTerminal() const
    {
        return terminal_;
    }

    // Takes the next value from the line the user typed; when that line is used up,
    // waits for the next line (a terminal sends input one line at a time)
    bool TACInterpreter::nextInputWord(const TACInstruction &instr, std::string &word)
    {
        std::istream &in = input_ ? *input_ : std::cin;
        while (pendingWords_.empty())
        {
            if (liveOutput_)
            {
                liveOutput_->flush(); // the prompt must be visible before we wait
            }
            std::string line;
            if (!std::getline(in, line))
            {
                if (pauseAtEndOfInput_)
                {
                    waitingForInput_ = true;
                    waitingType_ = instr.resultType;
                    waitingLine_ = instr.line;
                }
                else
                {
                    setRuntimeError(instr.line,
                                    "The program asked for input (" + dataTypeToString(instr.resultType) +
                                        ") but the input ended.");
                }
                return false;
            }
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            // Text printed without '\n' just before (a prompt) shares the line with what was typed
            terminal_.push_back(TerminalLine{true, line, terminalLine_});
            terminalLine_.clear();

            std::istringstream words(line);
            std::string w;
            while (words >> w)
            {
                pendingWords_.push_back(w);
            }
        }
        word = pendingWords_.front();
        pendingWords_.pop_front();
        return true;
    }

    // Reads the next value and converts it to the READ's type
    bool TACInterpreter::readValue(const TACInstruction &instr, RuntimeValue &out)
    {
        std::string word;
        if (!nextInputWord(instr, word))
        {
            return false;
        }
        inputsRead_.push_back(word);

        const std::string expected = dataTypeToString(instr.resultType);
        try
        {
            size_t used = 0;
            if (instr.resultType == DataType::INT)
            {
                long long v = std::stoll(word, &used);
                if (used != word.size() || v < -2147483648LL || v > 2147483647LL)
                {
                    throw std::invalid_argument("not an int");
                }
                out = RuntimeValue::makeInt(static_cast<int>(v));
                return true;
            }
            if (instr.resultType == DataType::FLOAT)
            {
                double v = std::stod(word, &used);
                if (used != word.size())
                {
                    throw std::invalid_argument("not a float");
                }
                out = RuntimeValue::makeFloat(v);
                return true;
            }
            if (instr.resultType == DataType::BOOL)
            {
                std::string lower;
                for (char c : word)
                {
                    lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
                }
                if (lower == "true" || lower == "1")
                {
                    out = RuntimeValue::makeBool(true);
                    return true;
                }
                if (lower == "false" || lower == "0")
                {
                    out = RuntimeValue::makeBool(false);
                    return true;
                }
            }
        }
        catch (const std::exception &)
        {
            // fall through to the error below
        }

        setRuntimeError(instr.line, "Input '" + word + "' is not a valid " + expected + ".");
        return false;
    }

    void TACInterpreter::setRuntimeError(int line, const std::string &message)
    {
        hasRuntimeError_ = true;
        if (line > 0)
        {
            runtimeError_ = "Runtime Error at line " + std::to_string(line) + ": " + message;
        }
        else
        {
            runtimeError_ = "Runtime Error: " + message;
        }
    }

    RuntimeValue TACInterpreter::resolveOperand(const std::string &operand, bool isString) const
    {
        if (isString)
        {
            return RuntimeValue::makeString(operand);
        }
        if (operand == "true")
        {
            return RuntimeValue::makeBool(true);
        }
        if (operand == "false")
        {
            return RuntimeValue::makeBool(false);
        }

        auto it = env_.find(operand);
        if (it != env_.end())
        {
            return it->second;
        }

        // Parse numeric literals
        if (!operand.empty())
        {
            bool looksNumeric = (operand[0] >= '0' && operand[0] <= '9') ||
                                operand[0] == '.' ||
                                ((operand[0] == '-' || operand[0] == '+') && operand.size() > 1);
            if (looksNumeric)
            {
                try
                {
                    if (operand.find('.') != std::string::npos ||
                        operand.find('e') != std::string::npos ||
                        operand.find('E') != std::string::npos)
                    {
                        return RuntimeValue::makeFloat(std::stod(operand));
                    }
                    return RuntimeValue::makeInt(std::stoi(operand));
                }
                catch (...)
                {
                    // Fall through to default 0
                }
            }
        }

        return RuntimeValue::makeInt(0);
    }

    bool TACInterpreter::outputEndedMidLine() const
    {
        return endedMidLine_;
    }

    void TACInterpreter::emitText(const std::string &text)
    {
        if (liveOutput_)
        {
            *liveOutput_ << text;
            liveOutput_->flush();
        }
        for (char c : text)
        {
            if (c == '\n')
            {
                outputs_.push_back(stdoutLine_);
                terminal_.push_back(TerminalLine{false, terminalLine_, ""});
                stdoutLine_.clear();
                terminalLine_.clear();
            }
            else
            {
                stdoutLine_ += c;
                terminalLine_ += c;
            }
        }
    }

    // Keeps the last unfinished line. While the program waits for input, the
    // terminal's unfinished line is the prompt shown in front of the input box.
    void TACInterpreter::finishOutput()
    {
        endedMidLine_ = !stdoutLine_.empty();
        if (!stdoutLine_.empty())
        {
            outputs_.push_back(stdoutLine_);
            stdoutLine_.clear();
        }
        if (!terminalLine_.empty() && !waitingForInput_)
        {
            terminal_.push_back(TerminalLine{false, terminalLine_, ""});
            terminalLine_.clear();
        }
    }

    namespace
    {
        // Formats one printf conversion ("%5d", "%.2f", "%s") the way C does
        std::string formatConversion(const std::string &spec, const RuntimeValue &value)
        {
            std::vector<FormatPiece> pieces;
            std::string error;
            if (!parsePrintfFormat(spec, pieces, error) || pieces.size() != 1 || !pieces[0].isConversion)
            {
                return value.toDisplayString();
            }
            const FormatPiece &p = pieces[0];
            std::string cfmt = "%" + p.flags;
            if (p.width >= 0)
                cfmt += std::to_string(p.width);
            if (p.precision >= 0)
                cfmt += "." + std::to_string(p.precision);

            std::vector<char> buffer(512);
            int written = 0;
            if (p.conversion == 'd')
            {
                int v = value.type == DataType::BOOL ? (value.boolVal ? 1 : 0) : value.intVal;
                cfmt += "d";
                written = std::snprintf(buffer.data(), buffer.size(), cfmt.c_str(), v);
            }
            else if (p.conversion == 'f')
            {
                cfmt += "f";
                written = std::snprintf(buffer.data(), buffer.size(), cfmt.c_str(), value.asDouble());
            }
            else
            {
                cfmt += "s";
                std::string text = value.type == DataType::STRING ? value.strVal : value.toDisplayString();
                buffer.resize(text.size() + 512);
                written = std::snprintf(buffer.data(), buffer.size(), cfmt.c_str(), text.c_str());
            }
            if (written < 0)
            {
                return value.toDisplayString();
            }
            if (static_cast<size_t>(written) >= buffer.size())
            {
                written = static_cast<int>(buffer.size()) - 1; // huge %f values are cut, never overflowed
            }
            return std::string(buffer.data(), static_cast<size_t>(written));
        }
    } // namespace

    bool TACInterpreter::execute(const TACProgram &program)
    {
        reset();
        bool ok = runProgram(program);
        finishOutput();
        return ok;
    }

    bool TACInterpreter::runProgram(const TACProgram &program)
    {
        const auto &instructions = program.getInstructions();
        if (instructions.empty())
        {
            return true;
        }

        // Pre-index all LABEL positions for O(1) jumps
        std::unordered_map<std::string, size_t> labelPositions;
        for (size_t i = 0; i < instructions.size(); ++i)
        {
            if (instructions[i].op == TACOp::LABEL)
            {
                labelPositions[instructions[i].result] = i;
            }
        }

        size_t pc = 0;
        while (pc < instructions.size())
        {
            if (++stepsExecuted_ > maxSteps_)
            {
                setRuntimeError(
                    instructions[pc].line,
                    "Execution halted after exceeding step limit (" +
                        std::to_string(maxSteps_) + " instructions). Possible infinite loop.");
                return false;
            }

            const auto &instr = instructions[pc];

            switch (instr.op)
            {
            case TACOp::LABEL:
                ++pc;
                break;

            case TACOp::GOTO:
            {
                auto it = labelPositions.find(instr.result);
                if (it == labelPositions.end())
                {
                    setRuntimeError(instr.line, "Jump to undefined label '" + instr.result + "'.");
                    return false;
                }
                pc = it->second;
                break;
            }

            case TACOp::IF_FALSE:
            case TACOp::IF_TRUE:
            {
                RuntimeValue cond = resolveOperand(instr.arg1, instr.arg1IsString);
                bool jump = (instr.op == TACOp::IF_TRUE) ? cond.asBool() : !cond.asBool();
                if (jump)
                {
                    auto it = labelPositions.find(instr.result);
                    if (it == labelPositions.end())
                    {
                        setRuntimeError(instr.line, "Branch to undefined label '" + instr.result + "'.");
                        return false;
                    }
                    pc = it->second;
                }
                else
                {
                    ++pc;
                }
                break;
            }

            case TACOp::ASSIGN:
            {
                RuntimeValue val = resolveOperand(instr.arg1, instr.arg1IsString);
                // Preserve target float type on int -> float widening
                if (instr.resultType == DataType::FLOAT && val.type == DataType::INT)
                {
                    val = RuntimeValue::makeFloat(static_cast<double>(val.intVal));
                }
                else
                {
                    auto existing = env_.find(instr.result);
                    if (existing != env_.end() &&
                        existing->second.type == DataType::FLOAT &&
                        val.type == DataType::INT)
                    {
                        val = RuntimeValue::makeFloat(static_cast<double>(val.intVal));
                    }
                }
                env_[instr.result] = std::move(val);
                ++pc;
                break;
            }

            case TACOp::ADD:
            case TACOp::SUB:
            case TACOp::MUL:
            case TACOp::DIV:
            case TACOp::MOD:
            {
                RuntimeValue lhs = resolveOperand(instr.arg1, instr.arg1IsString);
                RuntimeValue rhs = resolveOperand(instr.arg2, instr.arg2IsString);

                if (instr.op == TACOp::MOD)
                {
                    if (rhs.intVal == 0)
                    {
                        setRuntimeError(instr.line, "Modulo by zero.");
                        return false;
                    }
                    // long long avoids the INT_MIN % -1 hardware trap
                    env_[instr.result] = RuntimeValue::makeInt(
                        wrapInt(static_cast<long long>(lhs.intVal) % rhs.intVal));
                    ++pc;
                    break;
                }

                bool useFloat = (lhs.type == DataType::FLOAT || rhs.type == DataType::FLOAT ||
                                 instr.resultType == DataType::FLOAT);

                if (instr.op == TACOp::DIV)
                {
                    if (useFloat)
                    {
                        if (rhs.asDouble() == 0.0)
                        {
                            setRuntimeError(instr.line, "Division by zero.");
                            return false;
                        }
                        env_[instr.result] = RuntimeValue::makeFloat(lhs.asDouble() / rhs.asDouble());
                    }
                    else
                    {
                        if (rhs.intVal == 0)
                        {
                            setRuntimeError(instr.line, "Division by zero.");
                            return false;
                        }
                        // long long avoids the INT_MIN / -1 hardware trap
                        env_[instr.result] = RuntimeValue::makeInt(
                            wrapInt(static_cast<long long>(lhs.intVal) / rhs.intVal));
                    }
                    ++pc;
                    break;
                }

                if (useFloat)
                {
                    double a = lhs.asDouble();
                    double b = rhs.asDouble();
                    double res = 0.0;
                    if (instr.op == TACOp::ADD)
                        res = a + b;
                    else if (instr.op == TACOp::SUB)
                        res = a - b;
                    else if (instr.op == TACOp::MUL)
                        res = a * b;
                    env_[instr.result] = RuntimeValue::makeFloat(res);
                }
                else
                {
                    long long a = lhs.intVal;
                    long long b = rhs.intVal;
                    long long res = 0;
                    if (instr.op == TACOp::ADD)
                        res = a + b;
                    else if (instr.op == TACOp::SUB)
                        res = a - b;
                    else if (instr.op == TACOp::MUL)
                        res = a * b;
                    env_[instr.result] = RuntimeValue::makeInt(wrapInt(res));
                }
                ++pc;
                break;
            }

            case TACOp::NEG:
            {
                RuntimeValue val = resolveOperand(instr.arg1, instr.arg1IsString);
                if (val.type == DataType::FLOAT)
                {
                    env_[instr.result] = RuntimeValue::makeFloat(-val.floatVal);
                }
                else
                {
                    env_[instr.result] = RuntimeValue::makeInt(wrapInt(-static_cast<long long>(val.intVal)));
                }
                ++pc;
                break;
            }

            case TACOp::POS:
            {
                RuntimeValue val = resolveOperand(instr.arg1, instr.arg1IsString);
                env_[instr.result] = std::move(val);
                ++pc;
                break;
            }

            case TACOp::CAST:
            {
                RuntimeValue val = resolveOperand(instr.arg1, instr.arg1IsString);
                env_[instr.result] = castValue(val, instr.resultType);
                ++pc;
                break;
            }

            case TACOp::NOT:
            {
                RuntimeValue val = resolveOperand(instr.arg1, instr.arg1IsString);
                env_[instr.result] = RuntimeValue::makeBool(!val.asBool());
                ++pc;
                break;
            }

            case TACOp::EQ:
            case TACOp::NEQ:
            {
                RuntimeValue lhs = resolveOperand(instr.arg1, instr.arg1IsString);
                RuntimeValue rhs = resolveOperand(instr.arg2, instr.arg2IsString);
                bool equal = false;

                if (lhs.type == DataType::STRING && rhs.type == DataType::STRING)
                {
                    equal = (lhs.strVal == rhs.strVal);
                }
                else if (lhs.type == DataType::BOOL && rhs.type == DataType::BOOL)
                {
                    equal = (lhs.boolVal == rhs.boolVal);
                }
                else
                {
                    equal = (lhs.asDouble() == rhs.asDouble());
                }

                env_[instr.result] = RuntimeValue::makeBool(
                    instr.op == TACOp::EQ ? equal : !equal);
                ++pc;
                break;
            }

            case TACOp::LT:
            case TACOp::GT:
            case TACOp::LE:
            case TACOp::GE:
            {
                RuntimeValue lhs = resolveOperand(instr.arg1, instr.arg1IsString);
                RuntimeValue rhs = resolveOperand(instr.arg2, instr.arg2IsString);
                double a = lhs.asDouble();
                double b = rhs.asDouble();
                bool res = false;

                if (instr.op == TACOp::LT)
                    res = (a < b);
                else if (instr.op == TACOp::GT)
                    res = (a > b);
                else if (instr.op == TACOp::LE)
                    res = (a <= b);
                else if (instr.op == TACOp::GE)
                    res = (a >= b);

                env_[instr.result] = RuntimeValue::makeBool(res);
                ++pc;
                break;
            }

            case TACOp::READ:
            {
                RuntimeValue val;
                if (!readValue(instr, val))
                {
                    return false;
                }
                env_[instr.result] = std::move(val);
                ++pc;
                break;
            }

            case TACOp::RETURN:
            {
                // Leaving main ends the program; its value becomes the exit code
                if (!instr.arg1.empty())
                {
                    exitCode_ = resolveOperand(instr.arg1, instr.arg1IsString).intVal;
                }
                return true;
            }

            case TACOp::PRINT:
            {
                RuntimeValue val = resolveOperand(instr.arg1, instr.arg1IsString);
                emitText(val.toDisplayString() + "\n");
                ++pc;
                break;
            }

            case TACOp::WRITE:
            {
                RuntimeValue val = resolveOperand(instr.arg1, instr.arg1IsString);
                emitText(instr.arg2.empty() ? val.toDisplayString() : formatConversion(instr.arg2, val));
                ++pc;
                break;
            }
            }
        }

        return true;
    }

    const std::vector<std::string> &TACInterpreter::getOutputs() const
    {
        return outputs_;
    }

    bool TACInterpreter::hasRuntimeError() const
    {
        return hasRuntimeError_;
    }

    const std::string &TACInterpreter::getRuntimeError() const
    {
        return runtimeError_;
    }

    int TACInterpreter::getExitCode() const
    {
        return exitCode_;
    }

    size_t TACInterpreter::getStepsExecuted() const
    {
        return stepsExecuted_;
    }

    std::string TACInterpreter::outputsToJson() const
    {
        std::ostringstream ss;
        ss << "[";
        for (size_t i = 0; i < outputs_.size(); ++i)
        {
            if (i > 0)
            {
                ss << ",";
            }
            ss << "\"" << escapeJson(outputs_[i]) << "\"";
        }
        ss << "]";
        return ss.str();
    }

    std::string TACInterpreter::terminalToJson() const
    {
        std::ostringstream ss;
        ss << "[";
        for (size_t i = 0; i < terminal_.size(); ++i)
        {
            if (i > 0)
            {
                ss << ",";
            }
            ss << "{\"kind\":\"" << (terminal_[i].isInput ? "input" : "output")
               << "\",\"text\":\"" << escapeJson(terminal_[i].text) << "\"";
            if (terminal_[i].isInput)
            {
                ss << ",\"prompt\":\"" << escapeJson(terminal_[i].prompt) << "\"";
            }
            ss << "}";
        }
        ss << "]";
        return ss.str();
    }

    std::string TACInterpreter::waitingForInputToJson() const
    {
        if (!waitingForInput_)
        {
            return "null";
        }
        return "{\"type\":\"" + dataTypeToString(waitingType_) + "\",\"line\":" +
               std::to_string(waitingLine_) + ",\"prompt\":\"" + escapeJson(terminalLine_) + "\"}";
    }

    std::string TACInterpreter::runtimeErrorToJson() const
    {
        if (!hasRuntimeError_)
        {
            return "null";
        }
        return "\"" + escapeJson(runtimeError_) + "\"";
    }

} // namespace codeforge