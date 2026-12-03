#!/usr/bin/env python3
"""Hosted envelope boundary tests, not driver events or package admission.

A46 source: Next 67b384e0be946af43796852ceb920f15ee0b5c42, implement.md
section 10. Only lexical envelope acceptance is implemented here. Catalog,
installed facts, accepted-event correlation and semantic outcomes are separate
future gates. All parser/checker calls execute the actual production objects.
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


PROTOCOL = "qfli-toolchain/1"
SESSION = "0123456789abcdef0123456789abcdef"
DIGEST = SESSION * 2
SEMANTIC_KEYS = (
    "action", "language", "projectRoot", "entry", "outputDir", "assetsRoot",
    "timeoutMs", "stdinPresent", "argv", "options",
)
ROOT_KEYS = ("protocol", "sessionId", "lease", *SEMANTIC_KEYS)
LEASE_KEYS = ("packageName", "longVersionCode", "abi", "manifestSha256")
# Frozen extension suffixes are script/pyflow, not repository names lua/python.
EXTENSION_IDS = tuple(f"com.azurekiln.qfli.{suffix}.toolchain" for suffix in (
    "cpp", "dart", "go", "java", "json", "script", "note", "pyflow", "rust", "sql", "web",
))
FRAME_BEGIN = b"QFLI_ENVELOPE_TEST/1\n"
FRAME_END = b"\nEND_QFLI_ENVELOPE_TEST/1\n"
DEADLINE = 0.0
INVOCATIONS = 0


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def encode(value):
    return json.dumps(value, ensure_ascii=True, separators=(",", ":"),
                      allow_nan=False).encode("ascii")


def request():
    return {
        "protocol": PROTOCOL,
        "sessionId": SESSION,
        "lease": {
            "packageName": "com.azurekiln.qfli.web.toolchain",
            "longVersionCode": "1",
            "abi": "x86_64",
            "manifestSha256": DIGEST,
        },
    }


def identity(value):
    """Independent expected decoded bytes; this does not reimplement grammar."""
    lease = value["lease"]
    return {"protocol": value["protocol"], "sessionId": value["sessionId"],
            **{name: lease[name] for name in LEASE_KEYS}}


def no_duplicate_report_keys(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate key in test-only report: {key!r}")
        result[key] = value
    return result


def child(binary, arguments=("--stdin",), source=b"", environment=None):
    global INVOCATIONS
    remaining = DEADLINE - time.monotonic()
    require(remaining > 0, "envelope suite exceeded 180s deadline")
    INVOCATIONS += 1
    try:
        return subprocess.run(
            [str(binary), *map(str, arguments)], input=source,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            env=environment, timeout=min(10, remaining), check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"envelope child exceeded deadline: {arguments!r}") from error


def invoke(binary, arguments=("--stdin",), source=b"", environment=None):
    completed = child(binary, arguments, source, environment)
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
    # json.loads alone tolerates whitespace. Byte-exact canonical framing also
    # catches extra library whitespace/diagnostics before, inside or after it.
    require(isinstance(report, dict) and raw == FRAME_BEGIN + encode(report) + FRAME_END,
            "unexpected bytes/whitespace in test-only stdout framing")
    return report


def expect(binary, source=b"", outcome="OK", expected=None, *, parser="OK",
           reader="NOT_RUN", arguments=("--stdin",), environment=None, label=""):
    report = invoke(binary, arguments, source, environment)
    reader_calls = int(reader != "NOT_RUN")
    parser_calls = int(reader in ("NOT_RUN", "OK"))
    checker_calls = int(parser_calls == 1 and parser == "OK")
    checker = outcome if checker_calls else "NOT_RUN"
    fields = {}
    if checker == "OK":
        require(expected is not None, "success needs independent expected correlation bytes")
        fields = {name: {"length": len(text.encode("utf-8")),
                         "hex": text.encode("utf-8").hex()}
                  for name, text in expected.items()}
    wanted = {
        "reader": reader, "parser": parser, "checker": checker,
        "calls": {"reader": reader_calls, "parser": parser_calls, "checker": checker_calls},
        "raw_destroyed": bool(parser_calls), "cleared": checker != "OK",
        "allocations": 0, "fields": fields,
    }
    require(report == wanted, f"{label}: stage/view mismatch:\n{report!r}\n!=\n{wanted!r}")
    return report


def case(binary, value, good=True, label=""):
    return expect(binary, encode(value), "OK" if good else "PRE_REJECT",
                  identity(value) if good else None, label=label)


def replace_member_key(raw, name, spelling):
    old = encode(name) + b":"
    require(raw.count(old) == 1, f"ambiguous raw key fixture: {name}")
    return raw.replace(old, spelling + b":", 1)


def escape_ascii(text):
    require(all(ord(char) < 128 for char in text), "ASCII escape fixture input")
    return b'"' + "".join(f"\\u{ord(char):04x}" for char in text).encode("ascii") + b'"'


def package_case(binary, package, good=True, spelling=None, label="A46"):
    value = request()
    value["lease"]["packageName"] = package
    raw = encode(value)
    if spelling is not None:
        old = encode(package)
        require(raw.count(old) == 1, "ambiguous package spelling fixture")
        raw = raw.replace(old, spelling, 1)
    return expect(binary, raw, "OK" if good else "PRE_REJECT",
                  identity(value) if good else None, label=f"{label}: {package!r}")


def package_vectors(binary):
    positives = (
        "a.b", "A.B0_", "com.Example_tool.V2", "a.class", "a.z_09", "Z.A0_",
        *EXTENSION_IDS, "org.example.other", "com.azurekiln.qfli.webforge",
        "com.azurekiln.qflistudio", "android.app", "a.B", "a.b",
        "a." + "a" * 220, "a." + "a" * 221, "a" * 221 + ".b", "a." * 111 + "a",
    )
    require(len(EXTENSION_IDS) == 11 and len(set(EXTENSION_IDS)) == 11,
            "frozen eleven-ID fixture changed")
    for package in positives:
        package_case(binary, package)
    # The release testApk 200-character limit is not a lease limit. Exercise
    # every byte length in the explicitly permitted 201..223 interval.
    for length in range(201, 224):
        package = "a." + "b" * (length - 2)
        require(len(package.encode()) == length, "A46 decoded boundary fixture")
        package_case(binary, package, label=f"A46 lease length {length}")
    for length in (224, 256):
        package_case(binary, "a." + "a" * (length - 2), good=False)
    package_case(binary, "a.b", spelling=b'"\\u0061\\u002eb"')
    for length in (223, 224):
        package = "a." + "a" * (length - 2)
        spelling = escape_ascii(package)
        require(len(spelling) - 2 == length * 6, "fully escaped A46 length fixture")
        package_case(binary, package, length == 223, spelling, "A46 all escapes")
    negatives = (
        "", "a", "ab", "android", ".a", "a.", "a..b", ".", "..", "a.b.",
        "1a.b", "_a.b", "a.1b", "a._b", "a.$b", "a.b-c", "a.b+c",
        "a/b", "a\\b", "a:b", 'a."b', " a.b", "a.b ", "a. b", "a.b\r\n",
        "\u00e9.b", "a.\u4e2d", "\uff21.b", "a.\uff42", "a\uff0eb", "a.\u2028b",
        "a.\u2029b", "a.\U0001f600", "a.e\u0301", "a.b\u00a0", "\ufeffa.b",
    )
    for package in negatives:
        package_case(binary, package, False)
    # Complete C0 + DEL coverage at the start, inside and after a valid prefix.
    # JSON escapes keep these syntactically valid: rejection belongs here.
    for code in (*range(32), 127):
        for package in (chr(code) + "a.b", "a.b" + chr(code) + "c", "a.b" + chr(code)):
            package_case(binary, package, False)
    for punctuation in '!"#$%&\'()*+,-/:;<=>?@[\\]^`{|}~':
        package_case(binary, "a.b" + punctuation + "c", False)
    # Explicit escaped punctuation/whitespace cannot bypass the decoded grammar.
    for code in (0, 9, 10, 13, 32, 47, 92, 127):
        package = "a.b" + chr(code)
        package_case(binary, package, False,
                     b'"a.b\\u' + f"{code:04x}".encode() + b'"')
    for package in ("\u00e9.b", "a.\u4e2d", "a\uff0eb", "a.\U0001f600"):
        value = request()
        value["lease"]["packageName"] = package
        raw = json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        expect(binary, raw, "PRE_REJECT", label="A46 literal non-ASCII")


def closed_schema_and_types(binary):
    base = request()
    case(binary, base, label="minimal correlation-only request; all semantics absent")
    for root in (None, True, False, 0, 1.25, "text", [], [base], {}):
        case(binary, root, False, "root must be OBJECT with correlation")
    for name in ("protocol", "sessionId", "lease"):
        value = request()
        del value[name]
        case(binary, value, False, f"missing root {name}")
    for name in LEASE_KEYS:
        value = request()
        del value["lease"][name]
        case(binary, value, False, f"missing lease {name}")

    nonstrings = (None, True, False, 0, 1, 1.5, [], ["x"], {}, {"x": "x"})
    for name in ("protocol", "sessionId"):
        for wrong in nonstrings:
            value = request()
            value[name] = wrong
            case(binary, value, False, f"wrong type root {name}")
    for wrong in (*nonstrings[:8], "object is required", [base["lease"]], {}, {"unknown": None}):
        value = request()
        value["lease"] = wrong
        case(binary, value, False, "wrong type or incomplete closed lease")
    for name in LEASE_KEYS:
        for wrong in nonstrings:
            value = request()
            value["lease"][name] = wrong
            case(binary, value, False, f"wrong type lease {name}")

    for name in (*LEASE_KEYS, "", "unknown", "event", "seq", "lease.extra", "Protocol", "LEASE"):
        value = request()
        value[name] = None
        case(binary, value, False, f"closed root unknown {name!r}")
    for name in (*SEMANTIC_KEYS, "protocol", "sessionId", "lease", "", "unknown"):
        value = request()
        value["lease"][name] = None
        case(binary, value, False, f"closed lease unknown {name!r}")
    # Every allowed key must be compared by decoded byte length, not strcmp
    # on a NUL-truncated prefix, case folding, trimming or prefix matching.
    for name in ROOT_KEYS:
        for changed in (name + "\x00", name + "X", name.upper()):
            value = request()
            # Keep correlation valid even under a broken prefix/C-string
            # lookup, so rejection cannot be masked by a wrong-type value.
            value[changed] = copy.deepcopy(value.get(name))
            case(binary, value, False, f"closed root key {changed!r}")
    for name in LEASE_KEYS:
        for changed in (name + "\x00", name + "X", name.upper()):
            value = request()
            value["lease"][changed] = value["lease"][name]
            case(binary, value, False, f"closed lease key {changed!r}")

    full = request()
    full.update({name: None for name in SEMANTIC_KEYS})
    raw = encode(full)
    for name in (*ROOT_KEYS, *LEASE_KEYS):
        alias = replace_member_key(raw, name, escape_ascii(name))
        expect(binary, alias, expected=identity(full), label=f"decoded alias key {name}")
    all_aliases = raw
    for name in (*ROOT_KEYS, *LEASE_KEYS):
        all_aliases = replace_member_key(all_aliases, name, escape_ascii(name))
    expect(binary, all_aliases, expected=identity(full), label="all decoded key aliases")
    for name in ("protocol", "sessionId", *LEASE_KEYS):
        text = identity(base)[name]
        escaped = encode(base).replace(encode(text), escape_ascii(text), 1)
        expect(binary, escaped, expected=identity(base), label=f"decoded correlation value {name}")
    expect(binary, encode(base).replace(encode(PROTOCOL), b'"qfli-toolchain\\/1"', 1),
           expected=identity(base), label="escaped protocol slash")


def correlation_values(binary):
    for protocol in ("", "qfli-toolchain/2", "QFLI-toolchain/1", " " + PROTOCOL,
                     PROTOCOL + " ", PROTOCOL + "\n", PROTOCOL + "\x00",
                     PROTOCOL + "\x00ignored", "\x00" + PROTOCOL, PROTOCOL + "\u00e9"):
        value = request()
        value["protocol"] = protocol
        case(binary, value, False, "exact protocol STRING")
    for name, length in (("sessionId", 32), ("manifestSha256", 64)):
        for text in ("0" * length, "f" * length, ("0123456789abcdef" * 4)[:length]):
            value = request()
            (value if name == "sessionId" else value["lease"])[name] = text
            case(binary, value, label=f"{name} lowercase hex exact boundary")
        bad = ("", "a" * (length - 1), "a" * (length + 1), "A" * length,
               "a" * (length - 1) + "g", "-" + "a" * (length - 1),
               "a" * (length - 1) + "\x00", "a" * length + "\x00ignored",
               " " + "a" * (length - 1), "a" * (length - 1) + "\n",
               "\u00e9" + "a" * (length - 2), "\uff41" * length)
        for text in bad:
            value = request()
            (value if name == "sessionId" else value["lease"])[name] = text
            case(binary, value, False, f"{name} complete decoded lowercase hex")

    for version in ("1", "9", "10", "999999999999999999", "1000000000000000000",
                    "9007199254740993", "9223372036854775806", "9223372036854775807"):
        value = request()
        value["lease"]["longVersionCode"] = version
        case(binary, value, label="positive decimal STRING preserved without conversion")
    for version in ("", "0", "00", "01", "+1", "-1", "1.0", "1e0", "1E+0", " 1", "1 ",
                    "1\n", "1\r", "1\t", "\u0661", "\uff11", "1\x00", "1\x00" + "0" * 17,
                    "9223372036854775808", "9999999999999999999", "10000000000000000000",
                    "1_0", "0x1"):
        value = request()
        value["lease"]["longVersionCode"] = version
        case(binary, value, False, "canonical int64-positive decimal string boundary")
    # Distinguish JSON numbers/lexemes from decimal strings, even if exact.
    for number in (b"1", b"1.0", b"1e0", b"9223372036854775807"):
        raw = encode(request()).replace(b'"longVersionCode":"1"', b'"longVersionCode":' + number)
        expect(binary, raw, "PRE_REJECT", label="numeric version cannot coerce to STRING")
    for abi in ("", "arm64-v8a", "armeabi-v7a", "x64", "amd64", "X86_64", "x86_64 ",
                " x86_64", "x86_64\x00", "x86_64\x00arm64-v8a", "x86_64\n"):
        value = request()
        value["lease"]["abi"] = abi
        case(binary, value, False, "actual native x86_64 compiled identity only")


def semantics_and_shadowing(binary):
    # Every known semantic key may be omitted or contain any valid JSON type.
    # No semantic authorisation, path validation or accepted event is faked.
    values = (None, True, False, 17, 1.25, 1e30, "", "bad\x00value", [],
              [None, "x\x00y", {"unknown": True}], {"unknown": [1, {"nested": 2}]})
    full = request()
    full.update({name: {"unused": "\x00"} for name in SEMANTIC_KEYS})
    case(binary, full, label="all known semantic keys are opaque")
    for name in SEMANTIC_KEYS:
        absent = copy.deepcopy(full)
        del absent[name]
        case(binary, absent, label=f"semantic {name} may be absent")
        for anything in values:
            value = request()
            value[name] = anything
            case(binary, value, label=f"semantic {name} any JSON value")
    value = request()
    value.update({"action": "unknown-action", "language": None,
                  "projectRoot": "../not/absolute", "entry": "index\x00.html",
                  "outputDir": False, "assetsRoot": [], "stdinPresent": "wrong type",
                  "argv": ["arg\x00tail", {"unknown": None}],
                  "options": {"unadvertised": [False, {"other": 1.5}]}})
    for number in (b"1.5", b"1e3", b"-0.50E+02", b"1e999999999999999999"):
        raw = encode(value)[:-1] + b',"timeoutMs":' + number + b"}"
        expect(binary, raw, expected=identity(value), label="semantic NUL/decimal/exponent passes")

    shadow = {"protocol": "wrong", "sessionId": "not-hex", "lease": {
        "packageName": "invalid", "longVersionCode": "0", "abi": "arm64-v8a",
        "manifestSha256": "bad"}}
    for semantic in SEMANTIC_KEYS:
        value = request()
        value[semantic] = [shadow, {"deep": shadow}]
        # Put nested shadows before, between and after root correlation fields.
        for order in ((semantic, "protocol", "sessionId", "lease"),
                      ("lease", "sessionId", semantic, "protocol")):
            ordered = {name: value[name] for name in order}
            case(binary, ordered, label="nested invalid fields cannot shadow direct members")
    for root_name in ("protocol", "sessionId", "lease"):
        for replacement in ("missing", "wrong"):
            value = request()
            original = value.pop(root_name)
            if replacement == "wrong":
                value[root_name] = None
            value["options"] = {root_name: original}
            value["argv"] = [{"deep": {root_name: original}}]
            case(binary, value, False, f"nested {root_name} cannot supply direct {replacement} field")
    for lease_name in LEASE_KEYS:
        for replacement in ("missing", "wrong"):
            value = request()
            original = value["lease"].pop(lease_name)
            if replacement == "wrong":
                value["lease"][lease_name] = {lease_name: original}
            value["options"] = {"lease": {lease_name: original}, lease_name: original}
            case(binary, value, False, f"nested {lease_name} cannot supply direct lease member")
    value = request()
    value["lease"] = dict(reversed(list(value["lease"].items())))
    value = dict(reversed(list(value.items())))
    case(binary, value, label="root and lease order independent")


def decoded_duplicates_stay_parser_stage(binary):
    raw = encode(request())
    for name in ("protocol", "sessionId", "lease"):
        for spelling in (encode(name), escape_ascii(name)):
            duplicate = raw[:-1] + b"," + spelling + b":" + encode(request()[name]) + b"}"
            expect(binary, duplicate, parser="INVALID", label=f"decoded root duplicate {name}")
    for name in LEASE_KEYS:
        for spelling in (encode(name), escape_ascii(name)):
            duplicate = raw.replace(b'"lease":{', b'"lease":{' + spelling + b":" +
                                    encode(request()["lease"][name]) + b",", 1)
            expect(binary, duplicate, parser="INVALID", label=f"decoded lease duplicate {name}")
    for tail in (b',"entry":null,"\\u0065ntry":[]}',
                 b',"options":{"arbitrary":0,"\\u0061rbitrary":1}}',
                 b',"options":[{"deep":{"x":0,"\\u0078":1}}]}',
                 b',"unknown":true,"options":{"x":0,"x":1}}'):
        expect(binary, raw[:-1] + tail, parser="INVALID",
               label="duplicates at any depth reject before checker")


def compiled_identity_is_not_selectable(binary):
    selectors = ("ABI", "ANDROID_ABI", "CMAKE_ANDROID_ARCH_ABI", "EXPECTED_ABI",
                 "QFLI_ABI", "QFLI_COMPILED_ABI", "QFLI_TARGET_ABI", "QFLI_REQUEST_ABI")
    for bogus in ("arm64-v8a", "x86_64", "bogus"):
        environment = os.environ.copy()
        environment.update({name: bogus for name in selectors})
        for abi in ("x86_64", "arm64-v8a"):
            value = request()
            value["lease"]["abi"] = abi
            expect(binary, encode(value), "OK" if abi == "x86_64" else "PRE_REJECT",
                   identity(value) if abi == "x86_64" else None, environment=environment,
                   label=f"environment {bogus!r} cannot select compiled ABI")
    usage = (b"test envelope harness: usage: --stdin | --file PATH | --self-check "
             b"(no ABI selector)\n")
    for arguments in (("--abi", "arm64-v8a"), ("--stdin", "arm64-v8a"),
                      ("--compiled-abi=x86_64",), ("arm64-v8a",)):
        completed = child(binary, arguments, encode(request()))
        require(completed.returncode == 1 and completed.stdout == b"" and completed.stderr == usage,
                "test harness accepted an ABI argument or emitted a driver report")


def write_owned(path, payload):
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
    # This is deliberately not another reader fault matrix or JSON corpus.
    # Each fixture isolates the transition to the next actual stage.
    with tempfile.TemporaryDirectory(prefix="envelope owned ", dir=output) as name:
        fixtures = Path(name)
        valid = request()
        semantic = request()
        semantic.update({"entry": "index\x00.html", "argv": ["a\x00b"], "timeoutMs": 1.5,
                         "options": {"unknown": [None, {}]}})
        rejected = request()
        rejected["lease"]["packageName"] = "1bad.package"
        duplicate = encode(valid)[:-1] + b',"\\u0070rotocol":"qfli-toolchain/1"}'
        vectors = (
            ("valid spaces \u4e2d\U0001f600.json", encode(valid), "OK", "OK", identity(valid)),
            ("semantic.json", encode(semantic), "OK", "OK", identity(semantic)),
            ("empty.json", b"", "INVALID", "NOT_RUN", None),
            ("invalid utf8.json", b'"\xff"', "INVALID", "NOT_RUN", None),
            ("duplicate.json", duplicate, "INVALID", "NOT_RUN", None),
            ("bad envelope.json", encode(rejected), "OK", "PRE_REJECT", None),
        )
        for filename, payload, parser, checker, expected in vectors:
            path = fixtures / filename
            write_owned(path, payload)
            before = fingerprint(path)
            expect(binary, outcome=checker, expected=expected, reader="OK", parser=parser,
                   arguments=("--file", path), label=f"real reader -> parser -> checker: {filename}")
            require(fingerprint(path) == before, "composition changed source inode/metadata/bytes")
        unsafe = fixtures / "unsafe mode.json"
        write_owned(unsafe, encode(valid))
        os.chmod(unsafe, 0o644)
        require(stat.S_IMODE(unsafe.stat().st_mode) == 0o644, "unsafe mode fixture not applied")
        before = fingerprint(unsafe)
        expect(binary, reader="INVALID", parser="NOT_RUN", outcome="NOT_RUN",
               arguments=("--file", unsafe), label="unsafe reader failure stops both later stages")
        require(fingerprint(unsafe) == before, "unsafe source was mutated")
        expect(binary, reader="IO", parser="NOT_RUN", outcome="NOT_RUN",
               arguments=("--file", fixtures / "missing.json"), label="reader IO stops later stages")


def main():
    global DEADLINE
    if len(sys.argv) != 3:
        raise SystemExit("Usage: test_toolchain_request_envelope.py HARNESS OUTPUT_DIR")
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
    require(report == {"self_check": "OK", "iterations": 64, "free_orders": 2,
                       "null_checks": 3, "allocations": 0}, "null/clear/borrowed lifetime self-check")
    package_vectors(binary)
    closed_schema_and_types(binary)
    correlation_values(binary)
    semantics_and_shadowing(binary)
    decoded_duplicates_stay_parser_stage(binary)
    compiled_identity_is_not_selectable(binary)
    real_file_composition(binary, output)
    require(time.monotonic() < DEADLINE, "envelope suite exceeded 180s deadline")
    print(f"PASS: {INVOCATIONS} bounded real envelope harness invocations; A46 decoded package "
          "grammar, closed root/lease, correlation, opaque semantics, direct-child shadowing, "
          "duplicate syntax stage, NULL/output clearing, independent borrowed lifetimes, "
          "allocation-free checks, exact silent-library framing and owned-0600 reader/parser/"
          "checker composition with destroyed raw input. Actual Linux x86_64 only; "
          "no Android runtime, driver-event or installed-identity acceptance.", flush=True)


if __name__ == "__main__":
    main()
