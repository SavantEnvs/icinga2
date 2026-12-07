#!/usr/bin/env bash
# mayhem/build.sh — build icinga2's object libraries with ASan+UBSan, link the libFuzzer harnesses in
# mayhem/ against them (fuzzer + -standalone each), and build upstream's Boost.Test suite
# with normal flags for mayhem/test.sh (run through ctest). Re-runnable and offline: every dependency comes from apt.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS
cd "$SRC"

# The database writers (MySQL, PostgreSQL, IcingaDB/Redis) and OpenTelemetry (protobuf) need client
# libraries and a server, so they are off. COMPAT is off because its only input readers are the command
# pipe (ExternalCommandListener -> ExternalCommandProcessor, fuzzed directly by `extcmd`) and the
# checkresult spool directory; it needs no external service. Livestatus and the perfdata writers are on
# (the `livestatus` target and the livestatus/perfdata test suites).
COMMON_OPTS=(
  -DICINGA2_WITH_MYSQL=OFF -DICINGA2_WITH_PGSQL=OFF -DICINGA2_WITH_ICINGADB=OFF
  -DICINGA2_WITH_OPENTELEMETRY=OFF -DICINGA2_WITH_LIVESTATUS=ON -DICINGA2_WITH_PERFDATA=ON
  -DICINGA2_WITH_COMPAT=OFF -DICINGA2_UNITY_BUILD=ON
)
LIBS=(base config remote icinga methods livestatus)

# 1) Sanitized + coverage-instrumented build of the project (build dirs are gitignored: build*/).
# -DI2_DEBUG keeps icinga2's own ASSERT()s (lib/base/debug.hpp) live; upstream sets it only for Debug
# builds. The harnesses get it too: it changes Object's layout (lib/base/object.hpp).
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -DI2_DEBUG -fsanitize=fuzzer-no-link"
cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=OFF "${COMMON_OPTS[@]}" \
  -DCMAKE_C_FLAGS="$FUZZ_CFLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_CFLAGS" \
  -DCMAKE_C_FLAGS_RELWITHDEBINFO="-O1" -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O1"
cmake --build build-fuzz -j"$MAYHEM_JOBS" --target "${LIBS[@]}" mmatch socketpair mkembedconfig

OBJS=()
for d in "${LIBS[@]/#/lib/}" third-party/mmatch third-party/socketpair; do
  while IFS= read -r o; do OBJS+=("$o"); done < <(find "build-fuzz/$d/CMakeFiles" -name '*.o' | sort)
done

OUT="$SRC/build-fuzz/fuzzers"
mkdir -p "$OUT"
INC=(-I"$SRC" -I"$SRC/lib" -I"$SRC/build-fuzz" -I"$SRC/build-fuzz/lib"
     -isystem "$SRC/third-party/nlohmann_json" -isystem "$SRC/third-party/utf8cpp/source")
DEFS=(-DBOOST_ASIO_USE_TS_EXECUTOR_AS_DEFAULT -DBOOST_COROUTINES_NO_DEPRECATION_WARNING
      -DBOOST_FILESYSTEM_NO_DEPRECATED -DOPENSSL_SUPPRESS_DEPRECATED -D_GNU_SOURCE)
LDLIBS=(-lboost_coroutine -lboost_context -lboost_date_time -lboost_filesystem -lboost_iostreams
        -lboost_thread -lboost_program_options -lboost_regex -lssl -lcrypto -ledit -ldl -lpthread)

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o"

HARNESSES=(mayhem/fuzz_ToDateTimeValue.cpp mayhem/harnesses/fuzz_*.cpp)
for h in "${HARNESSES[@]}"; do
  n=$(basename "$h" .cpp)
  $CXX -std=c++17 $SANITIZER_FLAGS $DEBUG_FLAGS -DI2_DEBUG -fsanitize=fuzzer-no-link -O1 "${DEFS[@]}" "${INC[@]}" \
    -c "$h" -o "$OUT/$n.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$n.o" "$OUT/lsan_off.o" "${OBJS[@]}" \
    "${LDLIBS[@]}" -o "$OUT/$n"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link "$OUT/standalone_main.o" "$OUT/$n.o" \
    "$OUT/lsan_off.o" "${OBJS[@]}" "${LDLIBS[@]}" -o "$OUT/$n-standalone"
done
# mkembedconfig (file-input target): relinked here so it carries the LSan-off hook like every other binary.
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 -c tools/mkembedconfig/mkembedconfig.c \
  -o "$OUT/mkembedconfig.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link "$OUT/mkembedconfig.o" "$OUT/lsan_off.o" \
  -o "$OUT/mkembedconfig"

# 2) Upstream's Boost.Test executables with the project's normal flags, for mayhem/test.sh.
cmake -S . -B build-test -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "${COMMON_OPTS[@]}" \
  -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS"
cmake --build build-test -j"$MAYHEM_JOBS" --target testbase testtypes icinga_checkable testlivestatus
