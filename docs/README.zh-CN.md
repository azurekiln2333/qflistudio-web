# QFLIWebForge
[English](../README.md) | 简体中文 | [繁體中文](README.zh-TW.md)

QFLIWebForge 是离线网页编辑和学习应用，适合编写 HTML、CSS 和 JavaScript 网页的人。

## 功能

- 使用语法高亮编辑 HTML、CSS 和 JavaScript，支持同时打开多个文件。
- 使用空白模板或 Web 模板创建项目。
- 在本机预览项目，查看控制台消息、错误和网页请求。
- 长按运行按钮，预览当前 HTML 文件。
- 学习 481 个离线主题，每个主题都配有教程和可导入编辑器的示例。
- 查找缺失的网页资源，检查 HTML 标签配对和无障碍细节。
- 计算 CSS 颜色、对比度、盒子尺寸和选择器优先级。
  优先级决定样式的先后顺序。
- 在本机格式化 JSON，对网址和 Base64 编码或解码。
  Base64 是用文本表示二进制数据的格式。

教程和示例说明采用简体中文。
主题涵盖 HTML、CSS 和 JavaScript。

## 支持平台

- Android
- HarmonyOS / OpenHarmony
- iOS
- Linux
- Windows
- macOS

## 快速上手

1. 打开应用，用 Web 模板创建项目。
2. 在编辑器打开 `src/index.html`。
3. 编辑网页后保存文件。
4. 点击运行按钮，打开项目预览。
5. 打开工具页，查看本机请求或使用网页和 CSS 工具。

你也可以打开教程或示例，将代码导入编辑器。

## 隐私与权限

编辑器、课程和工具在本机工作，不要求账号，也不向云端上传内容。
Android 和 HarmonyOS 声明联网权限用于本机预览，HarmonyOS 还申请剪贴板权限用于粘贴。

## 不支持

- 不支持断点调试。
- 不提供账号登录、云同步或 Git 集成。
- 不提供外部 HTTP 客户端或外部代理控件。

## 相关项目

- [QFLIStudioN](https://github.com/azurekiln2333/qflistudio-next)：多语言编辑器。
- [QFLIPyFlow](https://github.com/azurekiln2333/qflistudio-python)：Python 编辑器。[QFLIDartWing](https://github.com/azurekiln2333/qflistudio-dart)：Dart 编辑器。
- [QFLIStudio Core](https://github.com/azurekiln2333/qflistudio-core)：共享编辑器组件。

## 许可证

应用代码采用 [GNU GPL v3.0](../LICENSE) 许可证。
原创课程采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 许可证。
单独声明许可证的内容沿用原许可证。
第三方许可见 [Nginx](../vendor/nginx/LICENSE)、[Android glob](../vendor/nginx/android-glob/LICENSE) 和 [QuickJS（MIT）](../vendor/quickjs/LICENSE)。

开发者文档：[docs/development.md](development.md)
