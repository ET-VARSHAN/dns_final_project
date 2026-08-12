#!/bin/bash
# ============================================================================
# run_coverage.sh - builds an instrumented (--coverage) copy of the test
# binaries, runs the unit + integration suites to populate the coverage
# counters, then produces a gcov text report and (if lcov/genhtml are
# installed) an HTML report under coverage/html.
#
# Every run is wrapped in precise start/end timestamps, written both to the
# console and to a timestamped log file under coverage/logs/, matching the
# millisecond-precision timestamps the running program itself writes to
# dns_system.log (see src/logger.c).
#
# Usage:
#   chmod +x scripts/run_coverage.sh
#   ./scripts/run_coverage.sh
# ============================================================================
set -u

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR" || exit 1

COVERAGE_DIR="coverage"
LOG_DIR="$COVERAGE_DIR/logs"
mkdir -p "$LOG_DIR"

TS="$(date '+%Y-%m-%d_%H-%M-%S')"
LOG_FILE="$LOG_DIR/coverage_${TS}.log"

log() {
    # Millisecond-precision timestamp on every line, mirroring src/logger.c
    local now
    now="$(date '+%Y-%m-%d %H:%M:%S.%3N')"
    echo "[$now] $*" | tee -a "$LOG_FILE"
}

log "===== Coverage run started ====="

UNIT_SRC="src/dns_types.c src/hash_table.c src/dns_cache.c src/validation.c src/collision_handling.c src/logger.c"
INTEGRATION_SRC="src/dns_types.c src/hash_table.c src/dns_cache.c src/collision_handling.c src/logger.c src/resolver.c src/file_storage.c src/concurrency.c"

log "Building instrumented unit test binary (--coverage)..."
gcc -O0 -g --coverage -Wall -Wextra -Iinclude -pthread \
    -o tests/unit/test_dns_cov tests/unit/test_dns.c $UNIT_SRC \
    -lcunit -lpthread 2>&1 | tee -a "$LOG_FILE"
UNIT_BUILD_STATUS=${PIPESTATUS[0]}

log "Building instrumented integration test binary (--coverage)..."
gcc -O0 -g --coverage -Wall -Wextra -Iinclude -pthread \
    -o tests/integration/test_integration_cov tests/integration/test_integration.c $INTEGRATION_SRC \
    -lcunit -lpthread 2>&1 | tee -a "$LOG_FILE"
INTEGRATION_BUILD_STATUS=${PIPESTATUS[0]}

if [ "$UNIT_BUILD_STATUS" -ne 0 ] || [ "$INTEGRATION_BUILD_STATUS" -ne 0 ]; then
    log "FATAL: one or more instrumented builds failed (unit=$UNIT_BUILD_STATUS, integration=$INTEGRATION_BUILD_STATUS)."
    log "Hint: is libcunit1-dev installed? (apt-get install libcunit1-dev)"
    log "===== Coverage run aborted ====="
    exit 1
fi

log "Running instrumented unit test suite..."
./tests/unit/test_dns_cov >>"$LOG_FILE" 2>&1
log "  unit suite exit code: $?"

log "Running instrumented integration test suite..."
./tests/integration/test_integration_cov >>"$LOG_FILE" 2>&1
log "  integration suite exit code: $?"

log "Generating per-file gcov text reports..."
mkdir -p "$COVERAGE_DIR/gcov"
# .gcda/.gcno files land next to the object files, which for this simple
# build is the project root / test dirs themselves (no separate obj/ dir).
gcov -o . src/*.c >"$COVERAGE_DIR/gcov/summary.txt" 2>&1
mv -f ./*.gcov "$COVERAGE_DIR/gcov/" 2>/dev/null

if command -v lcov >/dev/null 2>&1 && command -v genhtml >/dev/null 2>&1; then
    log "lcov/genhtml found - generating HTML coverage report..."
    lcov --capture --directory . --output-file "$COVERAGE_DIR/coverage.info" \
        --rc lcov_branch_coverage=1 >>"$LOG_FILE" 2>&1
    lcov --remove "$COVERAGE_DIR/coverage.info" '/usr/*' '*/tests/*' \
        --output-file "$COVERAGE_DIR/coverage.info" >>"$LOG_FILE" 2>&1
    genhtml "$COVERAGE_DIR/coverage.info" --output-directory "$COVERAGE_DIR/html" \
        >>"$LOG_FILE" 2>&1
    log "HTML report: $COVERAGE_DIR/html/index.html"
else
    log "lcov/genhtml not found - skipping HTML report (text report still generated)."
    log "Install with: apt-get install lcov"
fi

log "Coverage summary (line coverage per source file):"
grep -E "^File|Lines executed" "$COVERAGE_DIR/gcov/summary.txt" 2>>"$LOG_FILE" | tee -a "$LOG_FILE"

log "===== Coverage run finished ====="
log "Full log: $LOG_FILE"
