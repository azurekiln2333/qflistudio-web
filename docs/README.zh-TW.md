# QFLIWebForge
[English](../README.md) | [简体中文](README.zh-CN.md) | 繁體中文

QFLIWebForge 是離線網頁編輯與學習應用程式，適合編寫 HTML、CSS 和 JavaScript 網頁的人。

## 功能

- 使用語法醒目提示編輯 HTML、CSS 和 JavaScript，支援同時開啟多個檔案。
- 使用空白範本或 Web 範本建立專案。
- 在本機預覽專案，查看主控台訊息、錯誤和網頁請求。
- 長按執行按鈕，預覽目前的 HTML 檔案。
- 學習 481 個離線主題，每個主題都附有教學和可匯入編輯器的範例。
- 尋找缺少的網頁資源，檢查 HTML 標籤配對和無障礙細節。
- 計算 CSS 色彩、對比度、方塊尺寸和選擇器優先順序。
  優先順序決定樣式的先後順序。
- 在本機格式化 JSON，對網址和 Base64 編碼或解碼。
  Base64 是以文字表示二進位資料的格式。

教學和範例說明採用簡體中文。
主題涵蓋 HTML、CSS 和 JavaScript。

## 支援平台

- Android
- HarmonyOS / OpenHarmony
- iOS
- Linux
- Windows
- macOS

## 快速上手

1. 開啟應用程式，用 Web 範本建立專案。
2. 在編輯器開啟 `src/index.html`。
3. 編輯網頁後儲存檔案。
4. 點選執行按鈕，開啟專案預覽。
5. 開啟工具頁，查看本機請求或使用網頁和 CSS 工具。

你也可以開啟教學或範例，將程式碼匯入編輯器。

## 隱私與權限

編輯器、課程和工具在本機運作，不要求帳號，也不向雲端上傳內容。
Android 和 HarmonyOS 宣告網路權限供本機預覽，HarmonyOS 另申請剪貼簿權限供貼上內容。

## 不支援

- 不支援中斷點偵錯。
- 不提供帳號登入、雲端同步或 Git 整合。
- 不提供外部 HTTP 用戶端或外部代理控制項。

## 相關專案

- [QFLIStudioN](https://github.com/azurekiln2333/qflistudio-next)：多語言編輯器。
- [QFLIPyFlow](https://github.com/azurekiln2333/qflistudio-python)：Python 編輯器。[QFLIDartWing](https://github.com/azurekiln2333/qflistudio-dart)：Dart 編輯器。
- [QFLIStudio Core](https://github.com/azurekiln2333/qflistudio-core)：共用編輯器元件。

## 授權條款

應用程式碼採用 [GNU GPL v3.0](../LICENSE) 授權條款。
原創課程採用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 授權條款。
另行宣告授權條款的內容沿用原授權條款。
第三方授權條款見 [Nginx](../vendor/nginx/LICENSE)、[Android glob](../vendor/nginx/android-glob/LICENSE) 和 [QuickJS（MIT）](../vendor/quickjs/LICENSE)。

開發者文件：[docs/development.md](development.md)
