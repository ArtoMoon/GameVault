cmake_minimum_required(VERSION 3.20)
project(gamevault_cpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(GameVault WIN32
    src/main.cpp
    src/app.rc
)
set_property(SOURCE src/app.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/src/ui.html")

target_include_directories(GameVault PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/third_party
    ${CMAKE_SOURCE_DIR}/third_party/webview2
)

target_link_libraries(GameVault PRIVATE
    ${CMAKE_SOURCE_DIR}/third_party/webview2/WebView2LoaderStatic.lib
    winhttp
    dwmapi
    shell32
    ole32
    shlwapi
    user32
    gdi32
    advapi32
)

if (MSVC)
    target_compile_definitions(GameVault PRIVATE NOMINMAX UNICODE _UNICODE)
    target_compile_options(GameVault PRIVATE /W3 /utf-8 /O2 /EHsc /MT)
    target_link_options(GameVault PRIVATE /SUBSYSTEM:WINDOWS)
endif()
