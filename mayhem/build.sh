#!/usr/bin/env bash
# mayhem/build.sh — build the chatllm.cpp fuzz harnesses (sanitized, libFuzzer + standalone) and the
# functional selftest (normal flags). Runs in the commit image as `mayhem` in /mayhem; re-runnable and
# offline (no fetches: ggml is vendored in-tree).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export CC CXX
SRC="${SRC:-/mayhem}"
cd "$SRC"

# Coverage instrumentation for the library code (the harness link adds the libFuzzer runtime).
FUZZ_CFLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS"

# 1) Fuzz build: ggml (vendored) + upstream's core_files as a static lib + the harnesses.
#    GGML_NATIVE=OFF so the binaries run on any x86-64 host; no OpenMP (single-threaded, deterministic).
mkdir -p "$SRC/build-fuzz"
# C driver compiled as C, so its LLVMFuzzerTestOneInput reference keeps C linkage
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$SRC/build-fuzz/standalone_main.o"
cmake -S "$SRC/mayhem" -B "$SRC/build-fuzz" -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_C_FLAGS="$FUZZ_CFLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_CFLAGS" \
  -DCMAKE_C_FLAGS_RELWITHDEBINFO="-O1" -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O1" \
  -DFUZZ_ENGINE="$LIB_FUZZING_ENGINE" \
  -DLSAN_OFF_SRC="$SRC/mayhem/lsan_off.cc" \
  -DSTANDALONE_MAIN_OBJ="$SRC/build-fuzz/standalone_main.o" \
  -DBUILD_SHARED_LIBS=OFF -DGGML_NATIVE=OFF -DGGML_OPENMP=OFF -DGGML_BACKEND_DL=OFF \
  -DGGML_BUILD_TESTS=OFF -DGGML_BUILD_EXAMPLES=OFF
cmake --build "$SRC/build-fuzz" -j"$MAYHEM_JOBS"

for h in fuzz_model_inspect fuzz_model_load fuzz_tokenizer fuzz_vectorstore fuzz_json fuzz_unicode; do
  cp -f "$SRC/build-fuzz/$h" "$SRC/$h"
  cp -f "$SRC/build-fuzz/$h-standalone" "$SRC/$h-standalone"
done

# 2) Functional selftest with NORMAL flags (no sanitizers, no fuzzing instrumentation).
env -u CFLAGS -u CXXFLAGS cmake -S "$SRC/mayhem" -B "$SRC/build-test" -G Ninja \
  -DMAYHEM_FUZZ=OFF -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS"
cmake --build "$SRC/build-test" -j"$MAYHEM_JOBS"
cp -f "$SRC/build-test/chatllm_selftest" "$SRC/chatllm_selftest"
