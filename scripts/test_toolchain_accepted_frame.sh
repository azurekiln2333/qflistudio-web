#!/usr/bin/env bash
# Hosted Linux byte-encoder gate. Android uses this harness's narrow NDK branch.
set -euo pipefail

if [[ "$#" != 1 || -z "$1" ]]; then
  echo "Usage: bash scripts/test_toolchain_accepted_frame.sh OUTPUT_DIR" >&2
  exit 2
fi
if [[ "${GITHUB_ACTIONS:-}" != true || "${RUNNER_ENVIRONMENT:-}" != github-hosted ||
      "$(uname -s)" != Linux || "$(uname -m)" != x86_64 || "$(id -u)" == 0 ]]; then
  echo "The accepted-frame gate requires GitHub-hosted Linux x86_64 and a non-root user." >&2
  exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
compiler="${CC:-cc}"
symbol_tool="${NM:-nm}"
# CC/NM each name one executable, including a path containing spaces. No eval.
timeout --signal=TERM --kill-after=5s 10s mkdir -p -- "$1"
output="$(cd -- "$1" && pwd)"
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -Wmissing-prototypes -O1 -g -fno-omit-frame-pointer
  -fsanitize=address,undefined -fno-sanitize-recover=all
  -I "$root/native/toolchain/json" -I "$root/native/toolchain/request"
  -I "$root/native/toolchain/events")

# No target, ABI or limit override reaches any translation unit.
macros="$output/accepted-frame-native-target-builtins.txt"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -dM -E -x c /dev/null > "$macros"
timeout --signal=TERM --kill-after=5s 10s awk '
  $1 == "#define" && $2 == "__x86_64__" && $3 == "1" { x64 = 1 }
  $1 == "#define" && $2 == "__aarch64__" { arm64 = 1 }
  $1 == "#define" && $2 == "__ANDROID__" { android = 1 }
  $1 == "#define" && $2 == "__linux__" && $3 == "1" { linux_target = 1 }
  END {
    if (!x64 || arm64 || android || !linux_target) {
      print "accepted-frame runtime compiler is not actual Linux x86_64" > "/dev/stderr"
      exit 1
    }
  }
' "$macros"

# Compile all actual objects independently, with no production hooks/remaps.
for source in native/toolchain/json/qfli_json.c \
    native/toolchain/request/qfli_request_envelope.c \
    native/toolchain/events/qfli_accepted_frame.c; do
  name="${source##*/}"
  timeout --signal=TERM --kill-after=5s 60s \
    "$compiler" "${flags[@]}" -c "$root/$source" -o "$output/${name%.c}.o"
done

# Audit only the encoder OBJECT. The harness legitimately imports IO and
# allocation. Require the real checker, permit memory/compiler/sanitizer
# support, and reject parser, allocation, IO, environment and policy imports.
symbols="$output/accepted-frame-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s \
    "$symbol_tool" -u "$output/qfli_accepted_frame.o" > "$symbols"; then
  timeout --signal=TERM --kill-after=5s 10s awk '
    function fail(message) {
      print "accepted-frame symbol audit: " message > "/dev/stderr"
      failed = 1
      exit 1
    }
    {
      if (NR > 256 || length($0) > 4096) fail("unbounded nm output")
      if (NF == 0) next
      if (NF == 2 && $1 == "U") symbol = $2
      else if (NF >= 2 && $(NF - 1) == "U") symbol = $NF
      else fail("unrecognized nm output: " $0)
      sub(/@.*/, "", symbol)
      if (symbol == "qfli_request_envelope_check") checker_seen = 1
      else if (symbol == "memcmp" || symbol == "bcmp" || symbol == "memchr" ||
               symbol == "memcpy" || symbol == "memmove" || symbol == "memset") { }
      else if (symbol == "__stack_chk_fail" || symbol == "__stack_chk_guard" ||
               symbol == "_GLOBAL_OFFSET_TABLE_") { }
      else if (symbol ~ /^__asan_/ || symbol ~ /^__ubsan_/) { }
      else fail("unexpected encoder dependency: " symbol)
    }
    END {
      if (failed) exit 1
      if (!checker_seen) {
        print "accepted-frame symbol audit: missing real envelope checker" > "/dev/stderr"
        exit 1
      }
      print "accepted-frame symbol audit: real envelope and narrow memory/runtime imports only"
    }
  ' "$symbols"
else
  status=$?
  printf 'Accepted-frame nm failed with exit %s before dependency validation\n' "$status" >&2
  exit "$status"
fi

timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/test/native/toolchain_accepted_frame_harness.c" \
  -o "$output/toolchain_accepted_frame_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
  -Wl,--wrap=aligned_alloc \
  "$output/qfli_json.o" "$output/qfli_request_envelope.o" \
  "$output/qfli_accepted_frame.o" "$output/toolchain_accepted_frame_harness.o" \
  -o "$output/toolchain_accepted_frame_harness"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
# Bound the suite and every child. Keep all hosted outputs in the explicit path.
timeout --signal=TERM --kill-after=5s 140s \
  python3 -B -X faulthandler "$root/test/native/test_toolchain_accepted_frame.py" \
  "$output/toolchain_accepted_frame_harness"
