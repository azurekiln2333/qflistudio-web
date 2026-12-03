#!/usr/bin/env bash
# Hosted Linux only: actual non-root file fixtures, never a toolchain driver.
set -euo pipefail

if [[ "$#" != 1 || -z "$1" ]]; then
  echo "Usage: bash scripts/test_toolchain_request_files.sh OUTPUT_DIR" >&2
  exit 2
fi
if [[ "$(uname -s)" != Linux || "$(id -u)" == 0 ]]; then
  echo "The owned-request gate requires a non-root hosted Linux user." >&2
  exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
compiler="${CC:-cc}"
mkdir -p -- "$1"
output="$(cd -- "$1" && pwd)"
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all -I "$root/native/toolchain/files")

# Remap libc prototypes and calls only in the library object. The harness
# supplies test wrappers compiled normally, without production hooks/headers.
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -Dopen=qfli_test_open -Dopenat=qfli_test_openat \
  -Dfstat=qfli_test_fstat -Dread=qfli_test_read -Dclose=qfli_test_close \
  -Dgeteuid=qfli_test_geteuid -Dmalloc=qfli_test_malloc -Dfree=qfli_test_free \
  -c "$root/native/toolchain/files/qfli_request_files.c" \
  -o "$output/qfli_request_files_test.o"
echo "Reader test compiler:"
timeout --signal=TERM --kill-after=5s 10s "$compiler" --version
echo "Reader library object undefined symbols:"
timeout --signal=TERM --kill-after=5s 10s \
  nm -u "$output/qfli_request_files_test.o"
echo "Reader test feature and remap macros:"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" "${flags[@]}" \
  -Dopen=qfli_test_open -Dopenat=qfli_test_openat \
  -Dfstat=qfli_test_fstat -Dread=qfli_test_read -Dclose=qfli_test_close \
  -Dgeteuid=qfli_test_geteuid -Dmalloc=qfli_test_malloc -Dfree=qfli_test_free \
  -dM -E "$root/native/toolchain/files/qfli_request_files.c" \
  | awk '/^#define (_GNU_SOURCE|_FORTIFY_SOURCE|_FILE_OFFSET_BITS|_LARGEFILE_SOURCE|_LARGEFILE64_SOURCE|_TIME_BITS|__USE_|__GLIBC|__REDIRECT|__ASMNAME|__OPTIMIZE__|open |openat |fstat |read |close |geteuid |malloc |free )/'
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" \
  -c "$root/test/native/toolchain_request_files_harness.c" \
  -o "$output/toolchain_request_files_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all \
  "$output/qfli_request_files_test.o" "$output/toolchain_request_files_harness.o" \
  -o "$output/toolchain_request_files_harness"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
# Python uses sudo -n only to provision wrong-owner/search-only fixture paths
# under this explicit output. All reader invocations stay the actual user.
timeout --signal=TERM --kill-after=5s 180s \
  python3 -B -X faulthandler "$root/test/native/test_toolchain_request_files.py" \
  "$output/toolchain_request_files_harness" "$output"
