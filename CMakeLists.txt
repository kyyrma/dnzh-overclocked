cmake_minimum_required(VERSION 3.20)
file(STRINGS VERSION version)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
project(Overclocked VERSION ${version} LANGUAGES C CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The native game requires a 64-bit target")
endif()
set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    set(SDL2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/SDL2-2.28.5/cmake")
endif()
find_package(SDL2 CONFIG REQUIRED)
add_compile_definitions(SDL_MAIN_HANDLED)

set(game DukeNukemZeroHour)
set(ultra ${game}/libs/libultra)
set(mus ${game}/libs/libmus)
file(GLOB_RECURSE simulation CONFIGURE_DEPENDS ${game}/src/*.c)
file(GLOB geometry CONFIGURE_DEPENDS ${ultra}/src/gu/*.c)
file(GLOB sound CONFIGURE_DEPENDS ${mus}/src/*.c ${ultra}/src/audio/*.c)
list(APPEND simulation ${geometry} ${sound})

file(GLOB_RECURSE native CONFIGURE_DEPENDS src/*.c src/*.cpp)
file(GLOB imgui CONFIGURE_DEPENDS libs/imgui/*.cpp libs/imgui/backends/*.cpp)
# GCC has no equivalent of the Clang section pragma. Collect just the
# saveable objects, then rename their writable sections before the final link.
if(CMAKE_C_COMPILER_ID STREQUAL "GNU" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(saved ${simulation})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${native})
    foreach(file IN LISTS native)
        file(STRINGS "${file}" marker REGEX "^#include \"snapshot_sections.h\"")
        if(marker)
            list(APPEND saved "${file}")
            list(REMOVE_ITEM native "${file}")
        endif()
    endforeach()
    add_library(state OBJECT ${saved})
    target_compile_options(state PRIVATE -fno-common -includelibc_prefix.h)
    target_link_libraries(state PRIVATE SDL2::SDL2)
    add_custom_command(OUTPUT state.o
        COMMAND ${CMAKE_LINKER} -r -o state.o $<TARGET_OBJECTS:state>
        COMMAND ${CMAKE_OBJCOPY} --rename-section .data=gdata --rename-section .data.rel=gdata
                --rename-section .data.rel.local=gdata --rename-section .bss=gbss state.o
        DEPENDS state $<TARGET_OBJECTS:state> COMMAND_EXPAND_LISTS VERBATIM)
    add_executable(Overclocked state.o ${native} ${imgui})
else()
    add_executable(Overclocked ${simulation} ${native} ${imgui})
endif()

# Demo files store action indices. Compiling this file fails if the action order changes.
add_library(demo_actions OBJECT tools/demo_actions.cpp)
add_dependencies(Overclocked demo_actions)

add_compile_definitions(_LANGUAGE_C F3DEX_GBI_2 _FINALROM
    AVOID_UB _OLD_AUDIO_LIBRARY OVERCLOCKED)
include_directories(src ${game}/include ${mus}/src ${mus}/include
    ${ultra}/include/2.0I libs/imgui
    $<$<COMPILE_LANGUAGE:C>:${CMAKE_CURRENT_SOURCE_DIR}/${ultra}/include/2.0I/PR>)
target_link_libraries(Overclocked PRIVATE SDL2::SDL2 ${CMAKE_DL_LIBS})

file(GLOB_RECURSE resources CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" data/*)
foreach(resource IN LISTS resources)
    if(CMAKE_CONFIGURATION_TYPES)
        foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
            configure_file("${resource}" "${config}/${resource}" COPYONLY)
        endforeach()
    elseif(NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
        configure_file("${resource}" "${resource}" COPYONLY)
    endif()
endforeach()

set(patch "${PROJECT_VERSION_PATCH}")
if(NOT patch)
    set(patch 0)
endif()
configure_file(src/oc_version.h.in oc_version.h @ONLY)
target_include_directories(Overclocked PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

set(OVERCLOCKED_SETUP_MEDIA "" CACHE PATH "Optional Setup artwork, icons and fonts")
if(OVERCLOCKED_SETUP_MEDIA)
    file(GLOB media CONFIGURE_DEPENDS "${OVERCLOCKED_SETUP_MEDIA}/*.png"
        "${OVERCLOCKED_SETUP_MEDIA}/*.ttf" "${OVERCLOCKED_SETUP_MEDIA}/*.webp")
    if(NOT media)
        message(FATAL_ERROR "No Setup media found at ${OVERCLOCKED_SETUP_MEDIA}")
    endif()
    add_custom_command(OUTPUT setup_media.inc
        COMMAND ${CMAKE_COMMAND} "-DMEDIA=${OVERCLOCKED_SETUP_MEDIA}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/setup_media.cmake"
        DEPENDS ${media} data/fonts/LiberationSans-Bold.ttf tools/setup_media.cmake VERBATIM)
    target_sources(Overclocked PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/setup_media.inc")
    target_compile_definitions(Overclocked PRIVATE OC_SETUP_MEDIA)
endif()
if(WIN32)
    set_target_properties(Overclocked PROPERTIES WIN32_EXECUTABLE ON)
    target_sources(Overclocked PRIVATE src/icon/overclocked.rc)
    if(MSVC)
        # Keep the CRT's main(argc, argv) startup with SDL_MAIN_HANDLED.
        target_link_options(Overclocked PRIVATE /ENTRY:mainCRTStartup)
    endif()
    target_link_libraries(Overclocked PRIVATE ole32 shell32 uuid)
endif()
if(MSVC)
    set_source_files_properties(src/setup/wizard.cpp PROPERTIES COMPILE_OPTIONS "/utf-8")
    target_include_directories(Overclocked PRIVATE libs)
    target_compile_definitions(Overclocked PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(Overclocked PRIVATE /wd4244 /Zi /FS /permissive-)
    target_link_options(Overclocked PRIVATE /FIXED /DYNAMICBASE:NO /DEBUG /PDBALTPATH:%_PDB% /OPT:REF /OPT:ICF /INCREMENTAL:NO /MAP)
    add_custom_command(TARGET Overclocked POST_BUILD COMMAND ${CMAKE_COMMAND} -E
        copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:Overclocked>)
    set(force /FI)
else()
    set(force -include)
    # libmus relocates pointer fields through uintptr_t lvalues before reading them back.
    set_property(SOURCE ${mus}/src/player.c APPEND PROPERTY COMPILE_OPTIONS -fno-strict-aliasing)
    target_compile_options(Overclocked PRIVATE $<$<COMPILE_LANGUAGE:C>:-includelibc_prefix.h>)
    set_property(SOURCE src/altfire_scope.c src/casings.c APPEND PROPERTY COMPILE_OPTIONS -ffp-contract=off)
    if(APPLE)
        target_compile_definitions(Overclocked PRIVATE _FORTIFY_SOURCE=0)
    endif()
endif()
set_property(SOURCE ${simulation} APPEND PROPERTY COMPILE_OPTIONS "${force}snapshot_sections.h")
set_property(SOURCE ${mus}/src/player.c APPEND PROPERTY COMPILE_OPTIONS "${force}audio/mus_unlocked.h")
