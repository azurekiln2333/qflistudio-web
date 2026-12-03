# Project file helper decision — December 4, 2026

Root approves this independent private C slice against Next amendment 4
`bd9a9e5fd29ed2fbdaef3309efb719ea43fcbfcd`, design blob
`9ea3fe76c25afe3e007d338c06b15d4dd84892fc`, sections 6.1/6.1.1,
and implement blob `5c3356c780153bfdceb9601bffd610b63ce3fe75`, A39–A41.
The existing owned-request reader and JSON parser stay separate.

## Boundary and ownership

Add `native/toolchain/files/qfli_project_files.h` and `.c`. The helper opens a
readable project root and a regular entry beneath its held descriptor. It
does not parse JSON, emit events, read file content, create output, launch a
process, implement snapshots or certify lease provenance. A future caller
invokes these semantic checks only after emitting accepted; failures become
correlated bad_request. This helper's tests cannot prove that event ordering.

Inputs are borrowed valid UTF-8 decoded JSON STRING byte slices. The helper
checks byte lengths, embedded NUL and path grammar; it does not duplicate the
strict JSON Unicode decoder. No normalization or case folding is performed.

```c
typedef enum {
    QFLI_PROJECT_FILES_OK, QFLI_PROJECT_FILES_INVALID,
    QFLI_PROJECT_FILES_TOO_LARGE, QFLI_PROJECT_FILES_IO
} qfli_project_files_result;
qfli_project_files_result qfli_project_root_open(
    const unsigned char *path, size_t length, int *out_root_fd);
qfli_project_files_result qfli_project_entry_open(
    int borrowed_root_fd, const unsigned char *entry, size_t length,
    int *out_file_fd);
```

The header uses stddef.h and conditional C++ linkage guards. Every failure
sets a supplied output to -1. Null arguments are INVALID. Successful fds
belong to the caller, which closes them once. Entry opening never closes or
changes the borrowed root fd. The caller keeps that fd live throughout the
call. No production syscall hook or generic filesystem framework is added.

## Root spelling decision

Root accepts one leading slash and no repeated/trailing slash, empty, dot or
dot-dot component. `/` is lexically canonical and undergoes the same final
directory/readability/effective-UID checks; syntax alone never establishes
a private Next snapshot. This is the local API's canonical spelling decision,
not a new wire field. Do not impose entry restrictions on root components:
colon, backslash and non-NUL control bytes are preserved. Root has a 4096-byte
ceiling and no arbitrary component-count limit. Traverse components so an
exactly 4096-byte path does not depend on a single whole-path open.

Walk system ancestors with O_PATH|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC and verify
actual descriptor type. Search-only ancestors need not be caller-owned.
Acquire the final root with O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC and
require its directory type and actual process effective-UID ownership. Do not
infer readable access from O_PATH or impose outputDir's exact 0700 mode.

## Entry boundary

Entry is nonempty, at most 240 UTF-8 bytes, at most 64 components including
the filename. Reject absolute/drive-prefixed forms, colon, backslash, NUL,
C0 controls, DEL, empty/dot/dot-dot components. Leading-dot filenames other
than the exact dot/dot-dot components remain valid. Reject all intermediate
and final symlinks, including links whose targets remain inside the root.

Before traversal, fstat and F_GETFL the borrowed root: require an owned
directory, O_RDONLY access and no O_PATH. Acquire owned intermediate fds
relative to that root and never reopen its original pathname. The final file
uses O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK, then fstat proves regular type
and effective-UID ownership. No file-content ceiling, exact 0600 mode or
link-count-equals-one rule is added. Preserve the borrowed root on every path.
Handle EINTR on acquisition/metadata operations; retire every acquired fd
before one close and never retry close. Return IO if cleanup fails, without
publishing an output fd. No file creation, chmod, write or path fallback.

## Hosted gates and assignments

p2 owns only the new production header/source. p4 owns only
`test/native/toolchain_project_files_harness.c`,
`test/native/toolchain_project_files_interpose.h`,
`test/native/test_toolchain_project_files.py`, and
`scripts/test_toolchain_project_files.sh`. Root owns workflows/spec/task
records, Git and publication. p3 reviews source and test design read-only.
Agents must preserve each other's work. No local validation is authorized.

Use actual non-root hosted fixtures and mandatory bounded sudo provisioning
inside the explicit output directory for wrong owners and root-owned 0111
ancestors. Verify actual inode/type/UID/access flags and CLOEXEC, borrowed fd
lifetime, exact sentinel bytes and a file larger than 64 KiB. Cover root
4096/4097 bytes and more than 64 components, entry 240/241 UTF-8 bytes and
64/65 components, forbidden spellings, symlinks/FIFO/socket/nonregular files,
readability, wrong owners and root descriptor rejection. Preserve source
bytes/modes and prove no outputs created. Root paths longer than 240 bytes
and valid spaces/Unicode are positive controls.

Use test-library-only post-libc-header interposition with plain prototypes;
the harness calls real libc. Audit actual library object symbols before
linking. Sweep measured syscall failure/EINTR ordinals, inject fd-acquisition
and cleanup failures, count actual process fds and assert no repeated close.
Deterministic pathname replacement must fail or retain the original safe
inode; no outside sentinel may be read. Tests retain the borrowed root even
on failure and check repeated calls/lifetimes. Same-UID malicious mutation
is outside the contract's isolation claim; Next leases remain required.

Compile strict C11 with ASan/UBSan on GitHub-hosted Linux with bounded compile,
link, suite and subprocess timeouts and quoted paths. Root adds pull_request
coverage to the existing Native job and an NDK27.0.12077973/API24 compile/link
probe to its existing Android ABI matrix. Cross-compilation proves only
headers/source/link compatibility; actual Android UID/SELinux/fdsan and
composed driver gates remain separate. No source or test gate is passed yet.
