# Android Nginx inherited listener — December 3, 2026

Source review only. Contract authority remains Next
`2ceb001003b4185b01544242116bb7fb0d07e1e4`. HTTP drafts `f13ef071` and
`01b0ebb8072410beb109f78ed7e6be884ca35eaa` are not adopted. No runtime or
descriptor-transfer proof is claimed.

## Selected executable and exact source

The Android process builder is `scripts/build_nginx_android.sh`, producing
`libnginx_exec.so`. It uses retained `vendor/nginx/nginx-1.31.6.tar.gz`, SHA-256
`974ed5298a5e398e008704ed5db284e655fc270c596493dbccada452448fc9f1`.
Its Android/cross-compile patches do not remove the inherited-listener path.
The separate `scripts/build_nginx_embedded.sh` applies `embedded.patch`, which
removes `ngx_add_inherited_sockets`; that OHOS/iOS embedded build is not the
Android executable under review.

Member paths below are relative to the archive's `nginx-1.31.6/` directory.

| Source member | SHA-256 | Relevant lines |
| --- | --- | --- |
| `src/core/nginx.c` | `b2df6abf0ff363264250d8b9b22ea91408ec972d31d1274b49863224c7cb82eb` | 288–300, 342–365, 481–537, 750–762 |
| `src/core/ngx_connection.c` | `ea403130ae6371abbb8befe479c4c0eb50272a982f17b221ff02507582bfe389` | 134–229, 423–514, 1127–1207 |
| `src/core/ngx_cycle.c` | `9f4474071bc95db1e0b51e4db39c12bad09be0ac126760b3643f95abe95f9ad6` | 511–548, 719–751 |
| `src/core/ngx_inet.c` | `d45853bd6f695e4ef760cb66f64d5c1ee59ae193bf9f8559d53430856925859c` | 1327–1403 |
| `src/core/ngx_string.c` | `23554f737f5dd4c4b7a586dbe7b681adaa513423a7eb51cb78f3b996f8f8387c` | 966–990 |
| `src/os/unix/ngx_process_cycle.c` | `22e53fbe319d17565c923e723e9c22dd4524ac645063a059310787093861f2a1` | 128–132, 324–333, 681–724, 758–769 |

`src/core/nginx.h:22` names the environment variable `NGINX`. Its value is
decimal descriptor numbers delimited by `;` or `:`. Use the canonical single
listener spelling `NGINX=7;` for a descriptor actually inherited as 7. The
trailing delimiter is required by this parser: it consumes a number only when
it encounters a delimiter. Invalid input can leave a partial list, so the
launcher must validate its own single-descriptor value before exec.

Nginx imports descriptors before configuration initialization. It reads socket
address/type with `getsockname` and `SO_TYPE`, then matches the configured
listener by socket type and address including port. An unmatched configuration
can open a new socket. Thus config equality and native validation of the passed
socket are required; merely supplying `NGINX` does not prove adoption.

## Ownership proposal for Next review

Next's native broker should acquire the actual loopback FRONT listening socket
and retain its own duplicate continuously. BRIDGE is a separate held listener.
The driver receives a child descriptor and passes that same socket to Nginx.
No socket is released between selecting the port and Nginx accepting traffic.
No `reuseport`, wildcard listener, alternate port or additional listener is
allowed. The driver still owns Nginx startup and process-tree supervision.

Inherited sockets suppress Nginx's daemon fork, but do not disable the default
master/worker model. Worker death and master shutdown therefore require tree
supervision. Nginx closes its own listening descriptors during graceful worker
exit and final master/single-process exit. Those closes do not close the
broker's duplicate. The broker must not accept from its retained copy and must
not shut down the shared socket prematurely.

Keep the broker's copy through view disposal, cancellation/timeout/process-loss
handling, confirmed process-tree termination and pipe drain/closure. Release
it only after those owned cleanup gates. Until then, child death can make
traffic fail or stall, but must not make the port available to a foreign binder.
This concerns other UIDs; it is not a hostile same-UID isolation claim.

The amendment must define the native FD handoff, session/generation binding,
allowed descriptor number and lifetime, explicit `FD_CLOEXEC` treatment across
each exec, and closure of all unrelated descriptors. Do not assume Dart
`Process.start` forwards arbitrary FDs. Existing closed options and released
candidate retry text need owner review before adopting any new key or meaning.

## Required hosted proof before adoption

- Inspect the actual socket type, loopback address, listening state and port;
  reject absent/closed/stale/wrong-session descriptors or config disagreement.
- Prove broker, driver and Nginx refer to the same listening socket across the
  intended exec chain; prove unrelated descriptors do not leak.
- Kill worker, master and driver separately; keep the broker alive and require
  a foreign bind attempt to fail throughout view and process/pipe cleanup.
- Reject alternate listeners, `reuseport`, inherited-FD parse errors and a
  fallback fresh bind. Test cancellation/timeouts during every handoff phase.
- Close every owned reference after cleanup and prove the released socket can
  then be rebound; a leftover reference must fail the cleanup gate.
- Execute the final reviewed challenge proof on that actual socket, including
  malformed/duplicate headers, direct-bridge bypass, replay and redirect cases.

Root and the read-only reviewer inspected retained text members without
extracting or executing them. These are source feasibility findings for the
Next-owned startup amendment, not green Core/Next implementation pins.
