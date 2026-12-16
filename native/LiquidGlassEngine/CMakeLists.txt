set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(EMBEDDED_SHADERS_HEADER "${GENERATED_DIR}/EmbeddedShaders.h")

set(SHADER_COMMON       "${CMAKE_CURRENT_SOURCE_DIR}/shaders/Common.hlsli")
set(SHADER_KAWASE_BLUR  "${CMAKE_CURRENT_SOURCE_DIR}/shaders/KawaseBlur.hlsl")
set(SHADER_LIQUID_GLASS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/LiquidGlass.hlsl")
set(SHADER_TEXT_ATLAS   "${CMAKE_CURRENT_SOURCE_DIR}/shaders/TextAtlas.hlsl")

add_custom_command(
    OUTPUT "${EMBEDDED_SHADERS_HEADER}"
    COMMAND "${CMAKE_COMMAND}"
        "-DCOMMON_HLSLI=${SHADER_COMMON}"
        "-DKAWASE_BLUR_HLSL=${SHADER_KAWASE_BLUR}"
        "-DLIQUID_GLASS_HLSL=${SHADER_LIQUID_GLASS}"
        "-DTEXT_ATLAS_HLSL=${SHADER_TEXT_ATLAS}"
        "-DOUTPUT_HEADER=${EMBEDDED_SHADERS_HEADER}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedShaders.cmake"
    DEPENDS
        "${SHADER_COMMON}"
        "${SHADER_KAWASE_BLUR}"
        "${SHADER_LIQUID_GLASS}"
        "${SHADER_TEXT_ATLAS}"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedShaders.cmake"
    COMMENT "Embedding KawaseBlur, LiquidGlass & TextAtlas HLSL shaders into ${EMBEDDED_SHADERS_HEADER}"
    VERBATIM
)

# Meta Yoga v3.2.1 (MIT)
set(YOGA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/yoga")
file(GLOB_RECURSE YOGA_SOURCES CONFIGURE_DEPENDS "${YOGA_ROOT}/yoga/*.cpp")

add_library(yogacore STATIC ${YOGA_SOURCES})
target_include_directories(yogacore PUBLIC "${YOGA_ROOT}")
target_compile_features(yogacore PUBLIC cxx_std_20)
set_target_properties(yogacore PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(yogacore PRIVATE /W3 /utf-8 /EHsc /permissive- /Zc:__cplusplus)
endif()

add_library(LiquidGlassEngine SHARED
    include/LiquidGlassAPI.h
    src/API/LiquidGlassAPI.cpp
    src/Animation/SpringSystem.h
    src/Animation/SpringSystem.cpp
    src/Core/D3D11StateGuard.h
    src/Core/D3D11StateGuard.cpp
    src/Core/EngineContext.h
    src/Core/EngineContext.cpp
    src/Graphics/ShaderCompiler.h
    src/Graphics/ShaderCompiler.cpp
    src/Graphics/BackBufferCapture.h
    src/Graphics/BackBufferCapture.cpp
    src/Graphics/KawaseBlurPass.h
    src/Graphics/KawaseBlurPass.cpp
    src/Graphics/SdfRenderer.h
    src/Graphics/SdfRenderer.cpp
    src/Graphics/FontAtlasManager.h
    src/Graphics/FontAtlasManager.cpp
    src/Layout/CommandBuffer.h
    src/Layout/CommandBuffer.cpp
    src/Layout/YogaLayoutTree.h
    src/Layout/YogaLayoutTree.cpp
    src/Layout/HitTestRouter.h
    src/Layout/HitTestRouter.cpp
    "${EMBEDDED_SHADERS_HEADER}"
    "${SHADER_COMMON}"
    "${SHADER_KAWASE_BLUR}"
    "${SHADER_LIQUID_GLASS}"
    "${SHADER_TEXT_ATLAS}"
)

target_include_directories(LiquidGlassEngine
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${GENERATED_DIR}"
)

target_compile_definitions(LiquidGlassEngine
    PRIVATE
        LIQUIDGLASS_EXPORTS
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
)

if(MSVC)
    target_compile_options(LiquidGlassEngine PRIVATE
        /W4
        /WX-
        /utf-8
        /permissive-
        /Zc:__cplusplus
        /EHsc
    )
endif()

target_link_libraries(LiquidGlassEngine
    PRIVATE
        yogacore
        d3d11
        dxgi
        d3dcompiler
        dwrite
)
