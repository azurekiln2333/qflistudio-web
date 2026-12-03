# QFLIWebForge development

User documentation: [English](../README.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md).

This document indexes current development rules and historical engineering records.
It does not copy the implementation contracts from `.trellis/spec/`.
It links the original English, Simplified Chinese and Traditional Chinese README sources.
Identical translated facts appear once in this index.

## Current policy and release observation

- Run builds, tests, lint, analysis, dependency installation and package verification on GitHub-hosted runners only.
- Inspect and edit source locally. Keep SDKs, caches, generated output, private signing material and Actions artifacts out of the source workspace.
- The root coordinator owns Git mutations and workflow dispatch. Code and workflow changes require a pull request with all CI checks successful before merge. Documentation and Trellis records may publish directly to `main`.
- Distribution signing belongs to the private `qflistudio-release` repository. This repository does not store distribution signing keys.

See the [repository policy](../AGENTS.md) and [approved rollout requirements](../.trellis/tasks/archive/2026-12/12-02-product-rollout/prd.md).
Older local-execution, gate-file, mirror-publication and cleanup instructions remain historical records.

The GitHub API reported **0 GitHub Releases on December 2, 2026**.
This is a dated observation, not a permanent release policy.
Use the selected Actions run's source revision, artifact metadata, signing state and checksums as package evidence.

## Identity and pinned inputs

| Item | Value / source |
| --- | --- |
| Product | QFLIWebForge |
| Repository folder / Dart package | `qflistudio-web` / `qfli_web` |
| Shared-core folder / Dart package | Sibling `qflistudio-core` / `qfli_studio_core` |
| Version | `1.0.0+1` in [pubspec.yaml](../pubspec.yaml) |
| Dart SDK constraint | `^3.11.5` in [pubspec.yaml](../pubspec.yaml) |
| Android application ID | `com.azurekiln.qfli.webforge` in [Gradle configuration](../android/app/build.gradle.kts) |
| OHOS bundle name | `com.azurekiln.qfli.web` in [app.json5](../ohos/AppScope/app.json5) |
| Flutter tag | `3.41.10-ohos-1.0.0` |
| Flutter peeled commit | `244a0e8abb3085e8675589b13e219af8c41cb7aa` |
| Core commit | `b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce` |

`pubspec.yaml` resolves the shared package at `../qflistudio-core`.
Use the peeled Flutter commit, not the annotated tag-object SHA.
Record the Web source SHA with both dependency SHAs in hosted evidence.
The Android and OHOS identifiers are distinct. The old READMEs use the generic label "Application ID" for the Android value.
Older directory names remain in the historical source archive below.

## Workflows and package operations

| Work | Source |
| --- | --- |
| Source policy, Flutter analysis and tests | [Cloud checks](../.github/workflows/cloud-check.yml) |
| App package jobs and package-content checks | [App packages workflow](../.github/workflows/app-packages.yml) and [package guide](app-packages.md) |
| Android native libraries and Linux regression tests | [Native build workflow](../.github/workflows/native-build.yml) |
| OHOS native libraries | [Native OHOS workflow](../.github/workflows/native-ohos-build.yml) |
| iOS and macOS native libraries | [Native Apple workflow](../.github/workflows/native-apple-build.yml) |
| Native artifacts, 2026-11-17 run evidence and retention | [Native build guide](native-builds.md) |
| Workspace inventory and preservation decisions | [Workspace cleanup record](workspace-cleanup.md) |

A workflow definition is not proof of a successful run.
A package build, native host test, device run and distribution signature are separate evidence scopes.
A skipped platform is not a passed delivery gate.

## Implementation contracts

Use these specifications for the contracts and verification commands formerly embedded in the READMEs.
Their existing content is the source of truth. This index does not restate it.
The cloud-only policy above overrides local-execution examples in historical documents.

| Topic | Specification |
| --- | --- |
| Repository layout and shared-core ownership | [Directory structure](../.trellis/spec/backend/directory-structure.md) |
| Preview, current-file Run, `.qfli/web.json`, engines, proxy restrictions, diagnostics and CSP | [Web runtime](../.trellis/spec/backend/web-runtime.md) |
| Nginx process/embedded engines, packaging and lifecycle | [Native runtime](../.trellis/spec/backend/native-runtime.md) |
| HTML/CSS parsing, QuickJS, unsaved-buffer analysis and unavailable backends | [Code analysis](../.trellis/spec/backend/web-code-analysis.md) |
| Local tools, source inspection and terminal entry | [Offline Web tools](../.trellis/spec/frontend/offline-web-tools.md) |
| Tutorial/example imports and executable HTML format | [Content imports](../.trellis/spec/frontend/content-import.md) |
| Content generation, semantic assertions and ArkWeb verification | [Catalog verification](../.trellis/spec/backend/catalog-verification.md) |
| Release-mode dependency regeneration, signing and device evidence | [Release verification](../.trellis/spec/backend/release-verification.md) |
| Test conventions and evidence boundaries | [Quality guidelines](../.trellis/spec/backend/quality-guidelines.md) |

## Historical evidence index

These records retain dates, totals, hashes, failures and limits removed from the user READMEs.
Each record describes only its captured source and execution scope.
Source repairs do not change the outcome of an earlier run.

| Date / subject | Exact record |
| --- | --- |
| 2026-10-01 to 10-03 Windows, Android and Linux engine checks and platform limits | [Native runtime verification](../vendor/nginx/VALIDATION.md) |
| 2026-10-12 HarmonyOS embedded-engine phone evidence | [HarmonyOS record](../vendor/nginx/VALIDATION.md#harmonyos-embedded-engine-2026-10-12) |
| 2026-10-15 Android ARM64 native smoke | [Native integration result](../.trellis/tasks/10-15-webforge-nginx-integration/result.md) |
| 2026-10-15 app checks, artifact hashes, debug signing and unsigned OHOS limits | [Release results](../.trellis/tasks/10-15-webforge-store-readiness/results.md) and [artifact audit](../.trellis/tasks/10-15-webforge-store-readiness/final-artifact-audit.json) |
| 481-topic catalog totals and uniqueness | [Catalog audit](../.trellis/tasks/10-22-standalone-offline-ide/research/catalog-481-audit.md) |
| 2026-10-22 desktop and mobile browser runs | [Desktop](../.trellis/tasks/10-22-standalone-offline-ide/research/browser-481-desktop.md) and [mobile](../.trellis/tasks/10-22-standalone-offline-ide/research/browser-481-mobile.md) reports |
| 2026-10-22 ArkWeb result of 474/481 and seven failures | [ArkWeb report](../.trellis/tasks/10-22-standalone-offline-ide/research/ohos-481-final.md) and [acceptance ledger](../.trellis/tasks/10-22-standalone-offline-ide/research/acceptance-ledger.md) |
| 2026-10-26 production CSP regression and incomplete whole-suite gate | [C782 report](../.trellis/tasks/10-22-standalone-offline-ide/research/web-c782-validation-20261026.md) |
| Historical `5bd2e3a` publication and its scope | [Acceptance ledger](../.trellis/tasks/10-22-standalone-offline-ide/research/acceptance-ledger.md) |
| C843 failure and source-only follow-up boundary | [C843 report](../.trellis/tasks/10-22-standalone-offline-ide/research/web-c843-validation-20261026.md) |
| C895 phase counts, resource release, timing and C904 acceptance | [C895 report](../.trellis/tasks/10-22-standalone-offline-ide/research/web-c895-validation-20261026.md) |
| C895 Core binding, remaining open gates and non-proven claims | [C895 Core](../.trellis/tasks/10-22-standalone-offline-ide/research/web-c895-validation-20261026.md#core), [open gates](../.trellis/tasks/10-22-standalone-offline-ide/research/web-c895-validation-20261026.md#remaining-open) and [limits](../.trellis/tasks/10-22-standalone-offline-ide/research/web-c895-validation-20261026.md#not-proven) |
| 2026-11-17 native workflow runs and Apple build status at that checkpoint | [Native build guide](native-builds.md) |
| 2026-12-02 main rollout: five workflows and six platform package sets successful at `44b811ce8a1bd64e0586e8bbe82e6749db8f05ad` | [Acceptance and preservation record](../.trellis/tasks/archive/2026-12/12-02-product-rollout/research/preflight.md#accepted-rollout-source--recorded-2026-12-03) and [nine-file package receipt](../.trellis/tasks/archive/2026-12/12-02-product-rollout/research/main-package-receipt.json) |

## Original-language README archive

Commit **`b705431`** retains the former README content:

- [English README](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md).
- [简体中文 README](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.md).
- [繁體中文 README](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.zh-Hant.md).

These are archival links, not current setup instructions.
This map points to the source sections that contain facts outside the specifications and evidence index above.

| Retained source material | Exact source |
| --- | --- |
| Product identity, shared package and original product/profile description | [English product identity](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#product-identity), [Simplified Chinese source](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.md) and [Traditional Chinese source](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.zh-Hant.md) |
| Original feature inventory, offline/privacy boundary and system-browser limitation | [English features](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#features) and [offline boundary](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#offline-boundary). The two Chinese source files above retain their original wording |
| Original directory tree and source ownership outline | [English repository layout](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#repository-layout) |
| Optional `.qfli/web.json` example, historical setup, dependency-network caveat and build commands | [English quick start](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#quick-start), [Simplified Chinese source](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.md) and [Traditional Chinese source](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.zh-Hant.md) |
| Original verification command order and host/device distinction | [English verification](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#verification), plus both linked Chinese source files |
| Original platform table, snapshot-specific host/device availability and signing notes | [English platform limits](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#platform-limits), plus both linked Chinese source files. Dated evidence is indexed above |
| License scope and third-party notices | [English license](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.en.md#license), [Simplified Chinese source](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.md) and [Traditional Chinese source](https://github.com/azurekiln2333/qflistudio-web/blob/b705431/README.zh-Hant.md) |
| Earlier WebForge release-readiness and offline-IDE task context | [Store-readiness task](../.trellis/tasks/10-15-webforge-store-readiness/prd.md) and [offline-IDE task](../.trellis/tasks/10-22-standalone-offline-ide/prd.md) |

Chinese source links retain their exact original wording and modality, including “可能”.
They are not translated or duplicated in this entry document.
