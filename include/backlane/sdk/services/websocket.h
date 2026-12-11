#pragma once

#include "backlane/sdk/base.h"

#define BACKLANE_WEBSOCKET_SERVICE_V1_ID "backlane.websocket"
#define BACKLANE_WEBSOCKET_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

// This service owns a process-local WebSocket broadcast server. Plugins only
// enqueue UTF-8 text frames; connection management and socket I/O stay in the
// Runtime worker owned by the host.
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
    // Optional V1 tail. Check struct_size before accessing this operation.
    BacklaneStatusV1 (BACKLANE_CALL *set_port)(void* user, uint16_t port);
} BacklaneWebSocketServiceV1;

#ifdef __cplusplus
}
#endif
