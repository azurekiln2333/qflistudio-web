# Web review of the native listener proposal

Date: December 3, 2026. Reviewed exact Next proposal
`53e79830f9032746acb39681e51278cc5592bb04`,
`research/preview-native-listener-plan.md` under the cross-app task.
Frozen authority remains `2ceb001003b4185b01544242116bb7fb0d07e1e4`.
HTTP `01b0ebb8072410beb109f78ed7e6be884ca35eaa` remains a draft.

Outcome: the selected Android executable has the required inherited-socket
primitive. The proposal needs the nonblocking-state correction and the strict
guard details below before adoption. This review neither changes the contract
nor supplies a green implementation pin.

## Concrete nonblocking correction

Proposal section 4 step 1 creates FRONT with `SOCK_STREAM | SOCK_CLOEXEC`.
Add `SOCK_NONBLOCK`. Require `fcntl(F_GETFL)` to confirm `O_NONBLOCK` during
supervisor/driver validation and in the selected Nginx guarded import path.
All duplicates refer to the same socket state. No adapter may clear the flag.

Nginx `src/core/ngx_connection.c:504-510` skips inherited listeners, explicitly
leaving `TODO: nonblocking`. Its `ngx_nonblocking(s)` at lines 609-625 belongs
to fresh socket creation. Event registration, EPOLLEXCLUSIVE and accept-mutex
selection do not repair the inherited listener. `src/event/ngx_event_accept.c`
lines 58-78 and 336 can repeat accept; lines 183-203 configure accepted
connections, not the listening descriptor. A blocking inherited listener is
therefore an uncontrolled input to the event loop. Hosted proof must inspect
the actual inherited FD and exercise the real accept loop.

## Strict guard implementation seams

The proposed guard is new work. The generic Nginx importer is permissive:
`src/core/nginx.c:504-537` consumes only delimited numeric segments, logs and
breaks on a malformed segment, then still sets `ngx_inherited` and imports
the accumulated list. `NGINX=7;;` can retain FD 7. Merely counting one usable
imported socket does not reject the malformed raw value.

Before the import call at `src/core/nginx.c:288`, capture the driver-owned
guard and validate the entire raw spelling as exactly `NGINX=7;` for this
reserved-FD ABI. Reject missing, partial, duplicate and alternate descriptor
spellings. After import require one non-ignored AF_INET/SOCK_STREAM descriptor,
`SO_ACCEPTCONN=1`, `O_NONBLOCK`, exact loopback endpoint and no SO_REUSEPORT.
The generic checks at `src/core/ngx_connection.c:154-229` can mark descriptors
ignored and do not establish all these invariants.

After configured-listener matching in `src/core/ngx_cycle.c:511-611`, and
before `ngx_open_listening_sockets(cycle)` at line 632, require exactly one
configured listener mapped to that imported FD and endpoint. Reject wildcard,
IPv6, additional/ignored/unmatched listeners, reuseport and add-reuseport.
This guard must run on every cycle: reuseport can mutate an inherited socket
at `src/core/ngx_connection.c:456-497` before the inherited-FD skip, and an
unmatched listener otherwise reaches fresh socket creation/bind.

HUP reaches `ngx_init_cycle` in master and single-process modes. The per-cycle
guard covers that path. USR2 reaches `ngx_exec_new_binary`, which constructs
an environment including NGINX without automatically retaining the new guard.
For the proposal's stated no-hot-reexec policy, enforce the prohibition in
the preview process path. A process-local flag plus prose is insufficient.
The reviewed implementation must state its worker replacement policy so the
death/cleanup gates have one expected result.

## ABI and ownership review

Actual remapping to FD 7, SCM_RIGHTS transfer, retained broker ownership,
separate held BRIDGE, and the view/tree/pipe release barrier are compatible
with the selected executable. No request/options key change is needed merely
to carry the descriptor; the startup/environment amendment is still required.

The draft already distinguishes temporary transfer copies from the broker's
retained copy. Driver ownership of its Nginx child and supervisor ownership
of the complete process group are nested responsibilities, not contradictory
owners. Collision-safe remapping is required by the draft; its concrete
implementation must include the source-already-FD-7 case and set driver FD 7
CLOEXEC before any helper launch. These are implementation/hosted assertions,
not evidence of an existing launcher or a separate schema conflict.

## Exact selected source

Web receipt `936f902107e70dbdb42929fa2f4ede9bf47f7ef1` identifies the Android
executable builder. It omits `embedded.patch`; the embedded builder applies
that patch and removes the inherited importer. Keep those products distinct.

Archive `vendor/nginx/nginx-1.31.6.tar.gz` SHA-256:
`974ed5298a5e398e008704ed5db284e655fc270c596493dbccada452448fc9f1`.
Additional source member SHA-256 values used for this review:

| Member under nginx-1.31.6 | SHA-256 |
| --- | --- |
| src/core/ngx_connection.c | ea403130ae6371abbb8befe479c4c0eb50272a982f17b221ff02507582bfe389 |
| src/event/ngx_event_accept.c | 592352938a10c12aa584623e48ea9794b91b7caef286a1270fb39cdff88e535b |
| src/event/ngx_event.c | 973fe3f1e8ca5bdd3bda617ebff89ad7656704402a6b2ec3eb18a55795f1f80d |

Other core/process member hashes are in `nginx-inherited-listener.md`.
This is source review only. Actual FD transfer, Android UID isolation,
nonblocking accept, hostile rebind and cleanup remain hosted gates. Core S3
and Next UID implementation receipts remain absent.
