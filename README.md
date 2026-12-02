# QFLIWebForge
English | [简体中文](docs/README.zh-CN.md) | [繁體中文](docs/README.zh-TW.md)

QFLIWebForge is an offline web editor and learning app for people who want to create HTML, CSS, and JavaScript pages.

## Features

- Edit HTML, CSS, and JavaScript files with syntax highlighting and multiple open files.
- Start a project with an empty template or a Web template.
- Preview a project on your device and read its console messages, errors, and page requests.
- Long-press Run to preview the current HTML file.
- Learn from 481 offline topics, each with a tutorial and an example you can import into the editor.
- Find missing page resources and check HTML tag pairs and accessibility details.
- Calculate CSS colors, contrast, box sizes, and selector priority, which determines which style takes precedence.
- Format JSON and encode or decode web addresses and Base64, a text format for binary data, on your device.

Tutorials and example explanations use Simplified Chinese.
The topics cover HTML, CSS, and JavaScript.

## Platforms

- Android
- HarmonyOS / OpenHarmony
- iOS
- Linux
- Windows
- macOS

## Getting started

1. Open the app and create a project with the Web template.
2. Open `src/index.html` in the editor.
3. Edit the page and save your changes.
4. Tap Run to open the project preview.
5. Open Tools to inspect local requests or use the page and CSS tools.

You can also open a lesson or example and import its code into the editor.

## Privacy

The editor, lessons, and tools work locally without an account or cloud uploads.
Android and HarmonyOS declare network access for local preview, and HarmonyOS requests clipboard access for pasting into the editor.

## Not supported

- No breakpoint debugging.
- No account login, cloud sync, or Git integration in this app.
- No external HTTP client or external proxy controls.

## Related projects

- [QFLIStudioN](https://github.com/azurekiln2333/qflistudio-next), the multi-language editor.
- [QFLIPyFlow](https://github.com/azurekiln2333/qflistudio-python) for Python and [QFLIDartWing](https://github.com/azurekiln2333/qflistudio-dart) for Dart.
- [QFLIStudio Core](https://github.com/azurekiln2333/qflistudio-core), the shared editor components.

## License

The application code uses [GNU GPL v3.0](LICENSE).
The original curriculum uses [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
Content with a separate license keeps that license.
Third-party notices cover [Nginx](vendor/nginx/LICENSE), [Android glob](vendor/nginx/android-glob/LICENSE), and [QuickJS (MIT)](vendor/quickjs/LICENSE).

Developer documentation: [docs/development.md](docs/development.md)
