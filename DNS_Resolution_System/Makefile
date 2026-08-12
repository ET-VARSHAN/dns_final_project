# ============================================================================
#  MODULE 10: DEPLOYMENT & PROJECT CLOSURE MODULE
#  Makefile - builds every module, and exposes each QA/analysis check as
#  its own named target so any one of them can be run on its own:
#
#      make misra         1. GCC MISRA-oriented static analysis
#      make cppcheck       2. cppcheck static analysis
#      make valgrind       3. Valgrind memory analysis
#      make helgrind       4. Helgrind thread-race / synchronization analysis
#      make smoke          5. Smoke testing (black-box)
#      make test           6. Unit testing (CUnit)
#      make integration    7. Integration testing (CUnit, cross-module)
#      make coverage        8. Code coverage report (gcov / lcov)
#      make check           runs the full pipeline above, in order
# ============================================================================

CC        = gcc
INCLUDE   = -Iinclude
# -O2: optimization requirement. -pthread: build support for the internal
# concurrency module (see src/concurrency.c / src/hash_table.c / src/dns_cache.c).
CFLAGS    = -O2 -Wall -Wextra $(INCLUDE) -pthread
SRC       = $(wildcard src/*.c)
TARGET    = dns_system

TESTS_DIR        = tests
UNIT_TEST_DIR    = $(TESTS_DIR)/unit
INTEGRATION_DIR  = $(TESTS_DIR)/integration
SMOKE_SCRIPT     = $(TESTS_DIR)/smoke_test.sh
COVERAGE_DIR     = coverage

# Sources needed by the standalone UNIT test binary (test_dns.c) - the
# subset of modules it exercises directly, without main.c/ui.c.
UNIT_TEST_SRC = src/dns_types.c src/hash_table.c src/dns_cache.c \
                src/validation.c src/collision_handling.c src/logger.c

# Sources needed by the standalone INTEGRATION test binary
# (test_integration.c) - adds resolver.c, file_storage.c, and the
# concurrency.c module so real cross-module workflows can be driven,
# without main.c/ui.c (no interactive menu needed for these tests).
INTEGRATION_TEST_SRC = src/dns_types.c src/hash_table.c src/dns_cache.c \
                       src/collision_handling.c src/logger.c src/resolver.c \
                       src/file_storage.c src/concurrency.c

# Strict, "MISRA-oriented" GCC warning set. This is not a substitute for a
# licensed MISRA C:2012 checker (the rule TEXT is copyrighted and not
# bundled with any free tool) - it's a practical proxy built from GCC
# warnings that catch the same categories of defect MISRA cares about:
# implicit/unsafe conversions (Rule 10.x), shadowed identifiers (Rule 5.3),
# non-const-correct pointers (Rule 11.8), missing prototypes / old-style
# definitions (Rule 8.2), switch statements that don't handle every
# enumerator explicitly (Rule 16.1/16.3), float equality comparisons
# (Rule 14.4), and undefined-macro use in #if (Directive 4.10).
MISRA_FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
              -Wsign-conversion -Wcast-qual -Wcast-align -Wstrict-prototypes \
              -Wold-style-definition -Wmissing-prototypes -Wswitch-enum \
              -Wswitch-default -Wundef -Wfloat-equal -Wpointer-arith \
              -Wwrite-strings -Werror

.PHONY: all clean run misra cppcheck valgrind helgrind smoke test integration coverage check

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

run: $(TARGET)
	./$(TARGET)

# ---- 1. GCC MISRA-oriented analysis ----------------------------------------
# -Werror means this target FAILS the build (non-zero exit) if a single one
# of these warnings appears, so "no output = clean" the same way the other
# checks report clean.
misra:
	@echo "==================================================================="
	@echo " 1. GCC MISRA-oriented analysis (strict warnings-as-errors build)"
	@echo "==================================================================="
	@mkdir -p .misra_obj
	@for f in $(SRC); do \
		echo "  checking $$f ..."; \
		$(CC) $(MISRA_FLAGS) -pthread $(INCLUDE) -c "$$f" -o .misra_obj/$$(basename $$f).o || exit 1; \
	done
	@rm -rf .misra_obj
	@echo "  PASS - 0 MISRA-oriented warnings across $(words $(SRC)) files."

# ---- 2. cppcheck static analysis -------------------------------------------
# --error-exitcode=1 only fails the build on genuine error/warning findings.
# The two suppressions below are deliberate, not swept under the rug:
#   missingIncludeSystem  - cppcheck can't find system headers in some
#                            sandboxed build environments; irrelevant to
#                            code correctness.
#   constVariablePointer / constParameterPointer
#                          - cosmetic "could be const" suggestions on
#                            DNSRecord* locals/params; reviewed and left
#                            as-is.
cppcheck:
	@echo "==================================================================="
	@echo " 2. cppcheck static analysis"
	@echo "==================================================================="
	cppcheck --enable=all --std=c11 --inconclusive --error-exitcode=1 \
		--suppress=missingIncludeSystem \
		--suppress=constVariablePointer \
		--suppress=constParameterPointer \
		-I include src/ $(UNIT_TEST_DIR)/test_dns.c $(INTEGRATION_DIR)/test_integration.c

# ---- 3. Valgrind memory analysis -------------------------------------------
# Non-interactive sample session driving the real compiled program,
# including the concurrent-benchmark menu option (16). --error-exitcode=1
# makes this target fail the build the moment Valgrind reports ANY error.
valgrind: $(TARGET)
	@echo "==================================================================="
	@echo " 3. Valgrind memory analysis"
	@echo "==================================================================="
	printf "1\ngoogle.com\n16\n2\n200\n0\n" | \
		valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 ./$(TARGET)

# ---- 4. Helgrind thread-race / synchronization analysis --------------------
helgrind: $(TARGET)
	@echo "==================================================================="
	@echo " 4. Helgrind thread-synchronization analysis"
	@echo "==================================================================="
	printf "16\n4\n500\n0\n" | valgrind --tool=helgrind --error-exitcode=1 ./$(TARGET)

# ---- 5. Smoke testing -------------------------------------------------------
smoke: $(TARGET)
	@echo "==================================================================="
	@echo " 5. Smoke testing (black-box, drives the real compiled binary)"
	@echo "==================================================================="
	chmod +x $(SMOKE_SCRIPT)
	./$(SMOKE_SCRIPT)

# ---- 6. Unit testing (CUnit) ------------------------------------------------
test: test_dns
	@echo "==================================================================="
	@echo " 6. Unit testing (CUnit)"
	@echo "==================================================================="
	./test_dns

test_dns: $(UNIT_TEST_DIR)/test_dns.c $(UNIT_TEST_SRC)
	$(CC) -O0 -g -Wall -Wextra $(INCLUDE) -pthread -o test_dns $(UNIT_TEST_DIR)/test_dns.c $(UNIT_TEST_SRC) -lcunit -lpthread

# ---- 7. Integration testing (CUnit, cross-module workflows) ---------------
integration: test_integration
	@echo "==================================================================="
	@echo " 7. Integration testing (CUnit, cross-module workflows)"
	@echo "==================================================================="
	./test_integration

test_integration: $(INTEGRATION_DIR)/test_integration.c $(INTEGRATION_TEST_SRC)
	$(CC) -O0 -g -Wall -Wextra $(INCLUDE) -pthread -o test_integration $(INTEGRATION_DIR)/test_integration.c $(INTEGRATION_TEST_SRC) -lcunit -lpthread

# ---- 8. Code coverage (gcov / lcov) ----------------------------------------
# Rebuilds the unit + integration test binaries with --coverage (gcov
# instrumentation), runs them so the .gcda execution counters are
# populated, then produces both a per-file gcov text report and (when lcov
# is available) an HTML report under coverage/html. The run is wrapped in
# scripts/run_coverage.sh, which stamps start/end timestamps around it so
# the coverage output itself is timestamped, same as the runtime logs.
coverage:
	@echo "==================================================================="
	@echo " 8. Code coverage (gcov / lcov)"
	@echo "==================================================================="
	@chmod +x scripts/run_coverage.sh
	@./scripts/run_coverage.sh

# ---- Everything in one go, in the requested order ---------------------------
check: all misra cppcheck valgrind helgrind smoke test integration coverage
	@echo ""
	@echo "==================================================================="
	@echo " FULL PIPELINE COMPLETE:"
	@echo "   1. GCC MISRA-oriented analysis .... PASS"
	@echo "   2. cppcheck static analysis ....... PASS"
	@echo "   3. Valgrind memory analysis ....... PASS"
	@echo "   4. Helgrind thread-race analysis .. PASS"
	@echo "   5. Smoke testing ................... PASS"
	@echo "   6. Unit testing (CUnit) ............ PASS"
	@echo "   7. Integration testing (CUnit) ..... PASS"
	@echo "   8. Code coverage report ............ GENERATED (see coverage/)"
	@echo "==================================================================="

clean:
	rm -rf $(TARGET) test_dns test_integration *.log *.csv .misra_obj \
	       $(COVERAGE_DIR) *.gcno *.gcda *.gcov src/*.gcno src/*.gcda \
	       $(UNIT_TEST_DIR)/*.gcno $(UNIT_TEST_DIR)/*.gcda $(UNIT_TEST_DIR)/test_dns_cov \
	       $(INTEGRATION_DIR)/*.gcno $(INTEGRATION_DIR)/*.gcda $(INTEGRATION_DIR)/test_integration_cov
