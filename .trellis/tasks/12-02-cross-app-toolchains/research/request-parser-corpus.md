# Web request-parser corpus — amendment 3

Status: source plan for the future Web native driver. This note implements no
parser or test harness and records no passing gate. Root reviews and commits.
Authority: frozen contract `2ceb001003b4185b01544242116bb7fb0d07e1e4`,
`design.md` §6.1/§6.3 and `implement.md` A37–A39/A44 at that revision.

## Planned acceptance matrix

Mutate one boundary in an otherwise valid request. Preserve raw request bytes
for duplicate keys, numeric lexemes, malformed UTF-8 and escapes; do not pass
these cases through a serializer that normalizes or discards the evidence.

**PRE** means empty stdout/JSONL, one fixed UTF-8 stderr diagnostic containing
no caller-controlled values, at most 4096 bytes including LF, exit 2, and no
action side effect. **POST** means matching `accepted` first, then one
correlated terminal `error` with the stated code and matching nonzero process
exit; no action execution. Acceptance establishes correlation, not validity.

| Phase | Boundary vectors | Expected result |
| --- | --- | --- |
| PRE | Invalid UTF-8; invalid Unicode including unpaired surrogates; malformed JSON; NaN/Infinity; malformed numeric syntax | PRE rejection |
| PRE | Duplicate decoded keys at any depth, including `"a"` and `"\u0061"`, envelope, lease, or nested options duplicates | PRE rejection |
| PRE | Unknown top-level envelope key or unknown lease key | PRE rejection |
| PRE | Missing/wrong-type protocol, sessionId or lease; wrong protocol or noncanonical sessionId | PRE rejection |
| PRE | Closed lease has missing fields, wrong types, malformed packageName or non-lowercase/non-64-hex manifestSha256 | PRE rejection |
| PRE | longVersionCode is not a string, or is `"0"`, `"01"`, `"+1"`, whitespace, `"1.0"`, `"1e3"`, or `"9223372036854775808"` | PRE rejection |
| PRE | Lease ABI differs from compiled driver ABI, even when both ABI names are otherwise supported | PRE rejection |
| POST | timeoutMs is missing, wrong type, outside effective 1000..120000, or token `1000.5`, `1000.0`, `1e3` | bad_request |
| POST | Other integer-only semantic fields contain valid fractional/exponent tokens | Preserve lexeme through syntax parsing; bad_request without rounding, truncation or string coercion |
| POST | Valid escaped U+0000 in entry or an argv string | bad_request after accepted; invalid correlation/lease strings remain PRE |
| POST | Missing/wrong-type required semantic action, language, entry, roots, stdinPresent or argv | bad_request |
| POST | Optional options has wrong type, unknown action-specific key or invalid nested semantic type | bad_request; absent options alone is allowed |
| POST | Unknown string action | unsupported_action |
| POST | Unknown string language | unsupported_language |
| POST | entry is absolute/drive-prefixed, contains colon, backslash, controls, empty/dot/dot-dot segments, exceeds 240 UTF-8 bytes, escapes, links or is nonregular | bad_request |
| POST | projectRoot is not an absolute canonical readable staged directory; outputDir violates canonical absolute Next-owned mode-0700 session rules; assetsRoot differs from verified leased layout root | bad_request; do not apply relative-entry rules to these roots |

Positive controls pair integer timeout tokens with fractional/exponent negatives,
valid version strings `"1"` and `"9223372036854775807"` with lease negatives,
and valid multibyte relative paths with UTF-8 byte-limit negatives. Keep the
compiled ABI fixed in the executable fixture. No extra lease field or external
lease source is introduced. Capability-document float/NUL restrictions must not
replace request JSON syntax rules.

## Existing hosted native test patterns

- `scripts/test_web_cdp_transport.sh:10-20` compiles the real connector directly
  with `${CXX:-c++}`, strict warnings and an explicit output directory, then
  invokes Python under a 30-second timeout. It tests a different component.
- `test/native/test_web_cdp_transport.py:100` and `:109` exercise real Linux
  failure, binary/EOF and descriptor-lifetime boundaries through explicit
  assertions. They provide a native boundary-testing pattern.
- `native/web_syntax/test_native.py:16-40` calls the compiled library and checks
  valid/invalid source vectors, Unicode offsets, resource limits and repeated
  contexts. Its existing ctypes API is not a proposed driver API.
- `scripts/ci/test_verify_app_package.py:190` and `:227` show bounded subprocess
  checks, unittest assertions and isolated temporary fixtures.
- `.github/workflows/native-build.yml:21` already triggers on pull requests;
  native/** and test/native/** are covered. Its Linux job at `:51` runs on
  ubuntu-24.04, executes native regressions and uploads logs at `:95`.

These existing source patterns do not establish Web driver parser coverage.
The planned corpus depends on the frozen wire behavior, not ungreen Core code,
a new native API/schema, or copied Java/Core implementation.
