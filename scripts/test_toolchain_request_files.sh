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

# The forced include establishes feature macros and libc declarations before
# remapping, so this applies only to the library object. The harness is compiled
# normally and supplies wrappers without changing production headers.
reader_object="$output/qfli_request_files_test.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" \
  -include "$root/test/native/toolchain_request_files_interpose.h" \
  -c "$root/native/toolchain/files/qfli_request_files.c" \
  -o "$reader_object"
echo "Reader test wrapper symbol audit:"
symbols="$output/reader-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s nm -u "$reader_object" > "$symbols"; then
  cat -- "$symbols"
else
  symbol_status=$?
  printf 'Reader nm failed with exit %s before symbol validation\n' "$symbol_status" >&2
  cat -- "$symbols" >&2
  exit "$symbol_status"
fi
awk '
    function fail(message) {
      printf "nm symbol audit: %s\n", message > "/dev/stderr"
      failed = 1
      exit 1
    }
    BEGIN {
      required["qfli_test_open"] = 1
      required["qfli_test_openat"] = 1
      required["qfli_test_fstat"] = 1
      required["qfli_test_read"] = 1
      required["qfli_test_close"] = 1
      required["qfli_test_geteuid"] = 1
      required["qfli_test_malloc"] = 1
      required["qfli_test_free"] = 1
    }
    {
      if (NR > 256) fail("undefined-symbol output exceeds 256 lines")
      if (length($0) > 4096) fail("undefined-symbol line exceeds 4096 bytes")
      if (NF == 0) next
      if ($1 == "U") symbol = $2
      else if (NF >= 2 && $(NF - 1) == "U") symbol = $NF
      else fail("unrecognized nm output: " $0)
      sub(/@.*/, "", symbol)
      if (symbol == "") fail("empty undefined symbol")

      if (symbol ~ /^(__GI_)?(__libc_)?(__)?open(at)?(64)?(_(at)?2)?$/ ||
          symbol ~ /^(__GI_)?(__libc_)?(__)?openat2$/ ||
          symbol ~ /^(__GI_)?(__libc_)?(__)?read(_chk(_warn)?|_nocancel)?$/ ||
          symbol ~ /^(__GI_)?(__libc_)?(__)?(fstat|fstatat|fxstat|fxstatat)(64)?(_time64)?(_chk(_warn)?)?$/ ||
          symbol ~ /^(__GI_)?(__libc_)?(__)?close(_nocancel)?$/ ||
          symbol ~ /^(__GI_)?(__libc_)?(__)?geteuid$/ ||
          symbol ~ /^(__GI_)?(__libc_)?(__)?(malloc|free)$/) {
        fail("reader bypasses a test wrapper: raw undefined symbol " symbol)
      }
      if (symbol in required) {
        seen[symbol] = 1
        printf "  %s\n", symbol
      }
    }
    END {
      if (failed) exit 1
      for (symbol in required) {
        if (!(symbol in seen)) {
          printf "nm symbol audit: missing wrapper reference %s\n", symbol > "/dev/stderr"
          failed = 1
        }
      }
      if (failed) exit 1
    }
  ' "$symbols"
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
