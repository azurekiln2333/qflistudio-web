#!/usr/bin/env python3
"""Hosted presence/type tests for the POST request field views.

The real reader/parser/envelope/views objects are composed with counted stage
transitions and no driver accepted/error events. This suite proves only that
the helper returns the actual borrowed root tokens; selectors, paths, assets
provenance, closed options and admission remain later gates.
Keep the complete reader, JSON syntax, envelope and value corpora in their own
suites instead of copying them here.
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


FRAME_BEGIN = b"QFLI_VIEWS_TEST/1\n"
FRAME_END = b"\nEND_QFLI_VIEWS_TEST/1\n"
REQUIRED = ("action", "language", "projectRoot", "entry", "outputDir", "assetsRoot")
FIELDS = REQUIRED + ("options",)
DEADLINE = 0.0
INVOCATIONS = 0


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def encode(value, *, literal=False):
    return json.dumps(value, ensure_ascii=not literal, separators=(",", ":"),
                      allow_nan=False).encode("utf-8")


def request(**overrides):
    """Every request field of the frozen shape; only views fields vary here."""
    value = {
        "protocol": "qfli-toolchain/1",
        "sessionId": "0123456789abcdef0123456789abcdef",
        "lease": {
            "packageName": "a.b", "longVersionCode": "1", "abi": "x86_64",
            "manifestSha256": "0123456789abcdef" * 4,
        },
        "action": "preview",
        "language": "en-US",
        "projectRoot": "/srv/app",
        "entry": "index.html",
        "outputDir": "/srv/app/out",
        "assetsRoot": "assets",
        "timeoutMs": 1000,
        "stdinPresent": False,
        "argv": [],
        "options": {"target": "web"},
    }
    value.update(overrides)
    return value


def expected_fields(value):
    """Independent expectation from token metadata, not a JSON reserializer.

    A STRING token carries its decoded UTF-8 bytes. An OBJECT token has no text
    or length in the JSON API, so presence alone is reported for options.
    """
    fields = {}
    for name in FIELDS:
        if name not in value:
            fields[name] = None
        elif name == "options":
            fields[name] = {"kind": "OBJECT", "text": None, "length": 0}
        else:
            text = value[name].encode("utf-8")
            fields[name] = {"kind": "STRING", "length": len(text), "hex": text.hex()}
    return fields


def no_duplicate_report_keys(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate key in test-only report: {key!r}")
        result[key] = value
    return result


def invoke(binary, arguments=("--stdin",), source=b""):
    global INVOCATIONS
    remaining = DEADLINE - time.monotonic()
    require(remaining > 0, "views suite exceeded its 180s deadline")
    INVOCATIONS += 1
    try:
        completed = subprocess.run(
            [str(binary), *map(str, arguments)], input=source,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            timeout=min(10, remaining), check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"views child exceeded deadline: {arguments!r}") from error
    require(completed.returncode == 0,
            f"harness exit {completed.returncode}: {completed.stderr[-4000:]!r}")
    require(completed.stderr == b"",
            f"test stderr was not silent: {completed.stderr[-4000:]!r}")
    raw = completed.stdout
    require(raw.startswith(FRAME_BEGIN) and raw.endswith(FRAME_END),
            f"test-only framing polluted: {raw[:100]!r} ... {raw[-200:]!r}")
    payload = raw[len(FRAME_BEGIN):-len(FRAME_END)]
    try:
        report = json.loads(payload, object_pairs_hook=no_duplicate_report_keys)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"not one test-only report: {payload[-1000:]!r}") from error
    # Require every emitted byte: no production whitespace, warning or
    # diagnostic before, inside or after the one test-only report.
    require(isinstance(report, dict) and raw == FRAME_BEGIN + encode(report) + FRAME_END,
            "unexpected bytes/whitespace in test-only stdout framing")
    return report


def expect(binary, source=b"", outcome="OK", expected=None, *, parser="OK",
           envelope="OK", reader="NOT_RUN", arguments=("--stdin",), label=""):
    if parser == "OK":
        require(len(source) <= 65536, f"{label}: fixture exceeds the raw JSON cap")
    report = invoke(binary, arguments, source)
    reader_calls = int(reader != "NOT_RUN")
    parser_calls = int(reader in ("NOT_RUN", "OK"))
    envelope_calls = int(parser_calls == 1 and parser == "OK")
    envelope_result = envelope if envelope_calls else "NOT_RUN"
    views_calls = int(envelope_calls == 1 and envelope_result == "OK")
    views_result = outcome if views_calls else "NOT_RUN"
    fields = {name: None for name in FIELDS}
    if views_result == "OK":
        require(expected is not None, "successful views need independent expected bytes")
        fields = expected_fields(expected)
    wanted = {
        "reader": reader, "parser": parser, "envelope": envelope_result,
        "views": views_result,
        "calls": {"reader": reader_calls, "parser": parser_calls,
                  "envelope": envelope_calls, "views": views_calls},
        "raw_destroyed": bool(parser_calls), "cleared": views_result != "OK",
        "allocations": 0, "fields": fields,
    }
    require(report == wanted, f"{label}: stage/view mismatch:\n{report!r}\n!=\n{wanted!r}")
    return report


def case(binary, value, good=True, *, literal=False, label=""):
    return expect(binary, encode(value, literal=literal), "OK" if good else "BAD_REQUEST",
                  value if good else None, label=label)


def spelling(value, name, replacement):
    raw = encode(value)
    old = encode(name) + b":" + encode(value[name])
    require(raw.count(old) == 1, f"ambiguous raw fixture for {name}")
    return raw.replace(old, encode(name) + b":" + replacement, 1)


def escaped_ascii(text):
    require(all(ord(char) < 128 for char in text), "ASCII escape fixture input")
    return b'"' + "".join(f"\\u{ord(char):04x}" for char in text).encode("ascii") + b'"'


def required_presence(binary):
    case(binary, request(), label="six required STRINGs plus optional OBJECT options")
    for name in REQUIRED:
        value = request()
        del value[name]
        case(binary, value, False, label=f"required root {name} absent")
    # A non-OBJECT root is valid JSON but cannot carry a correlating envelope,
    # so the composed path stops one stage before the views helper.
    for root in ([], [request()], True, None, "text", 1000):
        expect(binary, encode(root), envelope="PRE_REJECT",
               label="non-OBJECT root cannot pass the real envelope")
    # A root without a correlating envelope stops at the envelope stage; it
    # never reaches the views helper.
    for root in ({}, {name: request()[name] for name in REQUIRED}):
        expect(binary, encode(root), envelope="PRE_REJECT",
               label="root without correlation stops before the views helper")


def wrong_types(binary):
    wrong = {
        "action": (None, True, False, 0, -1, 1.5, [], ["preview"], {}, {"action": "x"}),
        "language": (None, True, False, 0, 1.5, [], ["en-US"], {}, {"language": ""}),
        "projectRoot": (None, True, False, 0, -1.75, [], ["/srv"], {}, {"projectRoot": "/"}),
        "entry": (None, True, False, 0, 1e3, [], ["index.html"], {}, {"entry": "x"}),
        "outputDir": (None, False, True, 0, 0.5, [], ["out"], {}, {"outputDir": "o"}),
        "assetsRoot": (None, True, False, -0.0, 7, [], ["assets"], {}, {"assetsRoot": "a"}),
    }
    for name, values in wrong.items():
        for item in values:
            case(binary, request(**{name: item}), False,
                 label=f"required {name} must be STRING, not {item!r}")
    for item in (None, True, False, 0, 1.5, "", "{}", [], [{}], ["options"]):
        case(binary, request(options=item), False,
             label=f"present options must be OBJECT, not {item!r}; absent means NULL")


def options_members(binary):
    value = request()
    del value["options"]
    case(binary, value, label="absent options yields NULL")
    for content in ({}, {"target": "web"}, {"nested": {"deep": [{"x": [1, 2.5, None]}]}},
                    {"": 0, "\u0000": [], "\u4e2d\U0001f600": {"a": {"b": {}}}},
                    {"action": None, "entry": [], "options": "not-an-object"},
                    {"unknownSelector": True, "timeoutMs": "1e3"}):
        case(binary, request(options=content), label="options OBJECT content stays opaque")
    value = request()
    ordered = dict(reversed(list(value.items())))
    expect(binary, encode(ordered), expected=value,
           label="field order does not matter for the view lookup")


def decoded_keys(binary):
    value = request()
    aliases = encode(request())
    raw = aliases
    for name in FIELDS:
        old = encode(name) + b":"
        alias = escaped_ascii(name) + b":"
        replacement = encode(value[name])
        require(raw.count(old + replacement) == 1,
                f"ambiguous decoded key alias fixture for {name}")
        expect(binary, raw.replace(old + replacement, alias + replacement, 1), expected=value,
               label=f"complete decoded key alias {name}")
        aliases = aliases.replace(old + replacement, alias + replacement, 1)
    expect(binary, aliases, expected=value, label="all seven decoded key aliases")
    for name in REQUIRED:
        variants = [name + "X", name + "\x00", name + "\x00ignored", name.upper(),
                    "x" + name]
        if name.lower() != name:
            variants.append(name.lower())
        for changed in variants:
            require(changed != name, "variant must differ from the exact key")
            altered = request()
            altered[changed] = altered.pop(name)
            expect(binary, encode(altered), envelope="PRE_REJECT",
                   label=f"unknown decoded root key {changed!r} stops before views")
    for name in REQUIRED:
        for mode in ("missing", "wrong"):
            altered = request()
            original = altered.pop(name)
            if mode == "wrong":
                altered[name] = None
            altered["options"] = {"deep": [{name: original}], name: original}
            case(binary, altered, False,
                 label=f"nested {name} cannot supply the {mode} root field")
    # Only options is optional. An opaque argv subtree cannot supply it.
    absent = request()
    del absent["options"]
    absent["argv"] = [{"options": {"nested": True}}]
    case(binary, absent, label="absent options ignores a nested lookalike")
    shadow = {"action": 0, "language": [], "projectRoot": False,
              "assetsRoot": {"assetsRoot": "shadow"}}
    value = request()
    value["options"] = {"nested": [shadow], "direct": shadow}
    for order in (("options", "assetsRoot", "outputDir", "entry", "projectRoot",
                   "language", "action", "protocol", "sessionId", "lease"),
                  ("lease", "options", "assetsRoot", "entry", "outputDir",
                   "projectRoot", "language", "sessionId", "action", "protocol")):
        ordered = {name: value[name] for name in (*order, "timeoutMs", "stdinPresent", "argv")}
        case(binary, ordered, label="nested shadow subtrees skipped around direct fields")


def opaque_content(binary):
    controls = "".join(chr(code) for code in range(0, 32) if code != 0) + "\x7f"
    sentinels = ["", "unverified", "PREVIEW", "preview\u0000", "\u0000leading",
                 "pre\u0000fix", "trailing\u0000", "unknown-selector", controls,
                 "\u00e9", "e\u0301", "\u4e2d\U0001f600", "\u2028\u2029\ufeff",
                 "\u202eexact\u202c", "../relative", "/absolute", "C:\\windows",
                 "a" * 4000, "--flag", "$(not-a-command)"]
    for field in REQUIRED:
        for text in sentinels:
            for literal in (False, True):
                case(binary, request(**{field: text}), literal=literal,
                     label=f"{field} content stays opaque and byte-exact, literal={literal}")
    # Raw escaped spelling: decoded NUL, a surrogate-pair code point and a
    # two-byte escape producing a literal backslash followed by the text u0000.
    value = request(action="", language="\U0001f600\u4e2d", entry="\u0000",
                    assetsRoot="a" + chr(0) + "b", projectRoot="c\\u0000d")
    raw = spelling(value, "language", br'"\ud83d\ude00\u4e2d"')
    expect(binary, raw, expected=value,
           label="escaped spelling and decoded NUL/Unicode bytes survive unchanged")
    semantic = request(action="unverified", language="zz", projectRoot="relative/path",
                       entry="../../etc/passwd", outputDir="relative-out",
                       assetsRoot="missing-assets")
    case(binary, semantic,
         label="unknown selector and path spellings pass only the type slice")
    legacy = request(timeoutMs="wrong", stdinPresent="wrong", argv=["-x", {"argv": []}])
    case(binary, legacy, label="timeoutMs/stdinPresent/argv stay outside these views")
    extra = request()
    extra["options"] = {"closed": False}
    case(binary, extra, label="unknown options descendants stay opaque")


def earlier_stages(binary):
    value = request()
    expected = copy.deepcopy(value)
    bad_envelope = copy.deepcopy(value)
    bad_envelope["protocol"] = "qfli-toolchain/2"
    expect(binary, encode(bad_envelope), envelope="PRE_REJECT",
           label="envelope rejection cannot invoke the views helper")
    unknown_root = copy.deepcopy(value)
    unknown_root["unknown"] = 1
    expect(binary, encode(unknown_root), envelope="PRE_REJECT",
           label="closed-root rejection cannot invoke the views helper")
    bad_session = copy.deepcopy(value)
    bad_session["sessionId"] = bad_session["sessionId"].upper()
    expect(binary, encode(bad_session), envelope="PRE_REJECT",
           label="correlation failure cannot invoke the views helper")
    duplicate = encode(value)[:-1] + b',"\\u0061ction":"other"}'
    expect(binary, duplicate, parser="INVALID", label="decoded duplicate stops at syntax")
    expect(binary, b"", parser="INVALID", label="empty input stops at syntax")
    expect(binary, b'"\xff"', parser="INVALID", label="invalid UTF-8 stops at syntax")
    expect(binary, encode(value), expected=expected,
           label="full composition reaches the views helper only after both checks")


def write_owned(path, payload):
    require(len(payload) <= 65536, "small real-file fixture raw budget")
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
    with open(path, "rb") as stream:
        payload = stream.read()
    return (metadata.st_dev, metadata.st_ino, metadata.st_mode, metadata.st_uid,
            metadata.st_gid, metadata.st_nlink, metadata.st_size,
            metadata.st_mtime_ns, metadata.st_ctime_ns, payload)


def real_file_composition(binary, output):
    # Stage-transition sentinels only. The full reader, syntax and envelope
    # corpora remain separate; every stage here calls its real object.
    with tempfile.TemporaryDirectory(prefix="views owned ", dir=output) as name:
        fixtures = Path(name)
        good = request(entry="", action="\u4e2d\U0001f600")
        no_options = request()
        del no_options["options"]
        bad_action = request(action=None)
        bad_options = request(options=[{"target": "web"}])
        missing = request()
        del missing["entry"]
        duplicate = encode(request())[:-1] + b',"\\u0070rojectRoot":"/other"}'
        vectors = (
            ("valid spaces \u4e2d\U0001f600.json", encode(good), "OK", "OK", "OK", good),
            ("absent options.json", encode(no_options), "OK", "OK", "OK", no_options),
            ("bad action.json", encode(bad_action), "OK", "OK", "BAD_REQUEST", None),
            ("bad options.json", encode(bad_options), "OK", "OK", "BAD_REQUEST", None),
            ("missing entry.json", encode(missing), "OK", "OK", "BAD_REQUEST", None),
            ("empty.json", b"", "INVALID", "NOT_RUN", "NOT_RUN", None),
            ("invalid utf8.json", b'"\xff"', "INVALID", "NOT_RUN", "NOT_RUN", None),
            ("decoded duplicate.json", duplicate, "INVALID", "NOT_RUN", "NOT_RUN", None),
            ("bad envelope.json", encode(request(protocol="wrong")), "OK", "PRE_REJECT",
             "NOT_RUN", None),
        )
        for filename, payload, parser, envelope, views, expected in vectors:
            path = fixtures / filename
            write_owned(path, payload)
            before = fingerprint(path)
            expect(binary, outcome=views, expected=expected, reader="OK", parser=parser,
                   envelope=envelope, arguments=("--file", path),
                   label=f"real reader -> parser -> envelope -> views: {filename}")
            require(fingerprint(path) == before,
                    "composition changed source inode/metadata/bytes")
        unsafe = fixtures / "unsafe mode.json"
        write_owned(unsafe, encode(good))
        os.chmod(unsafe, 0o644)
        require(stat.S_IMODE(unsafe.stat().st_mode) == 0o644, "unsafe mode not applied")
        before = fingerprint(unsafe)
        expect(binary, reader="INVALID", parser="NOT_RUN", arguments=("--file", unsafe),
               label="reader unsafe mode stops all later stages")
        require(fingerprint(unsafe) == before, "unsafe source was mutated")
        expect(binary, reader="IO", parser="NOT_RUN", arguments=("--file", fixtures / "missing.json"),
               label="reader IO failure stops all later stages")


def main():
    global DEADLINE
    if len(sys.argv) != 3:
        raise SystemExit("Usage: test_toolchain_request_views.py HARNESS OUTPUT_DIR")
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
                       "null_checks": 3, "allocations": 0},
            "NULL/borrowed lifetime/immutability self-check")
    required_presence(binary)
    wrong_types(binary)
    options_members(binary)
    decoded_keys(binary)
    opaque_content(binary)
    earlier_stages(binary)
    real_file_composition(binary, output)
    require(time.monotonic() < DEADLINE, "views suite exceeded its 180s deadline")
    print(f"PASS: {INVOCATIONS} bounded real views-harness invocations; six required STRINGs "
          "and optional OBJECT options, exact decoded keys, opaque byte-exact content, "
          "zeroed failures, NULL arguments, immutable borrowed-document lifetimes, "
          "allocation-free checks and silent test-only framing. Small owned-0600 "
          "reader/parser/envelope/views sentinels verify stage counts and raw-input "
          "destruction. No selector, path, options-schema, admission, driver-event, "
          "Android-runtime or release acceptance.", flush=True)


if __name__ == "__main__":
    main()
