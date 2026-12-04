#!/usr/bin/env python3
"""Hosted tests for real terminal byte constructors, not a driver/event writer.

The unchanged parser/envelope/accepted encoder and both terminal constructors
are linked into one harness. Python independently projects closed objects and
encodes expected JSON bytes; raw text fixtures never pass through JSON parsing.
"""

import copy
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import time


FRAME_BEGIN = b"QFLI_TERMINAL_FRAME_TEST/1\n"
FRAME_END = b"\nEND_QFLI_TERMINAL_FRAME_TEST/1\n"
ERROR_CODES = (
    "bad_request", "unsupported_action", "unsupported_language", "manifest_invalid",
    "signature_mismatch", "package_changed", "abi_unsupported", "toolchain_unavailable",
    "busy", "payload_too_large", "payload_integrity", "insufficient_space",
    "compile_failed", "run_failed", "output_limit", "protocol_error", "timeout",
    "cancelled", "internal",
)
DEADLINE = 0.0
INVOCATIONS = 0


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def compact(value, *, ascii_only=True):
    return json.dumps(value, ensure_ascii=ascii_only, allow_nan=False,
                      separators=(",", ":")).encode("ascii" if ascii_only else "utf-8")


def no_duplicate_keys(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate decoded report/frame key: {key!r}")
        result[key] = value
    return result


def request(*, session="0" * 32, package="a.b", version="1", digest="0" * 64):
    return {
        "protocol": "qfli-toolchain/1", "sessionId": session,
        "lease": {"packageName": package, "longVersionCode": version,
                  "abi": "x86_64", "manifestSha256": digest},
    }


def accepted_object(value):
    return {
        "protocol": value["protocol"], "sessionId": value["sessionId"],
        "seq": 1, "event": "accepted",
        "lease": {key: value["lease"][key] for key in (
            "packageName", "longVersionCode", "abi", "manifestSha256")},
    }


def terminal_object(value, kind, seq, exit_code, truncated, code, text):
    result = {
        "protocol": value["protocol"], "sessionId": value["sessionId"],
        "seq": seq, "event": kind,
    }
    if kind == "error":
        # Strict stdlib decoding is independent of the C UTF-8 implementation.
        result.update(code=ERROR_CODES[code], text=text.decode("utf-8", errors="strict"))
    result.update(exitCode=exit_code, outputTruncated=bool(truncated))
    return result


def invoke(binary, source=b"", *, arguments=("--self-check",)):
    global INVOCATIONS
    remaining = DEADLINE - time.monotonic()
    require(remaining > 0, "terminal-frame suite exceeded its 210s deadline")
    INVOCATIONS += 1
    try:
        completed = subprocess.run(
            [str(binary), *arguments], input=source, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, timeout=min(35, remaining), check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError("terminal-frame child exceeded its bounded deadline") from error
    require(completed.returncode == 0,
            f"harness exit {completed.returncode}: {completed.stderr[-4000:]!r}")
    require(completed.stderr == b"", f"constructor/harness stderr not silent: {completed.stderr[-4000:]!r}")
    raw = completed.stdout
    require(len(raw) <= 70000 and raw.startswith(FRAME_BEGIN) and raw.endswith(FRAME_END),
            f"test-only framing polluted: {raw[:100]!r} ... {raw[-200:]!r}")
    payload = raw[len(FRAME_BEGIN):-len(FRAME_END)]
    try:
        report = json.loads(payload, object_pairs_hook=no_duplicate_keys)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"not one test-only report: {payload[-1000:]!r}") from error
    require(isinstance(report, dict) and raw == FRAME_BEGIN + compact(report) + FRAME_END,
            "extra stdout, noncanonical report, or production event escaped test-only framing")
    return report


def expect(binary, *, label, kind="error", value=None, source=None, seq=2,
           exit_code=None, truncated=0, code=0, text=b"", null_length=None,
           sweep=False, parser="OK", envelope="OK", result="OK"):
    if value is None:
        value = request()
    if source is None:
        source = compact(value)
    if exit_code is None:
        exit_code = 0 if kind == "done" else 1
    require(len(source) <= 65536, f"{label}: encoding fixtures do not duplicate parser size corpus")
    require(kind in ("done", "error"), "unknown test constructor")
    parsed = parser == "OK"
    admitted = parsed and envelope == "OK"
    success = admitted and result == "OK"
    actual_result = "NOT_RUN" if not parsed else "PRE_REJECT" if not admitted else result
    text_bytes = b"" if null_length == 0 else text
    wanted_object = terminal_object(value, kind, seq, exit_code, truncated, code, text_bytes) if success else None
    wire = compact(wanted_object, ascii_only=False) + b"\n" if success else b""
    accepted = compact(accepted_object(value), ascii_only=False) + b"\n" if admitted else b""
    checks = (len(wire) + 1 if sweep else 4) if success else 2 if parsed else 0
    calls = 1 + checks + 7 if parsed else 0
    report = invoke(binary, source, arguments=(
        "--case", kind, str(seq), str(exit_code), str(truncated), str(code),
        text.hex() if null_length is None else f"null:{null_length}", str(int(sweep)),
    ))
    wanted = {
        "parser": parser, "envelope": envelope if parsed else "NOT_RUN",
        "accepted": "OK" if admitted else "PRE_REJECT" if parsed else "NOT_RUN",
        "terminal": actual_result,
        # Direct harness calls only. Object audit separately requires the real
        # checker import on the production terminal encoder object.
        "calls": {"parser": 1, "envelope": int(parsed), "accepted": int(parsed),
                  "done": calls if kind == "done" else 0,
                  "error": calls if kind == "error" else 0},
        "raw_destroyed": True, "document_checked": parsed, "text_checked": parsed,
        "lifetime_checked": success, "allocations": 0, "capacity_checks": checks,
        "null_checks": 7 if parsed else 0, "written": len(wire),
        "accepted_hex": accepted.hex(), "frame_hex": wire.hex(),
    }
    require(report == wanted,
            f"{label}: exact stage/byte report mismatch:\n{report!r}\n!=\n{wanted!r}")
    actual = bytes.fromhex(report["frame_hex"])
    require(bytes.fromhex(report["accepted_hex"]) == accepted,
            f"{label}: real accepted encoder correlation bytes changed")
    if success:
        require(actual.endswith(b"\n") and actual.count(b"\n") == 1 and b"\x00" not in actual,
                f"{label}: require one final LF, no unescaped controls/NUL terminator")
        decoded = json.loads(actual, object_pairs_hook=no_duplicate_keys)
        require(decoded == wanted_object and actual == wire and report["written"] == len(actual),
                f"{label}: closed object, field order, scalar value, or exact UTF-8 bytes changed")
        require(type(decoded["seq"]) is int and type(decoded["exitCode"]) is int and
                type(decoded["outputTruncated"]) is bool,
                f"{label}: terminal scalar types changed")
        if kind == "error":
            require(type(decoded["code"]) is str and type(decoded["text"]) is str,
                    f"{label}: error scalar types changed")
    else:
        require(actual == b"" and report["written"] == 0,
                f"{label}: rejected input produced terminal bytes")
    return actual


def scalar_boundaries(binary):
    for kind in ("done", "error"):
        for seq in (2, 8192):
            for exit_code in ((0, 255) if kind == "done" else (1, 255)):
                for truncated in (0, 1):
                    expect(binary, label=f"{kind} legal scalar endpoints {seq}/{exit_code}/{truncated}",
                           kind=kind, seq=seq, exit_code=exit_code, truncated=truncated,
                           text=b"endpoint", sweep=seq == 2 and exit_code in (0, 1))
        for seq in (0, 1, 8193, 4294967295):
            expect(binary, label=f"{kind} invalid seq {seq}", kind=kind, seq=seq,
                   result="INVALID_ARGUMENT")
        for exit_code in ((256, 4294967295) if kind == "done" else (0, 256, 4294967295)):
            expect(binary, label=f"{kind} invalid exit {exit_code}", kind=kind,
                   exit_code=exit_code, result="INVALID_ARGUMENT")
        for truncated in (-2147483648, -1, 2, 2147483647):
            expect(binary, label=f"{kind} invalid boolean {truncated}", kind=kind,
                   truncated=truncated, result="INVALID_ARGUMENT")
    for index, name in enumerate(ERROR_CODES):
        expect(binary, label=f"exact error enum {index} maps to {name}", code=index,
               text=f"code:{name}".encode("ascii"), seq=2 + index,
               exit_code=1 + index, truncated=index % 2)
    for code in (-2147483648, -1, 19, 2147483647):
        expect(binary, label=f"invalid error enum {code}", code=code, result="INVALID_ARGUMENT")


def text_boundaries(binary):
    for label, text in (
        ("empty non-NULL explicit text", b""),
        ("embedded NUL with following bytes", b"before\x00after"),
        ("all C0 controls and DEL", bytes(range(32)) + b"\x7f"),
        ("quote backslash slash short escapes", b'"\\/\b\f\n\r\t'),
        ("ordinary ASCII with explicit non-terminated length", b"plain / punctuation <> & '"),
        ("Unicode scalar boundaries", "\x00\x7f\u0080\u07ff\u0800\ud7ff\ue000\uffff\U00010000\U0010ffff".encode("utf-8")),
        ("Unicode controls noncharacters and line separators",
         "\u0085\u009f\u200e\u2028\u2029\ufdd0\ufffe\U0010fffe".encode("utf-8")),
        ("literal escape-looking text is not reinterpreted", b"\\u0000 \\n \\ud800"),
    ):
        expect(binary, label=label, text=text, sweep=True)
    expect(binary, label="NULL text with zero length", null_length=0, sweep=True)
    for length in (1, 4096, 4097, 18446744073709551615):
        expect(binary, label=f"NULL text with nonzero length {length}", null_length=length,
               result="INVALID_ARGUMENT")
    long_texts = (
        ("4096 plain decoded bytes", b"a" * 4096),
        ("4096 decoded NUL bytes / 24576 escaped bytes", b"\x00" * 4096),
        ("4096 mixed controls, slash, quotes, non-ASCII", (b'\x00\n"\\/\xe4\xb8\xad' * 512)),
        ("4096 decoded four-byte scalar bytes", "\U0010ffff".encode("utf-8") * 1024),
    )
    for label, text in long_texts:
        require(len(text) == 4096, f"{label}: fixture must count decoded UTF-8 bytes")
        expect(binary, label=label, text=text, code=7, seq=8192, exit_code=255,
               truncated=1, sweep=True)
        expect(binary, label=f"{label} plus one decoded byte", text=text + b"x",
               result="INVALID_ARGUMENT")
    # Structural invalidity, not a replacement decoder or stream truncator.
    malformed = (
        ("standalone continuation low", b"\x80"), ("standalone continuation high", b"\xbf"),
        ("overlong two-byte NUL", b"\xc0\x80"), ("overlong two-byte ASCII", b"\xc1\xbf"),
        ("truncated two-byte scalar", b"\xc2"), ("two-byte noncontinuation", b"\xc2A"),
        ("overlong three-byte", b"\xe0\x9f\xbf"), ("truncated three-byte lead", b"\xe1"),
        ("truncated three-byte tail", b"\xe1\x80"), ("three-byte bad middle", b"\xe1A\x80"),
        ("three-byte bad tail", b"\xe1\x80A"), ("high surrogate first", b"\xed\xa0\x80"),
        ("low surrogate last", b"\xed\xbf\xbf"),
        ("encoded surrogate pair remains invalid", b"\xed\xa0\xbd\xed\xb8\x80"),
        ("overlong four-byte", b"\xf0\x8f\xbf\xbf"), ("truncated four-byte lead", b"\xf0"),
        ("truncated four-byte middle", b"\xf1\x80"),
        ("truncated four-byte tail", b"\xf1\x80\x80"),
        ("four-byte bad middle", b"\xf1\x80A\x80"),
        ("four-byte bad tail", b"\xf1\x80\x80A"),
        ("above U+10FFFF", b"\xf4\x90\x80\x80"), ("invalid f5 lead", b"\xf5\x80\x80\x80"),
        ("obsolete five-byte lead", b"\xf8\x88\x80\x80\x80"),
        ("obsolete six-byte lead", b"\xfc\x84\x80\x80\x80\x80"),
        ("invalid fe byte", b"\xfe"), ("invalid ff byte", b"\xff"),
        ("valid scalar followed by extra continuation", b"\xc2\x80\x80"),
        ("NUL does not stop UTF-8 validation", b"\x00\xff"),
        ("malformed at decoded 4096-byte boundary", b"a" * 4095 + b"\xc2"),
    )
    for label, text in malformed:
        expect(binary, label=label, text=text, result="INVALID_ARGUMENT")


def escaped_ascii(text):
    require(all(ord(char) < 128 for char in text), "escaped fixture must be ASCII")
    return b'"' + "".join(f"\\u{ord(char):04x}" for char in text).encode("ascii") + b'"'


def escaped_object(value):
    return b"{" + b",".join(
        escaped_ascii(key) + b":" + (escaped_object(item) if isinstance(item, dict)
                                    else escaped_ascii(item))
        for key, item in reversed(tuple(value.items()))
    ) + b"}"


def correlations_and_opaque_semantics(binary):
    for index, value in enumerate((request(), request(
            session="f" * 32, package="A" * 221 + ".B",
            version="9223372036854775807", digest="f" * 64))):
        for kind in ("done", "error"):
            plain = expect(binary, label=f"correlation {index} {kind}", value=value,
                           kind=kind, text=b"\x00 quoted \" /", sweep=True)
            alias = expect(binary, label=f"escaped/reordered correlation {index} {kind}",
                           value=value, source=escaped_object(value), kind=kind,
                           text=b"\x00 quoted \" /")
            require(alias == plain, "input escape spelling changed terminal bytes")
    baseline = request(session="0123456789abcdef" * 2, package="Com.Other_2.App")
    value = copy.deepcopy(baseline)
    value.update({
        "action": {"lease": None}, "language": [], "entry": "../unsafe\x00.html",
        "projectRoot": False, "outputDir": 17, "assetsRoot": [None],
        "timeoutMs": -1, "stdinPresent": "false", "argv": [None],
        "options": {"sessionId": "shadow", "lease": {"abi": "wrong"},
                    "opaque": "quote\" backslash\\ newline\n \u4e2d\U0001f600"},
    })
    ordered = {name: value[name] for name in (
        "options", "protocol", "action", "sessionId", "language", "entry", "lease",
        "projectRoot", "outputDir", "assetsRoot", "timeoutMs", "stdinPresent", "argv")}
    for kind in ("done", "error"):
        plain = expect(binary, label=f"opaque baseline {kind}", value=baseline, kind=kind)
        observed = expect(binary, label=f"opaque semantic fields {kind}", value=ordered,
                          kind=kind, source=b" \r\n\t" + compact(ordered) + b"\r\n ")
        require(observed == plain, "terminal constructor evaluated opaque action semantics")


def rejection_stages(binary):
    good = request()
    syntax = (
        ("unfinished JSON", b'{"protocol":'),
        ("decoded duplicate key", compact(good)[:-1] + b',"\\u0070rotocol":"qfli-toolchain/1"}'),
        ("malformed UTF-8 in request", b'"\xff"'),
    )
    for label, raw in syntax:
        for kind in ("done", "error"):
            expect(binary, label=f"{label} {kind}", source=raw, kind=kind, parser="INVALID")
    wrong_abi = request()
    wrong_abi["lease"]["abi"] = "arm64-v8a"
    extra = request()
    extra["event"] = "done"
    missing = request()
    del missing["lease"]["manifestSha256"]
    protocol = request()
    protocol["protocol"] = "qfli-toolchain/2"
    unsafe_session = request()
    unsafe_session["sessionId"] = '"' * 32
    negatives = (
        ("actual ABI mismatch", wrong_abi), ("closed root", extra),
        ("missing correlation", missing), ("protocol mismatch", protocol),
        ("unsafe decoded session", unsafe_session), ("nested envelope is not root", [good]),
    )
    for label, value in negatives:
        for kind in ("done", "error"):
            expect(binary, label=f"{label} {kind}", value=value, kind=kind, envelope="PRE_REJECT")
            # Envelope rejection must precede terminal scalar/text validation.
            expect(binary, label=f"{label} invalid terminal precedence {kind}", value=value,
                   kind=kind, envelope="PRE_REJECT", seq=1, exit_code=256,
                   truncated=2, code=19, text=b"\xff", result="INVALID_ARGUMENT")


def main():
    global DEADLINE
    if len(sys.argv) != 2:
        raise SystemExit("Usage: test_toolchain_terminal_frame.py HARNESS")
    require(sys.platform == "linux" and platform.machine() == "x86_64" and os.geteuid() != 0,
            "actual Linux x86_64 non-root execution is mandatory")
    require(os.environ.get("GITHUB_ACTIONS") == "true" and
            os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted",
            "execute only on a GitHub-hosted runner")
    binary = Path(sys.argv[1]).resolve(strict=True)
    require(binary.is_file(), "explicit real harness path is required")
    DEADLINE = time.monotonic() + 210
    report = invoke(binary)
    require(report == {"self_check": "OK", "documents": 4, "free_orders": 2,
                       "iterations": 32, "constructors": 2, "allocations": 0},
            "two-document, repeated-constructor, both-free-order report mismatch")
    scalar_boundaries(binary)
    text_boundaries(binary)
    correlations_and_opaque_semantics(binary)
    rejection_stages(binary)
    require(time.monotonic() < DEADLINE, "terminal-frame suite exceeded its deadline")
    print(f"PASS: {INVOCATIONS} bounded real parser/envelope/accepted/terminal harness invocations; "
          "both terminal shapes, all 19 error codes, strict scalar UTF-8 and exact JSON escaping, "
          "decoded 4096/4097-byte boundaries, seq/exit/bool limits, representative capacities "
          "zero through exact including worst escaping, unchanged failures and guard tails, "
          "NULL arguments and precedence, destroyed raw input, immutable documents/text, "
          "independent output lifetimes and no constructor allocation. Reports contain test-only "
          "bytes. Writer ordering, semantic admission, Android execution and release acceptance "
          "remain separate gates.", flush=True)


if __name__ == "__main__":
    main()
