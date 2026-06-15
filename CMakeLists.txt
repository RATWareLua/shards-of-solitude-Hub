cmake_minimum_required(VERSION 3.15)
project(sos_gl_internal CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(IMGUI    ${CMAKE_SOURCE_DIR}/vendor/imgui-1.92.8)
set(MINHOOK  ${CMAKE_SOURCE_DIR}/vendor/minhook-1.3.4)

file(GLOB_RECURSE PROJECT_SRC ${CMAKE_SOURCE_DIR}/src/*.cpp)

set(IMGUI_SRC
    ${IMGUI}/imgui.cpp
    ${IMGUI}/imgui_draw.cpp
    ${IMGUI}/imgui_tables.cpp
    ${IMGUI}/imgui_widgets.cpp
    ${IMGUI}/backends/imgui_impl_dx11.cpp
    ${IMGUI}/backends/imgui_impl_dx12.cpp
    ${IMGUI}/backends/imgui_impl_win32.cpp
)

set(MINHOOK_SRC
    ${MINHOOK}/src/buffer.c
    ${MINHOOK}/src/hook.c
    ${MINHOOK}/src/trampoline.c
    ${MINHOOK}/src/hde/hde32.c
    ${MINHOOK}/src/hde/hde64.c
)

add_library(${PROJECT_NAME} SHARED ${PROJECT_SRC} ${IMGUI_SRC} ${MINHOOK_SRC})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${IMGUI}
    ${IMGUI}/backends
    ${MINHOOK}/include
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

target_link_libraries(${PROJECT_NAME} PRIVATE d3d11 d3d12 dxgi d3dcompiler dxguid dwmapi gdi32 user32)

set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "sos_internal")
