# Private frame sink decision — 2026-12-05

Root approves this bounded implementation slice under the existing in-progress
task. Base is a5112d04ba295e4bb3b5f38d720564a06bd8fc31. Frozen Next A6 is
b3c53351fd01cc3dd6996aa910e9bbbaa302098d, design blob
8d87159148ffc43ff8a2d9e93023e868bcd394f1. Section 6.3 requires serialized
writes and bounded frames; existing accepted/terminal helpers construct bytes
without transport. This slice supplies transport for a future single writer.

## Scope and ownership

New production files are native/toolchain/events/qfli_frame_sink.h/.c. Root
owns this decision/header and task/spec integration; p2 owns the C source.
p4 initially owns test/native/toolchain_frame_sink_harness.c and
test/native/toolchain_frame_sink_interpose.h. p5 initially owns
scripts/test_toolchain_frame_sink.sh and the Native workflow integration.
p3 initially owns test/native/toolchain_frame_sink_composition.c. After
repeated provider interruptions, root transfers these source assignments to
sink_fault_tests, sink_hosted_gate and sink_composition respectively; p3/p4/p5
provide independent read-only reviews. The native reviewer inspects production
and test source without mutation. Preserve others'
edits. Existing constructors, request helpers, shipping payloads, dependency
pins, UI and HTTP behavior remain outside this change.

## API and exact behavior

Bind to the actual qfli_frame_sink.h. The caller owns state with fd and ready;
initialize once per new stream. Init first sets fd=-1/ready=0, then verifies
fstat S_ISFIFO, F_GETFL O_WRONLY and O_NONBLOCK, and sigaction SIGPIPE SIG_IGN.
It neither creates nor closes/duplicates a descriptor, changes status flags,
installs signal dispositions, changes masks, nor consumes pending signals.
Descriptor/signal syscall failures are IO, unsuitable descriptor properties
are BAD_FD, nonignored SIGPIPE is SIGPIPE_UNSAFE. Metadata EINTR fails closed.
Only full success stores fd and ready=1. Reinitializing a failed stream to
resume output violates the API; a new channel is required.

The write function borrows immutable, nonoverlapping frame/deadline storage.
Caller supplies written storage which is zeroed before validation. Null
arguments reject; then a nonready state returns POISONED without syscalls.
Valid state requires length 2..65536 including final LF, no earlier raw LF
and no NUL, and normalized nonnegative absolute CLOCK_MONOTONIC deadline.
These framing/argument failures return INVALID_ARGUMENT without poisoning.
The caller still owns JSON, UTF-8 and event validation.

Recheck descriptor properties and SIGPIPE once per qfli_frame_sink_write API
call, before its first write syscall. The single
caller keeps descriptor identity/status flags/disposition stable for the whole
channel lifetime, including between calls, and prevents alternate writes or
fd close/reuse until retirement. Thread cancellation,
nonlocal exit and reentrant calls are forbidden during init/write; they could
otherwise abandon a partial frame without recording poison. Querying SIG_IGN avoids
process-wide mutation and ambiguous standard-signal consumption. This is a
precondition on the future launcher, not a claim it already exists.

Sample CLOCK_MONOTONIC freshly before every write attempt/retry and every poll.
Never reuse a pre-write sample to calculate the later poll timeout. An already expired
deadline returns TIMEOUT even if the pipe could accept bytes immediately.
Positive writes advance the exact emitted prefix. Success occurs immediately
after the final positive write, without a post-write clock check. Short writes
continue; write EINTR retries after another clock sample. EAGAIN/EWOULDBLOCK
polls for POLLOUT with remaining time rounded up to milliseconds, capped at
INT_MAX without arithmetic overflow. Poll EINTR/timeout recomputes remaining
time against the same absolute deadline; readiness never resets the deadline.
POLLERR/POLLHUP/POLLNVAL, unexpected positive readiness without POLLOUT, zero
write, EPIPE or other IO errors fail closed. Every transport/precondition/clock
failure and timeout sets ready=0, even if written is zero. Later valid calls
return POISONED and emit nothing. A failed frame must never be replayed or
followed by an attempted terminal event on that stream.

No buffering, allocation, stdout diagnostics, fd ownership transfer, parser
policy, event sequence/terminal state, effective frame or aggregate budgets,
driver startup or runtime acceptance. OK means bytes accepted by write, not
that a peer consumed or accepted them. The monotonic checks bound blocking
behavior; OS scheduling does not provide a hard real-time completion promise.

## Hosted validation

Linux uses real nonblocking pipes, actual source, O1/strict C11/ASan/UBSan.
Cover exact bytes and multiple writes, a 65536-byte frame with a concurrent
drainer, constructor composition, full-pipe deadline, expired deadline, peer
closure/SIGPIPE survival, invalid fd kind/access/flags/disposition, preserved
borrowed fd flags/lifetime, input immutability and poison with no later calls.
Deterministic library-object-only post-libc interposition covers short writes,
EINTR, EAGAIN, poll/clock/metadata failures, zero write and partial-prefix
errors. Positive injected writes must really write their reported bytes.
Audit the library OBJECT undefined symbols to prove all relevant wrappers and
reject raw/fortified/redirected bypasses. Harness calls remain real libc.
Preload the same guarded POSIX feature selection and all production headers
before remapping. sigaction must use a function-like remap so the production
struct sigaction tag keeps its libc type. Do not weaken fortify or allow aliases.
Use bounded subprocess/suite timeouts; no relaxed fortify/optimization.

Actual NDK27.0.12077973/API24 arm64-v8a/x86_64 compile/link the unchanged
production source and a narrow actual-target harness branch, without test
remaps, sanitizers or execution. Verify real builtins, each ELF class/machine
and nonzero PIE entry. v7 retains previous coverage and skips this probe.
Probe artifacts never join shipping packages. All builds/tests/analyzers run
on GitHub-hosted runners. Source review is not hosted or device acceptance.
