cmake_minimum_required(VERSION 3.22)
project(ShadowTowerAbyssPort C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KF4_ASAN "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(KF4_TSAN "Build with ThreadSanitizer" OFF)
option(KF4_FRAME_POINTERS "Keep frame pointers" ON)
option(KF4_LTO "Build with link-time optimization" OFF)
option(KF4_PARALLEL_GS "Build with paraLLEl-GS reference renderer" ON)
option(KF4_VULKAN_PRESENTER "Build with Vulkan swapchain presenter" ON)
option(KF4_TESTS "Build unit tests" ON)

if(KF4_TESTS)
    enable_testing()
endif()

# ---- Compiler flags -----------------------------------------------------------------------------
set(STA_SAN_FLAGS "")
if(KF4_ASAN)
    list(APPEND STA_SAN_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)
elseif(KF4_TSAN)
    list(APPEND STA_SAN_FLAGS -fsanitize=thread -fno-omit-frame-pointer)
endif()

set(STA_OPT_FLAGS "")
if(KF4_FRAME_POINTERS)
    list(APPEND STA_OPT_FLAGS -fno-omit-frame-pointer)
endif()
if(KF4_LTO)
    list(APPEND STA_OPT_FLAGS -flto)
endif()

set(STA_EE_FLOAT_FLAGS)
if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
    set(STA_EE_FLOAT_FLAGS -fdenormal-fp-math=preserve-sign,preserve-sign)
endif()

set(STA_GAME_FLAGS
    -fno-strict-aliasing
    -fwrapv
    -ffp-contract=off
    -fno-fast-math
    -fno-math-errno
    -fsigned-char
    -fno-common
    -fgnu89-inline
    -fno-delete-null-pointer-checks
    -fno-stack-protector
    -Wno-unused-parameter
    -Wno-sign-compare
    -Wno-missing-field-initializers
    -Wno-unused-function
    -Wno-deprecated-non-prototype
    ${STA_EE_FLOAT_FLAGS}
    ${STA_SAN_FLAGS}
    ${STA_OPT_FLAGS}
)
if(WIN32)
    list(APPEND STA_GAME_FLAGS -mno-ms-bitfields)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-femulated-tls>)
endif()

set(STA_PORT_FLAGS
    -Wall
    -Wextra
    -Wno-unused-parameter
    ${STA_SAN_FLAGS}
    ${STA_OPT_FLAGS}
)

# ---- Dependencies -------------------------------------------------------------------------------
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
if(WIN32 AND NOT SDL2_DIR)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../toolchain/shared/sdl2/x86_64-w64-mingw32")
        list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../toolchain/shared/sdl2/x86_64-w64-mingw32")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../toolchain/pc/sdl2/x86_64-w64-mingw32")
        list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../toolchain/pc/sdl2/x86_64-w64-mingw32")
    endif()
endif()
find_package(SDL2 REQUIRED)
if(WIN32)
    add_link_options(-pthread)
endif()

# cJSON
add_library(cjson STATIC third_party/cjson/cJSON.c)
target_include_directories(cjson PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cjson)

# libchdr (native CHD disc image decoding)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(INSTALL_STATIC_LIBS OFF CACHE BOOL "" FORCE)
set(WITH_SYSTEM_ZLIB OFF CACHE BOOL "" FORCE)
set(WITH_SYSTEM_ZSTD OFF CACHE BOOL "" FORCE)
set(CHDR_WANT_TESTS OFF CACHE BOOL "" FORCE)
set(CHDR_WANT_RAW_DATA_SECTOR ON CACHE BOOL "" FORCE)
set(CHDR_WANT_SUBCODE ON CACHE BOOL "" FORCE)
set(CHDR_VERIFY_BLOCK_CRC ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/libchdr EXCLUDE_FROM_ALL)

# ico-audio (SPU2 / ADPCM)
add_subdirectory(third_party/ico-audio)

# Granite checkout patches & parallel-gs
if(KF4_PARALLEL_GS OR KF4_VULKAN_PRESENTER)
    set(GRANITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/parallel-gs/Granite")
    include(cmake/granite_depth_bounds.cmake)
    include(cmake/granite_dynamic_state.cmake)
    include(cmake/granite_pipeline_warm.cmake)
    include(cmake/granite_descriptor_reuse.cmake)
    include(cmake/granite_msaa.cmake)
    include(cmake/granite_try_frame_context.cmake)
    include(cmake/granite_layout_sync.cmake)

    kf4_granite_depth_bounds("${GRANITE_DIR}")
    kf4_granite_dynamic_state("${GRANITE_DIR}")
    kf4_granite_pipeline_warm("${GRANITE_DIR}")
    kf4_granite_pipeline_cache_locks("${GRANITE_DIR}")
    kf4_granite_descriptor_reuse("${GRANITE_DIR}")
    kf4_granite_msaa("${GRANITE_DIR}")
    kf4_granite_try_frame_context("${GRANITE_DIR}")
    kf4_granite_layout_sync("${GRANITE_DIR}")

    set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
    add_subdirectory(third_party/parallel-gs EXCLUDE_FROM_ALL)
endif()

# Dear ImGui
add_library(imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_sdl2.cpp
    third_party/imgui/backends/imgui_impl_sdlrenderer2.cpp
    third_party/imgui/backends/imgui_impl_vulkan.cpp
)
target_include_directories(imgui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
target_compile_definitions(imgui PUBLIC IMGUI_IMPL_VULKAN_NO_PROTOTYPES VK_NO_PROTOTYPES)
target_link_libraries(imgui PUBLIC SDL2::SDL2 granite-vulkan)

set(GOLEM_OVERLAY_BUILD_IMGUI OFF CACHE BOOL "" FORCE)
set(GOLEM_OVERLAY_BUILD_PREVIEW OFF CACHE BOOL "" FORCE)
set(GOLEM_IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui" CACHE PATH "" FORCE)
set(GOLEM_SDL2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../toolchain/shared/sdl2/x86_64-w64-mingw32" CACHE PATH "" FORCE)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../toolchain/bundled/golem-overlay" "${CMAKE_CURRENT_BINARY_DIR}/golem_overlay")

# ---- Renderer & GS Stack ------------------------------------------------------------------------
add_library(sta_part_moves STATIC port/render/part_moves.cpp)
target_include_directories(sta_part_moves PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${CMAKE_CURRENT_SOURCE_DIR}/port/render
)
target_compile_options(sta_part_moves PRIVATE ${STA_PORT_FLAGS})

add_library(sta_render STATIC
    port/render/pass_draw.cpp
    port/render/render.cpp
    port/render/ripple.cpp
    port/render/vu1_record.cpp
)
target_include_directories(sta_render PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/shared
    ${CMAKE_CURRENT_SOURCE_DIR}/port/render
)
target_link_libraries(sta_render PUBLIC sta_part_moves)
target_compile_options(sta_render PRIVATE ${STA_PORT_FLAGS})

add_library(sta_gsn_vram STATIC port/gs/shared/gsn_vram.c)
target_include_directories(sta_gsn_vram PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/shared
)
target_compile_options(sta_gsn_vram PRIVATE ${STA_PORT_FLAGS})

set(PCR_SEED_CPP "${CMAKE_CURRENT_BINARY_DIR}/pcr_pipeline_seed.cpp")
add_custom_command(
    OUTPUT "${PCR_SEED_CPP}"
    COMMAND ${CMAKE_COMMAND}
        "-DSEED=${CMAKE_CURRENT_SOURCE_DIR}/port/gs/pc/pipeline_seed.bin"
        "-DOUT=${PCR_SEED_CPP}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/pipeline_seed.cmake"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/port/gs/pc/pipeline_seed.bin"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/pipeline_seed.cmake"
)

add_library(sta_pc STATIC
    port/gs/pc/pcr.cpp
    port/gs/pc/pcr_between.cpp
    port/gs/pc/pcr_canvas.cpp
    port/gs/pc/pcr_census.cpp
    port/gs/pc/pcr_gif.cpp
    port/gs/pc/pcr_gpu_time.cpp
    port/gs/pc/pcr_hang_watch.cpp
    port/gs/pc/pcr_native.cpp
    port/gs/pc/pcr_pipelines.cpp
    port/gs/pc/pcr_plane_pass.cpp
    port/gs/pc/pcr_rt.cpp
    port/gs/pc/pcr_textures.cpp
    "${PCR_SEED_CPP}"
)
target_include_directories(sta_pc PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/shared
    ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/pc
    ${CMAKE_CURRENT_SOURCE_DIR}/port/render
)
target_link_libraries(sta_pc PUBLIC granite-vulkan sta_render sta_gsn_vram Threads::Threads)
target_compile_options(sta_pc PRIVATE ${STA_PORT_FLAGS})

add_library(sta_gs STATIC port/gs/gs_parallel.cpp)
target_include_directories(sta_gs PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${CMAKE_CURRENT_SOURCE_DIR}/port/platform
    ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/pc
)
target_link_libraries(sta_gs PUBLIC sta_pc)
if(KF4_PARALLEL_GS)
    target_link_libraries(sta_gs PUBLIC parallel-gs)
    target_compile_definitions(sta_gs PUBLIC KF4_HAVE_PARALLEL_GS=1)
endif()
target_compile_options(sta_gs PRIVATE ${STA_PORT_FLAGS})

# ---- PS2 Newlib libm ----------------------------------------------------------------------------
file(GLOB PS2_LIBM_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm/common/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm/math/*.c"
)
list(REMOVE_ITEM PS2_LIBM_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm/math/ef_sqrt.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm/math/wf_sqrt.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm/math/w_sqrt.c"
)
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm/math/sf_atan.c"
    PROPERTIES COMPILE_DEFINITIONS "atanf=ps2_atanf_newlib"
)
add_library(ps2_libm STATIC ${PS2_LIBM_SOURCES})
target_include_directories(ps2_libm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm
    ${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/newlib_libm/libc
)
target_compile_options(ps2_libm PRIVATE
    -include "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/libm_ps2_names.h"
    -fno-math-errno
    -ffp-contract=off
    -ffloat-store
    ${STA_EE_FLOAT_FLAGS}
    -w
)

# ---- Build revision header ----------------------------------------------------------------------
execute_process(
    COMMAND ${CMAKE_COMMAND}
        "-DSRC=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/build_rev.h"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_rev.cmake"
)
add_custom_target(sta_build_rev
    COMMAND ${CMAKE_COMMAND}
        "-DSRC=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/build_rev.h"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_rev.cmake"
    COMMENT "Checking build_rev.h"
)

# ---- Port runtime library (sta_port) ------------------------------------------------------------
file(GLOB PORT_PLATFORM_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/platform/*.c")
list(REMOVE_ITEM PORT_PLATFORM_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/port/platform/state_begin.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/platform/state_end.c"
)
file(GLOB PORT_AUDIO_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/audio/*.c")
file(GLOB PORT_DEBUG_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/debug/*.c")
file(GLOB PORT_MATH_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/math/*.c")
file(GLOB PORT_OVERLAY_C_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/overlay/*.c")
file(GLOB PORT_SDK_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/sdk/*.c")

add_library(sta_port STATIC
    ${PORT_PLATFORM_SOURCES}
    port/platform/present_vk.cpp
    ${PORT_AUDIO_SOURCES}
    ${PORT_DEBUG_SOURCES}
    ${PORT_MATH_SOURCES}
    ${PORT_OVERLAY_C_SOURCES}
    port/overlay/overlay.cpp
    port/overlay/profiler.cpp
    port/overlay/profile_run_view.cpp
    ${PORT_SDK_SOURCES}
)
add_dependencies(sta_port sta_build_rev)
target_include_directories(sta_port PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${CMAKE_CURRENT_SOURCE_DIR}/port/platform
    ${CMAKE_CURRENT_SOURCE_DIR}/port/audio
    ${CMAKE_CURRENT_SOURCE_DIR}/port/overlay
    ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/shared
    ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/pc
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libchdr/include
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_compile_definitions(sta_port PUBLIC
    KF4_HAVE_SDL=1
    PORT_GAME_SLUG="shadow-tower-abyss"
)
if(KF4_VULKAN_PRESENTER)
    target_compile_definitions(sta_port PUBLIC KF4_HAVE_VULKAN_PRESENTER=1)
endif()
if(KF4_PARALLEL_GS)
    target_compile_definitions(sta_port PUBLIC KF4_HAVE_PARALLEL_GS=1)
endif()
target_compile_options(sta_port PRIVATE ${STA_PORT_FLAGS})
set_source_files_properties(
    port/platform/vu1.c
    PROPERTIES COMPILE_OPTIONS "-frounding-math;-ffp-contract=off"
)
set_source_files_properties(
    port/math/libvu0.c
    port/sdk/libm_ps2.c
    PROPERTIES COMPILE_OPTIONS "${STA_EE_FLOAT_FLAGS};-ffp-contract=off;-fno-math-errno"
)
target_link_libraries(sta_port PUBLIC
    sta_gs
    sta_pc
    sta_render
    sta_gsn_vram
    chdr-static
    ico_audio
    imgui
    golem_overlay
    cjson
    ps2_libm
    SDL2::SDL2
    Threads::Threads
)
if(WIN32)
    target_link_libraries(sta_port PUBLIC winmm ws2_32 dwmapi ole32 shell32 uuid)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(sta_port PUBLIC m dl)
endif()

# ---- Shadow Tower Abyss PC executable (recomp bridge) -------------------------------------------
set(STA_RECOMP_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../semantic/Shadow Tower Abyss/recomp/src"
    CACHE PATH "Path to out-of-tree PS2Recomp C++ sources")

if(NOT EXISTS "${STA_RECOMP_SRC_DIR}/register_functions.cpp")
    message(FATAL_ERROR "Missing PS2Recomp sources at ${STA_RECOMP_SRC_DIR}")
endif()

set(STA_RECOMP_UNITY_DIR "${CMAKE_CURRENT_BINARY_DIR}/recomp_unity")
set(STA_RECOMP_SHARDS "")
foreach(_shard_idx RANGE 0 31)
    if(_shard_idx LESS 10)
        set(_shard_num "0${_shard_idx}")
    else()
        set(_shard_num "${_shard_idx}")
    endif()
    list(APPEND STA_RECOMP_SHARDS "${STA_RECOMP_UNITY_DIR}/recomp_unity_${_shard_num}.cpp")
endforeach()

find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(STA_SYMBOLS_TXT "${CMAKE_CURRENT_SOURCE_DIR}/../../semantic/Shadow Tower Abyss/decomp/config/symbol_addrs.txt")
set(STA_RECOMP_PATCHED_DIR "${CMAKE_CURRENT_BINARY_DIR}/recomp_patched")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_recomp_unity.py")
if(EXISTS "${STA_SYMBOLS_TXT}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${STA_SYMBOLS_TXT}")
endif()
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_recomp_unity.py"
        --src "${STA_RECOMP_SRC_DIR}" --out "${STA_RECOMP_UNITY_DIR}" --shards 32
        --symbols "${STA_SYMBOLS_TXT}" --patched-out "${STA_RECOMP_PATCHED_DIR}"
    RESULT_VARIABLE _sta_unity_result
)
if(NOT _sta_unity_result EQUAL 0)
    message(FATAL_ERROR "gen_recomp_unity.py failed with exit code ${_sta_unity_result}")
endif()

add_library(sta_recomp STATIC ${STA_RECOMP_SHARDS})
target_compile_features(sta_recomp PRIVATE cxx_std_20)
target_include_directories(sta_recomp PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/game/recomp_bridge
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${STA_RECOMP_SRC_DIR}
)
target_compile_options(sta_recomp PRIVATE
    -O2 -msse4.1 -mssse3 -fno-strict-aliasing -fwrapv
    -ffp-contract=off -fno-fast-math -Wno-everything ${STA_EE_FLOAT_FLAGS}
)

add_library(sta_recomp_bridge STATIC
    game/recomp_bridge/bridge_runtime.cpp
    game/recomp_bridge/bridge_syscalls.cpp
    game/recomp_bridge/bridge_stubs.cpp
    game/recomp_bridge/sta_port_hooks.cpp
    game/recomp_bridge/sta_menu_mouse.cpp
)
target_compile_features(sta_recomp_bridge PRIVATE cxx_std_20)
target_include_directories(sta_recomp_bridge PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/game/recomp_bridge
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${STA_RECOMP_SRC_DIR}
)
target_compile_options(sta_recomp_bridge PRIVATE
    -O2 -msse4.1 -mssse3 -Wall -Wextra -Wno-unused-parameter ${STA_EE_FLOAT_FLAGS}
)

add_executable(ShadowTowerAbyssPort
    port/platform/state_begin.c
    game/recomp_bridge/sta_recomp_main.cpp
    ${STA_RECOMP_SRC_DIR}/register_functions.cpp
    ${STA_RECOMP_UNITY_DIR}/register_extra_functions.cpp
    port/platform/state_end.c
)
target_compile_features(ShadowTowerAbyssPort PRIVATE cxx_std_20)
target_include_directories(ShadowTowerAbyssPort PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/game/recomp_bridge
    ${CMAKE_CURRENT_SOURCE_DIR}/port/include
    ${STA_RECOMP_SRC_DIR}
)
target_compile_options(ShadowTowerAbyssPort PRIVATE
    $<$<COMPILE_LANGUAGE:C>:${STA_GAME_FLAGS}>
    $<$<COMPILE_LANGUAGE:CXX>:-O2;-msse4.1;-mssse3;-Wno-unused-parameter>
)
target_link_libraries(ShadowTowerAbyssPort PRIVATE
    sta_recomp
    sta_recomp_bridge
    sta_port
    ps2_libm
    ico_audio
    SDL2::SDL2
)

if(WIN32)
    target_link_options(ShadowTowerAbyssPort PRIVATE -Wl,--disable-dynamicbase)
else()
    target_link_options(ShadowTowerAbyssPort PRIVATE -no-pie)
endif()
if(STA_SAN_FLAGS)
    target_link_options(ShadowTowerAbyssPort PRIVATE ${STA_SAN_FLAGS})
endif()
if(KF4_LTO)
    target_link_options(ShadowTowerAbyssPort PRIVATE -flto)
endif()

if(WIN32)
    get_filename_component(STA_COMPILER_BIN ${CMAKE_C_COMPILER} DIRECTORY)
    set(STA_RUNTIME_DLLS)
    foreach(dll libc++.dll libunwind.dll libwinpthread-1.dll libstdc++-6.dll libgcc_s_seh-1.dll)
        find_file(STA_DLL_${dll} ${dll} PATHS ${STA_COMPILER_BIN} ${STA_COMPILER_BIN}/../x86_64-w64-mingw32/bin
            NO_DEFAULT_PATH)
        if(STA_DLL_${dll})
            list(APPEND STA_RUNTIME_DLLS ${STA_DLL_${dll}})
        endif()
    endforeach()
    add_custom_command(TARGET ShadowTowerAbyssPort POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/out"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL2::SDL2>
            ${STA_RUNTIME_DLLS}
            $<TARGET_FILE_DIR:ShadowTowerAbyssPort>
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:ShadowTowerAbyssPort>
            $<TARGET_FILE:SDL2::SDL2>
            ${STA_RUNTIME_DLLS}
            "${CMAKE_CURRENT_SOURCE_DIR}/out"
        COMMAND_EXPAND_LISTS
    )
endif()

# ---- Unit Tests ---------------------------------------------------------------------------------
if(KF4_TESTS)
    function(sta_add_test name)
        add_executable(${name} ${ARGN})
        target_include_directories(${name} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/port/include
            ${CMAKE_CURRENT_SOURCE_DIR}/port/platform
            ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/shared
            ${CMAKE_CURRENT_SOURCE_DIR}/port/gs/pc
            ${CMAKE_CURRENT_SOURCE_DIR}/port/render
        )
        target_compile_options(${name} PRIVATE ${STA_PORT_FLAGS})
        if(UNIX AND NOT APPLE)
            target_link_libraries(${name} PRIVATE m)
        endif()
        add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endfunction()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/bug_media_test.c")
        sta_add_test(bug_media_test tests/bug_media_test.c port/debug/bug_media.c)
    endif()
    sta_add_test(adaptive_sync_test tests/adaptive_sync_test.c port/platform/adaptive_sync.c)
    sta_add_test(gsn_vram_test tests/gsn_vram_test.c)
    target_link_libraries(gsn_vram_test PRIVATE sta_gs)
    set_tests_properties(gsn_vram_test PROPERTIES SKIP_RETURN_CODE 77)

    sta_add_test(int_divide_test tests/int_divide_test.c port/platform/int_divide.c)
    target_compile_options(int_divide_test PRIVATE ${STA_GAME_FLAGS})
    set_target_properties(int_divide_test PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)

    sta_add_test(libm_test tests/libm_test.c port/sdk/libm_ps2.c)
    target_compile_options(libm_test PRIVATE ${STA_EE_FLOAT_FLAGS} -frounding-math -ffp-contract=off)
    target_link_libraries(libm_test PRIVATE ps2_libm)

    sta_add_test(part_moves_test tests/part_moves_test.cpp)
    target_link_libraries(part_moves_test PRIVATE sta_part_moves)

    sta_add_test(pass_draw_test tests/pass_draw_test.cpp port/render/pass_draw.cpp port/gs/pc/pcr_gif.cpp)
    target_link_libraries(pass_draw_test PRIVATE sta_part_moves sta_gsn_vram granite-vulkan Threads::Threads)

    sta_add_test(pcr_blend_test tests/pcr_blend_test.cpp)
    target_link_libraries(pcr_blend_test PRIVATE granite-vulkan)
    sta_add_test(pcr_copy_pool_test tests/pcr_copy_pool_test.cpp)
    sta_add_test(pcr_dead_writes_test tests/pcr_dead_writes_test.cpp)
    sta_add_test(pcr_frame_walk_test tests/pcr_frame_walk_test.cpp)
    sta_add_test(pcr_gif_test tests/pcr_gif_test.cpp)
    target_link_libraries(pcr_gif_test PRIVATE sta_pc)

    sta_add_test(pcr_hang_watch_test tests/pcr_hang_watch_test.cpp port/gs/pc/pcr_hang_watch.cpp)
    target_link_libraries(pcr_hang_watch_test PRIVATE Threads::Threads)
    add_test(NAME pcr_hang_watch COMMAND pcr_hang_watch_test hang $<TARGET_FILE:pcr_hang_watch_test>
        ${CMAKE_CURRENT_BINARY_DIR}/pcr_hang_watch_out)

    sta_add_test(pcr_late_test tests/pcr_late_test.cpp)
    sta_add_test(pcr_spares_test tests/pcr_spares_test.cpp)
    target_link_libraries(pcr_spares_test PRIVATE granite-vulkan Threads::Threads)

    sta_add_test(pcr_textures_test tests/pcr_textures_test.cpp)
    target_link_libraries(pcr_textures_test PRIVATE sta_pc)

    sta_add_test(plane_z_test tests/plane_z_test.cpp)
    sta_add_test(profile_test tests/profile_test.c port/platform/profile.c)
    sta_add_test(refresh_clock_test tests/refresh_clock_test.c port/platform/refresh_clock.c)

    sta_add_test(ripple_test tests/ripple_test.cpp port/render/ripple.cpp)
    target_compile_options(ripple_test PRIVATE -frounding-math -ffp-contract=off)
    target_link_libraries(ripple_test PRIVATE sta_part_moves)

    sta_add_test(sampler_test tests/sampler_test.c port/platform/sample_table.c port/platform/elf_symbols.c port/platform/sampler.c)
    if(WIN32)
        target_link_libraries(sampler_test PRIVATE psapi)
    elseif(UNIX AND NOT APPLE)
        target_link_libraries(sampler_test PRIVATE dl)
    endif()

    sta_add_test(vu1_record_test tests/vu1_record_test.cpp
        port/render/vu1_record.cpp
        port/platform/vu1.c
        port/platform/vu1_hle.c
        port/platform/vu1_hle_280.c
        port/platform/vu1_hle_5a0.c
        port/platform/vu1_hle_700.c
        port/math/libvu0.c
    )
    target_compile_options(vu1_record_test PRIVATE -frounding-math -ffp-contract=off)
    target_link_libraries(vu1_record_test PRIVATE sta_part_moves)

    sta_add_test(vu1_test tests/vu1_test.c
        port/platform/vu1.c
        port/platform/vu1_hle.c
        port/platform/vu1_hle_280.c
        port/platform/vu1_hle_5a0.c
        port/platform/vu1_hle_700.c
        port/math/libvu0.c
    )
    target_compile_options(vu1_test PRIVATE -frounding-math -ffp-contract=off)
endif()
