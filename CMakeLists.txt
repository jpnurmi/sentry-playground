cmake_minimum_required(VERSION 3.16)

project(sentry-playground VERSION 1.2.3 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

find_package(Qt6 REQUIRED COMPONENTS Core CorePrivate Gui Widgets)

qt_add_executable(sentry-playground
    MANUAL_FINALIZATION
    main.cpp
    assets/assets.qrc
    include/crashplugininterface.h
    src/app.h
    src/app.cpp
    src/crashpane.h
    src/crashpane.cpp
    src/crashpane.ui
    src/daemonlog.h
    src/daemonlog.cpp
    src/debugfilesdialog.h
    src/debugfilesdialog.cpp
    src/eventcard.h
    src/eventcard.cpp
    src/feedbackdialog.h
    src/feedbackdialog.cpp
    src/initpane.h
    src/initpane.cpp
    src/initpane.ui
    src/logview.h
    src/logview.cpp
    src/mainwindow.h
    src/mainwindow.cpp
    src/mainwindow.ui
    src/options.h
    src/options.cpp
    src/runtimepane.h
    src/runtimepane.cpp
    src/runtimepane.ui
    src/playground.h
    src/playground.cpp
    src/style.h
    src/style.cpp
    src/tracing.h
    src/tracing.cpp
)

add_library(crashplugin MODULE
    plugins/crashplugin.cpp
    plugins/crashplugin.h
    include/crashplugininterface.h
)

target_link_libraries(crashplugin PRIVATE Qt6::Core)
target_include_directories(crashplugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
add_dependencies(sentry-playground crashplugin)

set_target_properties(crashplugin PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
)

target_link_libraries(sentry-playground PRIVATE Qt6::Gui Qt6::CorePrivate Qt6::Widgets)

target_include_directories(sentry-playground PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

set_target_properties(sentry-playground PROPERTIES
    WIN32_EXECUTABLE TRUE
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    option(SEPARATE_DEBUG_INFO "Create a separate Linux debug info file" OFF)

    if(SEPARATE_DEBUG_INFO)
        if(CMAKE_OBJCOPY)
            set(SENTRY_PLAYGROUND_OBJCOPY "${CMAKE_OBJCOPY}")
        else()
            find_program(SENTRY_PLAYGROUND_OBJCOPY NAMES objcopy llvm-objcopy)
        endif()
        if(NOT SENTRY_PLAYGROUND_OBJCOPY)
            message(FATAL_ERROR "SEPARATE_DEBUG_INFO requires objcopy or llvm-objcopy")
        endif()

        target_compile_options(sentry-playground PRIVATE -g)
        target_link_options(sentry-playground PRIVATE -Wl,--build-id=sha1)

        # Qt's qt_enable_separate_debug_info() uses --strip-debug, which keeps
        # .symtab in the main ELF. Use --strip-all so symbol lookup has to go
        # through the .gnu_debuglink companion.
        add_custom_command(TARGET sentry-playground POST_BUILD
            COMMAND "${SENTRY_PLAYGROUND_OBJCOPY}"
                --only-keep-debug
                "$<TARGET_FILE_NAME:sentry-playground>"
                "$<TARGET_FILE_NAME:sentry-playground>.debug"
            COMMAND "${SENTRY_PLAYGROUND_OBJCOPY}"
                --strip-all
                "$<TARGET_FILE_NAME:sentry-playground>"
            COMMAND "${SENTRY_PLAYGROUND_OBJCOPY}"
                --add-gnu-debuglink=$<TARGET_FILE_NAME:sentry-playground>.debug
                "$<TARGET_FILE_NAME:sentry-playground>"
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:sentry-playground>"
            VERBATIM
        )
    endif()
endif()

if(APPLE)
    option(GET_TASK_ALLOW "Sign with the get-task-allow entitlement" ON)

    if(GET_TASK_ALLOW)
        # Let the sentry-crash daemon read the crashed process memory via
        # task_for_pid. The linker signs ad hoc without entitlements.
        add_custom_command(TARGET sentry-playground POST_BUILD
            COMMAND codesign --force --sign -
                --entitlements "${CMAKE_CURRENT_SOURCE_DIR}/sentry-playground.entitlements"
                "$<TARGET_FILE:sentry-playground>"
            VERBATIM
        )
    endif()

    # Collect the DWARF that the linker leaves in the object files into a
    # .dSYM next to each binary for debug file uploads.
    foreach(target sentry-playground crashplugin)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND dsymutil "$<TARGET_FILE:${target}>"
            VERBATIM
        )
    endforeach()
endif()

if(WIN32)
    target_sources(sentry-playground PRIVATE assets/sentry-playground.rc)
endif()

include(GNUInstallDirs)
install(TARGETS sentry-playground crashplugin
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

qt_finalize_executable(sentry-playground)

#set(SENTRY_BACKEND inproc)
#set(SENTRY_BACKEND breakpad)
#set(SENTRY_BACKEND crashpad)
set(SENTRY_BACKEND native)
set(SENTRY_BUILD_SHARED_LIBS ON)
set(CRASHPAD_ENABLE_STACKTRACE ON CACHE BOOL "" FORCE)
add_subdirectory(../sentry-native ${CMAKE_BINARY_DIR}/sentry-native)
target_link_libraries(sentry-playground PRIVATE sentry)

target_compile_definitions(sentry-playground PRIVATE
    NOMINMAX
    CRASH_PLUGIN_FILENAME="$<TARGET_FILE_NAME:crashplugin>"
    SENTRY_BACKEND="${SENTRY_BACKEND}"
    SENTRY_RELEASE="${PROJECT_NAME}@${PROJECT_VERSION}"
)

if(MSVC)
    target_compile_options(sentry-playground PRIVATE /Oy-)
else()
    target_compile_options(sentry-playground PRIVATE -fno-omit-frame-pointer)
endif()

set(SENTRY_PLAYGROUND_CUDA "AUTO" CACHE STRING "Enable optional CUDA GPU crash tests (AUTO, ON, OFF)")
set_property(CACHE SENTRY_PLAYGROUND_CUDA PROPERTY STRINGS AUTO ON OFF)
string(TOUPPER "${SENTRY_PLAYGROUND_CUDA}" SENTRY_PLAYGROUND_CUDA_MODE)

if(NOT SENTRY_PLAYGROUND_CUDA_MODE STREQUAL "OFF")
    include(CheckLanguage)
    check_language(CUDA)
    if(CMAKE_CUDA_COMPILER)
        find_package(CUDAToolkit QUIET)
    endif()

    if(CMAKE_CUDA_COMPILER AND CUDAToolkit_FOUND)
        if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
            if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
                set(CMAKE_CUDA_ARCHITECTURES native)
            else()
                set(CMAKE_CUDA_ARCHITECTURES 75)
            endif()
        endif()

        enable_language(CUDA)

        add_library(cudacrash STATIC
            src/cudacrash.h
            src/cudacrash.cu
        )
        set_target_properties(cudacrash PROPERTIES
            CUDA_STANDARD 17
            CUDA_STANDARD_REQUIRED ON
            AUTOMOC OFF
            AUTOUIC OFF
            AUTORCC OFF
        )
        target_link_libraries(cudacrash PRIVATE CUDA::cudart)
        target_link_libraries(sentry-playground PRIVATE cudacrash)
        target_compile_definitions(sentry-playground PRIVATE HAVE_CUDA)
        message(STATUS "CUDA support enabled: ${CMAKE_CUDA_COMPILER} (architectures: ${CMAKE_CUDA_ARCHITECTURES})")
    elseif(SENTRY_PLAYGROUND_CUDA_MODE STREQUAL "ON")
        message(FATAL_ERROR "SENTRY_PLAYGROUND_CUDA=ON but CUDA compiler or toolkit was not found")
    else()
        message(STATUS "CUDA not found; building without CUDA GPU crash support")
    endif()
endif()
