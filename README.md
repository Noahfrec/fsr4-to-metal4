# fsr4-to-metal4

A lightweight C/C++/Objective-C++ translation layer that intercepts **AMD FSR 4** (FidelityFX SDK 2.x) Upscaling and Frame Generation calls (`amd_fidelityfx_loader.dll`) and routes them to Apple **Metal 4 / MetalFX** (`MTL4FXTemporalScaler` & `MTL4FXFrameInterpolator`).

Built around the same shared `unified_upscaler.h` abstraction used by `dlss5-to-metal4` and `xess3-to-metal4`, so all three upscaler frontends share one Metal 4 backend.

## Translation Mapping

| AMD FSR 4 Feature | Intercepted Entry Points / Descriptors | Apple Metal 4 Counterpart |
| :--- | :--- | :--- |
| **FSR 4 Upscaling (4.1.2)** | `ffxCreateContext` / `ffxDispatch` (`ffxDispatchDescUpscale`) | `MTL4FXTemporalScaler` |
| **FSR 4 Frame Generation (4.0.2)** | `ffxConfigure` + `ffxDispatchDescFrameGenerationPrepareV2` / `FrameGeneration` | `MTL4FXFrameInterpolator` |
| **Reactive Mask & Pre-Exposure** | `reactive` resource & `preExposure` scalar | `reactiveMaskTexture` & `preExposure` |
| **Vendor / Version Check Bypass** | `ffxQuery` (`FFX_API_QUERY_DESC_TYPE_GET_VERSIONS`) | Advertises `4.1.2` / `4.0.2` directly |
| **Inverted Depth & Subrectangles** | `FFX_UPSCALE_ENABLE_DEPTH_INVERTED`, `renderSize` | Normalized via `normalizer.cpp` & `normalize_mv.metal` |

## What CI Verifies Automatically
Every push runs `.github/workflows/ci.yml` using a SHA-256-compatible `git clone`:
1. **Linux (`ubuntu-latest`)**: Compiles the shared core, `amd_fidelityfx_loader` shim, and test suite with `-Wall -Wextra -Werror`, then runs `ctest` to verify FSR 4 version queries, quality presets, Halton jitter math, `pNext` descriptor chaining, reactive masks, `preExposure`, and disjoint `frameID` history resets.

## Local Build (macOS 26+ / Apple Silicon)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
