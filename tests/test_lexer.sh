#!/usr/bin/env bash
# Phase 1 tests: Flex lexer (tokens, comments, literals, lexical errors)
set -u
source "$(dirname "$0")/test_helpers.sh"

echo "=== Running CodeForge Lexer Tests ==="

cat << 'EOF2' > "$TMP_DIR/tokens.c"
#include <stdbool.h>
int main() {
    int count = 42;
    float rate = 2.5;
    bool ok = count >= 10 && rate != 0.0;
    return 0;
}
EOF2
assert_pass_contains "Keywords, identifiers, literals and operators" \
    "$TMP_DIR/tokens.c" --tokens \
    --expect "TOK_INT" "TOK_ID" "TOK_INT_LIT" "TOK_FLOAT_LIT" "TOK_GE" "TOK_AND" "TOK_NEQ" "TOK_SEMI"

cat << 'EOF2' > "$TMP_DIR/comments.c"
int main() {
    // line comment with int x = 1;
    /* block comment
       spanning lines: float y = 2.0; */
    int z = 3;
    return 0;
}
EOF2
assert_pass_contains "Comments are skipped and line numbers still advance" \
    "$TMP_DIR/comments.c" --tokens \
    --expect "=== Tokens (14) ===" "TOK_INT             int                     5"

cat << 'EOF2' > "$TMP_DIR/string.c"
#include <stdio.h>
int main() {
    printf("Tab\tand \"quotes\"");
    return 0;
}
EOF2
assert_pass_contains "String literal with escape sequences" \
    "$TMP_DIR/string.c" --json \
    --expect '"type":"TOK_STRING_LIT"' '"output":["Tab\tand \"quotes\""]'

cat << 'EOF2' > "$TMP_DIR/bad_char.c"
int main() {
    int a = 5 @ 3;
    return 0;
}
EOF2
assert_fail_contains "Unexpected character reported with line" \
    "$TMP_DIR/bad_char.c" \
    --expect "[Lexical Error] Line 2: Unexpected character '@'"

cat << 'EOF2' > "$TMP_DIR/unterminated_string.c"
#include <stdio.h>
int main() {
    printf("never closed);
    return 0;
}
EOF2
assert_fail_contains "Unterminated string literal" \
    "$TMP_DIR/unterminated_string.c" \
    --expect "Unterminated string literal"

cat << 'EOF2' > "$TMP_DIR/unterminated_comment.c"
int main() {
    int a = 1;
    /* this comment never ends
    return 0;
}
EOF2
assert_fail_contains "Unterminated multi-line comment" \
    "$TMP_DIR/unterminated_comment.c" \
    --expect "[Lexical Error] Line 3: Unterminated multi-line comment"

cat << 'EOF2' > "$TMP_DIR/big_float.c"
int main() {
    float f = 1000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000.0;
    return 0;
}
EOF2
assert_fail_contains "Out-of-range float literal" \
    "$TMP_DIR/big_float.c" \
    --expect "is out of range"

cat << 'EOF2' > "$TMP_DIR/main_keyword.c"
int main() {
    return 0;
}
EOF2
assert_pass_contains "'main' and 'return' are keyword tokens" \
    "$TMP_DIR/main_keyword.c" --tokens \
    --expect "TOK_MAIN            main" "TOK_RETURN          return"

# Header files
cat << 'EOF2' > "$TMP_DIR/include.c"
#include <stdio.h>   // standard input/output
#include<stdbool.h>
int main() {
    return 0;
}
EOF2
assert_pass_contains "#include lines become TOK_INCLUDE tokens" \
    "$TMP_DIR/include.c" --tokens \
    --expect "TOK_INCLUDE         #include <stdio.h>" "TOK_INCLUDE         #include<stdbool.h>"

cat << 'EOF2' > "$TMP_DIR/bad_directive.c"
#define SIZE 10
#include stdio.h
int main() {
    return 0;
}
EOF2
assert_fail_contains "Unsupported and malformed preprocessor lines" \
    "$TMP_DIR/bad_directive.c" \
    --expect "[Lexical Error] Line 1: Unsupported preprocessor directive '#define'" \
             "[Lexical Error] Line 2: Malformed #include"

# Input tokens
cat << 'EOF2' > "$TMP_DIR/input_tokens.cpp"
#include <iostream>
#include <cstdio>
using namespace std;
int main() {
    int a;
    scanf("%d", &a);
    cin >> a;
    return 0;
}
EOF2
echo "1 2" > "$TMP_DIR/input_tokens.txt"
assert_pass_contains "scanf, &, cin and >> tokens" \
    "$TMP_DIR/input_tokens.cpp" --tokens --input "$TMP_DIR/input_tokens.txt" \
    --expect "TOK_SCANF" "TOK_AMP             &" "TOK_CIN" "TOK_SHR             >>"

finish_tests "Lexer"
