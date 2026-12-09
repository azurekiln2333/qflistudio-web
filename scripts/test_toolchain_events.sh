#!/usr/bin/env bash
# Hosted-only gate for the serialized toolchain event writer.
#   bash scripts/test_toolchain_events.sh OUTPUT_DIR             # Linux suite
#   bash scripts/test_toolchain_events.sh OUTPUT_DIR --android ABI  # link only
# The Android form compiles and links; it never executes the probe.
set -euo pipefail

if [[ ( "$#" != 1 && "$#" != 3 ) || -z "${1:-}" ]]; then
  echo "Usage: bash scripts/test_toolchain_events.sh OUTPUT_DIR [--android ABI]" >&2
  exit 2
fi
if [[ "${GITHUB_ACTIONS:-}" != true || "${RUNNER_ENVIRONMENT:-}" != github-hosted ||
      "$(uname -s)" != Linux || "$(uname -m)" != x86_64 || "$(id -u)" == 0 ]]; then
  echo "The toolchain-events gate requires GitHub-hosted Linux x86_64 and a non-root user." >&2
  exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mode=linux
abi=x86_64
if [[ "$#" == 3 ]]; then
  if [[ "$2" != --android ]]; then
    echo "Expected --android ABI after OUTPUT_DIR." >&2
    exit 2
  fi
  mode=android
  abi="$3"
  case "$abi" in
    arm64-v8a) triple=aarch64-linux-android ;;
    x86_64) triple=x86_64-linux-android ;;
    *) echo "The toolchain-events Android probe supports arm64-v8a/x86_64 only; CI skips v7." >&2; exit 2 ;;
  esac
fi

timeout --signal=TERM --kill-after=5s 10s mkdir -p -- "$1"
output="$(cd -- "$1" && pwd)"

# Sources the writer actually calls. The Android probe additionally needs the
# constructors and sink it links through the writer.
sources=(native/toolchain/json/qfli_json.c
  native/toolchain/request/qfli_request_envelope.c
  native/toolchain/events/qfli_accepted_frame.c
  native/toolchain/events/qfli_terminal_frame.c
  native/toolchain/events/qfli_frame_sink.c
  native/toolchain/events/qfli_toolchain_events.c)
inputs=(native/toolchain/events/qfli_toolchain_events.h
  native/toolchain/events/qfli_toolchain_events.c
  native/toolchain/events/qfli_frame_sink.h
  native/toolchain/events/qfli_accepted_frame.h
  native/toolchain/events/qfli_terminal_frame.h
  native/toolchain/request/qfli_request_envelope.h
  native/toolchain/json/qfli_json.h
  test/native/toolchain_events_writer.c
  test/native/toolchain_events_probe.c
  scripts/test_toolchain_events.sh)
# Keep the strictness of the other toolchain gates; no extra flags that could
# fail this slice for reasons unrelated to the writer.
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -Wmissing-prototypes -O1
  -I "$root/native/toolchain/json" -I "$root/native/toolchain/request"
  -I "$root/native/toolchain/events")

if [[ "$mode" == android ]]; then
  if [[ "${ANDROID_NDK_VERSION:-}" != 27.0.12077973 || -z "${QFLI_ANDROID_NDK:-}" ]]; then
    echo "The toolchain-events Android probe requires NDK 27.0.12077973 from QFLI_ANDROID_NDK." >&2
    exit 2
  fi
  timeout --signal=TERM --kill-after=5s 10s \
    grep -Eq '^Pkg\.Revision[[:space:]]*=[[:space:]]*27\.0\.12077973[[:space:]]*$' \
    "$QFLI_ANDROID_NDK/source.properties"
  toolchain="$QFLI_ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64"
  compiler="$toolchain/bin/clang"
  target=(--target="${triple}24" --sysroot="$toolchain/sysroot")
  flags+=(-fPIE)
  (
    set -euo pipefail
    set -x
    printf 'Toolchain-events compile/link only: ABI=%s NDK=%s API=24\n' \
      "$abi" "$ANDROID_NDK_VERSION"
    timeout --signal=TERM --kill-after=5s 10s "$compiler" --version
    timeout --signal=TERM --kill-after=5s 30s \
      "$compiler" "${target[@]}" -dM -E -x c /dev/null > "$output/target-macros.txt"
    objects=()
    for source in "${sources[@]}"; do
      name="${source##*/}"
      object="$output/${name%.c}.o"
      timeout --signal=TERM --kill-after=5s 60s \
        "$compiler" "${target[@]}" "${flags[@]}" -c "$root/$source" -o "$object"
      objects+=("$object")
    done
    timeout --signal=TERM --kill-after=5s 60s \
      "$compiler" "${target[@]}" "${flags[@]}" -c \
      "$root/test/native/toolchain_events_probe.c" -o "$output/toolchain_events_probe.o"
    timeout --signal=TERM --kill-after=5s 30s \
      "$compiler" "${target[@]}" -fPIE -pie -Wl,--no-undefined \
      -Wl,-z,max-page-size=16384 "${objects[@]}" "$output/toolchain_events_probe.o" \
      -o "$output/toolchain-events-link-check"
    timeout --signal=TERM --kill-after=5s 80s \
      python3 -B - "$output" "$abi" "$toolchain/bin/llvm-readelf" <<'PY'
from pathlib import Path
import re
import subprocess
import sys

output, abi, readelf = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
expected, excluded, machine = {
    "arm64-v8a": ("__aarch64__", "__x86_64__", "AArch64"),
    "x86_64": ("__x86_64__", "__aarch64__", "Advanced Micro Devices X86-64"),
}[abi]
macros = (output / "target-macros.txt").read_text(encoding="utf-8")
for required in ("__ANDROID__", expected):
    if not re.search(r"^#define " + required + r" 1$", macros, re.MULTILINE):
        raise RuntimeError("Missing actual Android target builtin")
    print(f"Verified actual compiler builtin: {required}=1", flush=True)
if re.search(r"^#define " + excluded + r"\b", macros, re.MULTILINE):
    raise RuntimeError("Ambiguous compiler target")
api = re.search(r"^#define __ANDROID_API__ (\S+)$", macros, re.MULTILINE)
minimum = re.search(r"^#define __ANDROID_MIN_SDK_VERSION__ (\d+)$", macros,
                    re.MULTILINE)
if (not api or (api.group(1) != "24" and
        not (api.group(1) == "__ANDROID_MIN_SDK_VERSION__" and
             minimum and minimum.group(1) == "24"))
        or (minimum and minimum.group(1) != "24")):
    raise RuntimeError("Expected actual Android API24 target builtin")
for name in ("qfli_toolchain_events.o", "qfli_frame_sink.o",
             "qfli_terminal_frame.o", "qfli_accepted_frame.o",
             "toolchain_events_probe.o", "toolchain-events-link-check"):
    header = subprocess.check_output([readelf, "-hW", str(output / name)],
                                     text=True, timeout=10)
    print(f"=== {name} ===\n{header}", flush=True)
    actual_class = re.search(r"^\s*Class:\s*(\S+)", header, re.MULTILINE)
    actual_machine = re.search(r"^\s*Machine:\s*(.+)$", header, re.MULTILINE)
    kind = re.search(r"^\s*Type:\s*(\S+)", header, re.MULTILINE)
    if (not actual_class or actual_class.group(1) != "ELF64" or
            not actual_machine or actual_machine.group(1).strip() != machine):
        raise RuntimeError("Wrong toolchain-events probe ELF class or machine")
    if name == "toolchain-events-link-check":
        entry = re.search(r"Entry point address:\s*(0x[0-9a-fA-F]+)", header)
        if (not kind or kind.group(1) != "DYN" or not entry or
                int(entry.group(1), 16) == 0):
            raise RuntimeError("Expected linked PIE with a nonzero entry point")
    elif not kind or kind.group(1) != "REL":
        raise RuntimeError("Expected relocatable production/probe object")
print(f"PASS: {abi} toolchain-events compile/link only; no Android execution",
      flush=True)
PY
    absolute_inputs=()
    for source in "${inputs[@]}"; do absolute_inputs+=("$root/$source"); done
    timeout --signal=TERM --kill-after=5s 10s \
      sha256sum -- "${absolute_inputs[@]}" "${objects[@]}" \
      "$output/toolchain_events_probe.o" "$output/toolchain-events-link-check"
  )
  exit 0
fi

compiler="${CC:-cc}"
symbol_tool="${NM:-nm}"
flags+=(-g -fno-omit-frame-pointer
  -fsanitize=address,undefined -fno-sanitize-recover=all)
macros="$output/toolchain-events-native-target-builtins.txt"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -dM -E -x c /dev/null > "$macros"
timeout --signal=TERM --kill-after=5s 10s awk '
  $1 == "#define" && $2 == "__x86_64__" && $3 == "1" { x64 = 1 }
  $1 == "#define" && $2 == "__aarch64__" { arm64 = 1 }
  $1 == "#define" && $2 == "__ANDROID__" { android = 1 }
  $1 == "#define" && $2 == "__linux__" && $3 == "1" { linux_target = 1 }
  END {
    if (!x64 || arm64 || android || !linux_target) {
      print "toolchain-events runtime compiler is not actual Linux x86_64" > "/dev/stderr"
      exit 1
    }
  }
' "$macros"

absolute_inputs=()
for source in "${inputs[@]}"; do absolute_inputs+=("$root/$source"); done
printf 'Toolchain-events test inputs (source hashes, not hosted acceptance):\n'
timeout --signal=TERM --kill-after=5s 10s sha256sum -- "${absolute_inputs[@]}"

objects=()
for source in "${sources[@]}"; do
  name="${source##*/}"
  object="$output/${name%.c}.o"
  timeout --signal=TERM --kill-after=5s 60s \
    "$compiler" "${flags[@]}" -c "$root/$source" -o "$object"
  objects+=("$object")
done

# Audit the production writer object: only the real envelope checker, both real
# constructors and the real sink may stay undefined, plus narrow libc support.
symbols="$output/toolchain-events-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s \
    "$symbol_tool" -u "$output/qfli_toolchain_events.o" > "$symbols"; then
  timeout --signal=TERM --kill-after=5s 10s awk '
    function fail(message) {
      print "toolchain-events symbol audit: " message > "/dev/stderr"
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
      if (symbol == "qfli_request_envelope_check") envelope_seen = 1
      else if (symbol == "qfli_accepted_frame_encode") accepted_seen = 1
      else if (symbol == "qfli_terminal_frame_done") done_seen = 1
      else if (symbol == "qfli_terminal_frame_error") error_seen = 1
      else if (symbol == "qfli_frame_sink_write") sink_seen = 1
      else if (symbol == "memcpy" || symbol == "memcmp" || symbol == "memset" ||
               symbol == "memchr" || symbol == "bcmp") { }
      else if (symbol == "__stack_chk_fail" || symbol == "__stack_chk_guard" ||
               symbol == "_GLOBAL_OFFSET_TABLE_") { }
      else if (symbol ~ /^__asan_/ || symbol ~ /^__ubsan_/) { }
      else fail("unexpected writer dependency or bypass: " symbol)
    }
    END {
      if (failed) exit 1
      if (!envelope_seen || !accepted_seen || !done_seen || !error_seen ||
          !sink_seen) {
        print "toolchain-events symbol audit: missing real composition dependency" > "/dev/stderr"
        exit 1
      }
      print "PASS: writer references the real envelope, constructors and sink only"
    }
  ' "$symbols"
else
  status=$?
  printf 'Toolchain-events nm failed with exit %s before dependency validation\n' \
    "$status" >&2
  exit "$status"
fi

# The harness must not import a second writer, and must not bypass the sink.
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/test/native/toolchain_events_writer.c" \
  -o "$output/toolchain_events_writer.o"
harness_symbols="$output/toolchain-events-harness-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s \
    "$symbol_tool" -u "$output/toolchain_events_writer.o" > "$harness_symbols"; then
  timeout --signal=TERM --kill-after=5s 10s awk '
    function fail(message) {
      print "toolchain-events harness audit: " message > "/dev/stderr"
      failed = 1
      exit 1
    }
    {
      if (NR > 512 || length($0) > 4096) fail("unbounded nm output")
      if (NF == 0) next
      symbol = (NF == 2 && $1 == "U") ? $2 : $NF
      sub(/@.*/, "", symbol)
      # The harness drives the writer API, the two unchanged constructors and
      # the parser/envelope it needs to build fixtures. Nothing else.
      if (symbol == "qfli_toolchain_events_init" ||
          symbol == "qfli_toolchain_events_write_accepted" ||
          symbol == "qfli_toolchain_events_write_done" ||
          symbol == "qfli_toolchain_events_write_error" ||
          symbol == "qfli_toolchain_events_release" ||
          symbol == "qfli_accepted_frame_encode" ||
          symbol == "qfli_terminal_frame_done" ||
          symbol == "qfli_terminal_frame_error" ||
          symbol == "qfli_json_parse" ||
          symbol == "qfli_json_free" ||
          symbol == "qfli_request_envelope_check") next
      # Setup needs exactly this one sink call to build a real borrowed sink.
      # Any other sink symbol would let the harness bypass the writer and make
      # an ordering or poison defect pass unnoticed.
      if (symbol == "qfli_frame_sink_init") sink_init_seen = 1
      else if (symbol ~ /^qfli_frame_sink_/) fail("harness bypasses the writer: " symbol)
      # Any other qfli_ symbol is either a bypass or an unintended dependency.
      else if (symbol ~ /^qfli_/) fail("unexpected project import: " symbol)
    }
    END {
      if (failed) exit 1
      if (!sink_init_seen) {
        print "toolchain-events harness audit: fixture setup never initialised a sink" > "/dev/stderr"
        exit 1
      }
      print "PASS: harness drives the writer API, constructors and sink setup only"
    }
  ' "$harness_symbols"
else
  status=$?
  printf 'Toolchain-events harness nm failed with exit %s\n' "$status" >&2
  exit "$status"
fi

# Link-only allocation guards prove the writer allocates nothing.
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Wl,--no-undefined -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc \
  -Wl,--wrap=free -Wl,--wrap=aligned_alloc "${objects[@]}" \
  "$output/toolchain_events_writer.o" -o "$output/toolchain_events_writer"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
timeout --signal=TERM --kill-after=5s 180s \
  python3 -B -X faulthandler - "$output" <<'PY'
from pathlib import Path
import subprocess
import sys

output = Path(sys.argv[1])
name = "toolchain_events_writer"
expected = b"PASS qfli_toolchain_events\n"
stdout_path, stderr_path = output / f"{name}.stdout", output / f"{name}.stderr"
with stdout_path.open("wb") as stdout, stderr_path.open("wb") as stderr:
    result = subprocess.run([str(output / name)], stdin=subprocess.DEVNULL,
                            stdout=stdout, stderr=stderr, timeout=120)
if stdout_path.stat().st_size > 65536 or stderr_path.stat().st_size > 65536:
    raise RuntimeError(f"{name} exceeded the bounded output contract")
actual, errors = stdout_path.read_bytes(), stderr_path.read_bytes()
if result.returncode != 0 or errors or actual != expected:
    sys.stdout.buffer.write(actual)
    sys.stderr.buffer.write(errors)
    raise RuntimeError(f"{name} failed: exit={result.returncode}; "
                       f"expected {expected!r} and empty stderr")
sys.stdout.buffer.write(actual)
sys.stdout.buffer.flush()
print("PASS: Linux writer ordering, session binding, terminal single-shot, "
      "retryable argument rejection, decoded-text ceiling, expired-deadline "
      "and partial-prefix poison with no later writes.", flush=True)
PY
