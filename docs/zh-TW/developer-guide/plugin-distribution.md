# 發佈第三方插件

這頁接著[插件開發](plugin-development.md)往下講：插件已經能編譯與執行，接下來怎麼把它放進 Backlane 的 **Plugins > 可用** 頁面

線上分發涉及發佈端與使用端兩份 JSON：

```text
发布端
  pluginmaster.json              插件索引，列出版本和 ZIP 下载地址
  插件 ZIP                        manifest.json、plugin.dll 和资源
  图标                            可选，供 IconUrl 直接访问

使用端
  Backlane\plugin-repositories.json  记录一个或多个 pluginmaster.json 地址
```

發佈者維護並託管 `pluginmaster.json`；使用者通常在介面中新增它的 URL，Runtime 會把該 URL 儲存到 `plugin-repositories.json`；插件列表、ZIP 與圖示都透過 HTTPS 提供；它們不走 Profile 使用的 `repository.json` 簽章索引，也不要打包成 `.backlane-package`

## 1. 先把插件包測通

下面假設 CMake 已經把目錄包輸出到 `build\package\MyPlugin`：

```powershell
backlane-plugin validate .\build\package\MyPlugin
backlane-plugin pack .\build\package\MyPlugin --output .\dist\packed
backlane-test-host --plugin .\dist\packed\example.my-plugin --reload 10 --ticks 60
```

`backlane-plugin pack` 會按照 Manifest ID 建立目錄，並產生 `package.sha256`；它的輸出仍然是目錄，不是第三方插件頁面能下載的 ZIP

具體的建置與 TestHost 用法見[插件開發](plugin-development.md#8-本地開發循環)

## 2. 製作下載 ZIP

壓縮的是包目錄裡的**內容**，不要把最外層的目錄一起套進去：

```powershell
$Packed = '.\dist\packed\example.my-plugin'
$Zip = '.\dist\example.my-plugin-1.2.0.zip'
Compress-Archive -Path "$Packed\*" -DestinationPath $Zip -Force
```

開啟 ZIP 時，第一層應該直接看到：

```text
manifest.json
plugin.dll
package.sha256
assets\               可选
locales\              可选
profile\              可选
其他 native DLL       可选
```

下面這種結構無法安裝，因為 `manifest.json` 不在 ZIP 根目錄：

```text
example.my-plugin\
  manifest.json
  plugin.dll
```

發佈前再核對一次 Manifest：

- `id` 是穩定的點分小寫 ID，後續版本不要更換
- `version` 是有效的 SemVer，並且與準備發佈的版本一致
- `games` 包含 `sp`，`api.major` 與目標 Runtime 一致
- `entry` 指向 ZIP 內實際存在的 DLL
- `license`、相依項、服務與 capability 都已寫齊

## 3. 編寫 pluginmaster.json

`pluginmaster.json` 的根必須是 JSON 陣列；通常一個插件 ID 只放目前的版本：

```json
[
  {
    "Name": "My Plugin",
    "InternalName": "example.my-plugin",
    "Version": "1.2.0",
    "Author": "Example Author",
    "Punchline": "在游戏内显示一项实用信息。",
    "Description": "说明插件解决什么问题、怎么使用，以及已知限制。",
    "Games": ["sp"],
    "ApiMajor": 1,
    "Tags": ["ui", "utility"],
    "RepoUrl": "https://github.com/example/my-plugin",
    "IconUrl": "https://example.com/my-plugin/icon.png",
    "DownloadLinkInstall": "https://github.com/example/my-plugin/releases/download/v1.2.0/example.my-plugin-1.2.0.zip",
    "DownloadLinkUpdate": "https://github.com/example/my-plugin/releases/download/v1.2.0/example.my-plugin-1.2.0.zip",
    "AcceptsFeedback": true
  }
]
```

JSON 欄位名稱區分大小寫，不支援註解或尾隨逗號；索引中有多個插件時，在同一個陣列中繼續新增物件，不要給根節點套上 `plugins` 或其他欄位

可以把上面的 JSON 範例作為插件索引的起點，填寫實際的發佈地址後再設定到插件來源

### 必填欄位

| 欄位 | 要求 |
| --- | --- |
| `Name` | 給使用者看的插件名稱，不能為空 |
| `InternalName` | 必須與 `manifest.json` 的 `id` 完全相同 |
| `Version` | 必須與 Manifest 版本完全相同，並且是有效的 SemVer |
| `DownloadLinkInstall` | 可直接下載 ZIP 的 HTTPS 地址 |

### 建議填寫

| 欄位 | 用途 |
| --- | --- |
| `Author` | 作者或維護者 |
| `Punchline` | 列表中的一句話簡介，盡量直接說明用途 |
| `Description` | 更完整的功能、使用方法與限制 |
| `Games` | 目前應為 `["sp"]`，用於在下載前判斷相容性 |
| `ApiMajor` | 目前為 `1`，用於在下載前判斷相容性 |
| `Tags` | 描述插件類別的短標籤中繼資料 |
| `RepoUrl` | 原始碼、問題回報或專案首頁 |
| `IconUrl` | 插件圖示的 HTTPS 地址 |
| `AcceptsFeedback` | 是否接受使用者回饋 |

解析器也接受 `DownloadLinkUpdate`；目前安裝與更新都以 `DownloadLinkInstall` 為下載地址，因此可以不寫，或者與 `DownloadLinkInstall` 保持一致

列表裡缺少欄位的單項會被跳過；整個檔案不是合法的 JSON 陣列時，該插件來源會重新整理失敗；欄位合約以 [`include/backlane/plugin_list.hpp`](../../../include/backlane/plugin_list.hpp) 為準

### 與 manifest.json 對應

以下欄位描述的是同一個發佈包；身份、版本與 API 主版本會在安裝時核對；遊戲相容範圍也應保持一致：

| `pluginmaster.json` | `manifest.json` / 發佈產物 | 要求 |
| --- | --- | --- |
| `InternalName` | `id` | 必須完全相同 |
| `Version` | `version` | 必須完全相同，並使用 SemVer |
| `Games` | `games` | 兩處都應包含目標遊戲；目前為 `sp` |
| `ApiMajor` | `api.major` | 應完全相同，並與目標 Runtime 的 Plugin API 主版本一致 |
| `DownloadLinkInstall` | 發佈的 ZIP | 必須是可直接下載該版本 ZIP 的 HTTPS URL |

`Name`、`Author` 與描述欄位用於線上目錄展示；安裝後以包內的 Manifest 為準；修改版本時，至少要同時更新 Manifest 的 `version`、索引的 `Version` 與 ZIP URL

## 4. 託管線上插件來源

索引可以放在 GitHub 倉庫、GitHub Pages 或任何能直接回傳檔案內容的 HTTPS 靜態網站；以 GitHub 為例，建議使用下面的分工：

```text
example/backlane-plugins
  pluginmaster.json       提交到默认分支，URL 保持稳定
  assets/my-plugin.png    可选图标

example/my-plugin
  Releases/v1.2.0
    example.my-plugin-1.2.0.zip
```

對應的 URL 應使用直接內容或直接下載地址：

| 用途 | URL 範例 |
| --- | --- |
| 插件來源 | `https://raw.githubusercontent.com/example/backlane-plugins/main/pluginmaster.json` |
| 圖示 | `https://raw.githubusercontent.com/example/backlane-plugins/main/assets/my-plugin.png` |
| 插件 ZIP | `https://github.com/example/my-plugin/releases/download/v1.2.0/example.my-plugin-1.2.0.zip` |
| 專案首頁 | `https://github.com/example/my-plugin` |

不要把 `https://github.com/example/backlane-plugins/blob/main/pluginmaster.json` 用作插件來源；這是回傳 HTML 的網頁地址，不是原始 JSON；ZIP 也應使用 Release asset 的下載地址，不能指向 Release 詳情頁

上傳後從公開網路 URL 重新取得索引與 ZIP，確認索引能解析、目標條目存在，且下載結果確實是壓縮檔：

```powershell
$IndexUrl = 'https://raw.githubusercontent.com/example/backlane-plugins/main/pluginmaster.json'
$PluginId = 'example.my-plugin'

$Entries = @(Invoke-RestMethod -Uri $IndexUrl)
$Entry = $Entries | Where-Object { $_.InternalName -eq $PluginId }
if ($null -eq $Entry) { throw "plugin is missing from the online index: $PluginId" }

Invoke-WebRequest -Uri $Entry.DownloadLinkInstall -OutFile .\dist\online-package.zip
Expand-Archive .\dist\online-package.zip .\dist\online-package -Force
Test-Path .\dist\online-package\manifest.json
```

最後一行必須輸出 `True`；再對解壓縮後的目錄執行 `backlane-plugin validate`，可以同時發現 Manifest 與包結構的問題

## 5. 設定 Runtime 使用線上插件來源

使用者端建議在 **Plugins > 第三方插件** 中點選「新增插件來源」，填入 `pluginmaster.json` 的 HTTPS URL 並套用；Runtime 會產生等價的 `Backlane\plugin-repositories.json`：

```json
{
  "schemaVersion": 1,
  "enabled": true,
  "allowInsecureSources": false,
  "repositories": [
    {
      "url": "https://raw.githubusercontent.com/example/backlane-plugins/main/pluginmaster.json",
      "enabled": true
    }
  ]
}
```

| 欄位 | 含義 |
| --- | --- |
| `schemaVersion` | 固定為 `1` |
| `enabled` | 第三方插件功能的總開關；為 `false` 時不會重新整理任何來源 |
| `allowInsecureSources` | 公開分發時保持 `false`；只在本地 `file://` 測試時設為 `true` |
| `repositories` | 插件來源列表，每項包含索引 URL 與獨立的啟用開關 |
| `repositories[].url` | `pluginmaster.json` 的直接 HTTPS 地址 |
| `repositories[].enabled` | 是否重新整理該插件來源 |

要設定多個線上插件來源，就在 `repositories` 中新增多個物件；套用後回到 **Plugins > 可用** 重新整理；不需要把發佈者的 `pluginmaster.json` 複製到 Runtime 目錄，也不要把插件來源寫進 `repository.json`

## 6. 發佈新版本的順序

一次正常的發佈按這個順序走：

1. 更新 Manifest 版本，建置 Release 包
2. 執行 `validate` 與 `backlane-test-host`
3. 產生 ZIP，確認根目錄結構
4. 把 ZIP 上傳到一個不會被覆寫的版本地址，例如 GitHub Release asset
5. 用瀏覽器重新下載一次，確認連結回傳的確實是 ZIP，不是登入頁或 HTML 錯誤頁
6. 最後更新 `pluginmaster.json` 的版本與下載地址

先發佈 ZIP、最後再改列表，可以避免使用者在檔案尚未就緒時看到新版本

不要重複使用並覆寫舊版本的 URL；不可變的版本連結更容易排錯，也能讓使用者知道自己拿到的是哪一版

## 7. 本地測試插件來源

`file://` 只用於受控的本地測試；先退出遊戲，再暫時修改 Runtime 目錄中的 `Backlane\plugin-repositories.json`：

```json
{
  "schemaVersion": 1,
  "enabled": true,
  "allowInsecureSources": true,
  "repositories": [
    {
      "url": "file:///C:/work/my-plugin/repository/pluginmaster.json",
      "enabled": true
    }
  ]
}
```

本地 `pluginmaster.json` 裡的 `DownloadLinkInstall` 也可以使用 `file:///C:/.../plugin.zip`；重新啟動 Runtime 後，在 **Plugins > 可用** 重新整理並走一遍安裝、啟用、更新與解除安裝

測試結束後把 `allowInsecureSources` 改回 `false`；公開分發的設定與地址都必須使用 HTTPS

## 8. 安裝器會核對什麼

使用者點選安裝後，Runtime 會：

1. 下載 ZIP，並限制壓縮檔與解壓縮內容的大小
2. 拒絕絕對路徑、`..` 越界、大小寫重複目標等危險的 ZIP 條目
3. 解析根目錄的 Manifest
4. 核對插件 ID、版本、遊戲與 Plugin API
5. 確認入口 DLL 位於包內
6. 透過 staging 與備份目錄取代舊版本；失敗時保留原本的安裝

這些是格式與一致性檢查，不是程式碼的安全稽核；平面的 `pluginmaster.json` 插件來源目前沒有發佈者簽章，也不會驗證 `package.sha256`；發佈者應保護插件來源倉庫、使用不可變的 Release 資源，並公開原始碼與版本說明，讓使用者能判斷來源

## 常見的發佈問題

| 現象 | 先檢查 |
| --- | --- |
| 插件沒有出現在「可用」 | `pluginmaster.json` 是否為陣列；四個必填欄位是否齊全；ID 與版本格式是否正確 |
| 整個插件來源重新整理失敗 | 插件來源 URL 是否直接回傳 JSON，而不是 GitHub `blob` 頁面、登入頁或 404 HTML；JSON 是否有註解、尾隨逗號或錯誤的欄位層級 |
| 插件顯示不相容 | `Games`、`ApiMajor` 是否與 Manifest 和目標 Runtime 一致 |
| 下載後安裝失敗 | `DownloadLinkInstall` 是否直接下載 ZIP；ZIP 是否直接以 `manifest.json` 為根；ID、版本、入口 DLL 是否一致 |
| 新版本沒有出現在「更新」 | 新的 `Version` 是否真的高於已安裝版本；列表與 Manifest 是否同時更新 |
| 本地 `file://` 被拒絕 | 是否只在測試設定中啟用了 `allowInsecureSources`，索引與 ZIP 是否都使用完整的檔案 URI |

## 相關文件

- [插件開發](plugin-development.md)
- [Manifest 與 capability](../api-reference/manifest-and-capabilities.md)
- [第三方插件使用者指南](../user-guide/third-party-plugins.md)
- [設定參考](../user-guide/configuration.md)
