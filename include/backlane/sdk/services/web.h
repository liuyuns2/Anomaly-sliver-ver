#pragma once

#include "backlane/sdk/base.h"

#define BACKLANE_WEB_SERVICE_V1_ID "backlane.web"
#define BACKLANE_WEB_SERVICE_V1_VERSION 1u
#define BACKLANE_WEB_MAX_REQUEST_BYTES_V1 65536u
#define BACKLANE_WEB_MAX_RESPONSE_BYTES_V1 1048576u

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BacklaneWebContentTypeV1 {
    BACKLANE_WEB_CONTENT_TYPE_V1_JSON = 0,
    BACKLANE_WEB_CONTENT_TYPE_V1_TEXT = 1
} BacklaneWebContentTypeV1;

typedef struct BacklaneWebRequestV1 {
    uint32_t struct_size;
    uint32_t reserved;
    BacklaneStringViewV1 method;
    // Application-relative path, including a leading slash (for example /api/state).
    BacklaneStringViewV1 path;
    BacklaneStringViewV1 body;
} BacklaneWebRequestV1;

typedef struct BacklaneWebResponseV1 {
    uint32_t struct_size;
    uint32_t http_status;
    uint32_t content_type;
    uint32_t reserved;
    // Host-owned writable storage; capacity is MAX_RESPONSE_BYTES. Do not replace it.
    BacklaneMutableByteSpanV1 body;
    size_t body_size;
} BacklaneWebResponseV1;

// Invoked once per authenticated API request on Runtime Worker, with a generation
// lease. Copy response bytes before returning. Game work must be enqueued for on_update.
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneWebCallbackV1)(
    void* user, const BacklaneWebRequestV1* request, BacklaneWebResponseV1* response);

typedef struct BacklaneWebServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    // Lifecycle/Worker only. Assets are relative to this DLL generation's package,
    // preloaded by Runtime Worker. One application per plugin generation.
    BacklaneStatusV1 (BACKLANE_CALL *register_application)(
        void* user, BacklaneStringViewV1 assets_relative_directory,
        BacklaneWebCallbackV1 callback, void* callback_user,
        BacklaneGenerationHandleV1* application);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_application)(
        void* user, BacklaneGenerationHandleV1 application);
    // Two-call NUL-terminated string protocol. URL includes the session token in
    // #token=...; API callers send it as X-Backlane-Token. Never persist this URL.
    BacklaneStatusV1 (BACKLANE_CALL *application_url)(
        void* user, BacklaneGenerationHandleV1 application,
        char* destination, size_t* inout_size);
} BacklaneWebServiceV1;

#ifdef __cplusplus
}
#endif
