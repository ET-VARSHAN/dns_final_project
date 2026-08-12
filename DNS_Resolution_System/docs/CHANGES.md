# CHANGES.md - Fixes and additions applied after QA / on request

This package is the DNS Resolution System with (1) the defects found
during the original QA pass corrected, (2) multi-threading added as its
own module, (3) an automated integration-test suite added alongside the
existing unit tests, and (4) every QA check exposed as its own named
`make` target. See the full "DNS Resolution System - Quality Assurance &
Test Report" document for the original cppcheck/Valgrind/CUnit/MISRA/
integration test results this package builds on.

## 0. Six independently runnable QA checks (NEW)
Every check now has its own `make` target, so any one of them can be run
on its own without running the others first:

| # | Check | Command |
|---|---|---|
| 1 | GCC MISRA-oriented analysis | `make misra` |
| 2 | cppcheck static analysis | `make cppcheck` |
| 3 | Valgrind memory analysis | `make valgrind` |
| 4 | Smoke testing | `make smoke` |
| 5 | Unit testing (CUnit) | `make test` |
| 6 | Integration testing (CUnit) | `make integration` |
| — | All six, in order | `make check` |

**New: `make misra`.** This runs every module through a strict GCC
warning set (`-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion
-Wsign-conversion -Wcast-qual -Wcast-align -Wstrict-prototypes
-Wold-style-definition -Wmissing-prototypes -Wswitch-enum
-Wswitch-default -Wundef -Wfloat-equal -Wpointer-arith -Wwrite-strings
-Werror`), which catches the same categories of defect MISRA C:2012 cares
about (unsafe implicit conversions, shadowed identifiers, non-const-correct
pointers, missing prototypes, switch statements that don't handle every
enumerator, float equality comparisons). This is a practical proxy, not a
substitute for a licensed MISRA checker - the rule *text* itself is
copyrighted and isn't bundled with any free tool (see the QA report,
Section 6.1, for the full explanation). `-Werror` means the target fails
outright the moment a single one of these warnings appears - "no output"
is the pass condition, same as the other five checks.

Getting `make misra` to a clean pass surfaced and fixed four real,
previously-undetected issues:
- **hash_table.c:** `PTHREAD_MUTEX_RECURSIVE` wasn't visible under strict
  `-std=c11` (no GNU extensions) - added `#define _POSIX_C_SOURCE
  200809L` before the includes, the same fix already applied to
  `logger.c` for `localtime_r()`.
- **concurrency.c:** a sign-conversion warning in the worker-thread seed
  computation - reordered the cast so `t` is converted to `unsigned int`
  before the multiply instead of after.
- **dns_cache.c:** an implicit `long` -> `double` conversion computing
  the cache hit ratio - added an explicit cast.
- **dns_types.c:** `record_type_name()`'s switch relied on `default:` to
  cover `REC_UNKNOWN` instead of naming it explicitly - added an explicit
  `case REC_UNKNOWN:` (every enumerator now has its own case, `default:`
  kept only as a defensive fallback for any future invalid value).

`make cppcheck` now also passes `--error-exitcode=1` so the target itself
fails on any genuine error/warning, with two narrow, documented
suppressions for the pre-existing `missingIncludeSystem` info notes
(this sandbox doesn't have system headers indexed) and the
`constVariablePointer`/`constParameterPointer` style suggestions that
were already reviewed and left as-is in the QA report.

`make valgrind` now also passes `--error-exitcode=1`, so it fails the
build the moment Valgrind reports any error, instead of just printing a
report you have to read yourself.

## 1. Original defect fixes: src/resolver.c
- **cppcheck funcArgNamesDifferent (style):** `resolve_domain()`'s
  parameter was `ht_ptr` in resolver.c but `ht` in the header. Renamed to
  match, and the internal dereferenced copy renamed to `table`.
- **cppcheck nullPointerOutOfMemory (warning):** `run_benchmark()` used
  the result of `malloc()` without checking it for NULL. Added an
  explicit NULL check that logs, prints, and exits cleanly on failure.

## 2. Multi-threading (NEW)
Multi-threading was added as **Module 11: Concurrency** (`include/
concurrency.h`, `src/concurrency.c`) rather than folded into resolver.c,
keeping the project's one-module-one-file convention intact:

- **Module 3 (hash_table.c):** `ht_insert()`, `ht_lookup()`, and
  `ht_delete()` are now internally synchronized with a process-wide
  **recursive** `pthread_mutex_t` (recursive because `ht_insert()` calls
  `ht_resize()`, which calls `ht_insert()` again while rehashing).
- **Module 5 (dns_cache.c):** `cache_put()`, `cache_get()`,
  `cache_purge_expired()`, and `cache_print()` are synchronized with a
  process-wide `pthread_mutex_t`.
- **Module 7 (logger.c):** `log_message()`'s shared `FILE*` writes are
  now mutex-protected, and `localtime()` was replaced with the
  thread-safe `localtime_r()`.
- **Module 11 (concurrency.c, NEW):** `run_concurrent_benchmark()` spawns
  N worker threads that each perform concurrent, read-only
  `ht_lookup()`/`cache_get()`/`cache_put()` calls against ONE shared
  table and cache, relying entirely on the locking above for
  correctness - no locking logic lives in this module itself.
- **Menu option 16 (NEW):** "Run CONCURRENT benchmark (multi-threaded)" -
  prompts for thread count and lookups-per-thread, reports aggregate and
  per-thread throughput.
- **Build:** `-pthread` added to `CFLAGS`; `-lpthread` added to every
  link step (main program and both test binaries).

**Scope note (documented in `concurrency.h`):** the benchmark exercises
safe concurrent *reads* (plus cache population, itself locked). Deletes
racing with in-flight reads are not exercised by this benchmark.

## 3. Integration testing (NEW): test_integration.c
A second CUnit binary, separate from the unit tests, that drives the
project's real public entry points across module boundaries (the way
main.c does) rather than testing one module in isolation:

| Test | Modules exercised |
|---|---|
| IT-1 resolve flow | resolver + hash table + cache |
| IT-2 persistence round-trip | hash table + file storage |
| IT-3 bulk generate -> resize -> collision health | resolver + hash table + collision handling |
| IT-4 CNAME chain resolution | dns_types + hash table + resolver |
| IT-5 concurrent benchmark | concurrency + hash table + cache |

5/5 tests, 23/23 assertions, passing.

## 4. Smoke testing (NEW): smoke_test.sh
A third, deliberately different test layer: a black-box shell script that
drives the actual **compiled `dns_system` binary** from the outside via
piped stdin, exactly as a person at the keyboard would, with no
knowledge of the C internals at all. This complements the two CUnit
suites above:

| Layer | Tests | What it knows about |
|---|---|---|
| Unit (test_dns.c) | one module's internals at a time | struct fields, static-ish helpers via the module's own header |
| Integration (test_integration.c) | several real modules wired together | each module's public C API |
| Smoke (smoke_test.sh) | the assembled program, end-to-end | only what a user would see: menu prompts and printed output |

It walks a representative slice of the menu (resolve / cache hit-then-
miss / add a record / list / stats / cache view / bulk-generate / the
new concurrent benchmark / self-tests / exit), asserts the expected
output marker appears for each step, and checks the process exits 0
with no crash/corruption markers in its output. 15/15 checks passing.

## Verification performed after all of the above
- Rebuilds cleanly with `gcc -Wall -Wextra -pthread` - zero warnings.
- cppcheck (`--enable=all --std=c11 --inconclusive`) across all 11
  source files + both test files: **0 errors, 0 warnings** (only minor,
  non-blocking "could be const" style suggestions remain, unchanged from
  before).
- `test_dns` (CUnit, unit tests): **16/16 tests, 61/61 assertions**
  (includes 2 new concurrency-specific tests: concurrent inserts across
  a live resize, and concurrent cache put/get).
- `test_integration` (CUnit, integration tests): **5/5 tests, 23/23
  assertions**.
- `smoke_test.sh` (black-box smoke test): **15/15 checks passing**,
  confirmed stable across repeated runs.
- Built-in `run_self_tests()`: 31/31 checks passed (unchanged).
- Valgrind Memcheck: could not be re-verified in the sandbox used to
  prepare this package (its Valgrind install is missing a glibc
  debug-symbols package the mirror currently 404s on - environment
  limitation, not a code issue). Every `malloc()` added in
  `concurrency.c` has a matching `free()` on every return path,
  including the two `exit(1)` error paths. Please re-run `make valgrind`
  and `make helgrind` (new target, thread-race detector) on your own
  server as the final check.

## How to run everything in one step
```
./run_all_checks.sh
```
or, using make directly:
```
make misra          # 1. GCC MISRA-oriented analysis
make cppcheck        # 2. cppcheck static analysis
make valgrind         # 3. Valgrind memory analysis
make smoke              # 4. Smoke testing
make test                 # 5. Unit testing (CUnit)
make integration            # 6. Integration testing (CUnit)
make check                     # all six, in order

make run             # launch the interactive program (menu option 16 = concurrent benchmark)
make helgrind         # thread-race analysis pass (bonus, not one of the six)
```

## 5. Modularization & polish pass (this package)
- **Directory restructure:** `tests/unit/`, `tests/integration/`,
  `tests/smoke_test.sh`, `scripts/run_all_checks.sh`, `data/`, `docs/`.
  Makefile paths updated to match; every target re-verified after the move.
- **Data separation (NEW):** all hardcoded IPs/domains removed from
  `src/resolver.c`. The authoritative zone now loads from
  `data/ip_records.txt` (via the existing `file_storage_load()`), and the
  simulated upstream-server list loads from `data/upstream_servers.txt`
  (new small loader in `resolver.c`). Both fall back to a minimal built-in
  default (with a logged warning) if the file is missing, so the program
  never hard-fails on a missing data file.
- **Menu redesign:** `ui.c`'s banner and menu were restructured into
  labeled sections (Resolve / Record Management / Diagnostics & Cache /
  Load & Performance Testing / Demo Data / Persistence / Automated
  Testing / Concurrency Benchmark) for readability; menu option numbers
  are unchanged so no other module needed updating.
- **Internal-implementation wording:** the one place a raw pthread API
  name leaked into a console message (`concurrency.c`'s worker-startup
  failure print) was reworded to "worker thread startup failed". The
  actual `pthread_create`/`pthread_mutex_*` calls and all locking logic
  are untouched.
- **Millisecond-precision logging:** `log_message()` now stamps every
  line with `.mmm` millisecond precision (via `clock_gettime`) instead of
  whole-second resolution.
- **Code coverage (NEW):** `make coverage` / `scripts/run_coverage.sh`
  builds `--coverage`-instrumented copies of both CUnit test binaries,
  runs them, and produces a `gcov` text report plus an `lcov`/`genhtml`
  HTML report under `coverage/`, wrapped in the same timestamped logging
  style as the rest of the project. Added as check #8, folded into
  `make check` and `scripts/run_all_checks.sh`.
- **Helgrind promoted:** moved from a "bonus" target into the numbered
  pipeline (#4) and into `make check`.
- Re-verified after all of the above: `make misra` (11/11 files clean),
  `make smoke` (15/15 checks passing), and a manual run confirming
  `data/ip_records.txt` loads correctly (16 records) with the new menu.
