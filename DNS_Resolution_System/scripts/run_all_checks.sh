#!/bin/bash
# ============================================================================
# run_all_checks.sh - one-click runner for all six QA checks
#
# Usage:
#   chmod +x run_all_checks.sh   (first time only)
#   ./run_all_checks.sh
#
# Each check is also runnable on its own via make:
#   make misra          1. GCC MISRA-oriented static analysis
#   make cppcheck        2. cppcheck static analysis
#   make valgrind         3. Valgrind memory analysis
#   make smoke              4. Smoke testing (black-box)
#   make test                 5. Unit testing (CUnit)
#   make integration            6. Integration testing (CUnit, cross-module)
#   make check                     runs ALL SIX in the order above
#
# This script wraps that same "make check" target, but reports progress
# check-by-check so it's easy to see exactly which of the six passed.
# ============================================================================
set -e

echo "==================================================================="
echo " Building dns_system ..."
echo "==================================================================="
make clean >/dev/null 2>&1 || true
make

STEP=1
run_check () {
    local name="$1" target="$2"
    echo ""
    echo "==================================================================="
    echo " Check $STEP/6: $name"
    echo "==================================================================="
    if make "$target"; then
        echo " -> $name: PASS"
    else
        echo " -> $name: FAILED (see output above)"
        exit 1
    fi
    STEP=$((STEP + 1))
}

run_check "GCC MISRA-oriented analysis" misra
run_check "cppcheck static analysis"    cppcheck

if command -v valgrind >/dev/null 2>&1; then
    run_check "Valgrind memory analysis" valgrind
else
    echo ""
    echo "==================================================================="
    echo " Check $STEP/6: Valgrind memory analysis"
    echo "==================================================================="
    echo " valgrind not found on this machine - install it and re-run"
    echo " 'make valgrind' separately. Skipping for now."
    STEP=$((STEP + 1))
fi

run_check "Smoke testing"       smoke
run_check "Unit testing"        test
run_check "Integration testing" integration

echo ""
echo "==================================================================="
echo " ALL CHECKS COMPLETE."
echo " To run the interactive program:  ./dns_system   (or: make run)"
echo "       (menu option 16 = multi-threaded concurrent benchmark)"
echo " To run the thread-race pass:     make helgrind"
echo "==================================================================="
