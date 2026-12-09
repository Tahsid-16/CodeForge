#!/usr/bin/env bash
# Phase 4 & 5 tests: TAC generation and the TAC interpreter (execution + runtime guards)
set -u
source "$(dirname "$0")/test_helpers.sh"

echo "=== Running CodeForge Codegen & Execution Tests ==="

# 1. Existing Demo Programs (TAC + Live Output + JSON)
assert_pass_contains "Demo C: TAC + execution output" \
    examples/demo_c.c --tac --output \
    --expect "=== Three-Address Code (TAC) ===" "main:" "ifFalse" "=== Program Output ===" "30"

assert_pass_contains "Demo C++: Scoped TAC + JSON output" \
    examples/demo_cpp.cpp --json \
    --expect '"success":true' '"result":"bonus#2"' '"output":["95","true"]' '"runtimeError":null'

assert_pass_contains "Demo Java: JSON contract & execution" \
    examples/demo_java.java --json \
    --expect '"success":true' '"language":"Java"' '"tac":[' '"output":["15","true"]' '"runtimeError":null'

# 2. String Literals (C++ + Equality)
cat << 'EOF2' > "$TMP_DIR/strings.cpp"
#include <iostream>
using namespace std;
int main() {
    cout << "Hello CodeForge";
    bool same = "abc" == "abc";
    bool diff = "abc" != "xyz";
    cout << same;
    cout << diff;
    return 0;
}
EOF2
assert_pass_contains "String literals & equality in C++" \
    "$TMP_DIR/strings.cpp" --json --lang cpp \
    --expect '"success":true' '"output":["Hello CodeForge","true","true"]'

# 3. Invalid String Operations Rejected at Compile Time
cat << 'EOF2' > "$TMP_DIR/bad_strings.c"
#include <stdio.h>
int main() {
    int x = "oops";
    if ("bad") { printf("no"); }
    printf("a" + "b");
    return 0;
}
EOF2
assert_fail_contains "Invalid string operations rejected" \
    "$TMP_DIR/bad_strings.c" --lang c \
    --expect "cannot assign 'string' to 'int'" "must have type 'bool', got 'string'" "requires numeric operands"

# 4. Lexical Shadowing Preservation (Outer var untouched by inner block)
cat << 'EOF2' > "$TMP_DIR/shadow.c"
#include <stdio.h>
int main() {
    int x = 10;
    {
        int x = 99;
        printf(x);
    }
    printf(x);
    return 0;
}
EOF2
assert_pass_contains "Lexical shadowing isolates inner vs outer scope" \
    "$TMP_DIR/shadow.c" --json --lang c \
    --expect '"success":true' '"result":"x#1"' '"result":"x#2"' '"output":["99","10"]'

# 5. Loops (for + while), Arithmetic, Unary Ops & Float Widening
cat << 'EOF2' > "$TMP_DIR/loops_math.java"
public class LoopsMath {
    public static void main(String[] args) {
        int sum = 0;
        for (int i = 1; i <= 5; i = i + 1) {
            sum = sum + i;
        }
        float avg = sum / 2.0;
        boolean ok = !(sum < 10);
        System.out.println(sum);
        System.out.println(avg);
        System.out.println(ok);
    }
}
EOF2
assert_pass_contains "For-loop, float math, and unary negation in Java" \
    "$TMP_DIR/loops_math.java" --json --lang java \
    --expect '"success":true' '"output":["15","7.5","true"]'

# 6. Dynamic Runtime Division by Zero
cat << 'EOF2' > "$TMP_DIR/rt_div0.c"
#include <stdio.h>
int main() {
    int a = 10;
    int b = 0;
    printf(a / b);
    return 0;
}
EOF2
assert_fail_contains "Runtime dynamic division by zero guard" \
    "$TMP_DIR/rt_div0.c" --json --lang c \
    --expect '"success":false' '"runtimeError":"Runtime Error at line 5: Division by zero."'

# 7. Dynamic Runtime Modulo by Zero
cat << 'EOF2' > "$TMP_DIR/rt_mod0.c"
#include <stdio.h>
int main() {
    int a = 10;
    int b = 0;
    printf(a % b);
    return 0;
}
EOF2
assert_fail_contains "Runtime dynamic modulo by zero guard" \
    "$TMP_DIR/rt_mod0.c" --json --lang c \
    --expect '"success":false' '"runtimeError":"Runtime Error at line 5: Modulo by zero."'

# 8. Infinite Loop Step Cap Guard
cat << 'EOF2' > "$TMP_DIR/rt_inf.c"
int main() {
    int i = 0;
    while (i < 5) {
        i = 0;
    }
    return 0;
}
EOF2
assert_fail_contains "Runtime infinite loop step cap guard" \
    "$TMP_DIR/rt_inf.c" --json --lang c \
    --expect '"success":false' "exceeding step limit"

# 9. Out-of-range integer literal is a lexical error, not a crash
cat << 'EOF2' > "$TMP_DIR/big_literal.c"
int main() {
    int x = 99999999999;
    return 0;
}
EOF2
assert_fail_contains "Out-of-range integer literal reported" \
    "$TMP_DIR/big_literal.c" --lang c \
    --expect "Integer literal '99999999999' is out of range"

# 10. Float literals keep full precision; int arithmetic wraps like a 32-bit int
cat << 'EOF2' > "$TMP_DIR/precision.c"
#include <stdio.h>
int main() {
    float f = 3.14159265;
    printf(f);
    int big = 2147483647;
    printf(big + 1);
    int m = -2147483647 - 1;
    printf(m / -1);
    return 0;
}
EOF2
assert_pass_contains "Float precision & 32-bit int wrap-around" \
    "$TMP_DIR/precision.c" --json --lang c \
    --expect '"success":true' '"output":["3.14159265","-2147483648","-2147483648"]'

# 11. && and || short-circuit (right side is skipped when the result is already known)
cat << 'EOF2' > "$TMP_DIR/short_circuit.c"
#include <stdio.h>
#include <stdbool.h>
int main() {
    int d = 0;
    if (d != 0 && 10 / d > 1) { printf("bad\n"); }
    if (d == 0 || 10 / d > 1) { printf("or-ok\n"); }
    bool both = true && false;
    bool either = false || true;
    printf(both);
    printf(either);
    return 0;
}
EOF2
assert_pass_contains "Short-circuit && and || skip the right operand" \
    "$TMP_DIR/short_circuit.c" --json --lang c \
    --expect '"success":true' '"output":["or-ok","false","true"]' '"op":"IF_TRUE"'

# 12. return ends main early and sets the exit code
cat << 'EOF2' > "$TMP_DIR/early_return.c"
#include <stdio.h>
int main() {
    int x = 5;
    if (x > 2) {
        printf(x);
        return 3;
    }
    printf("never printed\n");
    return 0;
}
EOF2
assert_pass_contains "return stops the program and sets the exit code" \
    "$TMP_DIR/early_return.c" --json --lang c \
    --expect '"success":true' '"output":["5"]' '"exitCode":3' '"text":"main:"' '"text":"return 3"'

# 13. User variables can never collide with compiler temporaries (t0, t1, ...)
cat << 'EOF2' > "$TMP_DIR/temp_names.c"
#include <stdio.h>
int main() {
    int t0 = 7;
    int y = 1 + 2;
    printf(t0);
    printf(y);
    return 0;
}
EOF2
assert_pass_contains "Variable named t0 is not overwritten by temporaries" \
    "$TMP_DIR/temp_names.c" --json --lang c \
    --expect '"success":true' '"output":["7","3"]'

# 14. User input: the running program reads scanf / cin / Scanner from the
# keyboard (here: a file sent to its stdin, as if typed into the terminal)
echo "3 4.5" > "$TMP_DIR/in_scanf.txt"
TEST_INPUT="$TMP_DIR/in_scanf.txt" assert_pass_contains "scanf reads an int and a float" \
    tests/valid/input_scanf.c --json \
    --expect '"success":true' '"output":["Enter an int and a float: 7.5"]' \
             '"text":"a#1 = read int"' '"text":"b#1 = read float"' '"inputsRead":["3","4.5"]' \
             '"terminal":[{"kind":"input","text":"3 4.5","prompt":"Enter an int and a float: "},{"kind":"output","text":"7.5"}]'

printf '6\n7\n1\n' > "$TMP_DIR/in_cin.txt"
TEST_INPUT="$TMP_DIR/in_cin.txt" assert_pass_contains "cin >> a >> b reads values across lines" \
    tests/valid/input_cin.cpp --json \
    --expect '"success":true' '"output":["42","true"]'

echo "5 2.5 TRUE" > "$TMP_DIR/in_scanner.txt"
TEST_INPUT="$TMP_DIR/in_scanner.txt" assert_pass_contains "Java Scanner nextInt / nextFloat / nextBoolean" \
    tests/valid/InputScanner.java --json \
    --expect '"success":true' '"output":["7.5","true"]' '"text":"t0 = read int"'

echo "abc" > "$TMP_DIR/in_bad.txt"
TEST_INPUT="$TMP_DIR/in_bad.txt" assert_fail_contains "Input that is not a number is a runtime error" \
    tests/valid/input_scanf.c --json \
    --expect '"success":false' "Input 'abc' is not a valid int."

# In the terminal, the prompt is printed before the program waits for the keyboard.
# (Typed input is not echoed into a pipe, so the answer follows the prompt directly.)
TEST_INPUT="$TMP_DIR/in_scanf.txt" assert_pass_contains "Terminal run prints the prompt, reads input, then continues" \
    tests/valid/input_scanf.c --output \
    --expect "=== Program Output ===
Enter an int and a float: 7.5
[Program exited with code 0]"

assert_fail_contains "Terminal run stops when the input ends" \
    tests/valid/input_scanf.c --output \
    --expect "Enter an int and a float: 
[Runtime Error at line 7: The program asked for input (int) but the input ended.]"

assert_output_lacks "Compiling without --output does not run the program or ask for input" \
    tests/valid/input_scanf.c --tac --expect "=== Program Output ===" "[Program exited" "Runtime Error"

# Web IDE: with no more input the program pauses and says what it is waiting for
assert_pass_contains "JSON run pauses and reports the value it is waiting for" \
    tests/valid/input_scanf.c --json \
    --expect '"success":true' '"terminal":[]' \
             '"waitingForInput":{"type":"int","line":7,"prompt":"Enter an int and a float: "}'

echo "3" > "$TMP_DIR/in_partial.txt"
TEST_INPUT="$TMP_DIR/in_partial.txt" assert_pass_contains "One typed line is used, then it waits for the next value" \
    tests/valid/input_scanf.c --json \
    --expect '"waitingForInput":{"type":"float","line":7,"prompt":""}' \
             '{"kind":"input","text":"3","prompt":"Enter an int and a float: "}'

TEST_INPUT="$TMP_DIR/in_scanf.txt" assert_pass_contains "A finished program is not waiting for input" \
    tests/valid/input_scanf.c --json --expect '"waitingForInput":null'

# printf with a format string, like C: lines end only where the format has \n
assert_pass_contains "printf formats %d, %.2f, %f, %s, widths and %%" \
    tests/valid/printf_format.c --output --expect \
"=== Program Output ===
0
1
2
Age 20, height 1.76 m (1.756000), ok=1, done, 100%
[   20] [20   ] [00020] [   1.756]
Sum: 5 (same line)
20
no newline at the end
[Program exited with code 0]"

assert_pass_contains "printf becomes write instructions in the TAC" \
    tests/valid/printf_format.c --tac --expect \
    'write "%d", i#2' 'write "\n"' 'write "%.2f", height#1' 'write " (same line)\n"'

finish_tests "Codegen"
