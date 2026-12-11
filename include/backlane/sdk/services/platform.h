#pragma once

#include "backlane/sdk/base.h"

#define BACKLANE_CONFIG_SERVICE_V1_ID "backlane.config"
#define BACKLANE_CONFIG_SERVICE_V1_VERSION 1u
#define BACKLANE_STORAGE_SERVICE_V1_ID "backlane.storage"
#define BACKLANE_STORAGE_SERVICE_V1_VERSION 1u
#define BACKLANE_RUNTIME_INFO_SERVICE_V1_ID "backlane.runtime-info"
#define BACKLANE_RUNTIME_INFO_SERVICE_V1_VERSION 1u
#define BACKLANE_DIAGNOSTICS_SERVICE_V1_ID "backlane.diagnostics"
#define BACKLANE_DIAGNOSTICS_SERVICE_V1_VERSION 1u
#define BACKLANE_SCHEDULER_SERVICE_V1_ID "backlane.scheduler"
#define BACKLANE_SCHEDULER_SERVICE_V1_VERSION 1u
#define BACKLANE_COMMANDS_SERVICE_V1_ID "backlane.commands"
#define BACKLANE_COMMANDS_SERVICE_V1_VERSION 1u
#define BACKLANE_NOTIFICATIONS_SERVICE_V1_ID "backlane.notifications"
#define BACKLANE_NOTIFICATIONS_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BacklaneNotificationSeverityV1 {
    BACKLANE_NOTIFICATION_V1_INFO = 0,
    BACKLANE_NOTIFICATION_V1_WARNING = 1,
    BACKLANE_NOTIFICATION_V1_ERROR = 2
} BacklaneNotificationSeverityV1;

typedef struct BacklaneRuntimeInfoV1 {
    uint32_t struct_size;
    uint32_t runtime_version_major;
    uint32_t runtime_version_minor;
    uint32_t runtime_version_patch;
    uint32_t process_id;
    uint32_t thread_id;
    uint64_t uptime_milliseconds;
    uint64_t plugin_generation;
} BacklaneRuntimeInfoV1;

typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneConfigMigrationV1)(
    void* user,
    uint32_t source_schema_version,
    BacklaneByteSpanV1 source,
    BacklaneMutableByteSpanV1 destination,
    size_t* inout_size);

typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneDiagnosticSelfTestV1)(
    void* user, BacklaneMutableByteSpanV1 destination, size_t* inout_size);

typedef void (BACKLANE_CALL *BacklaneTaskCallbackV1)(
    void* user, BacklaneGenerationHandleV1 task);

typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneCommandCallbackV1)(
    void* user,
    BacklaneStringViewV1 arguments,
    BacklaneMutableByteSpanV1 destination,
    size_t* inout_size);

typedef struct BacklaneConfigServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    // Register the JSON Schema for one plugin-local document. A plugin must
    // register its stable schema_id in every loaded generation before calling
    // read, write_atomic, or migrate. The returned handle is scope-owned.
    BacklaneStatusV1 (BACKLANE_CALL *register_schema)(
        void* user,
        BacklaneStringViewV1 schema_id,
        uint32_t schema_version,
        BacklaneByteSpanV1 schema_json,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_schema)(
        void* user, BacklaneGenerationHandleV1 handle);
    // Read the persisted JSON document through the standard two-call buffer
    // protocol. BACKLANE_STATUS_V1_NOT_FOUND means this plugin has no saved
    // document yet; the returned schema_version is the stored version.
    BacklaneStatusV1 (BACKLANE_CALL *read)(
        void* user,
        BacklaneStringViewV1 schema_id,
        uint32_t* schema_version,
        BacklaneMutableByteSpanV1 destination,
        size_t* inout_size);
    // Validate against the registered schema and atomically replace the
    // plugin-local document. The Host owns the durable state location.
    BacklaneStatusV1 (BACKLANE_CALL *write_atomic)(
        void* user,
        BacklaneStringViewV1 schema_id,
        uint32_t schema_version,
        BacklaneByteSpanV1 document);
    BacklaneStatusV1 (BACKLANE_CALL *migrate)(
        void* user,
        BacklaneStringViewV1 schema_id,
        BacklaneConfigMigrationV1 migration,
        void* migration_user);
} BacklaneConfigServiceV1;

typedef struct BacklaneStorageServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *read)(
        void* user,
        BacklaneStringViewV1 relative_path,
        BacklaneMutableByteSpanV1 destination,
        size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *write_atomic)(
        void* user, BacklaneStringViewV1 relative_path, BacklaneByteSpanV1 source);
    BacklaneStatusV1 (BACKLANE_CALL *remove)(
        void* user, BacklaneStringViewV1 relative_path);
} BacklaneStorageServiceV1;

typedef struct BacklaneRuntimeInfoServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(
        void* user, BacklaneRuntimeInfoV1* snapshot);
    BacklaneStatusV1 (BACKLANE_CALL *runtime_version_utf8)(
        void* user, char* destination, size_t* inout_size);
} BacklaneRuntimeInfoServiceV1;

typedef struct BacklaneDiagnosticsServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_self_test)(
        void* user,
        BacklaneStringViewV1 id,
        BacklaneDiagnosticSelfTestV1 callback,
        void* callback_user,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_self_test)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *run_self_test)(
        void* user,
        BacklaneStringViewV1 id,
        BacklaneMutableByteSpanV1 destination,
        size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_json)(
        void* user, BacklaneMutableByteSpanV1 destination, size_t* inout_size);
} BacklaneDiagnosticsServiceV1;

typedef struct BacklaneSchedulerServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *schedule)(
        void* user,
        uint32_t delay_milliseconds,
        BacklaneTaskCallbackV1 callback,
        void* callback_user,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *cancel)(
        void* user, BacklaneGenerationHandleV1 handle);
} BacklaneSchedulerServiceV1;

typedef struct BacklaneCommandsServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_command)(
        void* user,
        BacklaneStringViewV1 name,
        BacklaneStringViewV1 description,
        BacklaneCommandCallbackV1 callback,
        void* callback_user,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_command)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(
        void* user,
        BacklaneStringViewV1 name,
        BacklaneStringViewV1 arguments,
        BacklaneMutableByteSpanV1 destination,
        size_t* inout_size);
} BacklaneCommandsServiceV1;

typedef struct BacklaneNotificationsServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *post)(
        void* user,
        BacklaneNotificationSeverityV1 severity,
        BacklaneStringViewV1 title,
        BacklaneStringViewV1 body,
        uint32_t timeout_milliseconds,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *dismiss)(
        void* user, BacklaneGenerationHandleV1 handle);
} BacklaneNotificationsServiceV1;

#ifdef __cplusplus
}
#endif
