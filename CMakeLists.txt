cmake_minimum_required(VERSION 3.25)
project(Godfield-vita LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")

# The rules, the texts and the network. No Vita headers in here: the PC builds and tests it too.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS src/game/*.cpp src/net/*.cpp)
add_library(core STATIC ${CORE_SOURCES})
target_include_directories(core PUBLIC src)
target_include_directories(core SYSTEM PUBLIC third_party)
target_compile_options(core PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
target_precompile_headers(core PRIVATE third_party/json.hpp <functional> <string> <vector>) # most of the time went there

if(VITA)
    include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
    add_compile_options(-Wno-psabi) # everything here comes from one compiler
    target_compile_options(core PRIVATE -Wno-psabi)
    set(TITLE_ID GODF00001) # four letters and five digits; never change it, or the app is installed twice
    set(APP_VERSION 01.00)

    # Not from pkg-config: its -pthread links that library twice.
    target_link_libraries(core PUBLIC curl ssl crypto z zstd)

    file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/main.cpp src/audio/*.cpp src/gfx/*.cpp src/platform/*.cpp src/ui/*.cpp)
    add_executable(godfield ${APP_SOURCES})
    target_include_directories(godfield SYSTEM PRIVATE "$ENV{VITASDK}/arm-vita-eabi/include/freetype2")
    target_compile_options(godfield PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    set(KERNEL_LIMIT "" CACHE STRING "Refuse more locks than this, as a real console does at about 2000. For tests in an emulator.")
    if(KERNEL_LIMIT)
        target_compile_definitions(godfield PRIVATE GODFIELD_KERNEL_LIMIT=${KERNEL_LIMIT})
    endif()
    target_link_libraries(godfield PRIVATE core vita2d freetype png jpeg z bz2 m
        -Wl,--wrap=inet_pton
        -Wl,--wrap=sceKernelCreateSema,--wrap=sceKernelDeleteSema,--wrap=sceKernelCreateMutex,--wrap=sceKernelDeleteMutex
        -Wl,--wrap=sceKernelCreateEventFlag,--wrap=sceKernelDeleteEventFlag
        -Wl,--whole-archive pthread -Wl,--no-whole-archive # its parts find each other only when all of it is there
        SceDisplay_stub SceGxm_stub SceCommonDialog_stub SceAppUtil_stub SceCtrl_stub SceTouch_stub SceAudio_stub ScePvf_stub ScePgf_stub
        SceNet_stub SceNetCtl_stub SceSysmodule_stub ScePower_stub SceAppMgr_stub SceAppMgr_stub SceLibKernel_stub)
    target_precompile_headers(godfield PRIVATE third_party/json.hpp <functional> <string> <vector>)
    vita_create_self(eboot.bin godfield)

    file(GLOB_RECURSE FILES RELATIVE ${CMAKE_SOURCE_DIR} CONFIGURE_DEPENDS assets/* sce_sys/*)
    if(NOT FILES MATCHES "assets/gfx/manifest.json")
        message(FATAL_ERROR "There are no assets yet. Run scripts/build.sh, which makes them.")
    endif()
    set(PACKED FILE ${CMAKE_SOURCE_DIR}/LICENSES.txt LICENSES.txt)
    foreach(FILE ${FILES})
        list(APPEND PACKED FILE ${CMAKE_SOURCE_DIR}/${FILE} ${FILE})
    endforeach()
    vita_create_vpk(godfield-vita.vpk ${TITLE_ID} eboot.bin VERSION ${APP_VERSION} NAME "God Field" ${PACKED})
else()
    find_package(Threads REQUIRED)
    find_package(CURL REQUIRED)
    find_package(OpenSSL REQUIRED)
    target_link_libraries(core PUBLIC CURL::libcurl OpenSSL::SSL OpenSSL::Crypto Threads::Threads)

    # The whole app, which draws into pictures and is played by commands. scripts/play.sh runs it.
    find_package(Freetype REQUIRED)
    find_library(JPEG jpeg REQUIRED)
    find_library(PNG png16 REQUIRED) # CMake's own search also wants the headers of zlib
    file(GLOB PC_SOURCES CONFIGURE_DEPENDS src/gfx/*.cpp src/ui/*.cpp src/host/*.cpp)
    list(FILTER PC_SOURCES EXCLUDE REGEX "src/host/main.cpp$")
    add_library(app STATIC ${PC_SOURCES})
    target_link_libraries(app PUBLIC core Freetype::Freetype ${PNG} ${JPEG})
    target_compile_options(app PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    target_precompile_headers(app PRIVATE third_party/json.hpp <functional> <string> <vector>)
    add_executable(godfield_pc src/host/main.cpp)
    target_link_libraries(godfield_pc PRIVATE app)

    foreach(TEST core replay play net recording)
        add_executable(test_${TEST} tests/test_${TEST}.cpp)
        target_link_libraries(test_${TEST} PRIVATE app)
        target_compile_options(test_${TEST} PRIVATE -UNDEBUG) # the tests are asserts
    endforeach()
    enable_testing()
    add_test(NAME core COMMAND test_core WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    add_test(NAME replay COMMAND test_replay tests/games/games.json WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    add_test(NAME recording COMMAND test_recording tests/games/games.json WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    add_test(NAME net COMMAND scripts/test-net.sh $<TARGET_FILE:test_net> WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
