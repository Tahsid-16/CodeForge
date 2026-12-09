#!/usr/bin/env bash
# Phase 2 tests: Bison parser (grammar, precedence, dangling else, error recovery)
set -u
source "$(dirname "$0")/test_helpers.sh"

echo "=== Running CodeForge Parser Tests ==="

cat << 'EOF2' > "$TMP_DIR/precedence.c"
printf(2 + 3 * 4);
printf((2 + 3) * 4);
printf(10 - 4 - 3);
printf(-2 * 3);
printf(!false && false);
EOF2
assert_pass_contains "Operator precedence and associativity" \
    "$TMP_DIR/precedence.c" --json \
    --expect '"output":["14","20","3","-6","false"]'

cat << 'EOF2' > "$TMP_DIR/dangling_else.c"
if (true)
    if (false)
        printf("inner-then");
    else
        printf("inner-else");
EOF2
assert_pass_contains "Dangling else binds to the nearest if" \
    "$TMP_DIR/dangling_else.c" --json \
    --expect '"output":["inner-else"]'

cat << 'EOF2' > "$TMP_DIR/ast.c"
int x = 1;
while (x < 3) { x = x + 1; }
EOF2
assert_pass_contains "AST contains declaration, loop and assignment nodes" \
    "$TMP_DIR/ast.c" --ast \
    --expect "VarDecl(int x" "While [line 2]" "Assign(x" "BinaryExpr('<')"

cat << 'EOF2' > "$TMP_DIR/missing_semi.c"
int a = 1
int b = 2;
EOF2
assert_fail_contains "Missing semicolon is a syntax error" \
    "$TMP_DIR/missing_semi.c" \
    --expect "[Syntax Error] Line 2" "unexpected 'int', expecting ';'"

cat << 'EOF2' > "$TMP_DIR/recovery.c"
int a = ;
int b = 2;
int c = * 3;
printf(b);
EOF2
assert_fail_contains "Error recovery reports several errors in one run" \
    "$TMP_DIR/recovery.c" \
    --expect "[Syntax Error] Line 1" "[Syntax Error] Line 3"

cat << 'EOF2' > "$TMP_DIR/unclosed_block.c"
int a = 1;
if (a > 0) {
    printf(a);
EOF2
assert_fail_contains "Unclosed block is reported" \
    "$TMP_DIR/unclosed_block.c" \
    --expect "[Syntax Error] Line 4" "unexpected end of file"

finish_tests "Parser"
