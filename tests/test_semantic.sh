#!/usr/bin/env bash
# Phase 3 tests: semantic analysis (scopes, types, strict language modes, main)
set -u
source "$(dirname "$0")/test_helpers.sh"

echo "=== Running CodeForge Semantic Tests ==="

# Valid programs
assert_pass_contains "Demo C program" examples/demo_c.c --expect "Semantic analysis passed"
assert_pass_contains "Demo C++ program" examples/demo_cpp.cpp --expect "Semantic analysis passed"
assert_pass_contains "Demo Java program" examples/demo_java.java --expect "Semantic analysis passed"
assert_pass_contains "JSON output mode" examples/demo_java.java --json --expect '"success":true'
assert_pass_contains "Shadowing & int-to-float widening" tests/valid/semantic_scoping_widening.c \
    --symbols --expect "main#1" "block#2"

# Invalid semantic cases
assert_fail_contains "Undeclared variable read & assign" \
    tests/invalid/semantic_undeclared.c --expect \
    "Undeclared variable 'missing_var'" \
    "Assignment to undeclared variable 'ghost'"

assert_fail_contains "Same-scope redeclaration" \
    tests/invalid/semantic_redeclare.c --expect \
    "Redeclaration of variable 'count'"

assert_fail_contains "Type mismatch & non-bool condition" \
    tests/invalid/semantic_type_errors.c --expect \
    "Type mismatch in initialization of 'whole'" \
    "Type mismatch in initialization of 'flag'" \
    "Condition in 'if' must have type 'bool'"

assert_fail_contains "Division/modulo by zero & float modulo" \
    tests/invalid/semantic_div_mod.c --expect \
    "Division by zero" \
    "Modulo by zero" \
    "Operator '%' requires 'int' operands"

assert_fail_contains "Strict Java mode violations" \
    tests/invalid/semantic_strict_java.java --expect \
    "Strict Java mode error"

assert_fail_contains "Strict C mode violations" \
    tests/invalid/semantic_strict_c.c --expect \
    "Strict C mode error"

assert_fail_contains "Strict C++ mode violations" \
    tests/invalid/semantic_strict_cpp.cpp --expect \
    "Strict C++ mode error"

# main (a reserved keyword) and return
assert_fail_contains "void main cannot return a value" \
    tests/invalid/semantic_main_return.c --expect \
    "'main' is declared 'void', so 'return' cannot return a value"

assert_fail_contains "C++ requires int main" \
    tests/invalid/semantic_strict_main_cpp.cpp --expect \
    "Strict C++ mode error: 'main' must return 'int'"

assert_fail_contains "Java requires the class form of main" \
    tests/invalid/semantic_strict_main_java.java --lang java --expect \
    "Strict Java mode error: Java needs 'public class Name"

cat << 'EOF2' > "$TMP_DIR/return_type.c"
int main() {
    return;
}
EOF2
assert_fail_contains "int main needs a return value" \
    "$TMP_DIR/return_type.c" --expect "'int main' must return an int value"

finish_tests "Semantic"
