cmake_minimum_required(VERSION 3.21)
project(Panopticon LANGUAGES CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_source_config.cmake")

include(CTest)

# Panopticon -- CUSTOS // THE STEWARD
# System monitor: CPU / RAM / GPU / NETWORK / STORAGE cards, 1Hz live refresh.
# Pure Win32 metrics (no WMI) -- nvidia-smi is the only optional external.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(PANOPTICON_STATIC "Build with static Qt6" OFF)

if(PANOPTICON_STATIC)
    armistice_select_qt(TRUE)
else()
    armistice_select_qt(FALSE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
armistice_capture_qt_prefix()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../CORE ${CMAKE_BINARY_DIR}/armistice_core)

set(PANOPTICON_SOURCES
    src/main.cpp
    src/panopticon_window.cpp
    src/panopticon_launcher.cpp
    src/gpu_probe_controller.cpp
    src/gpu_probe_controller.h
    src/network_rate_tracker.cpp
    src/network_rate_tracker.h
    src/sys_metrics_win.cpp
)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_app_icon.cmake)
armistice_app_icon(panopticon PANOPTICON_RC)
add_executable(panopticon WIN32 ${PANOPTICON_SOURCES} ${PANOPTICON_RC})
qt_add_resources(panopticon panopticon_icon
    PREFIX "/panopticon"
    BASE "${ARMISTICE_ICO_DIR}"
    FILES "${ARMISTICE_ICO_DIR}/panopticon.ico"
)

target_include_directories(panopticon PRIVATE
    src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/include
)

target_compile_definitions(panopticon PRIVATE _CRT_SECURE_NO_WARNINGS)

if(PANOPTICON_STATIC)
    target_compile_definitions(panopticon PRIVATE QT_STATICPLUGIN)
    set_property(TARGET panopticon PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    set_property(TARGET armistice_core PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")

    set(QTS "${ARMISTICE_QT_ROOT}")
    target_link_options(panopticon PRIVATE
        /WHOLEARCHIVE:${QTS}/plugins/platforms/qwindows.lib
        /WHOLEARCHIVE:${QTS}/plugins/styles/qmodernwindowsstyle.lib
    )
    target_link_libraries(panopticon PRIVATE
        armistice_core
        ${QTS}/plugins/platforms/qwindows.lib
        ${QTS}/plugins/styles/qmodernwindowsstyle.lib
        ${QTS}/lib/Qt6BundledFreetype.lib
        ${QTS}/lib/Qt6BundledHarfbuzz.lib
        ${QTS}/lib/Qt6BundledLibpng.lib
        ${QTS}/lib/Qt6BundledZLIB.lib
        ${QTS}/lib/Qt6BundledPcre2.lib
        # sys_metrics_win.cpp deps
        powrprof iphlpapi ntdll
        # Qt transitive
        winspool uxtheme imm32 winmm d3d11 dxgi dxguid dwrite dwmapi
    )
else()
    target_link_libraries(panopticon PRIVATE
        armistice_core
        Qt6::Core Qt6::Gui Qt6::Widgets
        powrprof iphlpapi ntdll
        dwmapi)
endif()

target_compile_options(panopticon PRIVATE
    /Zc:__cplusplus /permissive- /W3 /utf-8 /O2 /fp:fast)

# Windows subsystem (no console window)
set_target_properties(panopticon PROPERTIES WIN32_EXECUTABLE TRUE)

if(BUILD_TESTING)
    add_executable(panopticon_network_counter_tests
        tests/network_rate_tracker_test.cpp
        src/network_rate_tracker.cpp
        src/network_rate_tracker.h
    )
    target_include_directories(panopticon_network_counter_tests PRIVATE src)
    target_link_libraries(panopticon_network_counter_tests PRIVATE Qt6::Core)
    target_compile_definitions(panopticon_network_counter_tests PRIVATE NOMINMAX)
    target_compile_options(panopticon_network_counter_tests PRIVATE
        /Zc:__cplusplus /permissive- /W4 /WX /utf-8)
    if(PANOPTICON_STATIC)
        set_property(TARGET panopticon_network_counter_tests PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded")
    endif()
    add_test(NAME panopticon_network_counter_width
             COMMAND panopticon_network_counter_tests)
    set_tests_properties(panopticon_network_counter_width PROPERTIES
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${ARMISTICE_QT_ROOT}/bin")

    add_executable(panopticon_gpu_probe_fake
        tests/gpu_probe_fake.cpp)
    target_compile_options(panopticon_gpu_probe_fake PRIVATE
        /Zc:__cplusplus /permissive- /W4 /WX /utf-8)

    add_executable(panopticon_gpu_probe_tests
        tests/gpu_probe_controller_test.cpp
        src/gpu_probe_controller.cpp
        src/gpu_probe_controller.h
    )
    target_include_directories(panopticon_gpu_probe_tests PRIVATE src)
    target_link_libraries(panopticon_gpu_probe_tests PRIVATE Qt6::Core)
    target_compile_definitions(panopticon_gpu_probe_tests PRIVATE NOMINMAX)
    target_compile_options(panopticon_gpu_probe_tests PRIVATE
        /Zc:__cplusplus /permissive- /W4 /WX /utf-8)
    add_dependencies(panopticon_gpu_probe_tests panopticon_gpu_probe_fake)
    if(PANOPTICON_STATIC)
        set_property(TARGET panopticon_gpu_probe_tests PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded")
    endif()
    add_test(NAME panopticon_gpu_probe_lifecycle
             COMMAND panopticon_gpu_probe_tests
                     $<TARGET_FILE:panopticon_gpu_probe_fake>)
    set_tests_properties(panopticon_gpu_probe_lifecycle PROPERTIES
        TIMEOUT 15
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${ARMISTICE_QT_ROOT}/bin")
endif()
