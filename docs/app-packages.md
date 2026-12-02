# GitHub 应用安装包构建

`App packages` 工作流在 GitHub 托管机上尝试构建六个平台的迁移包。
工作流定义不等于安装包结果。
只有托管运行产生安装包并通过内容验证，运行才提供安装包证据。
代理不在本地构建、测试、验证或下载安装包。

开发规则与历史证据见 [开发记录](development.md)。
打包契约与 2026-12-02 的历史运行见
[发布验证第 9 节](../.trellis/spec/backend/release-verification.md#9-webforge-rollout-package-contract--2026-12-02)。

## 所有权与发布

- 根协调者直接向 GitHub 推送功能分支并创建 PR。
- 代码和工作流变更须在 PR 检查全部成功后合并。
- 文档和 Trellis 记录可以直接推送 `main`。
- 本项目不再使用旧的 D 盘门禁请求文件。
- 根协调者负责 Git 操作、工作流触发和最终证据记录。
- 分发签名由私有 `qflistudio-release` 仓库负责。

## 固定输入

每次打包使用相同的不可变输入。
工作流不使用浮动分支和 `latest`。

| 输入 | 固定值 |
| --- | --- |
| Flutter 标签 | `3.41.10-ohos-1.0.0` |
| Flutter 剥离提交 | `244a0e8abb3085e8675589b13e219af8c41cb7aa` |
| Core 提交 | `b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce` |

`setup-app-build` 会检查 Flutter 标签指向上述剥离提交。
工作流会把 Core 检出到 `../qflistudio-core`。
Dart 包名保持 `qfli_studio_core`。
运行摘要会记录 Web、Core 和 Flutter 的提交值。

## 安装包与身份

工作流为每个平台定义一个包作业。
包名使用 `qfli-webforge-<版本>-<平台>[-<架构>]` 格式。
非标签运行使用 `pubspec.yaml` 版本和提交短编号。
标签运行使用去掉 `v` 前缀的标签名。

| 平台 | 输出文件 | 架构 | 身份 | 签名状态 |
| --- | --- | --- | --- | --- |
| Android | `*.apk` | `arm64-v8a`、`armeabi-v7a`、`x86_64` | applicationId `com.azurekiln.qfli.webforge` | 调试密钥 |
| OHOS | `*.hap`、`*.app` | `arm64-v8a` | bundleName `com.azurekiln.qfli.web` | 未签名 |
| iOS | `*.ipa` | arm64 | iOS Runner | 未签名 |
| Linux | `*.tar.gz`、`*.deb` | x86_64 | `qfli_web` | 不签名 |
| Windows | `*.zip`、`*-setup.exe` | x86_64 | `qfli_web.exe` | 不签名 |
| macOS | `*.dmg` | arm64 | macOS 应用 | ad-hoc，未公证 |

Android 和 OHOS 使用不同身份。
不要把 Android applicationId 写入 OHOS 配置。

`.github/release-artifacts.json` 绑定当前消费者契约：

| 平台 | Actions 产物 | 文件匹配 | 身份字段 |
| --- | --- | --- | --- |
| Android | `app-package-android` | `*.apk` | `com.azurekiln.qfli.webforge` |
| OHOS | `app-package-ohos` | `*.hap`、`*.app` | `com.azurekiln.qfli.web` |

## 触发方式

`app-packages.yml` 支持下列触发方式：

- `pull_request`：为 PR 运行源码检查和六个平台包作业。
- `push` 到 `main`：只在匹配路径变化时运行。
- `push` 标签 `v*`：运行标签打包流程。
- `workflow_dispatch`：在 Actions 页面手动运行。

`main` 推送路径包含工作流、发布清单、依赖锁文件、脚本、资源、安装程序、平台目录、`lib`、`test` 和 `integration_test`。
PR 与 `main` 推送都会先运行可复用的 `cloud-check.yml`。
手动运行不接受自定义输入。
固定输入写在工作流环境变量和 setup action 中。

标签运行只有在 `cloud-check` 和六个平台包作业全部成功时才会创建 GitHub Release。
作业失败、取消或跳过时不会创建 Release。
这条规则不把作业定义当成包结果。

## Actions 产物

非标签运行把已验证的包保存为 Actions 产物。

1. 打开对应的 Actions 运行记录。
2. 检查运行提交和输入摘要。
3. 在页面底部打开 `Artifacts`。
4. 下载所需产物并解压。

下载需要登录 GitHub。
产物保留 14 天。

| 产物名 | 内容 |
| --- | --- |
| `app-package-android` | APK、SHA-256 文件和摘要 |
| `app-package-ios` | IPA、SHA-256 文件和摘要 |
| `app-package-ohos` | HAP、APP、SHA-256 文件和摘要 |
| `app-package-linux` | `tar.gz`、`deb`、SHA-256 文件和摘要 |
| `app-package-windows` | `zip`、安装程序、SHA-256 文件和摘要 |
| `app-package-macos` | DMG、SHA-256 文件和摘要 |
| `app-build-logs-<平台>` | 对应平台的构建日志 |

每个包附带同名 `.sha256` 文件。
平台摘要记录包名、签名状态、Core 提交、Flutter 提交、原生来源和 SHA-256。
标签 Release 还包含 `SHA256SUMS` 和签名状态表。

## 签名策略

迁移包不使用分发签名凭据。
当前工作流不读取 Android 分发密钥。
Android release 使用 Gradle debug key。
摘要会记录 `debug key`。

OHOS 工作流在托管机副本中清空 `signingConfigs` 和产品签名字段。
工作流使用 `--no-codesign` 构建未签名 HAP 和 APP。
仓库不保存签名材料。

未签名或调试签名只证明迁移包内容。
它不证明商店发布、分发签名、设备安装或设备运行。

## OHOS HAP 与 APP

OHOS 包作业使用固定 Flutter 输入
`244a0e8abb3085e8675589b13e219af8c41cb7aa`。
它使用 Flutter APP 包装命令，而不是单独运行裸 `hvigorw assembleApp`：

```text
flutter build app --release --target-platform ohos-arm64 --no-codesign
```

工作流同时传入一个 `--dart-define`。
Flutter wrapper 把目标平台和 BuildInfo 参数传给 Hvigor。
`--target-platform ohos-arm64` 让 Flutter 运行时只使用 arm64。
工作流把 entry 模块的 `abiFilters` 临时改为 `arm64-v8a`。
仓库中的构建配置不被改写。

工作流要求本次运行产生一个新的非空 HAP 和一个新的非空 APP：

```text
ohos/entry/build/default/outputs/default/*-unsigned.hap
ohos/build/outputs/default/*.app
```

工作流把它们重命名为：

```text
qfli-webforge-<版本>-ohos-arm64.hap
qfli-webforge-<版本>-ohos-arm64.app
```

包验证器要求下列内容：

- HAP 只有请求的 arm64 运行时 ABI。
- 每个运行时 ABI 含 `libapp.so`、`libflutter.so`、`libqfli_nginx_napi.so`、`libqfli_web_syntax.so` 和 `libqfli_web_cdp_transport.so`。
- 每个 `libs/**/*.so` 是匹配目录 ABI 的小端 ELF64 DYN。
- Nginx 和 QuickJS 内容标记存在。
- HAP 不含进程式 Nginx 二进制文件。
- APP 恰好含一个嵌套 HAP，且不含 HSP。
- APP 的嵌套 HAP 与独立 HAP 的载荷成员相同。

验证还会检查 `module.json`、`pack.info`、版本和 bundleName。
完整成员、ABI、ELF、APP 嵌套成员和历史失败运行见
[发布验证第 9 节](../.trellis/spec/backend/release-verification.md#9-webforge-rollout-package-contract--2026-12-02)。

OHOS 工具链下载失败时，作业报告 `OHOS toolchain blocker` 并失败。
失败作业不产出可交付 HAP 或 APP。
跳过作业不计入六平台交付。

## Android APK

Android 作业为三个 ABI 构建 release APK：

```text
flutter build apk --release --target-platform android-arm,android-arm64,android-x64
```

工作流在托管机上为三个 ABI 构建 Nginx。
Gradle 构建 QuickJS 语法桥。
`apksigner verify --print-certs` 必须报告 Android Debug 证书。
包验证器还要求每个 ABI 的 Flutter、Nginx 和 QuickJS 成员。

这个 APK 只能作为迁移验证包。
分发前必须由中心签名仓库重新签名。

## Linux 包

Linux 作业在 Ubuntu 24.04 上构建 x86_64 包。
工作流安装 `libgtk-3-dev`、`liblzma-dev` 和 `libsecret-1-dev`。

Debian 包声明下列运行依赖：

```text
libgtk-3-0t64 | libgtk-3-0
liblzma5
libsecret-1-0
```

`tar.gz` 包含可运行的 `qfli_web` 和 Nginx 预览服务。
`deb` 复制同一应用目录，并提供启动器和桌面入口。
工作流不发布 RPM、AppImage 或 Flatpak。

## Windows 包

Windows 作业先准备固定版本的 Inno Setup 编译器。
工作流运行下列门禁：

1. 下载官方 Inno Setup `6.7.4` 安装程序。
2. 检查发布文件 SHA-256。
3. 检查 Authenticode 签名和签名者 `Pyrsys B.V.`。
4. 检查产品版本。
5. 要求三个 `PASS` 标记全部存在。

门禁通过后，工作流安装编译器并记录 `ISCC.exe` 路径。
门禁失败或缺少编译器时，作业失败。

Windows setup action 会启用 `git config --global core.longpaths true`。
工作流使用 `cygpath` 转换 Inno 路径。
带斜杠参数的命令使用 `MSYS_NO_PATHCONV=1`。

工作流运行 `flutter build windows --release`。
它上传 ZIP 和未签名的 `*-setup.exe`。
验证器会静默安装安装程序。
验证器会逐文件比对安装载荷。
验证器会静默卸载安装程序。

## 其他平台

iOS 作业使用 `flutter build ios --release --no-codesign`。
它上传未签名 arm64 IPA。

macOS 作业构建 arm64 应用并创建 DMG。
应用使用 ad-hoc 签名。
应用未经公证。

## 证据边界

`scripts/verify_app_package.py` 只验证包内容、成员、身份、原生库和 SHA-256 值。
Linux Debian 和 Windows 的包验证还会在托管机上比对载荷。
这些检查不验证设备安装、设备运行、商店接收或分发签名。

根协调者必须记录运行 URL、Web SHA、Core SHA、Flutter SHA、作业结论、实际包名、签名状态和 SHA-256。
历史运行保留在 [开发记录](development.md) 和 [发布验证第 9 节](../.trellis/spec/backend/release-verification.md#9-webforge-rollout-package-contract--2026-12-02)。
历史失败运行不能证明当前提交成功。
