#!/usr/bin/env bash
# Hosted pipe-transport gate; OUTPUT_DIR --android ABI is compile/link only.
set -euo pipefail

if [[ ( "$#" != 1 && "$#" != 3 ) || -z "${1:-}" ]]; then
  echo "Usage: bash scripts/test_toolchain_frame_sink.sh OUTPUT_DIR [--android ABI]" >&2
  exit 2
fi
if [[ "${GITHUB_ACTIONS:-}" != true || "${RUNNER_ENVIRONMENT:-}" != github-hosted ||
      "$(uname -s)" != Linux || "$(uname -m)" != x86_64 || "$(id -u)" == 0 ]]; then
  echo "The frame-sink gate requires GitHub-hosted Linux x86_64 and a non-root user." >&2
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
    *) echo "The frame-sink Android probe supports arm64-v8a/x86_64 only; CI skips v7." >&2; exit 2 ;;
  esac
fi

timeout --signal=TERM --kill-after=5s 10s mkdir -p -- "$1"
output="$(cd -- "$1" && pwd)"
flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -Wstrict-prototypes
  -Wmissing-prototypes -O1
  -I "$root/native/toolchain/json" -I "$root/native/toolchain/request"
  -I "$root/native/toolchain/events")
inputs=(native/toolchain/events/qfli_frame_sink.h native/toolchain/events/qfli_frame_sink.c
  test/native/toolchain_frame_sink_harness.c scripts/test_toolchain_frame_sink.sh)

if [[ "$mode" == android ]]; then
  if [[ "${ANDROID_NDK_VERSION:-}" != 27.0.12077973 || -z "${QFLI_ANDROID_NDK:-}" ]]; then
    echo "The frame-sink Android probe requires NDK 27.0.12077973 from QFLI_ANDROID_NDK." >&2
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
    printf 'Frame-sink compile/link only: ABI=%s NDK=%s API=24\n' "$abi" "$ANDROID_NDK_VERSION"
    timeout --signal=TERM --kill-after=5s 10s "$compiler" --version
    timeout --signal=TERM --kill-after=5s 30s \
      "$compiler" "${target[@]}" -dM -E -x c /dev/null > "$output/target-macros.txt"
    objects=()
    for source in native/toolchain/events/qfli_frame_sink.c test/native/toolchain_frame_sink_harness.c; do
      name="${source##*/}"
      object="$output/${name%.c}.o"
      timeout --signal=TERM --kill-after=5s 60s \
        "$compiler" "${target[@]}" "${flags[@]}" -c "$root/$source" -o "$object"
      objects+=("$object")
    done
    timeout --signal=TERM --kill-after=5s 30s \
      "$compiler" "${target[@]}" -fPIE -pie -Wl,--no-undefined \
      -Wl,-z,max-page-size=16384 "${objects[@]}" -o "$output/frame-sink-link-check"
    timeout --signal=TERM --kill-after=5s 40s \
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
minimum = re.search(r"^#define __ANDROID_MIN_SDK_VERSION__ (\d+)$", macros, re.MULTILINE)
if (not api or (api.group(1) != "24" and
        not (api.group(1) == "__ANDROID_MIN_SDK_VERSION__" and minimum and minimum.group(1) == "24"))
        or (minimum and minimum.group(1) != "24")):
    raise RuntimeError("Expected actual Android API24 target builtin")
for name in ("qfli_frame_sink.o", "toolchain_frame_sink_harness.o", "frame-sink-link-check"):
    header = subprocess.check_output([readelf, "-hW", str(output / name)],
                                     text=True, timeout=10)
    print(f"=== {name} ===\n{header}", flush=True)
    actual_class = re.search(r"^\s*Class:\s*(\S+)", header, re.MULTILINE)
    actual_machine = re.search(r"^\s*Machine:\s*(.+)$", header, re.MULTILINE)
    kind = re.search(r"^\s*Type:\s*(\S+)", header, re.MULTILINE)
    if (not actual_class or actual_class.group(1) != "ELF64" or not actual_machine or
            actual_machine.group(1).strip() != machine):
        raise RuntimeError("Wrong frame-sink probe ELF class or machine")
    if name == "frame-sink-link-check":
        entry = re.search(r"Entry point address:\s*(0x[0-9a-fA-F]+)", header)
        if not kind or kind.group(1) != "DYN" or not entry or int(entry.group(1), 16) == 0:
            raise RuntimeError("Expected linked PIE with a nonzero entry point")
    elif not kind or kind.group(1) != "REL":
        raise RuntimeError("Expected relocatable production/harness object")
print(f"PASS: {abi} frame-sink compile/link only; no Android execution", flush=True)
PY
    absolute_inputs=()
    for source in "${inputs[@]}"; do absolute_inputs+=("$root/$source"); done
    timeout --signal=TERM --kill-after=5s 10s \
      sha256sum -- "${absolute_inputs[@]}" "${objects[@]}" "$output/frame-sink-link-check"
  )
  exit 0
fi

compiler="${CC:-cc}"
symbol_tool="${NM:-nm}"
# CC/NM each name one executable. Test remaps apply to only the sink test object.
flags+=(-g -D_FORTIFY_SOURCE=3 -fno-omit-frame-pointer
  -fsanitize=address,undefined -fno-sanitize-recover=all)
macros="$output/frame-sink-native-target-builtins.txt"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -dM -E -x c /dev/null > "$macros"
timeout --signal=TERM --kill-after=5s 10s awk '
  $1 == "#define" && $2 == "__x86_64__" && $3 == "1" { x64 = 1 }
  $1 == "#define" && $2 == "__aarch64__" { arm64 = 1 }
  $1 == "#define" && $2 == "__ANDROID__" { android = 1 }
  $1 == "#define" && $2 == "__linux__" && $3 == "1" { linux_target = 1 }
  END {
    if (!x64 || arm64 || android || !linux_target) {
      print "frame-sink runtime compiler is not actual Linux x86_64" > "/dev/stderr"
      exit 1
    }
  }
' "$macros"

inputs+=(test/native/toolchain_frame_sink_interpose.h test/native/toolchain_frame_sink_composition.c
  native/toolchain/json/qfli_json.h native/toolchain/json/qfli_json.c
  native/toolchain/request/qfli_request_envelope.h native/toolchain/request/qfli_request_envelope.c
  native/toolchain/events/qfli_accepted_frame.h native/toolchain/events/qfli_accepted_frame.c
  native/toolchain/events/qfli_terminal_frame.h native/toolchain/events/qfli_terminal_frame.c)
absolute_inputs=()
for source in "${inputs[@]}"; do absolute_inputs+=("$root/$source"); done
printf 'Frame-sink test inputs (source hashes, not hosted acceptance):\n'
timeout --signal=TERM --kill-after=5s 10s sha256sum -- "${absolute_inputs[@]}"

library_object="$output/qfli_frame_sink_test.o"
timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -include "$root/test/native/toolchain_frame_sink_interpose.h" \
  -c "$root/native/toolchain/events/qfli_frame_sink.c" -o "$library_object"

# An allowlist rejects raw, redirected and fortified aliases of all six calls.
# Audit this OBJECT before linking; the harness deliberately imports real libc.
symbols="$output/frame-sink-undefined-symbols.txt"
if timeout --signal=TERM --kill-after=5s 60s "$symbol_tool" -u "$library_object" > "$symbols"; then
  timeout --signal=TERM --kill-after=5s 10s awk '
    function fail(message) {
      print "frame-sink symbol audit: " message > "/dev/stderr"
      failed = 1
      exit 1
    }
    BEGIN {
      required["qfli_test_fstat"] = 1
      required["qfli_test_fcntl"] = 1
      required["qfli_test_sigaction"] = 1
      required["qfli_test_clock_gettime"] = 1
      required["qfli_test_write"] = 1
      required["qfli_test_poll"] = 1
    }
    {
      if (NR > 256 || length($0) > 4096) fail("unbounded nm output")
      if (NF == 0) next
      if (NF == 2 && $1 == "U") symbol = $2
      else if (NF == 2 && $2 == "U") symbol = $1
      else if (NF >= 2 && $(NF - 1) == "U") symbol = $NF
      else fail("unrecognized nm output: " $0)
      sub(/@.*/, "", symbol)
      if (symbol in required) {
        seen[symbol] = 1
        print "  " symbol
      } else if (symbol == "__errno_location" || symbol == "memcmp" || symbol == "bcmp" ||
                 symbol == "memchr" || symbol == "memcpy" || symbol == "memmove" ||
                 symbol == "memset" || symbol == "__stack_chk_fail" ||
                 symbol == "__stack_chk_guard" || symbol == "_GLOBAL_OFFSET_TABLE_") { }
      else if (symbol ~ /^__asan_/ || symbol ~ /^__ubsan_/) { }
      else fail("unexpected import or libc wrapper bypass: " symbol)
    }
    END {
      if (failed) exit 1
      for (symbol in required) {
        if (!(symbol in seen)) {
          print "frame-sink symbol audit: missing wrapper " symbol > "/dev/stderr"
          failed = 1
        }
      }
      if (failed) exit 1
      print "PASS: frame-sink test object references all six wrappers with no libc bypass"
    }
  ' "$symbols"
else
  status=$?
  printf 'Frame-sink nm failed with exit %s before dependency validation\n' "$status" >&2
  exit "$status"
fi

timeout --signal=TERM --kill-after=5s 60s \
  "$compiler" "${flags[@]}" -c "$root/test/native/toolchain_frame_sink_harness.c" \
  -o "$output/toolchain_frame_sink_harness.o"
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all -Wl,--no-undefined \
  "$library_object" "$output/toolchain_frame_sink_harness.o" \
  -o "$output/toolchain_frame_sink_harness"

# Composition independently links the plain sink and the real constructors.
sources=(native/toolchain/events/qfli_frame_sink.c native/toolchain/json/qfli_json.c
  native/toolchain/request/qfli_request_envelope.c
  native/toolchain/events/qfli_accepted_frame.c native/toolchain/events/qfli_terminal_frame.c
  test/native/toolchain_frame_sink_composition.c)
objects=()
for source in "${sources[@]}"; do
  name="${source##*/}"
  object="$output/${name%.c}.o"
  timeout --signal=TERM --kill-after=5s 60s \
    "$compiler" "${flags[@]}" -c "$root/$source" -o "$object"
  objects+=("$object")
done
timeout --signal=TERM --kill-after=5s 30s \
  "$compiler" -fsanitize=address,undefined -fno-sanitize-recover=all -Wl,--no-undefined \
  "${objects[@]}" -o "$output/toolchain_frame_sink_composition"

export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
timeout --signal=TERM --kill-after=5s 150s \
  python3 -B -X faulthandler - "$output" <<'PY'
from pathlib import Path
import subprocess
import sys

output = Path(sys.argv[1])
for name, expected in (
        ("toolchain_frame_sink_harness", b"PASS qfli_frame_sink\n"),
        ("toolchain_frame_sink_composition", b"PASS qfli_frame_sink_composition\n")):
    stdout_path, stderr_path = output / f"{name}.stdout", output / f"{name}.stderr"
    with stdout_path.open("wb") as stdout, stderr_path.open("wb") as stderr:
        result = subprocess.run([str(output / name)], stdin=subprocess.DEVNULL,
                                stdout=stdout, stderr=stderr, timeout=60)
    if stdout_path.stat().st_size > 65536 or stderr_path.stat().st_size > 65536:
        raise RuntimeError(f"{name} exceeded the bounded output contract")
    stdout, stderr = stdout_path.read_bytes(), stderr_path.read_bytes()
    if result.returncode != 0 or stderr or stdout != expected:
        sys.stdout.buffer.write(stdout)
        sys.stderr.buffer.write(stderr)
        raise RuntimeError(f"{name} failed: exit={result.returncode}; expected {expected!r} and empty stderr")
    sys.stdout.buffer.write(stdout)
    sys.stdout.buffer.flush()
print("PASS: Linux frame-sink behavior and real-constructor composition", flush=True)
PY
