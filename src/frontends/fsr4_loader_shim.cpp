#include "fsr4_abi.h"
#include "unified_upscaler.h"

#include <cmath>
#include <cstdint>

namespace {

enum class FsrContextKind {
    Upscale,
    FrameGen
};

struct FsrContextInternal {
    FsrContextKind kind = FsrContextKind::Upscale;
    void* device = nullptr;
    void* backendCtx = nullptr;
    uint32_t flags = 0;

    /* Upscaler state */
    uint32_t maxRenderWidth = 0;
    uint32_t maxRenderHeight = 0;
    uint32_t maxUpscaleWidth = 0;
    uint32_t maxUpscaleHeight = 0;

    /* Frame Generation state */
    bool fgEnabled = false;
    bool hasPrevFrame = false;
    uint64_t lastFrameId = 0;
    void* prevColorTex = nullptr;
    void* hudlessColorTex = nullptr;
    void* uiTex = nullptr;
    void* depthTex = nullptr;
    void* motionTex = nullptr;
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float mvScaleX = 1.0f;
    float mvScaleY = 1.0f;
    bool pendingPrepareReset = false;
    uint32_t effectiveInterpolatedFrames = 1;
};

void* find_backend_device(const ffxApiHeader* head) {
    for (const ffxApiHeader* cur = head; cur != nullptr; cur = cur->pNext) {
        if (cur->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12) {
            const auto* dx12 = reinterpret_cast<const ffxCreateBackendDX12Desc*>(cur);
            return dx12->device;
        }
    }
    return nullptr;
}

float quality_mode_to_ratio(uint32_t mode) {
    switch (mode) {
        case FFX_UPSCALE_QUALITY_MODE_NATIVEAA:          return 1.0f;
        case FFX_UPSCALE_QUALITY_MODE_QUALITY:           return 1.5f;
        case FFX_UPSCALE_QUALITY_MODE_BALANCED:          return 1.7f;
        case FFX_UPSCALE_QUALITY_MODE_PERFORMANCE:       return 2.0f;
        case FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE: return 3.0f;
        default:                                         return 1.5f;
    }
}

ffxReturnCode_t create_upscale_context(
    ffxContext* outContext,
    const ffxCreateContextDescUpscale* desc
) {
    if (desc->maxRenderSize.width == 0 || desc->maxRenderSize.height == 0 ||
        desc->maxUpscaleSize.width == 0 || desc->maxUpscaleSize.height == 0) {
        return FFX_API_RETURN_ERROR_PARAMETER;
    }

    auto* ctx = new FsrContextInternal();
    ctx->kind             = FsrContextKind::Upscale;
    ctx->device           = find_backend_device(&desc->header);
    ctx->flags            = desc->flags;
    ctx->maxRenderWidth   = desc->maxRenderSize.width;
    ctx->maxRenderHeight  = desc->maxRenderSize.height;
    ctx->maxUpscaleWidth  = desc->maxUpscaleSize.width;
    ctx->maxUpscaleHeight = desc->maxUpscaleSize.height;

    const UnifiedBackendOps* backend = unified_get_backend();
    if (backend && backend->createUpscaler) {
        UnifiedUpscaleInitDesc init{};
        init.deviceHandle        = ctx->device;
        init.maxInputWidth       = ctx->maxRenderWidth;
        init.maxInputHeight      = ctx->maxRenderHeight;
        init.outputWidth         = ctx->maxUpscaleWidth;
        init.outputHeight        = ctx->maxUpscaleHeight;
        init.colorFormat         = (desc->flags & FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE)
                                       ? UNIFIED_FORMAT_RGBA16_FLOAT
                                       : UNIFIED_FORMAT_RGBA8_UNORM;
        init.depthFormat         = UNIFIED_FORMAT_R32_FLOAT;
        init.motionFormat        = UNIFIED_FORMAT_RG16_FLOAT;
        init.outputFormat        = init.colorFormat;
        init.reactiveFormat      = UNIFIED_FORMAT_R8_UNORM;
        init.depthReversed       = (desc->flags & FFX_UPSCALE_ENABLE_DEPTH_INVERTED) != 0;
        init.autoExposure        = (desc->flags & FFX_UPSCALE_ENABLE_AUTO_EXPOSURE) != 0;
        init.reactiveMaskEnabled = true;
        init.dynamicResolution   = true;
        init.minScaleFactor      = 1.0f;
        init.maxScaleFactor      = 3.0f;

        ctx->backendCtx = backend->createUpscaler(&init);
        if (!ctx->backendCtx) {
            delete ctx;
            return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
        }
    }

    *outContext = ctx;
    return FFX_API_RETURN_OK;
}

ffxReturnCode_t create_framegen_context(
    ffxContext* outContext,
    const ffxCreateContextDescFrameGeneration* desc
) {
    if (desc->displaySize.width == 0 || desc->displaySize.height == 0) {
        return FFX_API_RETURN_ERROR_PARAMETER;
    }

    auto* ctx = new FsrContextInternal();
    ctx->kind             = FsrContextKind::FrameGen;
    ctx->device           = find_backend_device(&desc->header);
    ctx->flags            = desc->flags;
    ctx->maxRenderWidth   = desc->maxRenderSize.width ? desc->maxRenderSize.width : desc->displaySize.width;
    ctx->maxRenderHeight  = desc->maxRenderSize.height ? desc->maxRenderSize.height : desc->displaySize.height;
    ctx->maxUpscaleWidth  = desc->displaySize.width;
    ctx->maxUpscaleHeight = desc->displaySize.height;
    ctx->effectiveInterpolatedFrames = unified_clamp_fg_interpolated_frames(1);

    const UnifiedBackendOps* backend = unified_get_backend();
    if (backend && backend->createFrameGen) {
        UnifiedFrameGenInitDesc init{};
        init.deviceHandle                = ctx->device;
        init.linkedUpscalerContext       = nullptr;
        init.inputWidth                  = ctx->maxRenderWidth;
        init.inputHeight                 = ctx->maxRenderHeight;
        init.outputWidth                 = ctx->maxUpscaleWidth;
        init.outputHeight                = ctx->maxUpscaleHeight;
        init.colorFormat                 = (desc->flags & FFX_FRAMEGENERATION_ENABLE_HIGH_DYNAMIC_RANGE)
                                               ? UNIFIED_FORMAT_RGBA16_FLOAT
                                               : UNIFIED_FORMAT_RGBA8_UNORM;
        init.depthFormat                 = UNIFIED_FORMAT_R32_FLOAT;
        init.motionFormat                = UNIFIED_FORMAT_RG16_FLOAT;
        init.outputFormat                = init.colorFormat;
        init.uiFormat                    = UNIFIED_FORMAT_RGBA8_UNORM;
        init.requestedInterpolatedFrames = 1;
        init.effectiveInterpolatedFrames = ctx->effectiveInterpolatedFrames;

        ctx->backendCtx = backend->createFrameGen(&init);
        if (!ctx->backendCtx) {
            delete ctx;
            return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
        }
    }

    *outContext = ctx;
    return FFX_API_RETURN_OK;
}

} /* namespace */

extern "C" {

FFX_EXPORT ffxReturnCode_t ffxCreateContext(
    ffxContext* context,
    ffxCreateContextDescHeader* desc,
    const ffxAllocationCallbacks* memCb
) {
    (void)memCb;
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;

    for (const ffxApiHeader* cur = desc; cur != nullptr; cur = cur->pNext) {
        if (cur->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE) {
            return create_upscale_context(
                context,
                reinterpret_cast<const ffxCreateContextDescUpscale*>(cur)
            );
        }
        if (cur->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION) {
            return create_framegen_context(
                context,
                reinterpret_cast<const ffxCreateContextDescFrameGeneration*>(cur)
            );
        }
    }

    return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
}

FFX_EXPORT ffxReturnCode_t ffxDestroyContext(
    ffxContext* context,
    const ffxAllocationCallbacks* memCb
) {
    (void)memCb;
    if (!context || !*context) return FFX_API_RETURN_ERROR_PARAMETER;

    auto* ctx = static_cast<FsrContextInternal*>(*context);
    const UnifiedBackendOps* backend = unified_get_backend();

    if (backend && ctx->backendCtx) {
        if (ctx->kind == FsrContextKind::Upscale && backend->destroyUpscaler) {
            backend->destroyUpscaler(ctx->backendCtx);
        } else if (ctx->kind == FsrContextKind::FrameGen && backend->destroyFrameGen) {
            backend->destroyFrameGen(ctx->backendCtx);
        }
    }

    delete ctx;
    *context = nullptr;
    return FFX_API_RETURN_OK;
}

FFX_EXPORT ffxReturnCode_t ffxConfigure(
    ffxContext* context,
    const ffxConfigureDescHeader* desc
) {
    if (!context || !*context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    auto* ctx = static_cast<FsrContextInternal*>(*context);

    if (desc->type == FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION) {
        if (ctx->kind != FsrContextKind::FrameGen) return FFX_API_RETURN_ERROR_PARAMETER;
        const auto* cfg = reinterpret_cast<const ffxConfigureDescFrameGeneration*>(desc);
        ctx->fgEnabled       = cfg->frameGenerationEnabled;
        ctx->hudlessColorTex = cfg->HUDLessColor.resource;
        ctx->uiTex           = cfg->uiTexture.resource;
        return FFX_API_RETURN_OK;
    }

    return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
}

FFX_EXPORT ffxReturnCode_t ffxQuery(
    ffxContext* context,
    ffxQueryDescHeader* desc
) {
    (void)context;
    if (!desc) return FFX_API_RETURN_ERROR_PARAMETER;

    switch (desc->type) {
        case FFX_API_QUERY_DESC_TYPE_GET_VERSIONS: {
            auto* q = reinterpret_cast<ffxQueryDescGetVersions*>(desc);
            if (!q->outputCount) return FFX_API_RETURN_ERROR_PARAMETER;

            const bool isFg = (q->createDescType == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION);
            const uint64_t versionId = isFg ? 0x00040002ULL : 0x00040102ULL;
            const char* versionName  = isFg ? "4.0.2 (Metal 4 Shim)" : "4.1.2 (Metal 4 Shim)";

            if (q->versionIds && q->versionNames && *q->outputCount >= 1) {
                q->versionIds[0]   = versionId;
                q->versionNames[0] = versionName;
            }
            *q->outputCount = 1;
            return FFX_API_RETURN_OK;
        }

        case FFX_API_QUERY_DESC_TYPE_UPSCALE_GETUPSCALERATIOFROMQUALITYMODE: {
            auto* q = reinterpret_cast<ffxQueryDescUpscaleGetUpscaleRatioFromQualityMode*>(desc);
            if (!q->pOutUpscaleRatio) return FFX_API_RETURN_ERROR_PARAMETER;
            *q->pOutUpscaleRatio = quality_mode_to_ratio(q->qualityMode);
            return FFX_API_RETURN_OK;
        }

        case FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE: {
            auto* q = reinterpret_cast<ffxQueryDescUpscaleGetRenderResolutionFromQualityMode*>(desc);
            if (!q->pOutRenderWidth || !q->pOutRenderHeight) return FFX_API_RETURN_ERROR_PARAMETER;
            const float ratio = quality_mode_to_ratio(q->qualityMode);
            unified_calc_render_resolution(
                q->displayWidth,
                q->displayHeight,
                ratio,
                q->pOutRenderWidth,
                q->pOutRenderHeight
            );
            return FFX_API_RETURN_OK;
        }

        case FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT: {
            auto* q = reinterpret_cast<ffxQueryDescUpscaleGetJitterPhaseCount*>(desc);
            if (!q->pOutPhaseCount || q->renderWidth == 0) return FFX_API_RETURN_ERROR_PARAMETER;
            const float ratio = static_cast<float>(q->displayWidth) / static_cast<float>(q->renderWidth);
            *q->pOutPhaseCount = static_cast<int32_t>(std::ceil(8.0f * ratio * ratio));
            return FFX_API_RETURN_OK;
        }

        case FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET: {
            auto* q = reinterpret_cast<ffxQueryDescUpscaleGetJitterOffset*>(desc);
            if (!q->pOutX || !q->pOutY || q->phaseCount <= 0) return FFX_API_RETURN_ERROR_PARAMETER;
            const int32_t idx = (q->index % q->phaseCount) + 1;
            *q->pOutX = unified_halton(idx, 2) - 0.5f;
            *q->pOutY = unified_halton(idx, 3) - 0.5f;
            return FFX_API_RETURN_OK;
        }

        case FFX_API_QUERY_DESC_TYPE_UPSCALE_GPU_MEMORY_USAGE_V2: {
            auto* q = reinterpret_cast<ffxQueryDescUpscaleGetGPUMemoryUsageV2*>(desc);
            if (!q->gpuMemoryUsageUpscaler) return FFX_API_RETURN_ERROR_PARAMETER;
            /* MetalFX manages private internal history allocations on Apple Silicon */
            q->gpuMemoryUsageUpscaler->totalUsageInBytes     = 64ULL * 1024ULL * 1024ULL;
            q->gpuMemoryUsageUpscaler->aliasableUsageInBytes = 0ULL;
            return FFX_API_RETURN_OK;
        }

        default:
            return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
    }
}

FFX_EXPORT ffxReturnCode_t ffxDispatch(
    ffxContext* context,
    const ffxDispatchDescHeader* desc
) {
    if (!context || !*context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    auto* ctx = static_cast<FsrContextInternal*>(*context);
    const UnifiedBackendOps* backend = unified_get_backend();

    if (desc->type == FFX_API_DISPATCH_DESC_TYPE_UPSCALE) {
        if (ctx->kind != FsrContextKind::Upscale) return FFX_API_RETURN_ERROR_PARAMETER;
        const auto* d = reinterpret_cast<const ffxDispatchDescUpscale*>(desc);
        if (!d->color.resource || !d->output.resource) return FFX_API_RETURN_ERROR_PARAMETER;

        UnifiedUpscaleDispatchDesc dispatch{};
        dispatch.commandBufferHandle = d->commandList;
        dispatch.colorTexture        = d->color.resource;
        dispatch.depthTexture        = d->depth.resource;
        dispatch.motionTexture       = d->motionVectors.resource;
        dispatch.exposureTexture     = d->exposure.resource;
        dispatch.reactiveMaskTexture = d->reactive.resource;
        dispatch.outputTexture       = d->output.resource;
        dispatch.jitterOffsetX       = d->jitterOffset.x;
        dispatch.jitterOffsetY       = d->jitterOffset.y;
        dispatch.preExposure         = (d->preExposure > 0.0f) ? d->preExposure : 1.0f;
        dispatch.depthReversed       = (ctx->flags & FFX_UPSCALE_ENABLE_DEPTH_INVERTED) != 0;
        dispatch.resetHistory        = d->reset;

        unified_clamp_subrect(
            d->renderSize.width,
            d->renderSize.height,
            ctx->maxRenderWidth,
            ctx->maxRenderHeight,
            &dispatch.inputContentWidth,
            &dispatch.inputContentHeight
        );

        const float scaleX = (d->motionVectorScale.x == 0.0f) ? 1.0f : d->motionVectorScale.x;
        const float scaleY = (d->motionVectorScale.y == 0.0f) ? 1.0f : d->motionVectorScale.y;

        unified_compute_mv_scale(
            false,
            false,
            dispatch.inputContentWidth,
            dispatch.inputContentHeight,
            scaleX,
            scaleY,
            &dispatch.motionVectorScaleX,
            &dispatch.motionVectorScaleY
        );

        if (backend && backend->dispatchUpscaler && ctx->backendCtx) {
            if (!backend->dispatchUpscaler(ctx->backendCtx, &dispatch)) {
                return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
            }
        }
        return FFX_API_RETURN_OK;
    }

    if (desc->type == FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2) {
        if (ctx->kind != FsrContextKind::FrameGen) return FFX_API_RETURN_ERROR_PARAMETER;
        const auto* p = reinterpret_cast<const ffxDispatchDescFrameGenerationPrepareV2*>(desc);
        ctx->depthTex            = p->depth.resource;
        ctx->motionTex           = p->motionVectors.resource;
        ctx->jitterX             = p->jitterOffset.x;
        ctx->jitterY             = p->jitterOffset.y;
        ctx->mvScaleX            = (p->motionVectorScale.x == 0.0f) ? 1.0f : p->motionVectorScale.x;
        ctx->mvScaleY            = (p->motionVectorScale.y == 0.0f) ? 1.0f : p->motionVectorScale.y;
        ctx->pendingPrepareReset = p->reset;
        return FFX_API_RETURN_OK;
    }

    if (desc->type == FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION) {
        if (ctx->kind != FsrContextKind::FrameGen) return FFX_API_RETURN_ERROR_PARAMETER;
        const auto* fg = reinterpret_cast<const ffxDispatchDescFrameGeneration*>(desc);

        if (!ctx->fgEnabled || !fg->outputs[0].resource) {
            return FFX_API_RETURN_OK;
        }

        /* Per AMD FSR FG spec, any non-exactly-1 jump in frameID must reset history */
        const bool disjointFrameId = ctx->hasPrevFrame && (fg->frameID != ctx->lastFrameId + 1ULL);
        const bool shouldReset     = !ctx->hasPrevFrame || fg->reset || ctx->pendingPrepareReset || disjointFrameId;
        void* currentColor         = ctx->hudlessColorTex ? ctx->hudlessColorTex : fg->presentColor.resource;

        UnifiedFrameGenDispatchDesc dispatch{};
        dispatch.commandBufferHandle = fg->commandList;
        dispatch.colorTexture        = currentColor;
        dispatch.prevColorTexture    = ctx->prevColorTex;
        dispatch.depthTexture        = ctx->depthTex;
        dispatch.motionTexture       = ctx->motionTex;
        dispatch.uiTexture           = ctx->uiTex;
        dispatch.outputTexture       = fg->outputs[0].resource;
        dispatch.jitterOffsetX       = ctx->jitterX;
        dispatch.jitterOffsetY       = ctx->jitterY;
        dispatch.motionVectorScaleX  = ctx->mvScaleX;
        dispatch.motionVectorScaleY  = ctx->mvScaleY;
        dispatch.depthReversed       = (ctx->flags & FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED) != 0;
        dispatch.shouldResetHistory  = shouldReset;

        if (backend && backend->dispatchFrameGen && ctx->backendCtx) {
            if (!backend->dispatchFrameGen(ctx->backendCtx, &dispatch)) {
                return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
            }
        }

        ctx->prevColorTex        = currentColor;
        ctx->lastFrameId         = fg->frameID;
        ctx->hasPrevFrame        = true;
        ctx->pendingPrepareReset = false;
        return FFX_API_RETURN_OK;
    }

    return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
}

} /* extern "C" */
