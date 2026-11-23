#ifndef CYVIDEOLAB_PLUGIN_ABI_H
#define CYVIDEOLAB_PLUGIN_ABI_H

#include <stdint.h>

#if defined(_WIN32)
#define CYVIDEOLAB_PLUGIN_CALL __cdecl
#define CYVIDEOLAB_PLUGIN_EXPORT __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#define CYVIDEOLAB_PLUGIN_CALL
#define CYVIDEOLAB_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
#define CYVIDEOLAB_PLUGIN_CALL
#define CYVIDEOLAB_PLUGIN_EXPORT
#endif

#define CYVIDEOLAB_PLUGIN_ABI_V1 UINT32_C(1)
#define CYVIDEOLAB_PLUGIN_ENTRY_V1 "cyvideolab_plugin_v1"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CyVideoLabPluginModelV1 {
    const char* id;
    const char* version;
    /* The host verified this file's size and SHA-256 just before the call. A plugin that reopens it
       later reads whatever the file holds then: keep the model cache writable only by trusted users. */
    const char* path_utf8;
} CyVideoLabPluginModelV1;

typedef struct CyVideoLabPluginRequestV1 {
    uint32_t struct_size;
    uint32_t model_count;
    const char* video_path_utf8;
    const char* source_sha256;
    uint64_t source_byte_size;
    /* Absolute start and duration in seconds. NaN means unknown. */
    double source_start_seconds;
    double source_duration_seconds;
    const CyVideoLabPluginModelV1* models;
    void* host_context;
    int32_t (CYVIDEOLAB_PLUGIN_CALL *stop_requested)(void* host_context);
    /* Called once on the analysis thread. Returns 0 when the host copies the result. */
    int32_t (CYVIDEOLAB_PLUGIN_CALL *publish_result)(void* host_context, const char* json_utf8, uint32_t size);
} CyVideoLabPluginRequestV1;

typedef struct CyVideoLabPluginV1 {
    uint32_t struct_size;
    uint32_t abi_version;
    const char* manifest_json_utf8;
    uint32_t manifest_size;
    /* All request data is borrowed for this call. Return 0 after publishing the result. */
    int32_t (CYVIDEOLAB_PLUGIN_CALL *analyze)(const CyVideoLabPluginRequestV1* request);
} CyVideoLabPluginV1;

/* Export CYVIDEOLAB_PLUGIN_ENTRY_V1 with this signature and a static descriptor. */
typedef const CyVideoLabPluginV1* (CYVIDEOLAB_PLUGIN_CALL *CyVideoLabPluginEntryV1)(void);

#ifdef __cplusplus
}
#endif

#endif
