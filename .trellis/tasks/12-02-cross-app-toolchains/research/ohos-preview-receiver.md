# OHOS Web preview receiver adapter research

Status: READY for root review. This is source research only; it does not enable the Web capability or claim runtime acceptance.

## Frozen inputs and inspected revisions

- The exact Next contract is `9e74ae678acf87573700161c38bc83e4aa09334f`; `git rev-parse <contract>:.trellis/tasks/12-02-cross-app-toolchains/design.md` verified design blob `e791debc8f9518009ba3b412461cce8ca1244cae`.
- Web source inspected at `98bee0fd00f83837a11862d2e6b705fa916d9ea5`.
- Core source inspected at `c2c3dd762f1e1f56bed60e511b8ef363cb6f8174`. This is not a green Core implementation pin. No Core source is copied here, and no proposed hook is treated as an existing signature.
- This report supplements the task design and earlier Web preview research in `10-22-standalone-offline-ide/research/web-owned-preview-next-integration-20261026.md`. That earlier ArkWeb work is a separate same-app static preview design, not the cross-app receiver implementation.

## Finding

Web already has an embedded Nginx runtime and a Dart session that can serve a project directory. It does not have an authenticated OHOS interop receiver, copied-project session lifecycle, or a receiver-owned browser surface. Existing OHOS preview opens an external view ability. The Core snapshot inspected has no Web target, `preview` action, revision-1 capability API, or receiver-owned preview UI hook. Therefore the runtime is a reusable engine candidate, not an adapter that can be wired today. Wait for the exact green Core receiver implementation and hook contract before source integration.

## Existing Web seams

| Source | Evidence | Relevance / limit |
|---|---|---|
| `lib/services/web_runtime.dart:47-79` | `WebRuntime.start(projectPath)` loads Web project config, selects embedded Nginx on OHOS/iOS, and falls back to WebForge only under its current `auto` conditions. | Entry accepts an app-local filesystem path; it has no interop session, copied-project ownership, token, timeout, or receiver UI input. Do not pass a sender path or infer the Core adapter API from this method. |
| `lib/services/nginx_session.dart:66-123` | `startWithHost` validates config, creates a temp Nginx prefix, starts `WebDevServer`, validates/starts the host and waits for readiness; failure cleans the partial session. | Strong lifecycle reuse candidate once the receiver hands the adapter its own validated staging root. Its existing initialization contract is product-specific. |
| `lib/services/nginx_session.dart:163-188, 259-275` | Readiness polls the listener and matches a session response header; `stop()` is memoized, stops Nginx, stops the middleware, drains logs/subscriptions, closes streams and removes the Nginx prefix. | Provides real readiness and idempotent engine teardown patterns. It does not own the receiver's copied project, OS ZIP grant, authenticated caller identity, receiver view or final interop callback. |
| `lib/services/nginx_session.dart:99-113, 314-345` | Current engine uses the temp-prefix basename as its token, `/__webforge/health`, `X-WebForge-Session`, and a project-generated Nginx configuration. | Does not meet the frozen OHOS receiver option names `/__qfli/health`, caller-provided receiver session secret, or receiver ownership by itself. Keep the contracts distinct; resolve a reviewed adapter mapping rather than silently aliasing fields. |
| `lib/services/nginx_host.dart:120-218` | `EmbeddedNginxHost` calls the existing `qflistudio/nginx` channel and waits for native stop/poll/release before returning. | Native lifecycle is reusable. This channel only forwards Nginx lifecycle calls; it is not an interop receiver or WebView bridge. |
| `ohos/entry/src/main/cpp/CMakeLists.txt:26-51`, `nginx_napi.cpp:1-9, 54-160` | Per-ABI embedded Nginx static archives link into `libqfli_nginx_napi`; NAPI exposes version/start/poll/stop/release. | Retain this engine unless the accepted Core interface requires a reviewed native change. Do not copy Core receiver code into this module. |
| `ohos/entry/src/main/ets/entryability/NginxBridge.ets:5-11, 20-56, 58-115` | `qflistudio/nginx` forwards the native lifecycle and ability destruction performs a bounded stop/poll/release. | Existing teardown concerns the Nginx worker only. It lacks project staging, session authentication, browser presentation, request timeout, and interop completion. |
| `ohos/entry/src/main/ets/entryability/EntryAbility.ets:36-43, 61-77, 107-113` | Ability registers Nginx; `openUrl` validates loopback HTTP(S) then starts a system `viewData` ability; destruction stops Nginx. | The current external-browser path is explicitly not receiver-owned preview. Add receiver integration separately and preserve unrelated `openUrl` behavior. |
| `ohos/entry/src/main/ets/pages/Index.ets:56-79` | Production page mounts only `FlutterPage`; back press emits the existing event. | There is no production preview component, close control, or receiver display state. A new owned preview surface and an explicit mount/visibility handoff are required. |

The contract calls for an OHOS copied-project Web receiver, with `presentation=receiver`, `delivery=final`, `sourceMode=copied-project`, `bridgeMode=receiver-owned`, loopback host, OS-assigned port, health path/token, 10-second startup limit, and final-on-close/timeout/cancel/error policy (contract §10, design lines 1019-1050). The receiver must not return the private project path or listener URL to Studio. `preview-ready` remains internal while the screen stays open.

## Core API gaps at inspected SHA

These gaps are directly visible in Core source and block claiming that a Web adapter is implementable against a current public API:

1. `lib/interop/interop_targets.dart:14-32, 36-66, 69-108` has only Java, C/C++, and Python targets. There is no Web target or per-platform capability document.
2. `lib/interop/interop_protocol.dart:19-26, 284-345` exposes only `compile`, `run`, and `analyze`; the request has no revision-1 `purpose`, preview options, generation, or expected receiver identity fields.
3. `lib/interop/interop_protocol.dart:522-580` models terminal/output events but has no `preview-ready`, receiver identity binding, capability document, or structured receiver terminal result.
4. `lib/interop/interop_transport.dart:124-135, 137-202, 204-303` exposes probe/start/cancel for the existing flow. Probe only returns protocol and languages. Cancel identifies the old run by session ID and has no confirmed-stop result on the foreground route.
5. `lib/interop/interop_runner.dart:103-175, 184-260` collects a general project snapshot and starts `run`; it has no Web preview/lifetime/UI adapter path.
6. `lib/interop/interop_payload.dart:33-45, 57-115` can collect bounded regular files while excluding links, hidden paths and build/cache directories. It is not the receiver's granted-URI ZIP copy/validation/extraction API. `lib/interop/interop_zip.dart:17-46` writes under shared `qfli_interop/out` and removes prior entries. Do not reuse that as the contract's per-session, concurrent-safe grant/staging lifecycle without the accepted Core implementation.
7. `lib/services/studio_profile.dart:145-168, 448-452` gives the app a local `webPreviewFactory(String projectPath)` and a session with only `url`, `debugStream`, and `stop()`. It defines no receiver-owned UI or authenticated interop hook.

Core may add synchronized OHOS receiver resources and a Dart capability/transport layer in its green implementation. Their paths, callback direction, payload types, error mapping and lifecycle methods are not available at the inspected SHA. Obtain that implementation SHA and source contract first; use its exact receiver entry and adapter hooks. Do not create lookalike public signatures in Web.

## Required lifetime mapping once Core hooks exist

| Concern | Receiver/framework ownership | Web adapter responsibility | Existing Web reuse / gap |
|---|---|---|---|
| Caller and session admission | Validate actual OS caller identity, expected Web bundle, negotiated receiver version, session token and generation before changing pending/active state. Bind the accepted identity tuple to that session. | Accept only an authenticated, negotiated Web `preview`; reject stale, foreign, duplicate, or busy requests. | No equivalent receiver exists in Web. The current preview server token only protects its own health route. |
| Project copy and lease | Consume the OS read-granted ZIP URI; copy to receiver-owned random staging; validate digest, paths, quotas and entries before extraction; keep concurrent sessions isolated. | Use only the Core-provided receiver staging root and its lifetime/lease. Never reopen an arbitrary caller path or rewrite the project. | Core's current payload collector is an outbound file list and current ZIP writer is shared-cache based. Neither is the inbound receiver contract. |
| Runtime setup | Own the request deadline and cleanup state while invoking the selected product adapter. | Start the existing Web serving engine against the validated staged root, with proxy/config policy explicit; do not treat general JS execution as a toolchain action. | `WebRuntime.start` loads per-project `.qfli/web.json` and accepts loopback proxy configuration under `validateOffline`; receiver-side policy/configuration needs a specific reviewed choice. No copied-session entry point exists. |
| Health/readiness | Bound startup; expose readiness only after actual loopback bind and exact session-token health response. | Start ArkUI presentation only after the receiver's own health probe succeeds; keep the listener URL and secret local to the receiver. | `NginxSession` has a bounded health probe, but its route/header/token contract differs from §10. |
| Preview UI | Keep the receiver surface and runtime alive across pause/focus loss/switch-away. | Present the staged site in receiver-owned UI; explicit close returns control to the framework. | `Index.ets` has no Web component; `EntryAbility.openUrl` opens another ability. |
| Close/cancel/timeout | One generation-scoped terminal; cancel only the matching request; timeout uses the original request deadline; a pause or ready state is not terminal. Report confirmed stop only after runtime and owned input/execution resources stop. | Make stop/close idempotent; stop UI/work admission, await Nginx/native release, then release receiver staging/grant and report the result through Core's exact final hook. | Nginx stop is memoized and waits for its native lifecycle. No receiver-level stop acknowledgment, request timeout, or final callback exists. |
| Failure/process loss | Emit one authenticated error terminal for receiver failures; if the OS kills the receiver without a terminal, caller reports unconfirmed transport loss rather than invented success. | Convert Nginx start/health/render failures into the accepted Core terminal error; make cleanup safe on ability destruction. | Current `openUrl` start success is not proof that a preview page rendered or that a session remains alive. |

The receiver health token and the interop callback session token are separate values with separate audiences. Keep both opaque and out of logs/UI. The contract gives the health token no generation grammar; use the exact Core/contract generator and validation once pinned, not a locally invented token format.

## Implementable Web-owned file boundary

After Core lands and root accepts its exact green SHA, keep Web ownership limited to:

- **New owner adapter:** `ohos/entry/src/main/ets/entryability/WebPreviewAdapter.ets` (working filename) for Web-specific preview setup/ready/close/error mapping through the accepted Core hook. Its callback and framework API must be taken from Core, not guessed here.
- **New owner UI:** `ohos/entry/src/main/ets/pages/WebToolchainPreview.ets` (working filename) for the receiver-owned Web surface and explicit close affordance. No external system-browser handoff.
- **`ohos/entry/src/main/ets/entryability/EntryAbility.ets`:** register/delegate the accepted receiver hook and route ability destruction through the framework's session cleanup, while retaining the normal platform `openUrl` branch.
- **`ohos/entry/src/main/ets/pages/Index.ets`:** mount/toggle the owner UI without disposing the existing Flutter page or changing startup splash/back behavior outside the receiver path.
- **`lib/services/` only if the accepted Core adapter contract runs the Web server in Dart:** add one Web-owned wrapper around the existing Nginx/WebDevServer lifecycle. The cross-runtime handoff is not specified by inspected Core; root must assign this Dart boundary only after reviewing the green hook. Keep `lib/services/nginx_session.dart`, `nginx_host.dart`, and the `qflistudio/nginx` wire contract unchanged unless a reviewed requirement proves they need changes.
- **Native Nginx files:** no C/CMake/NAPI change is currently justified. Reopen `ohos/entry/src/main/cpp/CMakeLists.txt` and `nginx_napi.cpp` only if accepted Core hooks require new native functionality; never copy receiver code into them as a shortcut.

Do not edit shared Core files, generated receiver files, app identity, Android application ABIs or the existing three-ABI Web app in this receiver slice. Any generated/shared source path must be decided by the Core owner and pinned before implementation.

## Hosted verification plan

1. **Core gate first:** Core's own GitHub-hosted tests must prove strict request decoding, full canonical dual-platform capability decoding, caller/session/generation binding, granted-URI ZIP validation, duplicate/stale/cancel behavior, single terminal delivery and lease cleanup. Pin the exact passing Core implementation SHA into the integration plan. Current Web `cloud-check.yml` path dependency resolves the sibling core; record that exact Core SHA for every run.
2. **Web Dart gate:** extend Web host tests with injected/fake Nginx host and a local loopback fixture. Cover staged-root-only serving; port 0; health-token match/mismatch and startup deadline; successful start before UI-ready; start/config/health failure cleanup; cancel/close/timeout races; duplicate stop; stale generation; and listener refusal plus staging/grant cleanup after confirmed stop. Reuse the existing suites `test/nginx_host_test.dart`, `test/nginx_session_test.dart`, `test/web_dev_server_test.dart`, and `test/web_app_test.dart` where their contracts fit; do not label these host tests as OHOS UI acceptance.
3. **OHOS source/package gate:** the PR-triggered `.github/workflows/app-packages.yml` OHOS job must compile the new ArkTS receiver adapter and Index UI, link the freshly built embedded Nginx, build a fresh unsigned arm64 HAP/APP, and verify package membership/ABI. `native-ohos-build.yml` is the existing PR-triggered native compile/ELF gate. Neither compile gate proves the receiver Web surface works on a device.
4. **ArkTS/receiver tests:** add tests under `ohos/entry/src/ohosTest` and invoke them in a GitHub-hosted OHOS SDK job if that runner/toolchain exposes the required test target. Exercise identity refusal, copied ZIP staging, token mismatch, readiness timeout, close/pause/resume semantics, one final terminal, late callback rejection and destruction cleanup. The current workflow evidence inspected builds HAP/APP but does not show an OHOS test-runner invocation; do not count test source files as executed tests.
5. **Runtime evidence boundary:** host Dart tests and HAP compilation cannot prove Web rendering, back/close, ArkUI lifecycle, actual health behavior on OHOS, or process-death reporting. Record those as explicit device/runtime gates through the authorized hosted route; do not convert a build into receiver acceptance.

## Handoff blockers

- Core receiver/capability green implementation SHA and exact owner hook are absent.
- Web's Nginx session health route/token contract is not the frozen Core receiver health route/token contract.
- No source path currently presents an owned Web view or links an authenticated received ZIP session to the Web runtime.
- Web project config permits validated literal-loopback proxies; decide the receiver's allowed project configuration from the frozen contract before exposing copied project settings to the runtime.
- The current HAP workflow is a compile/package gate, not an OHOS receiver test/device gate.

Source review is ready. No source was copied and no implementation signature was invented.
