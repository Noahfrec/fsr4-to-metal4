#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
    #define FFX_EXPORT __declspec(dllexport)
#else
    #define FFX_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Core AMD FSR API (ffx_api.h) Types & Return Codes
 * ========================================================================= */

typedef void*    ffxContext;
typedef uint64_t ffxStructType_t;
typedef uint32_t ffxReturnCode_t;

enum {
    FFX_API_RETURN_OK                    = 0,
    FFX_API_RETURN_ERROR                 = 1,
    FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE = 2,
    FFX_API_RETURN_ERROR_RUNTIME_ERROR   = 3,
    FFX_API_RETURN_NO_PROVIDER           = 4,
    FFX_API_RETURN_ERROR_MEMORY          = 5,
    FFX_API_RETURN_ERROR_PARAMETER       = 6
};

typedef struct ffxApiHeader {
    ffxStructType_t      type;
    struct ffxApiHeader* pNext;
} ffxApiHeader;

typedef ffxApiHeader ffxCreateContextDescHeader;
typedef ffxApiHeader ffxConfigureDescHeader;
typedef ffxApiHeader ffxQueryDescHeader;
typedef ffxApiHeader ffxDispatchDescHeader;

typedef struct ffxAllocationCallbacks {
    void* pUserData;
    void* (*alloc)(void* pUserData, uint64_t size);
    void  (*dealloc)(void* pUserData, void* pData);
} ffxAllocationCallbacks;

typedef struct FfxApiDimensions2D {
    uint32_t width;
    uint32_t height;
} FfxApiDimensions2D;

typedef struct FfxApiFloatCoords2D {
    float x;
    float y;
} FfxApiFloatCoords2D;

typedef struct FfxApiRect2D {
    int32_t left;
    int32_t top;
    int32_t width;
    int32_t height;
} FfxApiRect2D;

typedef struct FfxApiResource {
    void*    resource;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t state;
} FfxApiResource;

typedef struct FfxApiEffectMemoryUsage {
    uint64_t totalUsageInBytes;
    uint64_t aliasableUsageInBytes;
} FfxApiEffectMemoryUsage;

typedef void (*ffxApiMessage)(uint32_t type, const wchar_t* message);

/* =========================================================================
 * Descriptor Type IDs
 * ========================================================================= */

enum {
    /* Generic / Backend / Version descriptors */
    FFX_API_DESC_TYPE_OVERRIDE_VERSION                            = 0x00000001u,
    FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12                 = 0x00000002u,
    FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK                   = 0x00000003u,
    FFX_API_QUERY_DESC_TYPE_GET_VERSIONS                          = 0x00000004u,

    /* FSR 4 Upscaling descriptors */
    FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE                      = 0x00010000u,
    FFX_API_DISPATCH_DESC_TYPE_UPSCALE                            = 0x00010001u,
    FFX_API_QUERY_DESC_TYPE_UPSCALE_GETUPSCALERATIOFROMQUALITYMODE = 0x00010002u,
    FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE = 0x00010003u,
    FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT           = 0x00010004u,
    FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET               = 0x00010005u,
    FFX_API_QUERY_DESC_TYPE_UPSCALE_GPU_MEMORY_USAGE_V2           = 0x00010009u,
    FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION              = 0x0001000Au,

    /* FSR 4 Frame Generation descriptors */
    FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION              = 0x00020001u,
    FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION                   = 0x00020002u,
    FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION                    = 0x00020003u,
    FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2         = 0x00020008u
};

/* =========================================================================
 * FSR 4 Quality Modes & Flags
 * ========================================================================= */

typedef enum FfxApiUpscaleQualityMode {
    FFX_UPSCALE_QUALITY_MODE_NATIVEAA          = 0, /* 1.0x */
    FFX_UPSCALE_QUALITY_MODE_QUALITY           = 1, /* 1.5x */
    FFX_UPSCALE_QUALITY_MODE_BALANCED          = 2, /* 1.7x */
    FFX_UPSCALE_QUALITY_MODE_PERFORMANCE       = 3, /* 2.0x */
    FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE = 4  /* 3.0x */
} FfxApiUpscaleQualityMode;

typedef enum FfxApiCreateContextUpscaleFlags {
    FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE                 = 1 << 0,
    FFX_UPSCALE_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS  = 1 << 1,
    FFX_UPSCALE_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION = 1 << 2,
    FFX_UPSCALE_ENABLE_DEPTH_INVERTED                     = 1 << 3,
    FFX_UPSCALE_ENABLE_DEPTH_INFINITE                     = 1 << 4,
    FFX_UPSCALE_ENABLE_AUTO_EXPOSURE                      = 1 << 5,
    FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION                 = 1 << 6,
    FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE              = 1 << 8
} FfxApiCreateContextUpscaleFlags;

typedef enum FfxApiCreateContextFrameGenerationFlags {
    FFX_FRAMEGENERATION_ENABLE_ASYNC_WORKLOAD_SUPPORT             = 1 << 0,
    FFX_FRAMEGENERATION_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS  = 1 << 1,
    FFX_FRAMEGENERATION_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION = 1 << 2,
    FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED                     = 1 << 3,
    FFX_FRAMEGENERATION_ENABLE_DEPTH_INFINITE                     = 1 << 4,
    FFX_FRAMEGENERATION_ENABLE_HIGH_DYNAMIC_RANGE                 = 1 << 5
} FfxApiCreateContextFrameGenerationFlags;

/* =========================================================================
 * Chained Descriptor Structs
 * ========================================================================= */

typedef struct ffxCreateBackendDX12Desc {
    ffxCreateContextDescHeader header;
    void* device;
} ffxCreateBackendDX12Desc;

typedef struct ffxCreateContextDescUpscaleVersion {
    ffxCreateContextDescHeader header;
    uint32_t version;
} ffxCreateContextDescUpscaleVersion;

typedef struct ffxQueryDescGetVersions {
    ffxQueryDescHeader header;
    uint64_t           createDescType;
    void*              device;
    uint64_t*          outputCount;
    uint64_t*          versionIds;
    const char**       versionNames;
} ffxQueryDescGetVersions;

typedef struct ffxCreateContextDescUpscale {
    ffxCreateContextDescHeader header;
    uint32_t                   flags;
    FfxApiDimensions2D         maxRenderSize;
    FfxApiDimensions2D         maxUpscaleSize;
    ffxApiMessage              fpMessage;
} ffxCreateContextDescUpscale;

typedef struct ffxDispatchDescUpscale {
    ffxDispatchDescHeader header;
    void*                 commandList;
    FfxApiResource        color;
    FfxApiResource        depth;
    FfxApiResource        motionVectors;
    FfxApiResource        exposure;
    FfxApiResource        reactive;
    FfxApiResource        transparencyAndComposition;
    FfxApiResource        output;
    FfxApiFloatCoords2D   jitterOffset;
    FfxApiFloatCoords2D   motionVectorScale;
    FfxApiDimensions2D    renderSize;
    FfxApiDimensions2D    upscaleSize;
    bool                  enableSharpening;
    float                 sharpness;
    float                 frameTimeDelta;
    float                 preExposure;
    bool                  reset;
    float                 cameraNear;
    float                 cameraFar;
    float                 cameraFovAngleVertical;
    float                 viewSpaceToMetersFactor;
    uint32_t              flags;
} ffxDispatchDescUpscale;

typedef struct ffxQueryDescUpscaleGetUpscaleRatioFromQualityMode {
    ffxQueryDescHeader header;
    uint32_t           qualityMode;
    float*             pOutUpscaleRatio;
} ffxQueryDescUpscaleGetUpscaleRatioFromQualityMode;

typedef struct ffxQueryDescUpscaleGetRenderResolutionFromQualityMode {
    ffxQueryDescHeader header;
    uint32_t           displayWidth;
    uint32_t           displayHeight;
    uint32_t           qualityMode;
    uint32_t*          pOutRenderWidth;
    uint32_t*          pOutRenderHeight;
} ffxQueryDescUpscaleGetRenderResolutionFromQualityMode;

typedef struct ffxQueryDescUpscaleGetJitterPhaseCount {
    ffxQueryDescHeader header;
    uint32_t           renderWidth;
    uint32_t           displayWidth;
    int32_t*           pOutPhaseCount;
} ffxQueryDescUpscaleGetJitterPhaseCount;

typedef struct ffxQueryDescUpscaleGetJitterOffset {
    ffxQueryDescHeader header;
    int32_t            index;
    int32_t            phaseCount;
    float*             pOutX;
    float*             pOutY;
} ffxQueryDescUpscaleGetJitterOffset;

typedef struct ffxQueryDescUpscaleGetGPUMemoryUsageV2 {
    ffxQueryDescHeader       header;
    void*                    device;
    FfxApiDimensions2D       maxRenderSize;
    FfxApiDimensions2D       maxUpscaleSize;
    uint32_t                 flags;
    FfxApiEffectMemoryUsage* gpuMemoryUsageUpscaler;
} ffxQueryDescUpscaleGetGPUMemoryUsageV2;

typedef struct ffxCreateContextDescFrameGeneration {
    ffxCreateContextDescHeader header;
    uint32_t                   flags;
    FfxApiDimensions2D         displaySize;
    FfxApiDimensions2D         maxRenderSize;
    uint32_t                   backBufferFormat;
} ffxCreateContextDescFrameGeneration;

typedef struct ffxConfigureDescFrameGeneration {
    ffxConfigureDescHeader header;
    void*                  swapChain;
    bool                   frameGenerationEnabled;
    bool                   allowAsyncWorkloads;
    FfxApiResource         HUDLessColor;
    FfxApiResource         uiTexture;
    uint32_t               flags;
    bool                   onlyPresentGenerated;
    FfxApiRect2D           generationRect;
    uint64_t               frameID;
} ffxConfigureDescFrameGeneration;

typedef struct ffxDispatchDescFrameGenerationPrepareV2 {
    ffxDispatchDescHeader header;
    void*                 commandList;
    uint32_t              flags;
    FfxApiDimensions2D    renderSize;
    FfxApiFloatCoords2D   jitterOffset;
    FfxApiFloatCoords2D   motionVectorScale;
    float                 frameTimeDelta;
    bool                  reset;
    float                 cameraNear;
    float                 cameraFar;
    float                 cameraFovAngleVertical;
    float                 viewSpaceToMetersFactor;
    FfxApiResource        depth;
    FfxApiResource        motionVectors;
    uint64_t              frameID;
} ffxDispatchDescFrameGenerationPrepareV2;

typedef struct ffxDispatchDescFrameGeneration {
    ffxDispatchDescHeader header;
    void*                 commandList;
    FfxApiResource        presentColor;
    FfxApiResource        outputs[4];
    uint32_t              numGeneratedFrames;
    bool                  reset;
    uint64_t              frameID;
    uint32_t              flags;
} ffxDispatchDescFrameGeneration;

/* =========================================================================
 * The 5 Exported AMD FSR API Entry Points (amd_fidelityfx_loader.dll)
 * ========================================================================= */

FFX_EXPORT ffxReturnCode_t ffxCreateContext(
    ffxContext* context,
    ffxCreateContextDescHeader* desc,
    const ffxAllocationCallbacks* memCb
);

FFX_EXPORT ffxReturnCode_t ffxDestroyContext(
    ffxContext* context,
    const ffxAllocationCallbacks* memCb
);

FFX_EXPORT ffxReturnCode_t ffxConfigure(
    ffxContext* context,
    const ffxConfigureDescHeader* desc
);

FFX_EXPORT ffxReturnCode_t ffxQuery(
    ffxContext* context,
    ffxQueryDescHeader* desc
);

FFX_EXPORT ffxReturnCode_t ffxDispatch(
    ffxContext* context,
    const ffxDispatchDescHeader* desc
);

#ifdef __cplusplus
}
#endif
