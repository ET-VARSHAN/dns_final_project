#!/bin/bash
# ============================================================================
# smoke_test.sh - fast black-box smoke test for the DNS Resolution System
#
# Distinct from the other test layers in this project:
#   - test_dns.c (unit tests)          -> tests one module's internals at a time
#   - test_integration.c (integration) -> tests several real modules wired
#                                          together via their public API
#   - smoke_test.sh (THIS FILE)        -> tests the actual compiled dns_system
#                                          binary from the outside, exactly as
#                                          a user would run it, with no
#                                          knowledge of its internals at all
#
# It drives ./dns_system with piped input covering a representative slice
# of every menu option, then greps the captured output for the markers
# each option is expected to print. It is intentionally fast and shallow -
# the goal is "did the assembled program come up and do the basic things
# without crashing", not full functional coverage (that's what the unit
# and integration suites are for).
#
# Usage:
#   chmod +x smoke_test.sh   (first time only)
#   ./smoke_test.sh
#
# Exit code: 0 if every check passed, 1 if any check failed.
# ============================================================================
set -u

BINARY=./dns_system
OUT=$(mktemp)
FAIL=0

pass() { echo "  [PASS] $1"; }
fail() { echo "  [FAIL] $1"; FAIL=1; }

check_contains() {
    local desc="$1" marker="$2"
    if grep -qF "$marker" "$OUT"; then
        pass "$desc"
    else
        fail "$desc (expected to see: \"$marker\")"
    fi
}

echo "==================================================================="
echo " Smoke test: DNS Resolution System ($BINARY)"
echo "==================================================================="

if [ ! -x "$BINARY" ]; then
    echo "  [FAIL] $BINARY not found or not executable - run 'make' first."
    rm -f "$OUT"
    exit 1
fi

# Drive one pass through a representative slice of menu options:
#   1  resolve a seeded domain            -> expect a CACHE MISS -> RESOLVED
#   1  resolve it again                   -> expect a CACHE HIT this time
#   2  add a new record                   -> expect an insertion confirmation
#   1  resolve that new domain            -> expect a CACHE MISS -> RESOLVED
#   1  resolve it again                   -> expect a CACHE HIT this time
#   4  list all records                   -> expect the zone listing header
#   5  hash table statistics              -> expect the stats banner
#   7  resolver cache view                -> expect the cache banner
#   9  bulk-generate (small, fast)        -> expect the bulk summary line
#   16 concurrent benchmark (small, fast) -> expect the concurrent results banner
#   15 run built-in self-tests            -> expect ALL TESTS PASSED
#   0  exit                               -> expect a clean goodbye + exit code 0
printf '1\ngoogle.com\n1\ngoogle.com\n2\nsmoketest.example\nA\n203.0.113.55\n\n300\n1\nsmoketest.example\n1\nsmoketest.example\n4\n5\n7\n9\n50\n16\n2\n100\n15\n0\n' | "$BINARY" > "$OUT" 2>&1
EXIT_CODE=$?

echo ""
echo "--- Output checks -------------------------------------------------"
check_contains "startup banner printed"               "DNS RESOLUTION SYSTEM"
check_contains "option 1: resolve seeded domain (miss)" "[CACHE MISS -> RESOLVED] google.com"
check_contains "option 1 again: cache hit on seeded domain" "[CACHE HIT] google.com"
check_contains "option 2: new record inserted"          "Record for 'smoketest.example' inserted/updated successfully"
check_contains "option 1: resolve new domain (miss)"    "[CACHE MISS -> RESOLVED] smoketest.example"
check_contains "option 1 again: cache hit on new record" "[CACHE HIT] smoketest.example"
check_contains "option 4: zone listing header"          "ZONE"
check_contains "option 5: hash table statistics banner" "HASH TABLE STATISTICS"
check_contains "option 7: resolver cache banner"        "RESOLVER CACHE"
check_contains "option 9: bulk generation summary"      "[BULK] Generated and inserted 50"
check_contains "option 16: concurrent benchmark banner" "CONCURRENT BENCHMARK RESULTS"
check_contains "option 15: built-in self-tests pass"    "ALL TESTS PASSED"
check_contains "clean shutdown message"                 "Shutting down DNS resolution system. Goodbye!"

echo ""
echo "--- Process checks --------------------------------------------------"
if [ "$EXIT_CODE" -eq 0 ]; then
    pass "process exited with status 0"
else
    fail "process exited with status $EXIT_CODE (expected 0)"
fi

if grep -qiE "segmentation fault|core dumped|double free|glibc detected" "$OUT"; then
    fail "output contains a crash/corruption marker"
else
    pass "no crash / memory-corruption markers in output"
fi

echo ""
echo "==================================================================="
if [ "$FAIL" -eq 0 ]; then
    echo " SMOKE TEST: ALL CHECKS PASSED"
    echo "==================================================================="
    rm -f "$OUT"
    exit 0
else
    echo " SMOKE TEST: ONE OR MORE CHECKS FAILED - see [FAIL] lines above."
    echo " Full captured output left at: $OUT"
    echo "==================================================================="
    exit 1
fi
