#!/usr/bin/env python3
"""Hosted byte-encoder tests, independent of driver/event-writer admission.

Compose the unchanged parser, envelope and encoder. Keep the full existing
syntax/envelope corpora separate; these vectors exercise this encoding boundary.
Every stdout byte belongs to a test-only report, never a driver JSONL event.
"""

import copy
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import time


FRAME_BEGIN = b"QFLI_ACCEPTED_FRAME_TEST/1\n"
FRAME_END = b"\nEND_QFLI_ACCEPTED_FRAME_TEST/1\n"
DEADLINE = 0.0
INVOCATIONS = 0


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def encode(value):
    return json.dumps(value, ensure_ascii=True, allow_nan=False,
                      separators=(",", ":")).encode("ascii")


def no_duplicate_keys(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate decoded output key: {key!r}")
        result[key] = value
    return result


def request(*, package="a.b", version="1", session="0" * 32, digest="0" * 64):
    return {
        "protocol": "qfli-toolchain/1",
        "sessionId": session,
        "lease": {
            "packageName": package, "longVersionCode": version,
            "abi": "x86_64", "manifestSha256": digest,
        },
    }


def expected_frame(value):
    # Explicit closed projection and independent stdlib encoding. Do not derive
    # this expected object from the harness's bytes or acceptance result.
    return {
        "protocol": value["protocol"], "sessionId": value["sessionId"],
        "seq": 1, "event": "accepted",
        "lease": {name: value["lease"][name] for name in (
            "packageName", "longVersionCode", "abi", "manifestSha256")},
    }


def invoke(binary, source=b"", *, mode="--stdin"):
    global INVOCATIONS
    remaining = DEADLINE - time.monotonic()
    require(remaining > 0, "accepted-frame suite exceeded 120s deadline")
    INVOCATIONS += 1
    try:
        completed = subprocess.run(
            [str(binary), mode], input=source, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, timeout=min(10, remaining), check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError("accepted-frame child exceeded deadline") from error
    require(completed.returncode == 0,
            f"harness exit {completed.returncode}: {completed.stderr[-4000:]!r}")
    require(completed.stderr == b"",
            f"encoder/test stderr not silent: {completed.stderr[-4000:]!r}")
    raw = completed.stdout
    require(len(raw) <= 16384 and raw.startswith(FRAME_BEGIN) and raw.endswith(FRAME_END),
            f"test-only framing polluted: {raw[:100]!r} ... {raw[-200:]!r}")
    payload = raw[len(FRAME_BEGIN):-len(FRAME_END)]
    try:
        report = json.loads(payload, object_pairs_hook=no_duplicate_keys)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"not one test-only report: {payload[-1000:]!r}") from error
    require(isinstance(report, dict) and raw == FRAME_BEGIN + encode(report) + FRAME_END,
            "unexpected test-only report bytes or production output")
    return report


def expect(binary, source, *, value=None, parser="OK", envelope="OK", label):
    require(len(source) <= 65536, f"{label}: keep encoding sentinels within parser raw limit")
    valid = parser == "OK" and envelope == "OK"
    expected = expected_frame(value) if valid else None
    wire = encode(expected) + b"\n" if valid else b""
    parsed = parser == "OK"
    report = invoke(binary, source)
    wanted = {
        "parser": parser, "envelope": envelope if parsed else "NOT_RUN",
        "encoder": ("OK" if valid else "PRE_REJECT") if parsed else "NOT_RUN",
        # One baseline + every capacity 0..exact + seven NULL cases.
        # Internal encoder->checker calls are required by the object audit.
        "calls": {"parser": 1, "envelope": int(parsed),
                  "encoder": len(wire) + 9 if parsed else 0},
        "raw_destroyed": True, "document_checked": parsed, "lifetime_checked": valid,
        "allocations": 0, "capacity_checks": len(wire) + 1 if parsed else 0,
        "null_checks": 7 if parsed else 0, "written": len(wire), "frame_hex": wire.hex(),
    }
    require(report == wanted, f"{label}: exact stage/byte report mismatch:\n{report!r}\n!=\n{wanted!r}")
    actual = bytes.fromhex(report["frame_hex"])
    if valid:
        require(actual.endswith(b"\n") and actual.count(b"\n") == 1 and b"\x00" not in actual,
                f"{label}: require exactly one final LF and no NUL terminator")
        decoded = json.loads(actual, object_pairs_hook=no_duplicate_keys)
        require(decoded == expected and actual == wire and report["written"] == len(actual),
                f"{label}: exact closed object, deterministic key order or byte length changed")
        require(type(decoded["seq"]) is int and decoded["seq"] == 1 and
                all(type(decoded["lease"][name]) is str for name in decoded["lease"]),
                f"{label}: frame scalar types changed")
    else:
        require(actual == b"" and report["written"] == 0,
                f"{label}: a rejected request produced frame bytes")
    return actual


def escaped_ascii(text):
    require(all(ord(char) < 128 for char in text), "ASCII-only escape fixture")
    return b'"' + "".join(f"\\u{ord(char):04x}" for char in text).encode("ascii") + b'"'


def escaped_object(value):
    # Alter input spellings and order only. This is fixture construction, not
    # the expected frame encoder or a second implementation of admission.
    return b"{" + b",".join(
        escaped_ascii(key) + b":" + (escaped_object(item) if isinstance(item, dict)
                                    else escaped_ascii(item))
        for key, item in reversed(tuple(value.items()))
    ) + b"}"


def valid_correlations(binary):
    minimum = request()
    maximum = request(package="A" * 221 + ".B", version="9223372036854775807",
                      session="f" * 32, digest="f" * 64)
    require(len(maximum["lease"]["packageName"].encode("ascii")) == 223,
            "maximum decoded package fixture length")
    examples = (
        ("minimum valid values", minimum),
        ("maximum valid values", maximum),
        ("different syntactically valid package identity", request(
            package="Com.Other_2.App9", version="314159",
            session="0123456789abcdef" * 2, digest="fedcba9876543210" * 4)),
    )
    observed = []
    for label, value in examples:
        literal = expect(binary, encode(value), value=value, label=label)
        alias = expect(binary, escaped_object(value), value=value,
                       label=f"{label}: all decoded keys/values escaped and reordered")
        require(alias == literal, "escaped spelling changed correlation output bytes")
        observed.append(literal)
    # Independent contract arithmetic: 247 + package bytes + version bytes +
    # ABI bytes, including LF. Both x86_64 endpoints are actually attainable.
    require(len(observed[0]) == 257 and len(observed[1]) == 495,
            "minimum/maximum x86_64 frame must occupy exactly 257/495 bytes")
    require(len(set(observed)) == len(examples), "different package identities lost correlation")
    value = examples[2][1]
    spaced = b" \r\n\t" + json.dumps(value, indent=2).encode("ascii").replace(
        b"qfli-toolchain/1", b"qfli-toolchain\\/1") + b" \t\r\n"
    expect(binary, spaced, value=value, label="input whitespace and escaped slash are not copied")


def opaque_semantics(binary):
    value = request(package="another.Valid_package", version="7")
    plain = expect(binary, encode(value), value=value, label="semantic-free correlation baseline")
    value.update({
        "action": {"nested": [None, "\x00", {"lease": "shadow"}]},
        "language": [], "projectRoot": None, "entry": "../unsafe\x00.html",
        "outputDir": True, "assetsRoot": 17, "timeoutMs": -1,
        "stdinPresent": "false", "argv": [None, {"not": "an argument"}],
        "options": {"sessionId": "shadow", "lease": {"abi": "wrong"},
                    "opaque": "quote\" backslash\\ newline\n \u4e2d\U0001f600"},
    })
    # Put opaque subtrees before and between the direct correlation fields.
    ordered = {name: value[name] for name in (
        "options", "protocol", "action", "sessionId", "language", "entry",
        "lease", "projectRoot", "outputDir", "assetsRoot", "timeoutMs",
        "stdinPresent", "argv")}
    wire = expect(binary, encode(ordered), value=value, label="all known semantics stay opaque")
    require(wire == plain, "opaque semantics changed the accepted correlation frame")


def rejected_boundaries(binary):
    # Representative stage sentinels, not a second syntax/envelope grammar matrix.
    good = request()
    for label, raw in (
        ("unfinished JSON", b'{"protocol":'),
        ("decoded duplicate root key", encode(good)[:-1] + b',"\\u0070rotocol":"qfli-toolchain/1"}'),
        ("invalid UTF-8", b'"\xff"'),
    ):
        expect(binary, raw, parser="INVALID", label=label)
    negatives = []
    wrong_abi = request()
    wrong_abi["lease"]["abi"] = "arm64-v8a"
    negatives.append(("actual compiled ABI mismatch", wrong_abi))
    root_extra = request()
    root_extra["event"] = "accepted"
    negatives.append(("closed root extra field", root_extra))
    lease_extra = request()
    lease_extra["lease"]["extra"] = {"ignored": True}
    negatives.append(("closed lease extra field", lease_extra))
    missing = request()
    del missing["lease"]["manifestSha256"]
    negatives.append(("missing lease correlation field", missing))
    wrong_protocol = request()
    wrong_protocol["protocol"] = "qfli-toolchain/2"
    negatives.append(("wrong protocol", wrong_protocol))
    unsafe_alphabet = request(package='a.b"\\x')
    negatives.append(("unvalidated correlation cannot reach unescaped output", unsafe_alphabet))
    for label, value in negatives:
        expect(binary, encode(value), envelope="PRE_REJECT", label=label)
    expect(binary, encode([copy.deepcopy(good)]), envelope="PRE_REJECT",
           label="parsed non-object cannot encode a nested envelope")


def main():
    global DEADLINE
    if len(sys.argv) != 2:
        raise SystemExit("Usage: test_toolchain_accepted_frame.py HARNESS")
    require(sys.platform == "linux" and platform.machine() == "x86_64" and os.geteuid() != 0,
            "actual Linux x86_64 non-root execution is mandatory")
    require(os.environ.get("GITHUB_ACTIONS") == "true" and
            os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted",
            "execute only on a GitHub-hosted runner")
    binary = Path(sys.argv[1]).resolve(strict=True)
    require(binary.is_file(), "explicit real harness path is required")
    DEADLINE = time.monotonic() + 120
    report = invoke(binary, mode="--self-check")
    require(report == {"self_check": "OK", "iterations": 32, "free_orders": 2,
                       "documents": 4, "null_checks_per_document": 7, "allocations": 0},
            "two-document/repeated/free-order self-check report")
    valid_correlations(binary)
    opaque_semantics(binary)
    rejected_boundaries(binary)
    require(time.monotonic() < DEADLINE, "accepted-frame suite exceeded 120s deadline")
    print(f"PASS: {INVOCATIONS} bounded real parser/envelope/encoder invocations; "
          "exact closed object and deterministic JSONL bytes, decoded correlation boundaries, "
          "all capacities zero through exact, unchanged failures and guard tails, NULL arguments, "
          "destroyed raw input, immutable documents, independent output lifetimes and no encoder "
          "allocation. Reports contain test-only frame bytes. Event ordering, complete semantic "
          "admission, Android execution and release acceptance remain separate gates.", flush=True)


if __name__ == "__main__":
    main()
