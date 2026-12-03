#!/usr/bin/env bash
# Hosted Linux only: compile the real parser and its explicitly test-only harness.
set -euo pipefail

if [[ "$#" != 1 || -z "$1" ]]; then
  echo "Usage: bash scripts/test_toolchain_json.sh OUTPUT_DIR" >&2
  exit 2
fi
if [[ "$(uname -s)" != Linux ]]; then
  echo "The sanitized toolchain JSON regression requires hosted Linux." >&2
  exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
output="$1"
compiler="${CC:-cc}"
mkdir -p -- "$output"
output="$(cd -- "$output" && pwd)"

# CC is one compiler executable (including a path with spaces), not shell code.
# Both objects are instrumented; a sanitizer failure is fatal. Only the library
# sees the macro remap: its stdlib prototypes become qfli_test_* declarations,
# while the normally compiled harness wrappers call the real libc allocators.
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all -I "$root/native/toolchain/json")
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" \
  -Dmalloc=qfli_test_malloc -Dcalloc=qfli_test_calloc \
  -Drealloc=qfli_test_realloc -Dfree=qfli_test_free \
  -c "$root/native/toolchain/json/qfli_json.c" -o "$output/qfli_json_test.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/test/native/toolchain_json_harness.c" \
  -o "$output/toolchain_json_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all \
  "$output/qfli_json_test.o" "$output/toolchain_json_harness.o" \
  -o "$output/toolchain_json_harness"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
timeout --signal=TERM --kill-after=5s 180s \
  python3 -B -X faulthandler "$root/test/native/test_toolchain_json.py" \
  "$output/toolchain_json_harness"
