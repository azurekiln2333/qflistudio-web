#!/usr/bin/env python3
"""Hosted behavioral tests for the real C11 JSON syntax library."""

import json
import subprocess
import sys
import time
from pathlib import Path


MAX_INPUT = 65536
KIND_NAMES = {"OBJECT", "ARRAY", "STRING", "NUMBER", "TRUE", "FALSE", "NULL"}


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def run(binary, arguments=(), source=b"", timeout=8):
    try:
        completed = subprocess.run(
            [str(binary), *arguments],
            input=source,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=timeout,
            check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"harness exceeded {timeout}s: {arguments!r}") from error
    require(completed.returncode == 0,
            f"harness exit {completed.returncode}; stderr={completed.stderr[-4000:]!r}")
    require(completed.stderr == b"", f"unexpected stderr: {completed.stderr[-4000:]!r}")
    try:
        return json.loads(completed.stdout)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"harness did not emit one JSON report: {completed.stdout[-1000:]!r}") from error


def parse_ok(binary, source, timeout=8):
    report = run(binary, source=source, timeout=timeout)
    require(report.get("result") == "OK", f"expected valid JSON: {source[:160]!r}: {report}")
    tokens = report.get("tokens")
    require(isinstance(tokens, list) and tokens, f"missing root token: {report}")
    validate_tree(tokens)
    return tokens


def parse_invalid(binary, source, expected="INVALID"):
    report = run(binary, source=source)
    require(report == {"result": expected, "tokens": []},
            f"expected {expected} for {source[:100]!r}: {report}")


def validate_tree(tokens):
    """Check flat preorder indices, parents, subtree ends, and object pairs."""
    count = len(tokens)
    require(count <= MAX_INPUT, f"token count exceeds input bound: {count}")
    for index, token in enumerate(tokens):
        require(token.get("kind") in KIND_NAMES, f"unknown token kind at {index}: {token}")
        require(token.get("subtree_end", 0) > index and token["subtree_end"] <= count,
                f"invalid exclusive subtree end at {index}: {token}")
        if index == 0:
            require(token.get("parent") is None and token["subtree_end"] == count,
                    f"invalid root token: {token}")
        else:
            parent = token.get("parent")
            require(isinstance(parent, int) and 0 <= parent < index,
                    f"invalid parent index at {index}: {token}")
            require(tokens[parent]["kind"] in ("OBJECT", "ARRAY"),
                    f"scalar parent at {index}: {token}")
            require(index < tokens[parent]["subtree_end"],
                    f"token lies outside parent subtree at {index}: {token}")
        text = token.get("hextext")
        if token["kind"] in ("STRING", "NUMBER"):
            require(isinstance(text, str) and len(text) == token.get("length", -1) * 2,
                    f"bad length-aware text at {index}: {token}")
            try:
                bytes.fromhex(text)
            except ValueError as error:
                raise AssertionError(f"bad hex text at {index}: {token}") from error
            if token["kind"] == "NUMBER":
                require(token["length"] > 0, f"empty number token: {token}")
        else:
            require(text is None and token.get("length") == 0,
                    f"non-text token has text: {token}")
        if token["kind"] not in ("OBJECT", "ARRAY"):
            require(token["subtree_end"] == index + 1,
                    f"scalar token has descendants: {token}")

    for parent_index, parent in enumerate(tokens):
        if parent["kind"] not in ("OBJECT", "ARRAY"):
            continue
        child_index = parent_index + 1
        child_number = 0
        while child_index < parent["subtree_end"]:
            child = tokens[child_index]
            require(child.get("parent") == parent_index,
                    f"non-contiguous child at {child_index}: {child}")
            if parent["kind"] == "OBJECT":
                require(child_number % 2 == 0 and child["kind"] == "STRING",
                        f"object key is not a string at {child_index}: {child}")
                value_index = child["subtree_end"]
                require(value_index < parent["subtree_end"],
                        f"object key has no value at {child_index}")
                value = tokens[value_index]
                require(value.get("parent") == parent_index,
                        f"object value has wrong parent at {value_index}: {value}")
                child_index = value["subtree_end"]
                child_number += 2
            else:
                child_index = child["subtree_end"]
                child_number += 1
        require(child_index == parent["subtree_end"],
                f"container children do not end at subtree boundary: {parent}")


def expect_tree(binary, source, expected):
    tokens = parse_ok(binary, source)
    actual = [(token["kind"], token["parent"], token["subtree_end"],
               token["hextext"], token["length"]) for token in tokens]
    require(actual == expected, f"token tree mismatch for {source!r}:\n{actual!r}\n!=\n{expected!r}")


def expect_text(binary, source, expected, kind="STRING"):
    tokens = parse_ok(binary, source)
    require(len(tokens) == 1 and tokens[0]["kind"] == kind and
            tokens[0]["length"] == len(expected) and
            bytes.fromhex(tokens[0]["hextext"]) == expected,
            f"text/lexeme changed for {source[:100]!r}: {tokens}")


def valid_syntax(binary):
    scalars = [
        (b"null", "NULL"), (b"true", "TRUE"), (b"false", "FALSE"),
        (b'""', "STRING"), (b"0", "NUMBER"), (b"{}", "OBJECT"),
        (b"[]", "ARRAY"),
    ]
    for source, kind in scalars:
        tokens = parse_ok(binary, source)
        require(len(tokens) == 1 and tokens[0]["kind"] == kind,
                f"wrong scalar/root kind for {source!r}: {tokens}")

    for source in (b" \t\r\n null \t\r\n", b"[ ]", b'{ "x" : [ ] }',
                   b'[{},[],{"":[]},""]', b'{"x":{"a":1},"y":{"a":2}}',
                   b'{"x":1,"nested":{"x":2}}',
                   b'{"a":0,"a\\u0000":1}', b'{"":0,"\\u0000":1}',
                   b'{"\xc3\xa9":0,"e\\u0301":1}'):
        parse_ok(binary, source)

    number_lexemes = (
        b"0", b"-0", b"123", b"-123", b"1.0", b"-0.50E+02", b"6e0", b"6E+1",
        b"-2.3e-4", b"1E-0", b"1e+0000000000000001", b"-0.00000000000000000001",
        b"1234567890123456789012345678901234567890", b"1e999999999999999999999999",
    )
    for source in number_lexemes:
        expect_text(binary, source, source, kind="NUMBER")

    source = b'{"n":-0,"s":"A\\n\\u0000\\uD83D\\uDE00","a":[true,null,{"x":[]}]} '
    expected = [
        ("OBJECT", None, 12, None, 0),
        ("STRING", 0, 2, "6e", 1),
        ("NUMBER", 0, 3, "2d30", 2),
        ("STRING", 0, 4, "73", 1),
        ("STRING", 0, 5, "410a00f09f9880", 7),
        ("STRING", 0, 6, "61", 1),
        ("ARRAY", 0, 12, None, 0),
        ("TRUE", 6, 8, None, 0),
        ("NULL", 6, 9, None, 0),
        ("OBJECT", 6, 12, None, 0),
        ("STRING", 9, 11, "78", 1),
        ("ARRAY", 9, 12, None, 0),
    ]
    expect_tree(binary, source, expected)

    # Empty decoded text remains distinguishable from absent token text.
    expect_text(binary, b'""', b"")
    expect_text(binary, rb'"\"\\\/\b\f\n\r\t\u0000\u007f"',
                b'"\\/\b\f\n\r\t\x00\x7f')
    expect_text(binary, rb'"\u0041\u00e9\u4e2d\uD83D\uDE00"',
                "A\u00e9\u4e2d\U0001f600".encode("utf-8"))
    for text in ("\u0080", "\u07ff", "\u0800", "\ud7ff", "\ue000", "\uffff",
                 "\U00010000", "\U0010ffff", "\ufeff", "\u2028\u2029"):
        encoded = text.encode("utf-8")
        expect_text(binary, b'"' + encoded + b'"', encoded)
        expect_text(binary, json.dumps(text, ensure_ascii=True).encode("ascii"), encoded)
    tokens = parse_ok(binary, b'{"a\\u0000x":0,"a\\u0000y":1}')
    keys = [bytes.fromhex(token["hextext"]) for token in tokens if token["kind"] == "STRING"]
    require(keys == [b"a\x00x", b"a\x00y"], "distinct NUL-containing keys were truncated")


def invalid_syntax(binary):
    invalid = [
        b"", b" ", b"\t\r\n", b"nullx", b"null true", b"{}[]", b"[0,]",
        b'{"x":1,}', b"{x:1}", b"{'x':1}", b"{\"x\" 1}", b"{\"x\":}",
        b"[1 2]", b"[", b"]", b"{", b"}", b"[1", b'["x"', b'{"x":null',
        b"/*comment*/null", b"//comment\nnull", b"TRUE", b"False", b"NULL", b"nul",
        b"\xef\xbb\xbfnull", b"\x00null", b"null\x00", b"[\x01]",
        b'"raw\nnewline"', b'"raw\ttab"', b'"raw\x00nul"', b'"unterminated',
        b'"\\', b'"\\u', b'"\\u0', b'"\\u00', b'"\\u000',
        b'"\\x41"', b'"\\v"', b'"\\u12xz"', b'"\\u123"',
        b'"\\uD800"', b'"\\uDC00"', b'"\\uD800\\uD800"',
        b'"\\uD800x"', b'"\\uD800\\uDE00x\\uDC00"', b'"\\uDC00\\uD800"',
        b'"\\uD800\\n"', b'"\\uD800\\u1234"', b'"\\uD800\\uDC0"',
        b"+1", b".5", b"5.", b"01", b"-01", b"0x10", b"NaN", b"Infinity",
        b"-Infinity", b"+Infinity", b"1e", b"1e+", b"1e-", b"--1", b"-+1",
        b"1..0", b"1 true", b"1e+-2", b"1e--2", b"1e++2", b"1e-+2",
        b"-", b"-.5", b"00", b"1.e2", b"0X10", b"0o7", b"1_000", b"0 1",
    ]
    for source in invalid:
        parse_invalid(binary, source)
    for control in range(32):
        parse_invalid(binary, b'"' + bytes([control]) + b'"')
        if control not in (9, 10, 13):
            parse_invalid(binary, bytes([control]) + b"null")
    for non_whitespace in (b"\x0b", b"\x0c", b"\xc2\xa0"):
        parse_invalid(binary, b"null" + non_whitespace)

    # Distinct decoded spellings collide in every object, including NUL and
    # supplementary Unicode aliases. Comparison is not a C-string prefix scan.
    duplicates = [
        b'{"a":1,"\\u0061":2}',
        b'{"outer":{"x":0,"\\u0078":1}}',
        b'{"a":0,"nested":{"a":1},"\\u0061":2}',
        b'[{"ignored":{"a":0,"\\u0061":1}}]',
        b'{"":0,"":1}', b'{"\\u0000":0,"\\u0000":1}',
        b'{"a\\u0000x":0,"\\u0061\\u0000x":1}',
        b'{"\\uD83D\\uDE00":0,"\xf0\x9f\x98\x80":1}',
        b'{"/":0,"\\/":1}', b'{"\\\\":0,"\\u005c":1}',
        b'{"\xc3\xa9":0,"\\u00e9":1}',
    ]
    for source in duplicates:
        parse_invalid(binary, source)

    invalid_utf8 = [
        b"\xc0\x80", b"\xc1\xbf",  # overlong two-byte encoding
        b"\xe0\x80\x80",         # overlong three-byte encoding
        b"\xf0\x80\x80\x80",     # overlong four-byte encoding
        b"\xed\xa0\x80",         # encoded surrogate
        b"\xf4\x90\x80\x80",     # above U+10FFFF
        b"\x80", b"\xbf", b"\xc2", b"\xe2\x82", b"\xf0\x9f\x98",
        b"\xc2A", b"\xe2A\x80", b"\xf0\x9fA\x80", b"\xf5\x80\x80\x80",
        b"\xfe", b"\xff",
    ]
    for payload in invalid_utf8:
        parse_invalid(binary, b'"' + payload + b'"')
        parse_invalid(binary, b'{"' + payload + b'":0}')
    for truncated in (b"\xc2", b"\xe2", b"\xe2\x82", b"\xf0", b"\xf0\x9f", b"\xf0\x9f\x98"):
        parse_invalid(binary, b'"' + truncated)

    # Legal raw UTF-8 and a complete escaped surrogate pair decode identically.
    raw_emoji = parse_ok(binary, b'"\xf0\x9f\x98\x80"')
    escaped_emoji = parse_ok(binary, b'"\\uD83D\\uDE00"')
    require(raw_emoji[0]["hextext"] == escaped_emoji[0]["hextext"] == "f09f9880",
            "raw and escaped supplementary UTF-8 differ")


def exact_input_limit(binary):
    depth = MAX_INPUT // 2
    nested = b"[" * depth + b"]" * depth
    require(len(nested) == MAX_INPUT, "deep nesting fixture is not exactly 65536 bytes")
    tokens = parse_ok(binary, nested, timeout=15)
    require(len(tokens) == depth, f"deep nesting produced wrong token count: {len(tokens)}")
    for index, token in enumerate(tokens):
        require(token["kind"] == "ARRAY" and token["subtree_end"] == depth and
                token["parent"] == (None if index == 0 else index - 1),
                f"incorrect deep-array chain at {index}: {token}")

    object_depth = (MAX_INPUT - 1) // 6
    objects = b'{"x":' * object_depth + b"0" + b"}" * object_depth
    tokens = parse_ok(binary, objects, timeout=15)
    require(len(tokens) == object_depth * 2 + 1, "deep object token count")
    # Root values need not be objects; byte caps apply to their raw encodings.
    expect_text(binary, b'"' + b"a" * (MAX_INPUT - 2) + b'"', b"a" * (MAX_INPUT - 2))
    for codepoint in ("\u00e9", "\u4e2d", "\U0001f600"):
        unit = codepoint.encode("utf-8")
        repetitions, padding = divmod(MAX_INPUT - 2, len(unit))
        payload = unit * repetitions + b"a" * padding
        exact = b'"' + payload + b'"'
        oversized = b'"' + payload + b'a"'
        require(len(exact) == MAX_INPUT and len(oversized) == MAX_INPUT + 1,
                "raw multibyte boundary fixture has the wrong byte length")
        expect_text(binary, exact, payload)
        parse_invalid(binary, oversized, expected="TOO_LARGE")
    huge_number = b"-1e+" + b"9" * (MAX_INPUT - 4)
    expect_text(binary, huge_number, huge_number, kind="NUMBER")
    require(parse_ok(binary, b" " * (MAX_INPUT - 4) + b"null")[0]["kind"] == "NULL",
            "exact-limit surrounding whitespace rejected")

    parse_invalid(binary, nested + b" ", expected="TOO_LARGE")
    parse_invalid(binary, b'"' + b"a" * (MAX_INPUT - 1) + b'"', expected="TOO_LARGE")
    parse_invalid(binary, b" " * MAX_INPUT)
    parse_invalid(binary, b" " * (MAX_INPUT + 1), expected="TOO_LARGE")
    parse_invalid(binary, b"[" * depth + b"]" * (depth - 1))
    parse_invalid(binary, b"[" * MAX_INPUT)
    parse_invalid(binary, b'"' + b"a" * (MAX_INPUT - 1))


def wide_unique_object(binary):
    # 6000 distinct same-length keys keep the payload below the raw-byte cap.
    pairs = [f'"k{index:04d}":0'.encode("ascii") for index in range(6000)]
    source = b"{" + b",".join(pairs) + b"}"
    require(len(source) < MAX_INPUT, f"wide-object fixture exceeds cap: {len(source)}")
    started = time.monotonic()
    tokens = parse_ok(binary, source, timeout=20)
    elapsed = time.monotonic() - started
    require(len(tokens) == 12001, f"wide object token count: {len(tokens)}")
    require(elapsed < 20, f"wide unique-key parse exceeded its bound: {elapsed:.2f}s")
    actual_keys = [bytes.fromhex(token["hextext"]) for token in tokens
                   if token["kind"] == "STRING"]
    require(actual_keys == [f"k{index:04d}".encode("ascii") for index in range(6000)],
            "wide unique keys changed or collided")
    # This escaped last key must match its earlier decoded spelling, not the
    # source bytes. Keep the duplicate at the end to exercise the whole index.
    parse_invalid(binary, source[:-1] + b',"\\u006b5999":1}')


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: test_toolchain_json.py PATH_TO_HARNESS")
    binary = Path(sys.argv[1]).resolve()
    require(binary.is_file(), f"test harness does not exist: {binary}")
    report = run(binary, arguments=("--self-check",), timeout=30)
    require(report == {"self_check": "OK", "iterations": 256, "live_document_orders": 2},
            f"test-only parser self-check failed: {report}")
    allocation_report = run(binary, arguments=("--allocator-check",), timeout=30)
    require(set(allocation_report) == {"allocation_check", "ordinals", "outstanding"} and
            allocation_report["allocation_check"] == "OK" and
            isinstance(allocation_report["ordinals"], int) and
            allocation_report["ordinals"] > 0 and allocation_report["outstanding"] == 0,
            f"test-only allocation-failure sweep failed: {allocation_report}")
    print(f"PASS: fail-each-allocation sweep ({allocation_report['ordinals']} ordinals), "
          "no new outstanding allocations, retained document unchanged", flush=True)
    valid_syntax(binary)
    invalid_syntax(binary)
    exact_input_limit(binary)
    wide_unique_object(binary)
    print("PASS: real C JSON parser syntax, tokens, UTF-8, decoded duplicates, "
          "number lexemes, NUL, deep nesting, raw multibyte 65536-byte limits, "
          "two live documents/both free orders and repeated cleanup")


if __name__ == "__main__":
    main()
