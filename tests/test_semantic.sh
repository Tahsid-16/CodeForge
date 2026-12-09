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

# Header files
assert_pass_contains "C++ headers: iostream, cstdio, using namespace std" \
    tests/valid/headers_all_languages.cpp --json \
    --expect '"success":true' '"kind":"using namespace"' '"output":["cout via using namespace std","std::cout","printf via cstdio"]'

assert_pass_contains "Java imports" \
    tests/valid/headers_java_import.java --json \
    --expect '"success":true' '"kind":"import"' '"name":"java.util.Scanner"'

assert_fail_contains "C: printf needs stdio.h, bool needs stdbool.h" \
    tests/invalid/semantic_missing_headers.c --expect \
    "'printf' is declared in <stdio.h>; add '#include <stdio.h>'" \
    "'bool' needs '#include <stdbool.h>' in C"

assert_fail_contains "C++: cout needs iostream and using namespace std" \
    tests/invalid/semantic_missing_headers.cpp --expect \
    "'cout' is declared in <iostream>" \
    "'cout' was not declared in this scope; write 'std::cout' or add 'using namespace std;'"

assert_fail_contains "Wrong, unknown and user headers in C" \
    tests/invalid/semantic_bad_headers.c --expect \
    "Strict C mode error: <iostream> is a C++ header" \
    "Cannot open \"mylib.h\"" \
    "Header <unknown.h> not found" \
    "Strict C mode error: 'using namespace std;' is C++ only"

cat << 'EOF2' > "$TMP_DIR/include_in_java.java"
#include <stdio.h>
public class Wrong {
    public static void main(String[] args) {
        System.out.println(1);
    }
}
EOF2
assert_fail_contains "Java has no #include" \
    "$TMP_DIR/include_in_java.java" --expect "Strict Java mode error: Java has no #include"

# User input
assert_fail_contains "scanf: missing &, wrong count, wrong type, bad conversion, undeclared" \
    tests/invalid/semantic_input_errors.c --expect \
    "scanf needs the address of 'a': write '&a'" \
    "has 2 conversion(s) but 1 variable(s) were given" \
    "scanf format expects 'float' for 'a', but it is declared 'int'" \
    "Unsupported scanf conversion '%s'" \
    "Cannot read into undeclared variable 'missing'"

assert_fail_contains "Scanner needs the import; only supported methods" \
    tests/invalid/semantic_input_headers.java --expect \
    "Cannot find class 'Scanner': add 'import java.util.Scanner;'" \
    "Scanner method 'nextLine()' is not supported" \
    "'x' is a 'int', not a Scanner"

cat << 'EOF2' > "$TMP_DIR/cin_in_c.c"
#include <stdio.h>
int main() {
    int x;
    cin >> x;
    return 0;
}
EOF2
assert_fail_contains "cin is rejected in strict C mode" \
    "$TMP_DIR/cin_in_c.c" --expect "Strict C mode error: 'cin' is C++ syntax; use scanf()."

cat << 'EOF2' > "$TMP_DIR/cin_no_using.cpp"
#include <iostream>
int main() {
    int x;
    cin >> x;
    return 0;
}
EOF2
assert_fail_contains "plain cin needs using namespace std" \
    "$TMP_DIR/cin_no_using.cpp" --expect "'cin' was not declared in this scope"

# Warnings (compilation still succeeds)
assert_pass_contains "Warnings: used before set, unused, set-but-unused, unreachable" \
    tests/valid/warnings.c --output --expect \
    "[Warning] Line 7: Variable 'never_set' is used before it is given a value" \
    "[Warning] Line 5: Unused variable 'unused'." \
    "[Warning] Line 6: Variable 'set_only' is set but its value is never used." \
    "[Warning] Line 13: Unreachable code" \
    "passed with 0 errors and 4 warnings" \
    "[Program exited with code 2]"

assert_pass_contains "Warnings are listed in the JSON output" \
    tests/valid/warnings_void_main.c --json --expect \
    '"success":true' '"warnings":[{"phase":"Warning","line":3' "Return type of 'main' should be 'int'"

assert_output_lacks "Clean demo program has no warnings" \
    examples/demo_c.c --expect "[Warning]"

# Casts and implicit conversions
assert_pass_contains "Explicit casts and C's implicit float-to-int conversion" \
    tests/valid/casts.c --json --expect \
    '"success":true' '"output":["7","7","3.5","true","1","-2"]' \
    '"nodeType":"Cast"' '"nodeType":"ImplicitCast"' '"op":"CAST"' \
    "Implicit conversion from 'float' to 'int' in initialization of 'implicit'"

assert_fail_contains "Java rejects lossy and boolean casts" \
    tests/invalid/semantic_casts.java --expect \
    "Possible lossy conversion from 'float' to 'int' in initialization of 'lossy'" \
    "Cannot cast 'int' to 'bool' (Java does not convert between boolean and numbers)" \
    "Cannot cast 'bool' to 'int'"

# printf format strings
assert_fail_contains "printf format must match its values" \
    tests/invalid/semantic_printf_errors.c --expect \
    "Line 6: printf format has 2 conversions but 1 value was given." \
    "Line 7: Value 1 for '%d' must be an int, but it is float; use %f, or write (int) before it." \
    "Line 8: Value 1 for '%f' must be a float, but it is int; use %d, or write (float) before it." \
    "Line 9: Value 1 for '%s' must be a string, but it is int." \
    "Line 10: printf format: '%c' is not supported (CodeForge has no char type)" \
    "Line 11: printf format: A '%' must be followed by a conversion such as %d" \
    "Line 12: The first argument of printf must be a format string"

finish_tests "Semantic"
