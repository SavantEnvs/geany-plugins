#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Upstream's own unit tests (debugger gdb_mi_test golden diff, xmlsnippets_check) plus
# known-answer golden diffs over the other fuzzed parsers (markdown, pretty-printer, readtags).
# All programs were built by mayhem/build.sh with normal flags into mayhem/build/test.
B="$SRC/mayhem/build/test"
T="$SRC/mayhem/tests"
for p in gdb_mi_test xmlsnippets_check md_convert pp_convert tags_dump; do
  [ -x "$B/$p" ] || { echo "missing $B/$p: run mayhem/build.sh" >&2; exit 2; }
done
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
passed=0; failed=0
check() {  # check <name> <cmd...>: run, report
  local name="$1"; shift
  if "$@"; then echo "PASS $name"; passed=$((passed+1)); else echo "FAIL $name"; failed=$((failed+1)); fi
}
strip_comments() { sed -e '/^#/d'; }
gdbmi() {  # upstream debugger/src/tests/gdb_mi_test.sh, as a golden diff of the parse dump
  strip_comments < "$SRC/debugger/src/tests/gdb_mi_test.input" | "$B/gdb_mi_test" 2> "$tmp/gdbmi.out" &&
  strip_comments < "$SRC/debugger/src/tests/gdb_mi_test.expected" | diff -u - "$tmp/gdbmi.out"
}
xmlsnip() {  # upstream xmlsnippets/src/tests.c; also require that it ran its cases (it logs aborts)
  "$B/xmlsnippets_check" > "$tmp/xs.out" 2>&1 && grep -q "Autocompletion aborted" "$tmp/xs.out"
}
md() { "$B/md_convert" "$1" 3 < "$T/sample.md" > "$tmp/md$1" && diff -u "$T/sample.md.md$1.expected" "$tmp/md$1"; }
pp() { "$B/pp_convert" < "$T/sample.xml" > "$tmp/pp" && diff -u "$T/sample.xml.expected" "$tmp/pp"; }
tags() { "$B/tags_dump" "$T/sample.tags" beta > "$tmp/tags" && diff -u "$T/sample.tags.expected" "$tmp/tags"; }
check debugger-gdb_mi gdbmi
check xmlsnippets-tests xmlsnip
check markdown-html md 0
check markdown-latex md 1
check markdown-groff md 2
check pretty-printer pp
check readtags tags
emit_ctrf "geany-plugins-unit+golden" "$passed" "$failed" 0
