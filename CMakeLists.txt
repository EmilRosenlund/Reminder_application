cmake_minimum_required(VERSION 3.20)
project(PersistentReminder LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(PersistentReminder WIN32
    src/main.cpp
    src/app.cpp
    src/core.cpp
    src/json.cpp
    src/store.cpp
    src/urgency.cpp
    src/eml.cpp
    src/ui.cpp
    src/layered.cpp
    src/drop.cpp
    src/edge_tab.cpp
    src/dashboard.cpp
    src/deadline_picker.cpp
    src/popups.cpp
)

target_include_directories(PersistentReminder PRIVATE src)

target_compile_definitions(PersistentReminder PRIVATE
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00
)

target_link_libraries(PersistentReminder PRIVATE
    d2d1 dwrite
    user32 gdi32 ole32 oleaut32
    shell32 shlwapi dwmapi wtsapi32
    advapi32 uxtheme
)

if (MSVC)
    target_compile_options(PersistentReminder PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_link_options(PersistentReminder PRIVATE
        /MANIFEST:EMBED
        /MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/res/app.manifest
    )
    # Static CRT so the output is a genuinely dependency-free single exe.
    set_property(TARGET PersistentReminder PROPERTY MSVC_RUNTIME_LIBRARY
        "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
