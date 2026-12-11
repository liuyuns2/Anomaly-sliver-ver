# 本機網頁服務

`backlane.web` v1（capability：`web`）提供 Runtime 所有的本機 HTTP
端點，標頭檔為 `backlane/sdk/services/web.h`，它不相依遊戲和 Profile

服務圖中的 `backlane.internal.web-server` 是可選監聽器初始化任務，其 Ready
表示初始化任務已結束，不表示網頁端點可用，公開 `backlane.web` 只在版本化 provider
成功發布後可查詢，監聽或發布失敗會記錄具體原因，其他 Runtime 服務繼續啟動

外掛在 Lifecycle 或 Worker 查詢服務並呼叫 `register_application`，傳入當前包內的
相對資源目錄（例如 `assets/web`）、回呼和使用者指標，每個外掛 generation 可註冊一個
應用，宿主在 Worker 預載資源，要求存在 `index.html`，最多 64 個檔案、總計 8 MiB，
拒絕越界目錄與 reparse，網頁載入階段可能短暫回傳 503，靜態檔案只從預載快照提供

`application_url` 使用兩段式 NUL 結尾緩衝協定，回傳
`http://127.0.0.1:<port>/plugins/<plugin-id>/#token=<session-token>`，
連接埠由系統分配，令牌僅屬於本次註冊，不寫入設定或日誌，網頁從 URL fragment 取令牌，
在所有 `/api/` 請求中傳送 `X-Backlane-Token`，宿主同時檢查 Host 和存在時的 Origin，
靜態資源不需要令牌，API 不開放 CORS

回呼收到應用內路徑（如 `/api/state`）、GET/POST 方法與最多 64 KiB 的請求體，
呼叫透過 Runtime Worker Dispatcher 執行，持有 PluginScope generation lease，
不得直接存取 Game/Render 物件，遊戲操作應入佇列，在 Game update 執行，GET 應讀取已發布快照

每次請求只呼叫回呼一次，宿主提供 1 MiB 可寫回應緩衝，外掛填寫 `body_size`、
`http_status`（200..599）與 JSON/TEXT 內容類型，外掛不得替換緩衝指標或保留請求/回應參照，
RPC/業務成功由外掛協定定義，HTTP 200 本身不證明遊戲操作已生效

`unregister_application` 僅在 Lifecycle/Worker 呼叫，關閉入口並排空已進入的回呼，
在該應用自己的 HTTP 回呼內註銷回傳 `CONFLICT`，應向 Lifecycle 投遞停止意圖，
宿主停用/熱重新載入會透過 Scope ledger 自動撤銷遺漏資源，舊 generation 不再接收請求，
請求等待逾時回傳 504，已開始的回呼可能已產生業務效果，呼叫方不能據此自動重發
