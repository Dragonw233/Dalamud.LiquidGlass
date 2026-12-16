cmake_minimum_required(VERSION 3.22)

project(LiquidGlassWorkspace
    VERSION 0.1.0
    DESCRIPTION "Declarative DX11 Liquid Glass UI Engine for FFXIV Dalamud"
    LANGUAGES CXX
)

# 严格架构红线：仅允许 x64 编译（匹配 ffxiv_dx11.exe 与 Dalamud x64 运行时）
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "LiquidGlassEngine strictly targets x64 architecture (CMAKE_SIZEOF_VOID_P must be 8). Please pass '-A x64' to CMake.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 默认构建输出目录统一规划到工作区根部 build/bin/<Config>，便于 C# 工程联调拷贝
set(LG_ARTIFACT_ROOT "${CMAKE_SOURCE_DIR}/build")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${LG_ARTIFACT_ROOT}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${LG_ARTIFACT_ROOT}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${LG_ARTIFACT_ROOT}/lib")

foreach(OUTPUTCONFIG Debug RelWithDebInfo Release MinSizeRel)
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG_UPPER)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG_UPPER} "${LG_ARTIFACT_ROOT}/bin/${OUTPUTCONFIG}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG_UPPER} "${LG_ARTIFACT_ROOT}/bin/${OUTPUTCONFIG}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${OUTPUTCONFIG_UPPER} "${LG_ARTIFACT_ROOT}/lib/${OUTPUTCONFIG}")
endforeach()

add_subdirectory(native/LiquidGlassEngine)
