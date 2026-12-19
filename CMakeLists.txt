cmake_minimum_required(VERSION 3.20)
project(game2048 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(ANDROID)
    add_library(native_app_glue STATIC
        ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c
    )
    target_include_directories(native_app_glue PUBLIC
        ${ANDROID_NDK}/sources/android/native_app_glue
    )
    set_target_properties(native_app_glue PROPERTIES POSITION_INDEPENDENT_CODE ON)

    add_library(game2048 SHARED
        src/main.cpp
        src/platform/platform_android.cpp
        src/app/app.cpp
        src/app/input.cpp
        src/game/game.cpp
        src/render/renderer.cpp
        src/render/gl.cpp
    )
    target_include_directories(game2048 PRIVATE src third_party/stb)
    target_compile_definitions(game2048 PRIVATE GAME2048_GLES=1)
    target_link_libraries(game2048 PRIVATE
        native_app_glue
        android
        log
        EGL
        GLESv3
    )
    target_link_options(game2048 PRIVATE "-uANativeActivity_onCreate")
else()
    add_library(glad STATIC third_party/glad/src/gl.c)
    target_include_directories(glad PUBLIC third_party/glad/include)

    set(PLATFORM_SOURCES "")
    if(WIN32)
        set(PLATFORM_SOURCES src/platform/platform_win32.cpp)
    else()
        set(PLATFORM_SOURCES src/platform/platform_wayland.cpp)
        add_library(xdg_shell STATIC third_party/xdg-shell/xdg-shell-protocol.c)
        target_include_directories(xdg_shell PUBLIC third_party/xdg-shell)
        set_target_properties(xdg_shell PROPERTIES C_STANDARD 11)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(PKG_DEPS REQUIRED IMPORTED_TARGET
            wayland-client
            wayland-egl
            xkbcommon
            egl
        )
    endif()

    add_executable(game2048
        src/main.cpp
        src/app/app.cpp
        src/app/input.cpp
        src/game/game.cpp
        src/render/renderer.cpp
        src/render/gl.cpp
        ${PLATFORM_SOURCES}
    )
    target_include_directories(game2048 PRIVATE src third_party/stb third_party/xdg-shell)
    target_compile_definitions(game2048 PRIVATE
        GAME2048_SOURCE_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )

    if(WIN32)
        target_link_libraries(game2048 PRIVATE glad opengl32 gdi32 user32)
    else()
        target_link_libraries(game2048 PRIVATE
            glad
            xdg_shell
            PkgConfig::PKG_DEPS
            ${CMAKE_DL_LIBS}
        )
        target_compile_options(game2048 PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_custom_command(TARGET game2048 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets
            $<TARGET_FILE_DIR:game2048>/assets
    )

    enable_testing()
    add_executable(game2048_tests
        tests/game_test.cpp
        src/game/game.cpp
    )
    target_include_directories(game2048_tests PRIVATE src)
    if(NOT WIN32)
        target_compile_options(game2048_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME game2048_tests COMMAND game2048_tests)

    add_executable(game2048_input_tests
        tests/input_test.cpp
        src/app/input.cpp
    )
    target_include_directories(game2048_input_tests PRIVATE src)
    if(NOT WIN32)
        target_compile_options(game2048_input_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME game2048_input_tests COMMAND game2048_input_tests)
endif()
