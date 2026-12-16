cmake_minimum_required(VERSION 3.24)
project(AetheriusForja VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Permite apontar extern/ local ou compartilhar o extern/ já baixado no workspace Aetherius
set(AETHERIUS_EXTERN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern" CACHE PATH "Diretorio com CommonLibSSE-NG e imgui")

set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${AETHERIUS_EXTERN_DIR}/CommonLibSSE-NG" "${CMAKE_CURRENT_BINARY_DIR}/_deps/CommonLibSSE-NG" EXCLUDE_FROM_ALL)
include("${AETHERIUS_EXTERN_DIR}/CommonLibSSE-NG/cmake/CommonLibSSE.cmake")

find_package(nlohmann_json CONFIG REQUIRED)

if(EXISTS "${AETHERIUS_EXTERN_DIR}/imgui/imgui.cpp")
    add_library(aetherius_forja_imgui STATIC
        "${AETHERIUS_EXTERN_DIR}/imgui/imgui.cpp"
        "${AETHERIUS_EXTERN_DIR}/imgui/imgui_draw.cpp"
        "${AETHERIUS_EXTERN_DIR}/imgui/imgui_tables.cpp"
        "${AETHERIUS_EXTERN_DIR}/imgui/imgui_widgets.cpp"
        "${AETHERIUS_EXTERN_DIR}/imgui/backends/imgui_impl_dx11.cpp"
    )
    target_include_directories(aetherius_forja_imgui PUBLIC
        "${AETHERIUS_EXTERN_DIR}/imgui"
        "${AETHERIUS_EXTERN_DIR}/imgui/backends"
    )
    target_compile_definitions(aetherius_forja_imgui PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    add_library(imgui::imgui ALIAS aetherius_forja_imgui)
else()
    find_package(imgui CONFIG REQUIRED)
endif()

add_commonlibsse_plugin(${PROJECT_NAME}
    AUTHOR "Aetherius Lore"
    USE_ADDRESS_LIBRARY
    SOURCES
        src/plugin/main.cpp
        src/plugin/Config.cpp
        src/plugin/Overlay.cpp
        src/plugin/Scene.cpp
        src/plugin/Forge.cpp
        src/plugin/Audio.cpp
        src/plugin/SteamOverlay.cpp
        src/plugin/Render3D.cpp
        src/plugin/Ui.cpp
        src/plugin/Lang.cpp
        src/plugin/AetheriusForgeBridge.cpp
        src/sim/ForgeSim.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE src/plugin)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/plugin/PCH.h)
target_compile_definitions(${PROJECT_NAME} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(${PROJECT_NAME} PRIVATE imgui::imgui nlohmann_json::nlohmann_json d3d11 dxgi d3dcompiler ole32)

if (MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8 /permissive- /Zc:preprocessor)
    target_link_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:Release>:/DEBUG:FULL;/OPT:REF;/OPT:ICF>")
    set_source_files_properties(src/sim/ForgeSim.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
endif()
