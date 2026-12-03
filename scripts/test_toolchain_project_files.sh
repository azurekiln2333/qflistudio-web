#!/usr/bin/env bash
# Hosted Linux only. Compile the actual private library; no driver or SDK setup.
set -euo pipefail

if [[ "$#" != 1 || -z "$1" ]]; then
  echo "Usage: bash scripts/test_toolchain_project_files.sh OUTPUT_DIR" >&2
  exit 2
fi
if [[ "$(uname -s)" != Linux || "$(id -u)" == 0 || "${GITHUB_ACTIONS:-}" != true ||
      "${RUNNER_ENVIRONMENT:-}" != github-hosted ]]; then
  echo "The project-files gate requires a non-root GitHub-hosted Linux runner." >&2
  exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
compiler="${CC:-cc}"
mkdir -p -- "$1"
output="$(cd -- "$1" && pwd)"
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -Wmissing-prototypes -O1 -g -fno-omit-frame-pointer
  -fsanitize=address,undefined -fno-sanitize-recover=all
  -I "$root/native/toolchain/files")

printf 'Project helper test inputs (source hashes, not acceptance):\n'
sha256sum -- "$root/native/toolchain/files/qfli_project_files.h" \
  "$root/native/toolchain/files/qfli_project_files.c" \
  "$root/test/native/toolchain_project_files_interpose.h" \
  "$root/test/native/toolchain_project_files_harness.c" \
  "$root/test/native/test_toolchain_project_files.py" \
  "$root/scripts/test_toolchain_project_files.sh"

# Load every library libc header before defining plain wrapper prototypes and
# remaps. No command-line name remapping, forced header, or hooks on the harness.
library_object="$output/qfli_project_files_test.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" \
  -include "$root/test/native/toolchain_project_files_interpose.h" \
  -c "$root/native/toolchain/files/qfli_project_files.c" -o "$library_object"

echo "Project test-library wrapper symbol audit:"
symbols="$output/project-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s nm -u "$library_object" > "$symbols"; then
  cat -- "$symbols"
else
  symbol_status=$?
  printf 'Project nm failed with exit %s before symbol validation\n' "$symbol_status" >&2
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
    required["qfli_project_test_open"] = 1
    required["qfli_project_test_openat"] = 1
    required["qfli_project_test_fstat"] = 1
    required["qfli_project_test_fcntl"] = 1
    required["qfli_project_test_close"] = 1
    required["qfli_project_test_geteuid"] = 1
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
        symbol ~ /^(__GI_)?(__libc_)?(__)?fcntl(64)?(_nocancel)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?close(_nocancel)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?geteuid$/) {
      fail("library bypasses a test wrapper: " symbol)
    }
    # The helper must only open/inspect/close. Reading, creation, mutation,
    # allocator or descriptor-copy operations would escape this measured suite.
    if (symbol ~ /^(__GI_)?(__libc_)?(__)?(read|pread|write|pwrite|readv|writev)(64)?(_chk(_warn)?|_nocancel)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?(stat|lstat|statx|access|faccessat|faccessat2|fopen|freopen|creat)(64)?$/ ||
        symbol ~ /^(__GI_)?(__libc_)?(__)?(chmod|fchmod|fchmodat|chown|fchown|fchownat|truncate|ftruncate|mkdir|mkdirat|unlink|unlinkat|rename|renameat|renameat2|symlink|symlinkat|link|linkat|dup|dup2|dup3|malloc|calloc|realloc|free)(64)?$/) {
      fail("unexpected content, mutation, pathname fallback or allocation operation: " symbol)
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
  -c "$root/test/native/toolchain_project_files_harness.c" \
  -o "$output/toolchain_project_files_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all -Wl,--no-undefined \
  "$library_object" "$output/toolchain_project_files_harness.o" \
  -o "$output/toolchain_project_files_harness"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
export PYTHONDONTWRITEBYTECODE=1
# Mandatory bounded sudo provisions only owner/search-only fixtures within the
# explicit output subtree; the harness always runs as the actual non-root user.
timeout --signal=TERM --kill-after=5s 300s \
  python3 -B -X faulthandler "$root/test/native/test_toolchain_project_files.py" \
  "$output/toolchain_project_files_harness" "$output"
