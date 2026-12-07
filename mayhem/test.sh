#!/usr/bin/env bash
# mayhem/test.sh — run upstream's Boost.Test suite (testbase, built by mayhem/build.sh with normal
# flags) for the parsers the fuzz targets exercise. Each suite's assertions check parsed values
# (JSON, URL, perfdata, macros, time periods, DSL ops...), so a neutered binary fails.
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

RUNNER="$SRC/build-test/Bin/Release/testbase"
if [ ! -x "$RUNNER" ]; then
  echo "test.sh: $RUNNER missing — mayhem/build.sh did not build the test suite" >&2
  emit_ctrf "boost-test" 0 1
  exit 1
fi

SUITES=(
  base_array base_base64 base_convert base_dictionary base_fifo base_json base_match base_netstring
  base_object base_serialize base_shellescape base_string base_utility base_value
  config_ops config_apply icinga_legacytimeperiod icinga_macros icinga_perfdata icinga_checkresult
  remote_url remote_httputility
)
passed=0; failed=0
for s in "${SUITES[@]}"; do
  out=$(cd "$SRC/build-test" && "$RUNNER" --run_test="$s" --report_level=short 2>&1)
  # Boost.Test short report: "N test cases out of M passed" / "K test cases out of M failed".
  p=$(grep -oE '[0-9]+ test cases? out of [0-9]+ passed' <<<"$out" | awk '{n+=$1} END {if (NR) print n}')
  f=$(grep -oE '[0-9]+ test cases? out of [0-9]+ (failed|aborted)' <<<"$out" | awk '{n+=$1} END {if (NR) print n}')
  if [ -z "$p" ] && [ -z "$f" ]; then
    echo "FAIL $s: no Boost.Test report"; echo "$out" | tail -20
    failed=$((failed + 1)); continue
  fi
  p=${p:-0}; f=${f:-0}
  echo "suite $s: $p passed, $f failed"
  [ "$f" -eq 0 ] || echo "$out" | tail -40
  passed=$((passed + p)); failed=$((failed + f))
done
emit_ctrf "boost-test" "$passed" "$failed"
