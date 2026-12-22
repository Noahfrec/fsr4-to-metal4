cmake_minimum_required(VERSION 3.20)
project(fsr4_to_metal4 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Werror)
endif()

# 1. Shared normalization core
add_library(unified_core STATIC
    src/core/normalizer.cpp
)
target_include_directories(unified_core PUBLIC include)

# 2. FSR 4 Loader proxy library (amd_fidelityfx_loader.dll on Windows)
add_library(fsr4_loader_shim SHARED
    src/frontends/fsr4_loader_shim.cpp
)
target_link_libraries(fsr4_loader_shim PRIVATE unified_core)
set_target_properties(fsr4_loader_shim PROPERTIES
    OUTPUT_NAME "amd_fidelityfx_loader"
    PREFIX ""
)

# 3. macOS Metal 4 / MetalFX Backend
if(APPLE)
    enable_language(OBJCXX)
    add_library(metal4_upscaler SHARED
        src/backend/metal4_backend.mm
    )
    target_link_libraries(metal4_upscaler PRIVATE
        unified_core
        "-framework Foundation"
        "-framework Metal"
        "-framework MetalFX"
    )
    target_compile_options(metal4_upscaler PRIVATE -fobjc-arc)
endif()

# 4. Unit tests (runs on Linux, Windows, and macOS)
enable_testing()
add_executable(test_fsr4_translation
    tests/test_fsr4_translation.cpp
    src/frontends/fsr4_loader_shim.cpp
)
target_link_libraries(test_fsr4_translation PRIVATE unified_core)
add_test(NAME fsr4_translation_suite COMMAND test_fsr4_translation)
