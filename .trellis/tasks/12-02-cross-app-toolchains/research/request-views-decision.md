# Private request field views — December 4, 2026

Root approves this independent POST prerequisite after p2 and p5 source
review. Authority is Next amendment 5 commit
`67b384e0be946af43796852ceb920f15ee0b5c42`, design blob
`40c81bc0e2da3c9339ecaab8c0069627d92c637a`, sections 6.1 and 6.3.
The branch starts from PR #8 head `876241b2451ed315040417310d8c51e7b0fcb853`.
PR #8 stays frozen until its remaining Apple jobs finish.

## Boundary and API

Add only `native/toolchain/request/qfli_request_views.h` and `.c` for the
production helper. Existing reader, parser, envelope, values and file helpers
remain separate. The private API is:

```c
typedef enum {
    QFLI_REQUEST_VIEWS_OK = 0,
    QFLI_REQUEST_VIEWS_BAD_REQUEST
} qfli_request_views_result;

typedef struct {
    const qfli_json_token *action;
    const qfli_json_token *language;
    const qfli_json_token *project_root;
    const qfli_json_token *entry;
    const qfli_json_token *output_dir;
    const qfli_json_token *assets_root;
    const qfli_json_token *options;
} qfli_request_views;

qfli_request_views_result qfli_request_views_check(
    const qfli_json_doc *doc, qfli_request_views *out);
```

The header includes the existing JSON header and conditional C++ linkage guards.
Input is an actual opaque strict-parser document with an OBJECT root. Traverse
direct root key/value pairs using parent/end and full decoded key lengths.
Require action, language, projectRoot, entry, outputDir and assetsRoot to be
STRINGs. options is optional; if present it must be OBJECT. Absent options
returns NULL. Return the actual token addresses, borrowed until doc is freed.
Reject NULL arguments and clear all seven supplied output pointers before
every failure. Perform no allocation, IO, document mutation or document release.
Emit no events, stdout or diagnostics. No production test hooks or policy input.

This helper checks presence and types only. Empty strings, decoded NUL,
controls, Unicode, unknown selector spellings and arbitrary valid options
contents pass these checks and retain their exact bytes. They remain subject
to later semantic rejection. No string length, vocabulary, path, options-key
or lease-provenance rule is added here. There is no unsupported-selector result.
Unknown envelope keys and duplicate keys are still rejected by earlier layers.
timeoutMs/stdinPresent/argv remain owned by the existing values helper.

A real caller must validate the envelope and emit accepted before this check.
No operation starts until complete semantic validation. Helper success is not
admission. No ordering between different semantic failures is specified here.
Canonical capability membership, effective limits/stdinPolicy, assets provenance,
closed action options and HTTP/startup remain later work under their own gates.

## Hosted acceptance

p5 owns exactly three new tests: `test/native/toolchain_request_views_harness.c`,
`test/native/test_toolchain_request_views.py` and
`scripts/test_toolchain_request_views.sh`. Bind to p2's published actual header.

The Linux non-root x86_64 harness composes the actual owned reader, parser,
envelope and views objects, with explicit stage counts. Destroy raw input after
parsing and before checking. Reports have exact test-only framing, not driver
accepted/error events. Check stdout silence and require empty successful stderr.
Use strict C11/Werror, ASan/UBSan, bounded child/suite/compiler deadlines,
quoted executable/output paths, an object import audit and allocation guards
confined to the hosted test executable. No libc remaps or preinclude here.

Cover each mandatory member missing and every non-STRING kind; options absent,
empty/nested OBJECT and every other kind; reordered/escaped decoded keys;
nested lookalikes that cannot satisfy root fields; content-neutral decoded
STRING sentinels; and a few earlier-stage failure cases. Do not copy the full
reader/parser/envelope corpora. Assert exact borrowed identities, lengths and
bytes; NULL handling and complete failure clearing; unchanged documents;
repeated checks with two live documents and both free orders. No view is read
after its owning doc is freed. Baseline contains all nine required semantic
fields, although this helper checks only the six STRINGs and optional OBJECT.

Root adds actual NDK27/API24 arm64-v8a and x86_64 compile/link-only probes.
Use a narrow Android branch in the same harness, referencing the real parser,
envelope and views API. Select ABI only from actual compiler builtins. Do not
compile the Linux allocator/reader/runtime branch or execute Android output.
Check actual target macros and ELF class/machine for all objects and linked
probe. v7 keeps existing coverage but skips this two-ABI probe. No shipped
payload, dependency pin, runtime or device acceptance is changed.

## Ownership and delivery

p2 owns only the new production header/source and publishes the header first.
p5 owns only the three new tests. p4 reviews source without editing. Root owns
workflow, specs, task records, Git and CI. Preserve every other agent's work.
No local builds/tests/analyzers/install/downloads. All validation runs in
GitHub-hosted Actions. Push this code through a PR and require all exact-head
workflows before merge. The parent task remains in progress.
