#pragma once

#include "backlane/sdk/base.h"

#define BACKLANE_SIGNATURE_SERVICE_V1_ID "backlane.interop.signature"
#define BACKLANE_SIGNATURE_SERVICE_V1_VERSION 1u
#define BACKLANE_SIGNATURE_SERVICE_V2_ID BACKLANE_SIGNATURE_SERVICE_V1_ID
#define BACKLANE_SIGNATURE_SERVICE_V2_VERSION 2u
#define BACKLANE_SIGNATURE_SERVICE_V3_ID BACKLANE_SIGNATURE_SERVICE_V1_ID
#define BACKLANE_SIGNATURE_SERVICE_V3_VERSION 3u
#define BACKLANE_SIGNATURE_BATCH_MAX_PATTERNS_V3 128u
#define BACKLANE_SIGNATURE_LAYOUT_MAX_FIELDS_V2 32u
#define BACKLANE_SIGNATURE_LAYOUT_MAX_WITNESSES_V2 32u
#define BACKLANE_HOOK_SERVICE_V1_ID "backlane.interop.hook"
#define BACKLANE_HOOK_SERVICE_V1_VERSION 1u
#define BACKLANE_PATCH_SERVICE_V1_ID "backlane.interop.patch"
#define BACKLANE_PATCH_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BacklaneHookKindV1 {
    BACKLANE_HOOK_V1_FUNCTION = 1,
    BACKLANE_HOOK_V1_IAT = 2,
    BACKLANE_HOOK_V1_EXPORT = 3,
    BACKLANE_HOOK_V1_VTABLE = 4
} BacklaneHookKindV1;

typedef struct BacklaneHookRequestV1 {
    uint32_t struct_size;
    uint32_t kind;
    uintptr_t target;
    void* detour;
    BacklaneStringViewV1 label;
} BacklaneHookRequestV1;

typedef struct BacklaneSignatureServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *resolve)(
        void* user,
        BacklaneStringViewV1 module_name,
        BacklaneStringViewV1 section_name,
        BacklaneStringViewV1 pattern,
        uintptr_t* address);
} BacklaneSignatureServiceV1;

typedef enum BacklaneSignatureMemberAccessV2 {
    BACKLANE_SIGNATURE_MEMBER_READ_V2 = 1,
    BACKLANE_SIGNATURE_MEMBER_WRITE_V2 = 2,
    BACKLANE_SIGNATURE_MEMBER_ADDRESS_V2 = 4
} BacklaneSignatureMemberAccessV2;

/* Seeds identify fields in the original instructions; they are never fallback values. */
typedef struct BacklaneSignatureFieldV2 {
    uint32_t struct_size;
    BacklaneStringViewV1 id;
    uint32_t seed_offset;
    uint32_t alignment;
} BacklaneSignatureFieldV2;

typedef struct BacklaneSignatureMemberV2 {
    uint32_t struct_size;
    uint32_t field_index;
    int32_t addend; /* instruction member offset = field offset + addend */
    uint32_t width; /* bytes read/written; address-only uses do not access the field */
    uint32_t access; /* BacklaneSignatureMemberAccessV2 flags */
} BacklaneSignatureMemberV2;

/* Witnesses begin at function entry with the object in RCX (Windows x64). */
typedef struct BacklaneSignatureWitnessV2 {
    uint32_t struct_size;
    BacklaneStringViewV1 id;
    BacklaneStringViewV1 pattern;
    const BacklaneSignatureMemberV2* members;
    uint32_t member_count;
} BacklaneSignatureWitnessV2;

typedef struct BacklaneSignatureLayoutRequestV2 {
    uint32_t struct_size;
    BacklaneStringViewV1 module_name;
    BacklaneStringViewV1 section_name;
    const BacklaneSignatureFieldV2* fields;
    uint32_t field_count;
    const BacklaneSignatureWitnessV2* witnesses;
    uint32_t witness_count;
} BacklaneSignatureLayoutRequestV2;

typedef struct BacklaneSignatureServiceV2 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *resolve)(
        void* user, BacklaneStringViewV1 module_name, BacklaneStringViewV1 section_name,
        BacklaneStringViewV1 pattern, uintptr_t* address);
    /* Lifecycle/Worker only. Caller owns the arrays, in declaration order.
       Counts must equal request counts. For a live plugin context, once the request prefix and output
       counts/pointers are valid, failure clears both arrays. Success publishes
       a complete, validated layout: one offset for every declared field and one address per declared
       witness, where a witness the module no longer contains is published as zero and contributes no
       field evidence. An ambiguous witness fails the call with BACKLANE_STATUS_V1_CONFLICT.
       No handle or host object escapes. */
    BacklaneStatusV1 (BACKLANE_CALL *resolve_layout)(
        void* user, const BacklaneSignatureLayoutRequestV2* request,
        uintptr_t* addresses, uint32_t address_count,
        uint32_t* offsets, uint32_t offset_count);
} BacklaneSignatureServiceV2;

typedef struct BacklaneSignatureServiceV3 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *resolve)(
        void* user, BacklaneStringViewV1 module_name, BacklaneStringViewV1 section_name,
        BacklaneStringViewV1 pattern, uintptr_t* address);
    BacklaneStatusV1 (BACKLANE_CALL *resolve_layout)(
        void* user, const BacklaneSignatureLayoutRequestV2* request,
        uintptr_t* addresses, uint32_t address_count,
        uint32_t* offsets, uint32_t offset_count);
    /* Lifecycle/Worker only. Each result is independently OK, NOT_FOUND, or
       CONFLICT; addresses are zero unless the corresponding result is OK. */
    BacklaneStatusV1 (BACKLANE_CALL *resolve_batch)(
        void* user, BacklaneStringViewV1 module_name, BacklaneStringViewV1 section_name,
        const BacklaneStringViewV1* patterns, uint32_t count,
        uint32_t* status_codes, uintptr_t* addresses);
} BacklaneSignatureServiceV3;

typedef struct BacklaneHookServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *create)(
        void* user,
        const BacklaneHookRequestV1* request,
        uintptr_t* original,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *begin_callback)(
        void* user,
        BacklaneGenerationHandleV1 hook,
        BacklaneGenerationHandleV1* callback_lease);
    BacklaneStatusV1 (BACKLANE_CALL *end_callback)(
        void* user, BacklaneGenerationHandleV1 callback_lease);
} BacklaneHookServiceV1;

typedef struct BacklanePatchServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *apply)(
        void* user,
        uintptr_t address,
        BacklaneByteSpanV1 replacement,
        BacklaneStringViewV1 label,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(
        void* user, BacklaneGenerationHandleV1 handle);
} BacklanePatchServiceV1;

#ifdef __cplusplus
}
#endif
