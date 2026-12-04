# Output directory acquisition decision — December 4, 2026

Root approves this private, independent Linux/Android slice within the active
task. Authority is Next A5 `67b384e0be946af43796852ceb920f15ee0b5c42`, design
blob `40c81bc0e2da3c9339ecaab8c0069627d92c637a`, sections 6.1 and 6.1.1.
The behavior gap is acquisition of the request's existing output directory.
It is separate from projectRoot's 4096-byte limit and request-file modes.

## API and boundary

Add only `native/toolchain/files/qfli_output_dir.h` and `.c`:

```c
typedef enum {
    QFLI_OUTPUT_DIR_OK = 0,
    QFLI_OUTPUT_DIR_INVALID,
    QFLI_OUTPUT_DIR_NO_MEMORY,
    QFLI_OUTPUT_DIR_IO
} qfli_output_dir_result;
qfli_output_dir_result qfli_output_dir_open(
    const unsigned char *path, size_t length, int *out_fd);
```

The header uses stddef.h and C++ linkage guards. Inputs are borrowed, valid
decoded UTF-8 JSON STRING bytes. No Unicode decoder, locale transformation,
normalization or C-string length inference is added. Null path/output, zero
length and length SIZE_MAX are INVALID; every supplied output is first set to
-1. The caller supplies an accessible input slice. Avoid length+1 overflow.
There is no outputDir total-byte or component-count ceiling in A5. Allocate
one length+1 path copy after lexical validation; allocation failure returns
NO_MEMORY. A real long-path positive must exceed 4096 bytes using dirfd setup.

Root adopts the existing project helper's canonical absolute spelling: one
leading slash, no repeated or trailing slash and no empty/dot/dot-dot component.
The single slash is lexically valid and receives the same final metadata checks.
Reject embedded decoded NUL. Preserve spaces, non-ASCII, colon, backslash and
other non-NUL controls; entry's independent character rules do not apply.

Walk from slash through held directory descriptors. Intermediate acquisition
uses O_PATH|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC and fstat directory checks. Those
ancestors need not be owned or readable/listable by the caller. Open the final
directory with O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC. On the acquired
descriptor require directory type, actual effective-UID ownership, and all
permission/special bits exactly 0700 (mask 07777). Recheck effective UID before
publication. Return one distinct caller-owned descriptor. No pathname reopen.

Retry open/openat/fstat only for EINTR. Retire owned fds before one close, never
retry close. A cleanup error returns IO without publishing an fd. Syscall errors
are IO; successful metadata with wrong type/owner/mode is INVALID. Release the
path copy and all temporary descriptors on every failure. Successful output
stays live until the caller closes it. No requirement of an empty directory,
specific session basename, path-prefix equality or no hard links is invented.

The helper is silent and performs acquisition only. It does not create/chmod
directories, reserve/write output files, delete contents, hash/promote artifacts,
authenticate a Next session, inspect environment, emit events or start a runtime.
The future caller uses it after real accepted; tests must not fake those events.
No production hooks or shared walker refactor. Existing helpers stay unchanged.

## Ownership and hosted acceptance

p5 owns only the new header/source. Publish the actual header before tests bind.
p4 owns only `test/native/toolchain_output_dir_harness.c`,
`test/native/toolchain_output_dir_interpose.h`,
`test/native/test_toolchain_output_dir.py`, and
`scripts/test_toolchain_output_dir.sh`. Root owns workflow/spec/task records,
commits, PR and CI. Everyone preserves other agents' work. No local compilation,
tests, lint, analyzers, installs, downloads or worker Git/CI mutations.

Hosted Linux uses strict C11, warnings as errors, -O1 and ASan/UBSan. All compiler,
link, suite and child commands have bounds. Require a real non-root fixture
owner, sudo-created wrong-owner fixture and root-owned 0111 ancestor inside the
explicit output path. No skipped mandatory fixture. Set special mode bits after
filesystem mutations and assert actual setup before testing.

Cover exact 0700 success and nonmatching mode/special-bit/owner/type failures;
symlinks at every level; relative, repeated/trailing slash, dot/dot-dot, NUL and
null inputs; long paths and >64 components; Unicode/spaces/punctuation controls;
readable directory/CLOEXEC flags; exact inode retention through deterministic
rename/replacement; repeated open/close and input-content/mode preservation.
Prove existing directory contents are permitted and untouched.

Test-library-only forced inclusion loads _GNU_SOURCE and the full libc header
inventory before plain wrapper declarations/remaps. Harness uses real libc.
Audit actual library object references to all seven wrappers (open, openat,
fstat, close, geteuid, malloc, free) and reject raw/redirected bypasses before
linking. Preserve fortify and sanitizer flags. Sweep measured syscall/allocation
failure and EINTR ordinals, UID changes, cleanup errors, allocation/fd ledgers
and actual process fd counts. Failure always clears the output and publishes no
descriptor. Do not weaken unowned/repeated-close assertions.

The Linux corpus may report exact test-only status/fd metadata. Production stdout
and stderr stay silent; unit reports are not accepted/error protocol proof. The
existing real envelope corpus already establishes semantic opacity, so do not
duplicate that corpus or invent a driver in this slice.

Root adds Linux execution and actual NDK27.0.12077973/API24 arm64-v8a/x86_64
compile+link-only coverage to the existing Native workflow. Android probes use
the unchanged production source, no remaps/host sanitizers, strict warnings and
undefined-symbol failure. Verify ELF class/machine and source hashes. Isolated
probe DSO remains outside the explicit shipped Android payload. This proves
source/header/link compatibility only, not Android execution, UID/SELinux/fdsan,
Next session identity, actual two-APK acceptance or full preview admission.
