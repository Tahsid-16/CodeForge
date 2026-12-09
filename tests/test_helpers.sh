#!/usr/bin/env bash
# Shared helpers for the CodeForge test scripts (source this file).
#
#   assert_pass_contains <name> <file> [flags...] --expect <text>...
#       compile must succeed (exit 0) and the output must contain every <text>
#   assert_fail_contains <name> <file> [flags...] --expect <text>...
#       compile must fail (non-zero exit) and the output must contain every <text>
#   assert_output_lacks <name> <file> [flags...] --expect <text>...
#       the output must NOT contain any <text> (exit code ignored)

COMPILER="./codeforge_compiler"
if [ -x "./codeforge_compiler.exe" ]; then
    COMPILER="./codeforge_compiler.exe"
fi

if [ ! -x "$COMPILER" ]; then
    echo "FAIL: compiler binary not found. Run 'make' first."
    exit 1
fi

TMP_DIR=$(mktemp -d 2>/dev/null || mktemp -d -t 'codeforge_test')
cleanup() {
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT

PASS=0
FAIL=0

# Splits "<file> [flags...] --expect <text>..." into RUN_FILE, RUN_FLAGS, RUN_EXPECT
_split_args() {
    RUN_FILE="$1"
    shift
    RUN_FLAGS=()
    while [ $# -gt 0 ] && [ "$1" != "--expect" ]; do
        RUN_FLAGS+=("$1")
        shift
    done
    if [ $# -gt 0 ] && [ "$1" = "--expect" ]; then
        shift
    fi
    RUN_EXPECT=("$@")
}

# The program's keyboard input comes from the file in TEST_INPUT, like typing it
# into the terminal (no input at all when TEST_INPUT is not set):
#   TEST_INPUT="$TMP_DIR/numbers.txt" assert_pass_contains ...
_run() {
    local stdin_file="${TEST_INPUT:-/dev/null}"
    if [ ${#RUN_FLAGS[@]} -gt 0 ]; then
        RUN_OUTPUT=$("$COMPILER" "$RUN_FILE" "${RUN_FLAGS[@]}" < "$stdin_file" 2>&1)
    else
        RUN_OUTPUT=$("$COMPILER" "$RUN_FILE" < "$stdin_file" 2>&1)
    fi
    RUN_STATUS=$?
    RUN_OUTPUT="${RUN_OUTPUT//$'\r'/}" # Windows line endings
}

_check_contains() {
    local name="$1"
    local expected
    for expected in "${RUN_EXPECT[@]}"; do
        if [[ "$RUN_OUTPUT" != *"$expected"* ]]; then
            echo "[FAIL] $name (missing expected text: $expected)"
            echo "$RUN_OUTPUT"
            FAIL=$((FAIL + 1))
            return 1
        fi
    done
    echo "[PASS] $name"
    PASS=$((PASS + 1))
    return 0
}

assert_pass_contains() {
    local name="$1"
    shift
    _split_args "$@"
    _run
    if [ $RUN_STATUS -ne 0 ]; then
        echo "[FAIL] $name (expected exit 0, got $RUN_STATUS)"
        echo "$RUN_OUTPUT"
        FAIL=$((FAIL + 1))
        return
    fi
    _check_contains "$name"
}

assert_fail_contains() {
    local name="$1"
    shift
    _split_args "$@"
    _run
    if [ $RUN_STATUS -eq 0 ]; then
        echo "[FAIL] $name (expected non-zero exit, got 0)"
        echo "$RUN_OUTPUT"
        FAIL=$((FAIL + 1))
        return
    fi
    _check_contains "$name"
}

assert_output_lacks() {
    local name="$1"
    shift
    _split_args "$@"
    _run
    local unexpected
    for unexpected in "${RUN_EXPECT[@]}"; do
        if [[ "$RUN_OUTPUT" == *"$unexpected"* ]]; then
            echo "[FAIL] $name (unexpected text present: $unexpected)"
            echo "$RUN_OUTPUT"
            FAIL=$((FAIL + 1))
            return
        fi
    done
    echo "[PASS] $name"
    PASS=$((PASS + 1))
}

# Prints the summary line and exits non-zero if anything failed
finish_tests() {
    echo "----------------------------------------"
    echo "$1 Test Summary: $PASS passed, $FAIL failed"
    if [ $FAIL -ne 0 ]; then
        exit 1
    fi
    exit 0
}
