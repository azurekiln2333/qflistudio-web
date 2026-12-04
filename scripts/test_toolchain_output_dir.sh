#!/usr/bin/env bash
# Hosted Linux behavior gate for the silent output-directory library.
set -euo pipefail

if [[ "$#" != 1 || -z "$1" ]]; then
  echo "Usage: bash scripts/test_toolchain_output_dir.sh OUTPUT_DIR" >&2
  exit 2
fi
if [[ "$(uname -s)" != Linux || "$(id -u)" == 0 ||
      "${GITHUB_ACTIONS:-}" != true || "${RUNNER_ENVIRONMENT:-}" != github-hosted ]]; then
  echo "The output-directory gate requires a non-root GitHub-hosted Linux runner." >&2
  exit 2
fi
if ! command -v sudo >/dev/null 2>&1; then
  echo "Mandatory wrong-owner/search-only fixtures require hosted sudo." >&2
  exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
compiler="${CC:-cc}"
mkdir -p -- "$1"
output="$(cd -- "$1" && pwd)"
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -Wmissing-prototypes -O1 -g -D_FORTIFY_SOURCE=3 -fno-omit-frame-pointer
  -fsanitize=address,undefined -fno-sanitize-recover=all
  -I "$root/native/toolchain/files")

printf 'Output-directory test inputs (source hashes, not hosted acceptance):\n'
sha256sum -- "$root/native/toolchain/files/qfli_output_dir.h" \
  "$root/native/toolchain/files/qfli_output_dir.c" \
  "$root/test/native/toolchain_output_dir_interpose.h" \
  "$root/test/native/toolchain_output_dir_harness.c" \
  "$root/test/native/test_toolchain_output_dir.py" \
  "$root/scripts/test_toolchain_output_dir.sh"

# Force the test interposition header into only the library test object. It
# loads libc declarations before remapping, preserving fortify and sanitizers.
library_object="$output/qfli_output_dir_test.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" \
  -include "$root/test/native/toolchain_output_dir_interpose.h" \
  -c "$root/native/toolchain/files/qfli_output_dir.c" -o "$library_object"

echo "Output-directory test-library wrapper symbol audit:"
symbols="$output/output-dir-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s nm -u "$library_object" > "$symbols"; then
  cat -- "$symbols"
else
  symbol_status=$?
  printf 'Output-directory nm failed with exit %s before symbol validation\n' "$symbol_status" >&2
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
    required["qfli_output_dir_test_open"] = 1
    required["qfli_output_dir_test_openat"] = 1
    required["qfli_output_dir_test_fstat"] = 1
    required["qfli_output_dir_test_close"] = 1
    required["qfli_output_dir_test_geteuid"] = 1
    required["qfli_output_dir_test_malloc"] = 1
    required["qfli_output_dir_test_free"] = 1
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

    if (symbol ~ /^(__GI_)?(__libc_)?(__)?open(at)?(64)?(_(at)?2|_nocancel)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?openat2$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?(fstat|fstatat|fxstat|fxstatat)(64)?(_time64)?(_chk(_warn)?)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?close(_nocancel)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?geteuid$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?(malloc|free|calloc|realloc)(64)?$/) {
      fail("library bypasses a test wrapper: raw/redirected operation " symbol)
    }
    if (symbol ~ /^(__GI_)?(__libc_)?(__)?(stat|lstat|statx|access|faccessat|faccessat2|fopen|freopen|creat)(64)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?(chmod|fchmod|fchmodat|chown|fchown|fchownat|mkdir|mkdirat|unlink|unlinkat|rename|renameat|renameat2|symlink|symlinkat|link|linkat|dup|dup2|dup3|read|write|pread|pwrite)(64)?(_chk(_warn)?|_nocancel)?$/) {
      fail("unexpected pathname fallback, content IO, mutation, or descriptor-copy operation: " symbol)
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

# The harness uses real libc. The forced include/remaps are never applied to it.
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" \
  -c "$root/test/native/toolchain_output_dir_harness.c" \
  -o "$output/toolchain_output_dir_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Wl,--no-undefined "$library_object" "$output/toolchain_output_dir_harness.o" \
  -o "$output/toolchain_output_dir_harness"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
export PYTHONDONTWRITEBYTECODE=1
timeout --signal=TERM --kill-after=5s 300s \
  python3 -B -X faulthandler "$root/test/native/test_toolchain_output_dir.py" \
  "$output/toolchain_output_dir_harness" "$output"
