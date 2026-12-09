#ifndef CODEFORGE_CODEGEN_TAC_INTERPRETER_H
#define CODEFORGE_CODEGEN_TAC_INTERPRETER_H

#include <cstddef>
#include <deque>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
#include "codegen/tac.h"
#include "common/types.h"

namespace codeforge {

struct RuntimeValue {
    DataType type = DataType::INT;
    int intVal = 0;
    double floatVal = 0.0;
    bool boolVal = false;
    std::string strVal;

    static RuntimeValue makeInt(int v);
    static RuntimeValue makeFloat(double v);
    static RuntimeValue makeBool(bool v);
    static RuntimeValue makeString(std::string v);

    double asDouble() const;
    bool asBool() const;
    std::string toDisplayString() const;
};

// Converts a value for a CAST instruction: (int) truncates, (float) widens, (bool) tests != 0
RuntimeValue castValue(const RuntimeValue& val, DataType target);

// One line of the program's terminal: a printed line, or a line the user typed.
// 'prompt' is text printed on that line just before the user typed (printf("Age: ")).
struct TerminalLine {
    bool isInput;
    std::string text;
    std::string prompt;
};

class TACInterpreter {
private:
    size_t maxSteps_;
    size_t stepsExecuted_ = 0;
    std::unordered_map<std::string, RuntimeValue> env_;
    std::vector<std::string> outputs_;
    bool hasRuntimeError_ = false;
    int exitCode_ = 0;
    std::istream* input_ = nullptr;   // where READ takes its values from (std::cin when not set)
    std::ostream* liveOutput_ = nullptr;
    bool pauseAtEndOfInput_ = false;
    bool waitingForInput_ = false;
    DataType waitingType_ = DataType::INT;
    int waitingLine_ = 0;
    std::deque<std::string> pendingWords_;   // rest of the line the user typed last
    std::vector<std::string> inputsRead_;
    std::vector<TerminalLine> terminal_;
    std::string stdoutLine_;     // printed text after the last '\n' (not finished yet)
    std::string terminalLine_;   // same, for the terminal transcript (cleared when the user types)
    bool endedMidLine_ = false;

    bool runProgram(const TACProgram& program);
    void emitText(const std::string& text);   // program output; lines end only at '\n'
    void finishOutput();

    bool nextInputWord(const TACInstruction& instr, std::string& word);
    bool readValue(const TACInstruction& instr, RuntimeValue& out);
    std::string runtimeError_;

    RuntimeValue resolveOperand(const std::string& operand, bool isString) const;
    void setRuntimeError(int line, const std::string& message);

public:
    explicit TACInterpreter(size_t maxSteps = 10000);

    // Sets the stream that scanf / cin / Scanner read from (std::cin when not set).
    // Input is read a line at a time, like a terminal: one line can hold several values.
    void setInput(std::istream* input);
    const std::vector<std::string>& getInputsRead() const;

    // Prints each output line to this stream the moment it is produced, so prompts
    // appear before the program waits for the keyboard (used by the CLI)
    void setLiveOutput(std::ostream* out);

    // Instead of failing when the input ends, stop and report which value the
    // program is waiting for (used by the Web IDE, which then asks the user)
    void setPauseAtEndOfInput(bool pause);
    bool isWaitingForInput() const;

    // Output lines and typed lines in the order they happened
    const std::vector<TerminalLine>& getTerminal() const;

    // True when the last thing printed did not end with '\n' (the CLI then adds one
    // before its "[Program exited ...]" line)
    bool outputEndedMidLine() const;

    // Executes a TACProgram; returns true if execution finished with no runtime error
    bool execute(const TACProgram& program);
    void reset();

    const std::vector<std::string>& getOutputs() const;
    bool hasRuntimeError() const;
    const std::string& getRuntimeError() const;
    size_t getStepsExecuted() const;
    int getExitCode() const;

    // CLI & --json formatters
    std::string outputsToJson() const;
    std::string runtimeErrorToJson() const;
    std::string terminalToJson() const;
    std::string waitingForInputToJson() const;
};

} // namespace codeforge

#endif // CODEFORGE_CODEGEN_TAC_INTERPRETER_H