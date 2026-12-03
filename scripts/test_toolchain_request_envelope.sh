#!/usr/bin/env bash
# GitHub-hosted Linux x86_64/non-root only; not a driver or Android runtime gate.
set -euo pipefail

if [[ "$#" != 1 || -z "$1" ]]; then
  echo "Usage: bash scripts/test_toolchain_request_envelope.sh OUTPUT_DIR" >&2
  exit 2
fi
if [[ "${GITHUB_ACTIONS:-}" != true || "${RUNNER_ENVIRONMENT:-}" != github-hosted ||
      "$(uname -s)" != Linux || "$(uname -m)" != x86_64 || "$(id -u)" == 0 ]]; then
  echo "The envelope gate requires an actual GitHub-hosted Linux x86_64 non-root user." >&2
  exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
compiler="${CC:-cc}"
# CC is one executable, including paths containing spaces. Never eval/split it.
timeout --signal=TERM --kill-after=5s 10s mkdir -p -- "$1"
output="$(cd -- "$1" && pwd)"
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -Wmissing-prototypes -O1 -g -fno-omit-frame-pointer
  -fsanitize=address,undefined -fno-sanitize-recover=all
  -I "$root/native/toolchain/json" -I "$root/native/toolchain/files"
  -I "$root/native/toolchain/request")

# Prove the executed compiler target is real x86_64, not an argv/environment
# test identity. No builtin override, EXPECTED_ABI or selector reaches a TU.
macros="$output/native-target-builtins.txt"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -dM -E -x c /dev/null > "$macros"
timeout --signal=TERM --kill-after=5s 10s awk '
  $1 == "#define" && $2 == "__x86_64__" && $3 == "1" { x64 = 1 }
  $1 == "#define" && $2 == "__aarch64__" { arm64 = 1 }
  $1 == "#define" && $2 == "__linux__" && $3 == "1" { linux_target = 1 }
  END {
    if (!x64 || arm64 || !linux_target) {
      print "envelope harness compiler is not actual Linux x86_64" > "/dev/stderr"
      exit 1
    }
  }
' "$macros"

# Compile the unchanged real reader/parser/checker separately. In particular,
# the envelope object has no test preinclude, remap or target override.
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/native/toolchain/json/qfli_json.c" \
  -o "$output/qfli_json.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/native/toolchain/files/qfli_request_files.c" \
  -o "$output/qfli_request_files.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/native/toolchain/request/qfli_request_envelope.c" \
  -o "$output/qfli_request_envelope.o"

# A narrow allowlist complements runtime allocation guards: no direct IO,
# allocator, environment or alternate parser/selector imports in the checker.
# Retain sanitizer runtime references; nm failure is distinct from audit failure.
symbols="$output/envelope-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s nm -u "$output/qfli_request_envelope.o" > "$symbols"; then
  timeout --signal=TERM --kill-after=5s 10s awk '
    function fail(message) {
      print "envelope symbol audit: " message > "/dev/stderr"
      failed = 1
      exit 1
    }
    {
      if (NR > 256 || length($0) > 4096) fail("unbounded nm output")
      if (NF == 0) next
      if ($1 == "U") symbol = $2
      else if (NF >= 2 && $(NF - 1) == "U") symbol = $NF
      else fail("unrecognized nm output: " $0)
      sub(/@.*/, "", symbol)
      if (symbol == "qfli_json_token_count") count_seen = 1
      else if (symbol == "qfli_json_token_at") token_seen = 1
      else if (symbol == "memcmp" || symbol == "bcmp" || symbol == "memcpy" ||
               symbol == "memmove" || symbol == "memset") { }
      else if (symbol == "__stack_chk_fail" || symbol == "__stack_chk_guard" ||
               symbol == "_GLOBAL_OFFSET_TABLE_") { }
      else if (symbol ~ /^__asan_/ || symbol ~ /^__ubsan_/) { }
      else fail("unexpected checker dependency: " symbol)
    }
    END {
      if (failed) exit 1
      if (!count_seen || !token_seen) {
        print "envelope symbol audit: missing real parser token accessor" > "/dev/stderr"
        exit 1
      }
    }
  ' "$symbols"
else
  status=$?
  printf 'Envelope nm failed with exit %s before dependency validation\n' "$status" >&2
  exit "$status"
fi

timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/test/native/toolchain_request_envelope_harness.c" \
  -o "$output/toolchain_request_envelope_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
  -Wl,--wrap=aligned_alloc \
  "$output/qfli_json.o" "$output/qfli_request_files.o" \
  "$output/qfli_request_envelope.o" "$output/toolchain_request_envelope_harness.o" \
  -o "$output/toolchain_request_envelope_harness"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
# The shell and Python impose suite deadlines; every child also has a deadline.
# Fixtures stay below this explicit output path, including any spaces in it.
timeout --signal=TERM --kill-after=5s 200s \
  python3 -B -X faulthandler "$root/test/native/test_toolchain_request_envelope.py" \
  "$output/toolchain_request_envelope_harness" "$output"
