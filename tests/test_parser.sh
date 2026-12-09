#!/usr/bin/env bash
# Phase 2 tests: Bison parser (grammar, precedence, dangling else, error recovery)
set -u
source "$(dirname "$0")/test_helpers.sh"

echo "=== Running CodeForge Parser Tests ==="

cat << 'EOF2' > "$TMP_DIR/precedence.c"
#include <stdio.h>
int main() {
    printf(2 + 3 * 4);
    printf((2 + 3) * 4);
    printf(10 - 4 - 3);
    printf(-2 * 3);
    printf(!false && false);
    return 0;
}
EOF2
assert_pass_contains "Operator precedence and associativity" \
    "$TMP_DIR/precedence.c" --json \
    --expect '"output":["14","20","3","-6","false"]'

cat << 'EOF2' > "$TMP_DIR/dangling_else.c"
#include <stdio.h>
int main() {
    if (true)
        if (false)
            printf("inner-then\n");
        else
            printf("inner-else\n");
    return 0;
}
EOF2
assert_pass_contains "Dangling else binds to the nearest if" \
    "$TMP_DIR/dangling_else.c" --json \
    --expect '"output":["inner-else"]'

cat << 'EOF2' > "$TMP_DIR/ast.c"
int main() {
    int x = 1;
    while (x < 3) { x = x + 1; }
    return 0;
}
EOF2
assert_pass_contains "AST contains declaration, loop and assignment nodes" \
    "$TMP_DIR/ast.c" --ast \
    --expect "VarDecl(int x" "MainFunction(int main)" "While [line 3]" "Assign(x" "BinaryExpr('<')"

cat << 'EOF2' > "$TMP_DIR/missing_semi.c"
int main() {
    int a = 1
    int b = 2;
    return 0;
}
EOF2
assert_fail_contains "Missing semicolon is a syntax error" \
    "$TMP_DIR/missing_semi.c" \
    --expect "[Syntax Error] Line 3" "unexpected 'int', expecting ';'"

cat << 'EOF2' > "$TMP_DIR/recovery.c"
#include <stdio.h>
int main() {
    int a = ;
    int b = 2;
    int c = * 3;
    printf(b);
    return 0;
}
EOF2
assert_fail_contains "Error recovery reports several errors in one run" \
    "$TMP_DIR/recovery.c" \
    --expect "[Syntax Error] Line 3" "[Syntax Error] Line 5"

cat << 'EOF2' > "$TMP_DIR/unclosed_block.c"
#include <stdio.h>
int main() {
    int a = 1;
    if (a > 0) {
        printf(a);
    return 0;
}
EOF2
assert_fail_contains "Unclosed block is reported" \
    "$TMP_DIR/unclosed_block.c" \
    --expect "unexpected end of file"

# main is a reserved keyword and every statement must live inside it
cat << 'EOF2' > "$TMP_DIR/outside_main.c"
int x = 1;
int main() {
    return 0;
}
EOF2
assert_fail_contains "Statements outside main are rejected" \
    "$TMP_DIR/outside_main.c" \
    --expect "expecting 'main'" "Every statement must be inside 'int main() { ... }'"

cat << 'EOF2' > "$TMP_DIR/main_as_name.c"
int main() {
    int main = 5;
    return 0;
}
EOF2
assert_fail_contains "'main' cannot be used as a variable name" \
    "$TMP_DIR/main_as_name.c" \
    --expect "unexpected 'main', expecting identifier"

cat << 'EOF2' > "$TMP_DIR/no_main.c"
EOF2
assert_fail_contains "A program without main is rejected" \
    "$TMP_DIR/no_main.c" \
    --expect "Program has no 'main' function"

cat << 'EOF2' > "$TMP_DIR/void_main.c"
#include <stdio.h>
void main(void) {
    printf("void main\n");
}
EOF2
assert_pass_contains "void main(void) is accepted in C" \
    "$TMP_DIR/void_main.c" --json \
    --expect '"success":true' '"returnType":"void"' '"output":["void main"]'

cat << 'EOF2' > "$TMP_DIR/JavaMain.java"
class JavaMain {
    public static void main(String args[]) {
        System.out.println("java main");
    }
}
EOF2
assert_pass_contains "Java class with static void main" \
    "$TMP_DIR/JavaMain.java" --json \
    --expect '"success":true' '"style":"java-class"' '"className":"JavaMain"' '"output":["java main"]'

cat << 'EOF2' > "$TMP_DIR/cast_precedence.c"
#include <stdio.h>
int main() {
    printf((int) 2.5 * 2);
    printf((int) (2.5 * 2));
    printf(-(int) 3.9);
    return 0;
}
EOF2
assert_pass_contains "A cast binds tighter than * and works with unary minus" \
    "$TMP_DIR/cast_precedence.c" --json \
    --expect '"output":["4","5","-3"]'

cat << 'EOF2' > "$TMP_DIR/printf_args.c"
#include <stdio.h>
int main(){
    for(int i =0;i<5;i=i+1){
        printf("%d\n",i);
    }
    return 0;
}
EOF2
assert_pass_contains "printf with a format string and arguments" \
    "$TMP_DIR/printf_args.c" --json \
    --expect '"format":"%d\n"' '"args":[{"nodeType":"Identifier"' '"output":["0","1","2","3","4"]'

finish_tests "Parser"
