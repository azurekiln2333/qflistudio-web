#!/usr/bin/env bash
# Hosted Linux x86_64 runtime only. Root owns actual-target Android probes.
set -euo pipefail

if [[ "$#" != 1 || -z "$1" ]]; then
  echo "Usage: bash scripts/test_toolchain_request_values.sh OUTPUT_DIR" >&2
  exit 2
fi
if [[ "${GITHUB_ACTIONS:-}" != true || "${RUNNER_ENVIRONMENT:-}" != github-hosted ||
      "$(uname -s)" != Linux || "$(uname -m)" != x86_64 || "$(id -u)" == 0 ]]; then
  echo "The values gate requires an actual GitHub-hosted Linux x86_64 non-root user." >&2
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
  -I "$root/native/toolchain/json" -I "$root/native/toolchain/files"
  -I "$root/native/toolchain/request")

# Compiler builtins and the harness's conditional branch must agree. Never
# inject __ANDROID__, an architecture macro or any test ABI/limit selector.
macros="$output/values-native-target-builtins.txt"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -dM -E -x c /dev/null > "$macros"
timeout --signal=TERM --kill-after=5s 10s awk '
  $1 == "#define" && $2 == "__x86_64__" && $3 == "1" { x64 = 1 }
  $1 == "#define" && $2 == "__aarch64__" { arm64 = 1 }
  $1 == "#define" && $2 == "__ANDROID__" { android = 1 }
  $1 == "#define" && $2 == "__linux__" && $3 == "1" { linux_target = 1 }
  END {
    if (!x64 || arm64 || android || !linux_target) {
      print "values runtime compiler is not actual Linux x86_64" > "/dev/stderr"
      exit 1
    }
  }
' "$macros"

# Compile unchanged real objects independently. No hooks, allocator remaps,
# forced header, test target override or effective-limit API reaches them.
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/native/toolchain/json/qfli_json.c" \
  -o "$output/qfli_json.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/native/toolchain/files/qfli_request_files.c" \
  -o "$output/qfli_request_files.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/native/toolchain/request/qfli_request_envelope.c" \
  -o "$output/qfli_request_envelope.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/native/toolchain/request/qfli_request_values.c" \
  -o "$output/qfli_request_values.o"

# Audit the value OBJECT, not the executable (whose harness legitimately does
# IO/allocation). This rejects envelope/parser calls, filesystem/environment,
# floating conversions, allocators, diagnostics, exits and policy lookups.
# nm timeout/failure is distinct from a successful nm followed by audit failure.
symbols="$output/values-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s \
    "$symbol_tool" -u "$output/qfli_request_values.o" > "$symbols"; then
  timeout --signal=TERM --kill-after=5s 10s awk '
    function fail(message) {
      print "values symbol audit: " message > "/dev/stderr"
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
      if (symbol == "qfli_json_token_count") count_seen = 1
      else if (symbol == "qfli_json_token_at") token_seen = 1
      else if (symbol == "memcmp" || symbol == "bcmp" || symbol == "memchr" ||
               symbol == "memcpy" || symbol == "memmove" || symbol == "memset") { }
      else if (symbol == "__stack_chk_fail" || symbol == "__stack_chk_guard" ||
               symbol == "_GLOBAL_OFFSET_TABLE_") { }
      else if (symbol ~ /^__asan_/ || symbol ~ /^__ubsan_/) { }
      else fail("unexpected value dependency: " symbol)
    }
    END {
      if (failed) exit 1
      if (!count_seen || !token_seen) {
        print "values symbol audit: missing real parser token accessor" > "/dev/stderr"
        exit 1
      }
      print "values symbol audit: real token accessors and narrow memory/runtime imports only"
    }
  ' "$symbols"
else
  status=$?
  printf 'Values nm failed with exit %s before dependency validation\n' "$status" >&2
  exit "$status"
fi

timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/test/native/toolchain_request_values_harness.c" \
  -o "$output/toolchain_request_values_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
  -Wl,--wrap=aligned_alloc \
  "$output/qfli_json.o" "$output/qfli_request_files.o" \
  "$output/qfli_request_envelope.o" "$output/qfli_request_values.o" \
  "$output/toolchain_request_values_harness.o" \
  -o "$output/toolchain_request_values_harness"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
# Suite and individual children have deadlines. All real-file fixtures stay in
# this explicit output directory, including when it contains spaces.
timeout --signal=TERM --kill-after=5s 200s \
  python3 -B -X faulthandler "$root/test/native/test_toolchain_request_values.py" \
  "$output/toolchain_request_values_harness" "$output"
