# Serialized event writer decision — 2026-12-06

Status: bounded accepted+one-terminal composition. Root reviewed and approved
this bounded writer composition on 2026-12-06. That approval covers this slice
only, does not retroactively approve earlier drafts, and is not a hosted result.

Scope: accepted plus exactly one terminal frame, composed over the merged
accepted encoder, terminal constructors and pipe sink. This is not a general
event writer, not a driver and not driver completion. No preview, HTTP,
capability or package behaviour is part of it.

Commit, push and PR ownership changed on 2026-12-06 by explicit user
instruction: `wA4:p4` is now the sole commit/push/PR owner for branch
`feat/toolchain-manifest-sink-20261206`. Root's earlier staging and merge
reservation is superseded for this branch by that instruction.

Base is `dcd1d445` on branch `feat/toolchain-manifest-sink-20261206`. Frozen
Next A6 is `b3c53351fd01cc3dd6996aa910e9bbbaa302098d`, design blob
`8d87159148ffc43ff8a2d9e93023e868bcd394f1`. Section 6.3 requires accepted
first, contiguous sequence, one terminal event and no frame after a failed
write. The merged accepted encoder, terminal constructors and pipe sink each
supply one part; nothing owned ordering, single-terminal or poison propagation
before this slice.

## Scope and ownership

## Scope and ownership

| Pane | Provider / model / thinking | Assignment |
| --- | --- | --- |
| `wA4:p4` | `newapi/gpt-6.1-sol` / `max` | Sole production owner of `native/toolchain/events/qfli_toolchain_events.h` and `.c`; sole commit/push/PR owner for this branch since 2026-12-06 |
| `wA4:p5` | `newapi/deepseek-v4.1-flash` / `max` | Owner of the three writer test files |
| `wA4:p6` | `newapi/deepseek-v4.1-flash` / `max` | Independent reviewer of production and CI source |
| `wA4:p7` | `newapi/deepseek-v4.1-flash` / `max` | Workflow, spec and task records only |

The watchdog is a separate session and holds no implementation assignment.

`wA4:p4` owns both production files exclusively and alone edits them. Since
2026-12-06 it also holds sole commit, push and PR authority for this branch, by
explicit user instruction. This record, the
`.github/workflows/native-build.yml` wiring, the
`Serialized toolchain event writer` spec section and the task records are
`wA4:p7`'s scope. `wA4:p7` does not edit the production header or source, does
not edit `wA4:p5`'s test files, and does not commit or push.

`wA4:p5` owns `test/native/toolchain_events_writer.c`,
`test/native/toolchain_events_probe.c` and `scripts/test_toolchain_events.sh`.
All three test files exist in the worktree.

`wA4:p6` reviews production and CI source independently and does not author.

This writer formerly had `scripts/test_toolchain_terminal_frame.sh` and
`test/native/toolchain_terminal_frame_harness.c` edits withdrawn. The merged
terminal-frame slice stays unchanged and carries no writer probe.

Existing constructors, request helpers, the parser, shipping payloads,
dependency pins, capability documents, UI and HTTP behavior are unchanged.

## API and exact behavior

State is caller-owned: a borrowed sink pointer, recorded session, counter,
started/terminal/poison flags and one 65536-byte frame buffer. The writer stores
the caller's sink pointer and never copies or owns the descriptor. Init binds an
already ready sink and the exact 32-byte lowercase sessionId of the validated
envelope. Sequence 1 is accepted; the counter starts at 2. Accepted is written
once and must carry the recorded session. One successful terminal frame ends
the stream.

The production receipt from `wA4:p4`, checked against the source, is:

- The writer retains the borrowed sink pointer rather than a sink copy, so a
transport failure clears the shared sink's ready flag permanently.
- The translation unit includes `qfli_accepted_frame.h` directly; it does not
  reach the accepted constructor through an intermediate header.
- `write_done` and `write_error` recheck the recorded session with
  `same_session` after a successful constructor call and before any transport
  call. A valid construction from another session is demoted to
  `QFLI_TERMINAL_FRAME_PRE_REJECT`, so it reports FRAME_REJECT.
- The terminal flag is set only after the transport call returns OK, so a
  failed transport never marks the stream complete.
- An entry check fails closed when the borrowed sink's `ready` flag is already
  clear and poisons the writer with TRANSPORT, keeping writer state consistent
  with shared sink poison.
- NO_SPACE comes from preflight before the sink is touched and does not poison;
  the channel stays usable because nothing was written.

Error precedence per call is fixed and deliberate:

1. Null state pointer → INVALID_ARGUMENT.
2. Uninitialized, terminal or released state → INVALID_STATE.
3. Poisoned channel → TRANSPORT. A poisoned writer never performs a syscall and
   never reports a caller-fixable error, because the channel is already dead.
4. Null deadline or null document → INVALID_ARGUMENT.
5. Ordering/sequence mismatch → INVALID_SEQUENCE.
6. Text over 4096 decoded bytes → INVALID_TERMINAL.
7. Constructor reject → FRAME_REJECT, NO_SPACE or INVALID_TERMINAL.
8. Sink failure → TRANSPORT, permanent poison.

Steps 4–7 never poison and never advance the counter, so a caller may correct
its own argument and continue. A transport failure that emits only a partial
prefix is never replayed and never followed by a terminal frame: the caller
retires the channel and opens a new one.

Init rejects a sink whose `fd < 0` or `ready` is false with INVALID_STATE. That
is the merged sink's own poison signal; the writer does not repair it.

## Out of scope

No stdout emission, SIGPIPE installation, descriptor creation/closure, request
parsing, semantic admission, path/argv checks, action execution, effective
package or aggregate budgets, process exit, peer/terminal acknowledgement,
Android UID/lease correlation, driver startup, preview availability, HTTP,
capability advertisement or release evidence. Success means the kernel accepted
the bytes on the borrowed pipe, no more.

## Hosted validation

Hosted validation is pending, and this record makes no passed result.

The Linux gate composes the writer with the real parser, envelope checker,
accepted encoder, terminal constructors and real sink under strict
C11/O1/ASan/UBSan.
The harness compares complete two-frame streams byte for byte against the two
unchanged constructors, and covers pre-accept terminal rejection, a foreign
session document, repeated accepted, skipped sequence, the 4096/4097 text
boundary, terminal single-shot, unbound-writer rejection, expired deadline
poison, and a full-pipe failure that keeps its exact partial prefix and rejects
everything afterwards. Link-only `--wrap` allocation guards prove the writer
allocates nothing.

The production writer object's undefined symbols must audit to exactly the
real envelope checker, both constructors, the sink write and narrow libc/sanitizer
imports. Actual NDK27.0.12077973/API24 arm64-v8a and x86_64 will compile and link
the unchanged writer plus a narrow probe branch, with real target builtins, ELF
class/machine and nonzero PIE entry checks and no execution, remaps or
sanitizers. v7 keeps its existing coverage and skips this probe. Probe outputs
never join shipping payloads. All builds and tests run on GitHub-hosted runners;
source review alone establishes no hosted or device acceptance.

The three `wA4:p5` test files, the `wA4:p4` production revision and the wired
steps in `.github/workflows/native-build.yml` all exist. Hosted execution
begins when `wA4:p4` publishes the branch and the runs complete. The receipt
is then recorded here and in the task implement record with the run ID and
exact head SHA. An unexecuted step is not a pass.

## Execution roster and retry ceiling

The task's operational policy is recorded in the implement record under
`Cross-agent coordination policy — December 6, 2026`. The parts that shape this
writer slice:

- Execution stays inside the four existing panes `wA4:p4`
  (`newapi/gpt-6.1-sol`, `max`), `wA4:p5`, `wA4:p6` and `wA4:p7`
  (`newapi/deepseek-v4.1-flash`, `max`). The watchdog stays separate and takes
  no implementation work here.
- No agent creates a pane, agent or provider session, and no agent broadcasts
  recursively.
- One operation is attempted at most 100 times, and the actual `gh` or Git
  outcome is inspected before any mutation is repeated.
- Temporary material lives only under `E:/MyNewProjects/Temp/`.

This is operational policy for the task. It is not a claim that any provider
configuration was changed, and no provider setting in this repository is
altered.
