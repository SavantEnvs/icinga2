#!/usr/bin/env bash
# mayhem/test.sh — run upstream's whole Boost.Test suite through ctest (built by mayhem/build.sh with normal flags).
# Its assertions check parsed values (JSON, URL, perfdata, macros, time periods, DSL ops, Livestatus
# query output...), so a neutered binary fails.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"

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

# Every Boost.Test case of the four executables test/CMakeLists.txt defines for this configuration
# (testbase with the perfdata writer suites, testtypes, icinga_checkable, testlivestatus), run the way
# upstream CI runs them: through ctest, one process per test case (cmake/DiscoverBoostTests.cmake
# registers each case as `<exe> --run_test=<case>`). Running an executable whole in one process is not
# supported upstream: icinga_notification's fixture calls Application::GetTP().Stop(), after which
# ThreadPool::Post drops callbacks, so methods_pluginnotificationtask/truncate_long_output waits forever.
# Every case and the whole run are under a timeout, so a hang fails fast.
TEST_DIR="$SRC/build-test"
for r in testbase testtypes icinga_checkable testlivestatus; do
  if [ ! -x "$TEST_DIR/Bin/Release/$r" ]; then
    echo "FAIL $r: missing; mayhem/build.sh did not build the test suite" >&2
    emit_ctrf "boost-test+ctest" 0 1; exit 1
  fi
done
out=$(cd "$TEST_DIR" && BOOST_TEST_COLOR_OUTPUT=no timeout 1200 ctest -V -j"$(nproc)" --timeout 300 2>&1); rc=$?
echo "$out" | grep -E '^ *[0-9]+/[0-9]+ Test|tests passed|failed out of' | tail -300
# ctest summary: "NN% tests passed, F tests failed out of N".
sum=$(grep -oE '[0-9]+ tests? failed out of [0-9]+' <<<"$out" | tail -1)
if [ -z "$sum" ]; then
  echo "FAIL: no ctest summary (exit $rc)" >&2
  emit_ctrf "boost-test+ctest" 0 1; exit 1
fi
failed=$(awk '{print $1}' <<<"$sum"); total=$(awk '{print $NF}' <<<"$sum")
skipped=$(grep -cE '\*\*\*(Skipped|Not Run|Disabled)' <<<"$out" || true)
if [ "$total" -lt 250 ]; then
  echo "FAIL: ctest found only $total test cases (expected the whole suite, ~279)" >&2
  failed=$((failed + 1))
fi
# Behavior, not exit codes: every case's own Boost.Test run must report its assertions passed
# ("*** No errors detected", printed per process in ctest -V's "<test#>: " prefixed output).
ok=$(grep -cE '^[0-9]+: .*\*\*\* No errors detected' <<<"$out" || true)
if [ "$ok" -ne "$(( total - skipped ))" ]; then
  echo "FAIL: only $ok of $(( total - skipped )) test cases reported \"*** No errors detected\"" >&2
  failed=$(( failed + total - skipped - ok ))
fi
if [ "$rc" -ne 0 ] && [ "$failed" -eq 0 ]; then
  echo "FAIL: ctest exit $rc with no failed test reported" >&2; failed=1
fi
emit_ctrf "boost-test+ctest" "$(( total - failed - skipped ))" "$failed" "$skipped"
