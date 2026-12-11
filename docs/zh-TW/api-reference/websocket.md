# WebSocket 服務

`backlane.websocket` 是通用的 Runtime 服務，它與 UE、遊戲專屬 adapter、
Profile 和算繪無關，Runtime 擁有監聽器、連線生命週期
和 socket I/O，插件只能將 UTF-8 文字 frame 入佇列以供廣播

## 端點

- 監聽器：預設 `127.0.0.1:14514`，若被佔用或保留，啟動時依序
  嘗試到 `14530` 為止的後續連接埠，`server_info` 回報實際的
  連接埠，連接埠可在執行時變更
- 傳輸：RFC 6455 WebSocket，文字 frame
- 範圍：僅限 process-local 用戶端
- 佇列：有界，當 frame 無法被接納時 `publish_text` 回傳 `CONFLICT`

此服務不賦予 JSON 載荷任何意義，也不分派傳入的
應用訊息，協定的產生方與消費方在此傳輸邊界之上定義自己的
訊息 schema

## ABI

```c
#define BACKLANE_WEBSOCKET_SERVICE_V1_ID "backlane.websocket"
#define BACKLANE_WEBSOCKET_SERVICE_V1_VERSION 1u

typedef struct BacklaneWebSocketServerInfoV1 {
    uint32_t struct_size;
    uint16_t port;
    uint16_t reserved;
    uint32_t connected_clients;
    uint64_t published_messages;
    uint64_t dropped_messages;
} BacklaneWebSocketServerInfoV1;

typedef struct BacklaneWebSocketServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *publish_text)(
        void* user, BacklaneStringViewV1 message);
    BacklaneStatusV1 (BACKLANE_CALL *server_info)(
        void* user, BacklaneWebSocketServerInfoV1* info);
    BacklaneStatusV1 (BACKLANE_CALL *set_port)(void* user, uint16_t port);
} BacklaneWebSocketServiceV1;
```

`publish_text` 將 frame 複製進 Runtime 佇列，並在任何
網路 I/O 之前回傳，它在 Runtime 關閉後回傳 `UNAVAILABLE`，在有界佇列
已滿時回傳 `CONFLICT`，`server_info` 需要呼叫方先初始化
`struct_size`，並在監聽器不可用時回報 `port = 0`

`set_port` 是可選的尾端欄位，呼叫方在解參照它之前
必須確認 `struct_size` 已涵蓋該欄位，它接受 `1..65535` 的連接埠，並
在將變更排入佇列後回傳，socket 繫結在 Runtime 所有的
worker 上執行，輪詢 `server_info` 以觀察使用中的連接埠，worker 會先繫結
替換的監聽器，再關閉當前監聽器，因此繫結失敗時
當前監聽器及其連接埠維持不變

當多個變更在 worker 處理之前排入佇列時，最新的
請求會取代先前擱置的請求

插件必須宣告 `websocket` capability 才能查詢此服務，當插件在沒有本機地圖
消費方的情況下也能運作時，該服務可被標記為可選
