#!/usr/bin/env python3
"""Hosted three-field host-ceiling tests, not full request admission.

The real reader/parser/envelope/value objects are composed without driver
accepted/error events. --values-only isolates the private helper's boundary;
it is not a production path or permission to omit envelope/event ordering.
Keep the existing complete reader/parser/envelope corpora in their own suites.
"""

import copy
import json
import os
import platform
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import time


FRAME_BEGIN = b"QFLI_VALUES_TEST/1\n"
FRAME_END = b"\nEND_QFLI_VALUES_TEST/1\n"
FIELDS = ("timeoutMs", "stdinPresent", "argv")
DEADLINE = 0.0
INVOCATIONS = 0


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def encode(value, *, literal=False):
    return json.dumps(value, ensure_ascii=not literal, separators=(",", ":"),
                      allow_nan=False).encode("utf-8")


def request(timeout=1000, stdin_present=False, argv=None):
    return {
        "protocol": "qfli-toolchain/1",
        "sessionId": "0123456789abcdef0123456789abcdef",
        "lease": {
            "packageName": "a.b", "longVersionCode": "1", "abi": "x86_64",
            "manifestSha256": "0123456789abcdef" * 4,
        },
        "timeoutMs": timeout, "stdinPresent": stdin_present,
        "argv": [] if argv is None else argv,
    }


def expected_values(value):
    # Independent expected bytes, not a reimplementation of acceptance rules.
    arguments = [text.encode("utf-8") for text in value["argv"]]
    return {
        "timeout_ms": value["timeoutMs"], "stdin_present": int(value["stdinPresent"]),
        "argc": len(arguments), "argv_bytes": sum(map(len, arguments)),
        "argv": [{"length": len(text), "hex": text.hex()} for text in arguments],
    }


def no_duplicate_report_keys(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate key in test-only report: {key!r}")
        result[key] = value
    return result


def invoke(binary, arguments=("--stdin",), source=b""):
    global INVOCATIONS
    remaining = DEADLINE - time.monotonic()
    require(remaining > 0, "values suite exceeded 180s deadline")
    INVOCATIONS += 1
    try:
        completed = subprocess.run(
            [str(binary), *map(str, arguments)], input=source,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            timeout=min(10, remaining), check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"values child exceeded deadline: {arguments!r}") from error
    require(completed.returncode == 0,
            f"harness exit {completed.returncode}: {completed.stderr[-4000:]!r}")
    require(completed.stderr == b"",
            f"production/test stderr was not silent: {completed.stderr[-4000:]!r}")
    raw = completed.stdout
    require(raw.startswith(FRAME_BEGIN) and raw.endswith(FRAME_END),
            f"test-only framing polluted: {raw[:100]!r} ... {raw[-200:]!r}")
    payload = raw[len(FRAME_BEGIN):-len(FRAME_END)]
    try:
        report = json.loads(payload, object_pairs_hook=no_duplicate_report_keys)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"not one test-only report: {payload[-1000:]!r}") from error
    # json.loads alone permits whitespace. Require every emitted byte, including
    # no production whitespace/diagnostic before, inside or after the report.
    require(isinstance(report, dict) and raw == FRAME_BEGIN + encode(report) + FRAME_END,
            "unexpected bytes/whitespace in test-only stdout framing")
    return report


def expect(binary, source=b"", outcome="OK", expected=None, *, parser="OK",
           envelope="OK", reader="NOT_RUN", arguments=("--stdin",), label=""):
    if parser == "OK":
        require(len(source) <= 65536, f"{label}: fixture exceeds raw JSON cap")
    report = invoke(binary, arguments, source)
    direct = arguments == ("--values-only",)
    reader_calls = int(reader != "NOT_RUN")
    parser_calls = int(reader in ("NOT_RUN", "OK"))
    envelope_calls = int(parser_calls == 1 and parser == "OK" and not direct)
    envelope_result = envelope if envelope_calls else "NOT_RUN"
    values_calls = int(parser_calls == 1 and parser == "OK" and
                       (direct or envelope_result == "OK"))
    values_result = outcome if values_calls else "NOT_RUN"
    value = {"timeout_ms": 0, "stdin_present": 0, "argc": 0, "argv_bytes": 0, "argv": []}
    if values_result == "OK":
        require(expected is not None, "successful values need independent expected bytes")
        value = expected_values(expected)
    wanted = {
        "reader": reader, "parser": parser, "envelope": envelope_result,
        "values": values_result,
        "calls": {"reader": reader_calls, "parser": parser_calls,
                  "envelope": envelope_calls, "values": values_calls},
        "raw_destroyed": bool(parser_calls), "cleared": values_result != "OK",
        "allocations": 0, "value": value,
    }
    require(report == wanted, f"{label}: stage/view mismatch:\n{report!r}\n!=\n{wanted!r}")
    return report


def case(binary, value, good=True, *, literal=False, direct=False, label=""):
    return expect(binary, encode(value, literal=literal), "OK" if good else "BAD_REQUEST",
                  value if good else None,
                  arguments=("--values-only",) if direct else ("--stdin",), label=label)


def spelling(value, name, replacement):
    raw = encode(value)
    old = encode(name) + b":" + encode(value[name])
    require(raw.count(old) == 1, f"ambiguous raw value fixture: {name}")
    return raw.replace(old, encode(name) + b":" + replacement, 1)


def escaped_ascii(text):
    require(all(ord(char) < 128 for char in text), "ASCII escape fixture input")
    return b'"' + "".join(f"\\u{ord(char):04x}" for char in text).encode("ascii") + b'"'


def required_and_types(binary):
    case(binary, request(), label="only correlation plus three required value fields")
    for name in FIELDS:
        value = request()
        del value[name]
        case(binary, value, False, label=f"required root {name} absent")
    wrong = {
        "timeoutMs": (None, True, False, "", "1000", "1e3", "\uff11\uff10\uff10\uff10",
                      [], [1000], {}, {"timeoutMs": 1000}),
        "stdinPresent": (None, 0, 1, -1, 1.5, "", "true", "false", [], [True], {},
                         {"stdinPresent": False}),
        "argv": (None, True, False, 0, 1.5, "", "[]", "argument", {}, {"argv": []}),
    }
    for name, values in wrong.items():
        for item in values:
            value = request(argv=["retained", "prefix"])
            value[name] = item
            case(binary, value, False, label=f"{name} cannot coerce {item!r}")
    # Every JSON non-STRING kind in the array, before/after valid prefixes.
    for item in (None, True, False, 0, -1, 1.5, {}, {"argv": ["shadow"]}, [], ["shadow"]):
        for arguments in ([item], ["first", item, "last"], ["first", "second", item]):
            case(binary, request(argv=arguments), False, label=f"nonstring argv {item!r}")
    for root in (None, True, False, 1000, "text", [], [request()], {}):
        case(binary, root, False, direct=True, label="helper consumes a strict-parser OBJECT")


def timeout_lexemes(binary):
    base = request()
    for number in (1000, 1001, 65535, 99999, 119999, 120000):
        value = request(timeout=number)
        case(binary, value, label=f"integer timeout {number}")
    bad = (
        b"0", b"1", b"999", b"120001", b"4294967295", b"4294967296", b"4294968296",
        b"18446744073709551615", b"18446744073709552616", b"9" * 1024,
        b"1" + b"0" * 60000, b"-0", b"-1", b"-1000", b"-120000", b"1000.0",
        b"120000.0", b"999.999", b"1000.00000000000000000001", b"1e3", b"1E+3",
        b"1000e0", b"100000e-2", b"12e4", b"1e99999999999999999999999999999999999",
    )
    for lexeme in bad:
        expect(binary, spelling(base, "timeoutMs", lexeme), "BAD_REQUEST",
               label=f"integer lexeme/bounds: {lexeme[:70]!r}")
    # Narrow syntax-stage sentinels only; the full number corpus stays separate.
    for lexeme in (b"+1000", b"01000", b"--1000"):
        expect(binary, spelling(base, "timeoutMs", lexeme), parser="INVALID",
               label=f"invalid JSON sign/leading zero stops both checkers: {lexeme!r}")
    expect(binary, b" \r\n" + spelling(base, "timeoutMs", b"\t1000\n") + b"\t ",
           expected=base, label="JSON whitespace is not part of the number lexeme")


def booleans_and_counts(binary):
    for present in (False, True):
        for arguments in ([], [""], ["--stdin", "not stdin input"], [""] * 64):
            case(binary, request(stdin_present=present, argv=arguments),
                 label="stdinPresent independent of empty strings/count/argument spelling")
    for count in (0, 1, 63, 64, 65):
        case(binary, request(argv=[f"arg-{index}" for index in range(count)]), count <= 64,
             label=f"direct argv count {count}")
    case(binary, request(argv=[""] * 65), False, label="65 empty arguments still exceed count")


def decoded_sizes(binary):
    for length in (4095, 4096, 4097):
        case(binary, request(argv=["a" * length]), length <= 4096,
             label=f"ASCII decoded per-argument bytes {length}")
        value = request(argv=["a" * length])
        raw = spelling(value, "argv", b"[" + escaped_ascii("a" * length) + b"]")
        expect(binary, raw, "OK" if length <= 4096 else "BAD_REQUEST",
               value if length <= 4096 else None,
               label=f"six-byte escape spelling counts as one decoded byte: {length}")
    utf8 = (
        ("\u00e9" * 2048, True), ("\u00e9" * 2048 + "a", False),
        ("\u4e2d" * 1365, True), ("\u4e2d" * 1365 + "a", True),
        ("\u4e2d" * 1365 + "ab", False),
        ("\U0001f600" * 1024, True), ("\U0001f600" * 1024 + "a", False),
    )
    for argument, good in utf8:
        for literal in (False, True):
            case(binary, request(argv=[argument]), good, literal=literal,
                 label=f"UTF-8 per-argument {len(argument.encode('utf-8'))} bytes literal={literal}")
    for total in (16383, 16384, 16385):
        # Every individual argument stays <=4096; only the total can reject.
        arguments = ["a" * 4096, "b" * 4096, "c" * 4096, "d" * min(4096, total - 12288)]
        if total == 16385:
            arguments.append("e")
        require(sum(len(text.encode("utf-8")) for text in arguments) == total,
                "aggregate ASCII fixture byte sum")
        case(binary, request(argv=arguments), total <= 16384,
             label=f"decoded argv total {total}; no separators/terminators")
    for last in (256, 257):
        arguments = ["x" * 256] * 63 + ["y" * last]
        case(binary, request(argv=arguments), last == 256,
             label=f"64 arguments at aggregate boundary {16128 + last}")
    for unit in ("\u00e9" * 2048, "\u4e2d" * 1365 + "a", "\U0001f600" * 1024):
        for tail in ([], ["z"]):
            arguments = [unit] * 4 + tail
            total = sum(len(text.encode("utf-8")) for text in arguments)
            require(total == 16384 + len(tail), "aggregate UTF-8 fixture byte sum")
            # Literal UTF-8 deliberately keeps the JSON fixture below 65536.
            # Never accidentally turn a value-ceiling test into raw-cap rejection.
            case(binary, request(argv=arguments), not tail, literal=True,
                 label=f"literal UTF-8 aggregate {total}")
    value = request(argv=["a" * 4096] * 4)
    raw_array = b"[" + escaped_ascii("a" * 4096) + b"," + b",".join(
        encode(text) for text in value["argv"][1:]) + b"]"
    raw = spelling(value, "argv", raw_array)
    require(16384 < len(raw) <= 65536, "mixed literal/escape aggregate raw budget")
    expect(binary, raw, expected=value, label="aggregate counts decoded bytes, not JSON spelling")
    case(binary, request(argv=["\n" * 4096] * 4),
         label="two-byte escape spelling, no separator/terminator bytes at total ceiling")


def bytes_order_and_nul(binary):
    controls = "".join(chr(code) for code in range(1, 32)) + "\x7f"
    arguments = [
        "", "same", "same", "--help", "--output", "-o", "@response-file", "../entry",
        "/absolute", "C:\\path", "a b", "$(not-a-command)", "`not-a-command`", "*.html",
        "|&<>$'\"`*?[]{}()!~;", controls, "slash/quote\"backslash\\", "\u00e9", "e\u0301",
        "\u4e2d\U0001f600", "\u2028\u2029\ufeff", "\u202eexact\u202c",
    ]
    for literal in (False, True):
        case(binary, request(argv=arguments), literal=literal,
             label="exact Unicode/control/punctuation/order; no driver flags or shell interpretation")
    value = request(argv=["a", "/", "\u00e9", "\U0001f600", "\n\t\\\""])
    escaped = br'["\u0061","\/","\u00e9","\ud83d\ude00","\n\t\\\""]'
    expect(binary, spelling(value, "argv", escaped), expected=value,
           label="decoded escape bytes and surrogate pair preserved in original order")
    for argument in ("\x00", "\x00prefix", "pre\x00fix", "suffix\x00", "\u4e2d\x00\U0001f600"):
        for position in (0, 2):
            arguments = ["first", "second"]
            arguments.insert(position, argument)
            case(binary, request(argv=arguments), False,
                 label="decoded NUL anywhere rejects after any valid prefix")


def direct_keys_and_scope(binary):
    value = request(argv=["actual", "", "same", "same"])
    raw = encode(value)
    aliases = raw
    for name in FIELDS:
        old = encode(name) + b":"
        alias = escaped_ascii(name) + b":"
        require(raw.count(old) == 1, "decoded key alias fixture")
        expect(binary, raw.replace(old, alias, 1), expected=value,
               label=f"complete decoded key alias {name}")
        aliases = aliases.replace(old, alias, 1)
    expect(binary, aliases, expected=value, label="all three decoded key aliases")
    for name in FIELDS:
        for changed in (name + "X", name + "\x00", name + "\x00ignored", name.upper(), "x" + name):
            altered = copy.deepcopy(value)
            altered[changed] = altered.pop(name)
            # Envelope closed-key rejection must not mask helper prefix bugs.
            case(binary, altered, False, direct=True,
                 label=f"private exact complete decoded root key: {changed!r}")
        for mode in ("missing", "wrong"):
            altered = request()
            original = altered.pop(name)
            if mode == "wrong":
                altered[name] = None
            altered["options"] = [{"deep": {name: original}}, {name: original}]
            case(binary, altered, False, label=f"nested {name} cannot supply {mode} root field")
    shadow = {"timeoutMs": -1, "stdinPresent": "wrong", "argv": [None, {"argv": ["shadow"]}]}
    value["options"] = [{"nested": [shadow]}, shadow]
    for order in (
        ("options", "timeoutMs", "protocol", "stdinPresent", "sessionId", "argv", "lease"),
        ("argv", "lease", "options", "stdinPresent", "sessionId", "protocol", "timeoutMs"),
        ("timeoutMs", "stdinPresent", "argv", "protocol", "sessionId", "lease", "options"),
    ):
        ordered = {name: value[name] for name in order}
        case(binary, ordered, label="nested shadow subtrees skipped before/between direct fields")
    # One representative scope sentinel, not a duplicate all-semantics corpus.
    # These other fields are NOT validated or admitted by the value helper.
    other_semantics = request(argv=["-o", "arbitrary argument"])
    other_semantics.update({"action": {}, "language": [], "projectRoot": None,
                            "entry": "index\x00.html", "outputDir": True, "assetsRoot": 17,
                            "options": {"unadvertised": "\x00"}})
    case(binary, other_semantics, label="other semantics opaque in this three-field slice")
    standalone = {name: value[name] for name in FIELDS}
    standalone["unknown"] = {"timeoutMs": False, "argv": [None]}
    case(binary, standalone, direct=True,
         label="private helper has no envelope lookup, closed-schema or other-semantic API")
    # The same real document is envelope-rejected by composed invocation.
    expect(binary, encode(standalone), envelope="PRE_REJECT",
           label="composed envelope failure cannot invoke the value helper")


def write_owned(path, payload):
    require(len(payload) <= 65536, "small real-file sentinel raw budget")
    descriptor = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_CLOEXEC, 0o600)
    with os.fdopen(descriptor, "wb") as stream:
        stream.write(payload)
        stream.flush()
        os.fchmod(stream.fileno(), 0o600)
    metadata = path.stat()
    require(stat.S_ISREG(metadata.st_mode) and stat.S_IMODE(metadata.st_mode) == 0o600 and
            metadata.st_uid == os.geteuid(), "mandatory actual owned-0600 fixture")


def fingerprint(path):
    metadata = path.stat()
    return (metadata.st_dev, metadata.st_ino, metadata.st_mode, metadata.st_uid,
            metadata.st_gid, metadata.st_nlink, metadata.st_size,
            metadata.st_mtime_ns, metadata.st_ctime_ns, path.read_bytes())


def real_file_composition(binary, output):
    # Stage-transition sentinels only. Existing low-level fault and full syntax/
    # envelope corpora remain separate; every stage here calls its real object.
    with tempfile.TemporaryDirectory(prefix="values owned ", dir=output) as name:
        fixtures = Path(name)
        good = request(stdin_present=True, argv=["", "\u4e2d\U0001f600", "--stdin"])
        bad_envelope = request(timeout=999)
        bad_envelope["protocol"] = "wrong"
        missing = request()
        del missing["argv"]
        duplicate = encode(request())[:-1] + b',"\\u0061rgv":[]}'
        vectors = (
            ("valid spaces \u4e2d\U0001f600.json", encode(good), "OK", "OK", "OK", good),
            ("false empty.json", encode(request()), "OK", "OK", "OK", request()),
            ("bad timeout.json", encode(request(timeout=999)), "OK", "OK", "BAD_REQUEST", None),
            ("bad bool.json", encode(request(stdin_present=0)), "OK", "OK", "BAD_REQUEST", None),
            ("bad argv.json", encode(request(argv=["prefix", None])), "OK", "OK", "BAD_REQUEST", None),
            ("missing argv.json", encode(missing), "OK", "OK", "BAD_REQUEST", None),
            ("empty.json", b"", "INVALID", "NOT_RUN", "NOT_RUN", None),
            ("invalid utf8.json", b'"\xff"', "INVALID", "NOT_RUN", "NOT_RUN", None),
            ("decoded duplicate.json", duplicate, "INVALID", "NOT_RUN", "NOT_RUN", None),
            ("bad envelope.json", encode(bad_envelope), "OK", "PRE_REJECT", "NOT_RUN", None),
        )
        for filename, payload, parser, envelope, values, expected in vectors:
            path = fixtures / filename
            write_owned(path, payload)
            before = fingerprint(path)
            expect(binary, outcome=values, expected=expected, reader="OK", parser=parser,
                   envelope=envelope, arguments=("--file", path),
                   label=f"real reader -> parser -> envelope -> values: {filename}")
            require(fingerprint(path) == before, "composition changed source inode/metadata/bytes")
        unsafe = fixtures / "unsafe mode.json"
        write_owned(unsafe, encode(good))
        os.chmod(unsafe, 0o644)
        require(stat.S_IMODE(unsafe.stat().st_mode) == 0o644, "unsafe mode fixture not applied")
        before = fingerprint(unsafe)
        expect(binary, reader="INVALID", parser="NOT_RUN", arguments=("--file", unsafe),
               label="reader unsafe mode stops all three later stages")
        require(fingerprint(unsafe) == before, "unsafe source was mutated")
        expect(binary, reader="IO", parser="NOT_RUN", arguments=("--file", fixtures / "missing.json"),
               label="reader IO failure stops all three later stages")


def main():
    global DEADLINE
    if len(sys.argv) != 3:
        raise SystemExit("Usage: test_toolchain_request_values.py HARNESS OUTPUT_DIR")
    require(sys.platform == "linux" and platform.machine() == "x86_64" and os.geteuid() != 0,
            "actual Linux x86_64 non-root execution is mandatory")
    require(os.environ.get("GITHUB_ACTIONS") == "true" and
            os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted",
            "execute only on a GitHub-hosted runner")
    binary = Path(sys.argv[1]).resolve(strict=True)
    output = Path(sys.argv[2]).resolve(strict=True)
    require(binary.is_file() and output.is_dir(), "explicit harness/output paths are required")
    DEADLINE = time.monotonic() + 180
    report = invoke(binary, ("--self-check",))
    require(report == {"self_check": "OK", "iterations": 32, "free_orders": 2,
                       "null_checks": 3, "allocations": 0}, "null/zero/borrowed lifetime self-check")
    required_and_types(binary)
    timeout_lexemes(binary)
    booleans_and_counts(binary)
    decoded_sizes(binary)
    bytes_order_and_nul(binary)
    direct_keys_and_scope(binary)
    real_file_composition(binary, output)
    require(time.monotonic() < DEADLINE, "values suite exceeded 180s deadline")
    print(f"PASS: {INVOCATIONS} bounded real value-harness invocations; timeoutMs/stdinPresent/argv "
          "host ceilings only, decoded byte/count boundaries, exact keys/order, zeroed failures, "
          "NULL arguments, immutable borrowed-document lifetimes, allocation-free value checks "
          "and silent test-only framing. Small owned-0600 reader/parser/envelope/value sentinels "
          "verify stage counts and raw-input destruction. No effective-limit, full-semantic, "
          "driver-event, Android-runtime or release acceptance.", flush=True)


if __name__ == "__main__":
    main()
