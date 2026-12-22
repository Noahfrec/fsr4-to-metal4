#include "fsr4_abi.h"
#include "unified_upscaler.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define ASSERT_TRUE(cond)                                                          \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond); \
            std::exit(1);                                                          \
        }                                                                          \
    } while (0)

#define ASSERT_NEAR(a, b, eps) ASSERT_TRUE(std::fabs((a) - (b)) <= (eps))

namespace {

struct MockState {
    int createUpscalerCalls = 0;
    int dispatchUpscalerCalls = 0;
    int destroyUpscalerCalls = 0;
    int createFgCalls = 0;
    int dispatchFgCalls = 0;
    int destroyFgCalls = 0;

    UnifiedUpscaleInitDesc lastInit{};
    UnifiedUpscaleDispatchDesc lastDispatch{};
    UnifiedFrameGenInitDesc lastFgInit{};
    UnifiedFrameGenDispatchDesc lastFgDispatch{};
};

MockState g_mock;

void* mock_create_upscaler(const UnifiedUpscaleInitDesc* desc) {
    g_mock.createUpscalerCalls++;
    g_mock.lastInit = *desc;
    return reinterpret_cast<void*>(0x1001);
}

bool mock_dispatch_upscaler(void* ctx, const UnifiedUpscaleDispatchDesc* desc) {
    ASSERT_TRUE(ctx == reinterpret_cast<void*>(0x1001));
    g_mock.dispatchUpscalerCalls++;
    g_mock.lastDispatch = *desc;
    return true;
}

void mock_destroy_upscaler(void* ctx) {
    ASSERT_TRUE(ctx == reinterpret_cast<void*>(0x1001));
    g_mock.destroyUpscalerCalls++;
}

void* mock_create_fg(const UnifiedFrameGenInitDesc* desc) {
    g_mock.createFgCalls++;
    g_mock.lastFgInit = *desc;
    return reinterpret_cast<void*>(0x2002);
}

bool mock_dispatch_fg(void* ctx, const UnifiedFrameGenDispatchDesc* desc) {
    ASSERT_TRUE(ctx == reinterpret_cast<void*>(0x2002));
    g_mock.dispatchFgCalls++;
    g_mock.lastFgDispatch = *desc;
    return true;
}

void mock_destroy_fg(void* ctx) {
    ASSERT_TRUE(ctx == reinterpret_cast<void*>(0x2002));
    g_mock.destroyFgCalls++;
}

const UnifiedBackendOps g_mockOps = {
    &mock_create_upscaler,
    &mock_dispatch_upscaler,
    &mock_destroy_upscaler,
    &mock_create_fg,
    &mock_dispatch_fg,
    &mock_destroy_fg
};

void test_versions_and_queries() {
    uint64_t count = 1;
    uint64_t verId = 0;
    const char* verName = nullptr;

    ffxQueryDescGetVersions verQuery{};
    verQuery.header.type    = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
    verQuery.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    verQuery.outputCount    = &count;
    verQuery.versionIds     = &verId;
    verQuery.versionNames   = &verName;

    ASSERT_TRUE(ffxQuery(nullptr, &verQuery.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(count == 1 && verId == 0x00040102ULL);
    ASSERT_TRUE(verName != nullptr && std::strstr(verName, "4.1.2") != nullptr);

    float ratio = 0.0f;
    ffxQueryDescUpscaleGetUpscaleRatioFromQualityMode ratioQ{};
    ratioQ.header.type      = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETUPSCALERATIOFROMQUALITYMODE;
    ratioQ.qualityMode      = FFX_UPSCALE_QUALITY_MODE_PERFORMANCE;
    ratioQ.pOutUpscaleRatio = &ratio;
    ASSERT_TRUE(ffxQuery(nullptr, &ratioQ.header) == FFX_API_RETURN_OK);
    ASSERT_NEAR(ratio, 2.0f, 1e-5f);

    uint32_t rw = 0, rh = 0;
    ffxQueryDescUpscaleGetRenderResolutionFromQualityMode resQ{};
    resQ.header.type      = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE;
    resQ.displayWidth     = 3840;
    resQ.displayHeight    = 2160;
    resQ.qualityMode      = FFX_UPSCALE_QUALITY_MODE_PERFORMANCE;
    resQ.pOutRenderWidth  = &rw;
    resQ.pOutRenderHeight = &rh;
    ASSERT_TRUE(ffxQuery(nullptr, &resQ.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(rw == 1920 && rh == 1080);

    int32_t phases = 0;
    ffxQueryDescUpscaleGetJitterPhaseCount phaseQ{};
    phaseQ.header.type    = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT;
    phaseQ.renderWidth    = 1920;
    phaseQ.displayWidth   = 3840;
    phaseQ.pOutPhaseCount = &phases;
    ASSERT_TRUE(ffxQuery(nullptr, &phaseQ.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(phases == 32);

    float jx = 0.0f, jy = 0.0f;
    ffxQueryDescUpscaleGetJitterOffset jitterQ{};
    jitterQ.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET;
    jitterQ.index       = 0;
    jitterQ.phaseCount  = phases;
    jitterQ.pOutX       = &jx;
    jitterQ.pOutY       = &jy;
    ASSERT_TRUE(ffxQuery(nullptr, &jitterQ.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(jx >= -0.5f && jx <= 0.5f);
    ASSERT_TRUE(jy >= -0.5f && jy <= 0.5f);
}

void test_fsr4_upscale_translation() {
    g_mock = MockState{};
    unified_register_backend(&g_mockOps);

    int fakeDevice = 1, fakeCmd = 2, fakeColor = 3, fakeDepth = 4, fakeMv = 5, fakeReactive = 6, fakeOut = 7;

    ffxCreateBackendDX12Desc dx12{};
    dx12.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
    dx12.device      = &fakeDevice;

    ffxCreateContextDescUpscaleVersion verDesc{};
    verDesc.header.type  = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
    verDesc.header.pNext = &dx12.header;
    verDesc.version      = 0x00040102u;

    ffxCreateContextDescUpscale createDesc{};
    createDesc.header.type    = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    createDesc.header.pNext   = &verDesc.header;
    createDesc.flags          = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE |
                                FFX_UPSCALE_ENABLE_DEPTH_INVERTED |
                                FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
    createDesc.maxRenderSize  = {1920, 1080};
    createDesc.maxUpscaleSize = {3840, 2160};

    ffxContext ctx = nullptr;
    ASSERT_TRUE(ffxCreateContext(&ctx, &createDesc.header, nullptr) == FFX_API_RETURN_OK);
    ASSERT_TRUE(g_mock.createUpscalerCalls == 1);
    ASSERT_TRUE(g_mock.lastInit.deviceHandle == &fakeDevice);
    ASSERT_TRUE(g_mock.lastInit.depthReversed == true);
    ASSERT_TRUE(g_mock.lastInit.autoExposure == true);
    ASSERT_TRUE(g_mock.lastInit.reactiveMaskEnabled == true);

    ffxDispatchDescUpscale dispatch{};
    dispatch.header.type       = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    dispatch.commandList       = &fakeCmd;
    dispatch.color.resource    = &fakeColor;
    dispatch.depth.resource    = &fakeDepth;
    dispatch.motionVectors.resource = &fakeMv;
    dispatch.reactive.resource = &fakeReactive;
    dispatch.output.resource   = &fakeOut;
    dispatch.renderSize        = {1600, 900}; /* Dynamic resolution subrectangle */
    dispatch.jitterOffset      = {-0.25f, 0.125f};
    dispatch.motionVectorScale = {-1600.0f, -900.0f};
    dispatch.preExposure       = 2.5f;
    dispatch.reset             = true;

    ASSERT_TRUE(ffxDispatch(&ctx, &dispatch.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(g_mock.dispatchUpscalerCalls == 1);
    ASSERT_TRUE(g_mock.lastDispatch.inputContentWidth == 1600);
    ASSERT_TRUE(g_mock.lastDispatch.inputContentHeight == 900);
    ASSERT_TRUE(g_mock.lastDispatch.reactiveMaskTexture == &fakeReactive);
    ASSERT_NEAR(g_mock.lastDispatch.preExposure, 2.5f, 1e-5f);
    ASSERT_NEAR(g_mock.lastDispatch.motionVectorScaleX, -1600.0f, 1e-4f);
    ASSERT_NEAR(g_mock.lastDispatch.motionVectorScaleY, -900.0f, 1e-4f);
    ASSERT_TRUE(g_mock.lastDispatch.resetHistory == true);

    ASSERT_TRUE(ffxDestroyContext(&ctx, nullptr) == FFX_API_RETURN_OK);
    ASSERT_TRUE(ctx == nullptr && g_mock.destroyUpscalerCalls == 1);
}

void test_fsr4_framegen_translation() {
    g_mock = MockState{};
    unified_register_backend(&g_mockOps);

    int fakeDevice = 1, fakeCmd = 2;
    int color0 = 10, color1 = 11, color2 = 12, depth = 13, mv = 14, ui = 15, out = 16;

    ffxCreateBackendDX12Desc dx12{};
    dx12.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
    dx12.device      = &fakeDevice;

    ffxCreateContextDescFrameGeneration fgCreate{};
    fgCreate.header.type   = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
    fgCreate.header.pNext  = &dx12.header;
    fgCreate.flags         = FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED |
                             FFX_FRAMEGENERATION_ENABLE_HIGH_DYNAMIC_RANGE;
    fgCreate.maxRenderSize = {1920, 1080};
    fgCreate.displaySize   = {3840, 2160};

    ffxContext fgCtx = nullptr;
    ASSERT_TRUE(ffxCreateContext(&fgCtx, &fgCreate.header, nullptr) == FFX_API_RETURN_OK);
    ASSERT_TRUE(g_mock.createFgCalls == 1);
    ASSERT_TRUE(g_mock.lastFgInit.effectiveInterpolatedFrames == 1);

    /* Configure Frame Generation with HUD-less color & UI overlay */
    ffxConfigureDescFrameGeneration cfg{};
    cfg.header.type            = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
    cfg.frameGenerationEnabled = true;
    cfg.HUDLessColor.resource  = &color0;
    cfg.uiTexture.resource     = &ui;
    ASSERT_TRUE(ffxConfigure(&fgCtx, &cfg.header) == FFX_API_RETURN_OK);

    /* Prepare pass (V2) */
    ffxDispatchDescFrameGenerationPrepareV2 prep{};
    prep.header.type       = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2;
    prep.commandList       = &fakeCmd;
    prep.depth.resource    = &depth;
    prep.motionVectors.resource = &mv;
    prep.jitterOffset      = {0.1f, -0.2f};
    prep.motionVectorScale = {1.0f, 1.0f};
    prep.frameID           = 100;
    ASSERT_TRUE(ffxDispatch(&fgCtx, &prep.header) == FFX_API_RETURN_OK);

    /* Frame 100 (first frame -> forces shouldResetHistory = true) */
    ffxDispatchDescFrameGeneration gen{};
    gen.header.type        = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION;
    gen.commandList        = &fakeCmd;
    gen.outputs[0].resource = &out;
    gen.numGeneratedFrames = 1;
    gen.frameID            = 100;
    ASSERT_TRUE(ffxDispatch(&fgCtx, &gen.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(g_mock.lastFgDispatch.shouldResetHistory == true);
    ASSERT_TRUE(g_mock.lastFgDispatch.uiTexture == &ui);

    /* Frame 101 (sequential frameID -> shouldResetHistory = false) */
    cfg.HUDLessColor.resource = &color1;
    ASSERT_TRUE(ffxConfigure(&fgCtx, &cfg.header) == FFX_API_RETURN_OK);
    gen.frameID = 101;
    ASSERT_TRUE(ffxDispatch(&fgCtx, &gen.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(g_mock.lastFgDispatch.shouldResetHistory == false);
    ASSERT_TRUE(g_mock.lastFgDispatch.prevColorTexture == &color0);
    ASSERT_TRUE(g_mock.lastFgDispatch.colorTexture == &color1);

    /* Frame 105 (disjoint frameID jump -> must reset history per FSR FG spec) */
    cfg.HUDLessColor.resource = &color2;
    ASSERT_TRUE(ffxConfigure(&fgCtx, &cfg.header) == FFX_API_RETURN_OK);
    gen.frameID = 105;
    ASSERT_TRUE(ffxDispatch(&fgCtx, &gen.header) == FFX_API_RETURN_OK);
    ASSERT_TRUE(g_mock.lastFgDispatch.shouldResetHistory == true);

    ASSERT_TRUE(ffxDestroyContext(&fgCtx, nullptr) == FFX_API_RETURN_OK);
    ASSERT_TRUE(fgCtx == nullptr && g_mock.destroyFgCalls == 1);
}

} /* namespace */

int main() {
    test_versions_and_queries();
    test_fsr4_upscale_translation();
    test_fsr4_framegen_translation();
    std::printf("ALL FSR 4 -> METAL 4 TRANSLATION TESTS PASSED\n");
    return 0;
}
