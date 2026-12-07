#!/usr/bin/env bash
#
# mayhem/build.sh — build glbinding's fuzz harnesses and its functional selftest.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

FUZZERS="meta_string_fuzzer contextinfo_fuzzer meta_value_fuzzer"
CMAKE_COMMON=(-DBUILD_SHARED_LIBS=OFF -DOPTION_BUILD_TOOLS=OFF -DOPTION_BUILD_EXAMPLES=OFF
              -DOPTION_BUILD_DOCS=OFF -DOPTION_BUILD_OWN_KHR_HEADERS=ON
              -DOPTION_USE_GIT_INFORMATION=OFF)

# 1) libglbinding + libglbinding-aux, sanitized and SanCov-instrumented (build-fuzz/ is gitignored by
#    upstream's `build*`). No -DCMAKE_*_COMPILER: CMake takes $CC/$CXX.
cmake -S . -B build-fuzz "${CMAKE_COMMON[@]}" -DOPTION_BUILD_TESTS=OFF \
      -DCMAKE_C_FLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link -O1 $DEBUG_FLAGS" \
      -DCMAKE_CXX_FLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link -O1 $DEBUG_FLAGS"
cmake --build build-fuzz -j"$MAYHEM_JOBS" --target glbinding glbinding-aux

INCS=(-I"$SRC/source/glbinding/include" -I"$SRC/source/glbinding-aux/include"
      -I"$SRC/build-fuzz/source/glbinding/include" -I"$SRC/build-fuzz/source/glbinding-aux/include"
      -I"$SRC/source/3rdparty/KHR/include" -I"$SRC/mayhem/harnesses")
LIBS=("$SRC/build-fuzz/libglbinding-aux.a" "$SRC/build-fuzz/libglbinding.a" -ldl -lpthread)

# 2) Each harness twice: libFuzzer binary and run-once standalone reproducer; LSan off via lsan_off.cc.
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o build-fuzz/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build-fuzz/standalone_main.o
for f in $FUZZERS; do
  $CXX -std=c++17 $SANITIZER_FLAGS -O1 $DEBUG_FLAGS "${INCS[@]}" -c "$SRC/mayhem/harnesses/$f.cpp" -o "build-fuzz/$f.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build-fuzz/$f.o" build-fuzz/lsan_off.o "${LIBS[@]}" -o "$SRC/$f"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "build-fuzz/$f.o" build-fuzz/standalone_main.o build-fuzz/lsan_off.o "${LIBS[@]}" -o "$SRC/$f-standalone"
done

# 3) Functional oracle, built with NORMAL flags (no sanitizers): upstream's own gtest suite
#    (glbinding-test: RingBuffer, SharedBitfield, AllVersions, Boolean and the regression tests; the
#    two GLFW tests SUCCEED() early when there is no display, and test.sh reports them as skipped),
#    plus the known-answer selftest as an extra. googletest and GLFW come from apt in the Dockerfile.
cmake -S . -B build-test "${CMAKE_COMMON[@]}" -DOPTION_BUILD_TESTS=ON \
      -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS"
cmake --build build-test -j"$MAYHEM_JOBS" --target glbinding glbinding-aux glbinding-test
TINCS=("${INCS[@]/build-fuzz/build-test}")
$CXX -std=c++17 -O1 $COVERAGE_FLAGS "${TINCS[@]}" "$SRC/mayhem/harnesses/selftest.cpp" \
     "$SRC/build-test/libglbinding-aux.a" "$SRC/build-test/libglbinding.a" -ldl -lpthread \
     -o "$SRC/build-test/glbinding-selftest"
