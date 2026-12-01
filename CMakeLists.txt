cmake_minimum_required(VERSION 3.27)

# This file has two jobs:
# 1. Normal configuration (cmake -S ... -B ...) skips this block and continues
#    below to define the build commands. It does not write version.txt yet.
# 2. Web builds and deployment staging recursively run a second CMake command:
#      cmake -DGAMEOFF_VERSION_OUTPUT=<path>/version.txt -P CMakeLists.txt
#    -D supplies the output path. -P sets CMAKE_SCRIPT_MODE_FILE and runs this
#    block, which writes a new eight-character random version and then returns.
#    Returning prevents this second command from configuring the project again.
# The HTML reads version.txt and adds its value to download URLs. A new version
# means new URLs, so the browser does not reuse files cached under an old version.
if(CMAKE_SCRIPT_MODE_FILE)
    if(NOT DEFINED GAMEOFF_VERSION_OUTPUT)
        message(FATAL_ERROR "GAMEOFF_VERSION_OUTPUT is required")
    endif()
    string(RANDOM LENGTH 8 ALPHABET 0123456789abcdef GAMEOFF_VERSION)
    file(WRITE "${GAMEOFF_VERSION_OUTPUT}" "${GAMEOFF_VERSION}\n")
    return()
endif()

project(gameoff2026 LANGUAGES C CXX)

set(CMAKE_CONFIGURATION_TYPES "Debug;Release" CACHE STRING "Build configurations" FORCE)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/SDL/CMakeLists.txt")
    message(FATAL_ERROR "SDL is missing. Run: git submodule update --init --recursive")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/SDL_mixer/CMakeLists.txt")
    message(FATAL_ERROR "SDL_mixer is missing. Run: git submodule update --init --recursive")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/SDL_ttf/external/freetype/CMakeLists.txt")
    message(FATAL_ERROR "SDL_ttf or its FreeType dependency is missing. Run: git submodule update --init --recursive")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/stb/stb_image.h")
    message(FATAL_ERROR "stb is missing. Run: git submodule update --init --recursive")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/jsmn/jsmn.h")
    message(FATAL_ERROR "jsmn is missing. Run: git submodule update --init --recursive")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/glm/CMakeLists.txt")
    message(FATAL_ERROR "GLM is missing. Run: git submodule update --init --recursive")
endif()

set(SDL_SHARED OFF CACHE BOOL "Build shared SDL" FORCE)
set(SDL_STATIC ON CACHE BOOL "Build static SDL" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "Build SDL test library" FORCE)
set(SDL_TESTS OFF CACHE BOOL "Build SDL tests" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "Build SDL examples" FORCE)
if(EMSCRIPTEN)
    set(SDL_PTHREADS OFF CACHE BOOL "Use threads in SDL" FORCE)
endif()
add_subdirectory(thirdparty/SDL EXCLUDE_FROM_ALL SYSTEM)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libraries" FORCE)

# Use the same bundled audio decoders on native and browser builds.
set(SDLMIXER_DEPS_SHARED OFF CACHE BOOL "Load codec dependencies dynamically" FORCE)
set(SDLMIXER_VENDORED ON CACHE BOOL "Use vendored codec dependencies" FORCE)
set(SDLMIXER_STRICT ON CACHE BOOL "Require enabled codec dependencies" FORCE)
set(SDLMIXER_WAVE ON CACHE BOOL "Enable WAVE audio" FORCE)
set(SDLMIXER_MP3 ON CACHE BOOL "Enable MP3 audio" FORCE)
set(SDLMIXER_MP3_DRMP3 ON CACHE BOOL "Decode MP3 with bundled dr_mp3" FORCE)
set(SDLMIXER_VORBIS_STB ON CACHE BOOL "Decode Vorbis with bundled stb_vorbis" FORCE)
set(SDLMIXER_MP3_MPG123 OFF CACHE BOOL "Disable mpg123" FORCE)
set(SDLMIXER_VORBIS_VORBISFILE OFF CACHE BOOL "Disable libvorbisfile" FORCE)
set(SDLMIXER_VORBIS_TREMOR OFF CACHE BOOL "Disable Tremor" FORCE)
set(SDLMIXER_FLAC OFF CACHE BOOL "Disable FLAC audio" FORCE)
set(SDLMIXER_OPUS OFF CACHE BOOL "Disable Opus audio" FORCE)
set(SDLMIXER_WAVPACK OFF CACHE BOOL "Disable WavPack audio" FORCE)
set(SDLMIXER_MOD OFF CACHE BOOL "Disable tracker audio" FORCE)
set(SDLMIXER_MIDI OFF CACHE BOOL "Disable MIDI audio" FORCE)
set(SDLMIXER_GME OFF CACHE BOOL "Disable game-music-emu" FORCE)
set(SDLMIXER_AIFF OFF CACHE BOOL "Disable AIFF audio" FORCE)
set(SDLMIXER_AU OFF CACHE BOOL "Disable AU audio" FORCE)
set(SDLMIXER_VOC OFF CACHE BOOL "Disable VOC audio" FORCE)
set(SDLMIXER_TESTS OFF CACHE BOOL "Disable SDL_mixer tests" FORCE)
set(SDLMIXER_EXAMPLES OFF CACHE BOOL "Disable SDL_mixer examples" FORCE)
set(SDLMIXER_INSTALL OFF CACHE BOOL "Disable SDL_mixer installation" FORCE)
set(SDLMIXER_WERROR OFF CACHE BOOL "Disable SDL_mixer warnings as errors" FORCE)
add_subdirectory(thirdparty/SDL_mixer EXCLUDE_FROM_ALL SYSTEM)

# Basic font rendering with bundled FreeType on native and browser builds.
set(SDLTTF_VENDORED ON CACHE BOOL "Use bundled font dependencies" FORCE)
set(SDLTTF_STRICT ON CACHE BOOL "Require enabled font dependencies" FORCE)
set(SDLTTF_HARFBUZZ OFF CACHE BOOL "Disable advanced text shaping" FORCE)
set(SDLTTF_PLUTOSVG OFF CACHE BOOL "Disable SVG color emoji" FORCE)
set(SDLTTF_SAMPLES OFF CACHE BOOL "Disable SDL_ttf samples" FORCE)
set(SDLTTF_INSTALL OFF CACHE BOOL "Disable SDL_ttf installation" FORCE)
set(SDLTTF_INSTALL_CPACK OFF CACHE BOOL "Disable SDL_ttf packaging" FORCE)
set(SDLTTF_INSTALL_MAN OFF CACHE BOOL "Disable SDL_ttf man pages" FORCE)
set(SDLTTF_SAMPLES_INSTALL OFF CACHE BOOL "Disable SDL_ttf sample installation" FORCE)
set(SDLTTF_WERROR OFF CACHE BOOL "Disable SDL_ttf warnings as errors" FORCE)
set(FT_DISABLE_ZLIB ON CACHE BOOL "Disable external zlib in FreeType" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "Disable bzip2 in FreeType" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "Disable PNG in FreeType" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "Disable Brotli in FreeType" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "Disable HarfBuzz in FreeType" FORCE)
set(FT_ENABLE_ERROR_STRINGS OFF CACHE BOOL "Disable FreeType error strings" FORCE)
block()
    # FreeType uses a generic install switch. Keep it local to this dependency.
    set(SKIP_INSTALL_ALL ON)
    add_subdirectory(thirdparty/SDL_ttf EXCLUDE_FROM_ALL SYSTEM)
endblock()

set(DAWN_BUILD_MONOLITHIC_LIBRARY STATIC CACHE STRING "Build static Dawn" FORCE)
set(DAWN_BUILD_SAMPLES OFF CACHE BOOL "Disable Dawn samples" FORCE)
set(DAWN_BUILD_TESTS OFF CACHE BOOL "Disable Dawn tests" FORCE)
set(TINT_BUILD_TESTS OFF CACHE BOOL "Disable Tint tests" FORCE)
set(DAWN_USE_GLFW OFF CACHE BOOL "Disable GLFW" FORCE)
# The game uses WebGPU headers, so it does not need Dawn's C++ module.
set(DAWN_SUPPORTS_CXX_MODULES OFF CACHE BOOL "Disable Dawn C++ module" FORCE)

# Cache the fetched Dawn revision per build directory to avoid slow dependency
# checks on every configure. Fetch again for a fresh build or a changed revision.
function(add_dawn_with_dependencies_fetched_once_per_revision)
    execute_process(
        COMMAND git rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/dawn"
        OUTPUT_VARIABLE dawn_revision
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )

    if("${DAWN_FETCHED_REVISION}" STREQUAL "${dawn_revision}")
        set(DAWN_FETCH_DEPENDENCIES OFF CACHE BOOL "Fetch Dawn dependencies" FORCE)
    else()
        set(DAWN_FETCH_DEPENDENCIES ON CACHE BOOL "Fetch Dawn dependencies" FORCE)
    endif()

    add_subdirectory(thirdparty/dawn EXCLUDE_FROM_ALL SYSTEM)

    set(DAWN_FETCHED_REVISION "${dawn_revision}"
        CACHE INTERNAL "Dawn revision whose dependencies were fetched" FORCE)
endfunction()

add_dawn_with_dependencies_fetched_once_per_revision()
target_compile_definitions(dawn_utils_config INTERFACE
    "$<$<CONFIG:Debug>:DAWN_ENABLE_ASSERTS>"
)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "Build compiled GLM library" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "Build GLM tests" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "Generate GLM install rules" FORCE)
add_subdirectory(thirdparty/glm EXCLUDE_FROM_ALL SYSTEM)

# Enable analysis after third-party targets and before project targets are created.
option(ENABLE_CLANG_TIDY "Analyze project code with clang-tidy" ON)
if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE NAMES clang-tidy REQUIRED)
    set(CMAKE_C_CLANG_TIDY "${CLANG_TIDY_EXE}")
    set(CMAKE_CXX_CLANG_TIDY "${CLANG_TIDY_EXE}")

    if(EMSCRIPTEN)
        foreach(language C CXX)
            list(APPEND CMAKE_${language}_CLANG_TIDY
                "--extra-arg=--target=wasm32-unknown-emscripten"
                "--extra-arg=--sysroot=${EMSCRIPTEN_SYSROOT}"
                "--extra-arg=-isystem${EMSCRIPTEN_SYSROOT}/include/compat"
            )
        endforeach()
    endif()

endif()

set(GAMEOFF_SOURCES
    src/Actors/AmbientAudio.h
    src/Actors/AmbientAudio.cpp
    src/Actors/Caretaker.h
    src/Actors/Caretaker.cpp
    src/Actors/LostSoul.h
    src/Actors/LostSoul.cpp
    src/Actors/ScorePopup.h
    src/Actors/ScorePopup.cpp
    src/Actors/Tombstone.h
    src/Actors/Tombstone.cpp
    src/Angle.h
    src/AudioClip.h
    src/AudioClip.cpp
    src/AudioClipLoader.h
    src/AudioClipLoader.cpp
    src/AudioPlayer.h
    src/AudioPlayer.cpp
    src/BoundedVector.h
    src/CellMap.h
    src/CellMap.cpp
    src/Colors.h
    src/Defer.h
    src/Diag.h
    src/Diag.cpp
    src/EntityComponents.h
    src/EntityId.h
    src/FileFetcher.h
    src/FileFetcher.cpp
    src/Font.h
    src/Font.cpp
    src/FontLoader.h
    src/FontLoader.cpp
    src/Game.h
    src/Game.cpp
    src/Geometry2D.h
    src/GpuErrorScope.h
    src/GpuErrorScope.cpp
    src/InlineString.h
    src/InlineVector.h
    src/Input.h
    src/Input.cpp
    src/jsmn.cpp
    src/JsonDocument.h
    src/JsonDocument.cpp
    src/Level.h
    src/Level.cpp
    src/LevelLoader.h
    src/LevelLoader.cpp
    src/LevelParser.h
    src/LevelParser.cpp
    src/main.cpp
    src/NameTypes.h
    src/NameTypes.cpp
    src/Pool.h
    src/Prop.h
    src/Prop.cpp
    src/Renderer.h
    src/Renderer.cpp
    src/Result.h
    src/Random.h
    src/Random.cpp
    src/ResourceDefs.h
    src/ResourceDefs.cpp
    src/Shortcuts.h
    src/Sprite.h
    src/Sprite.cpp
    src/SpriteSequenceLoader.h
    src/SpriteSequenceLoader.cpp
    src/TextureLoader.h
    src/TextureLoader.cpp
    src/Timer.h
    src/Timer.cpp
    src/Transform2D.h
    src/stb_image.cpp
    src/WebGpu.h
    src/WebGpu.cpp
)

add_executable(gameoff2026 ${GAMEOFF_SOURCES})
target_include_directories(gameoff2026 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(gameoff2026 PRIVATE SDL3::SDL3-static)
target_link_libraries(gameoff2026 PRIVATE SDL3_mixer::SDL3_mixer-static)
target_link_libraries(gameoff2026 PRIVATE SDL3_ttf::SDL3_ttf-static)
target_link_libraries(gameoff2026 PRIVATE glm::glm-header-only)
if(EMSCRIPTEN)
    target_link_libraries(gameoff2026 PRIVATE emdawnwebgpu_cpp)
else()
    target_link_libraries(gameoff2026 PRIVATE dawn::webgpu_dawn)
endif()
target_include_directories(gameoff2026 SYSTEM PRIVATE thirdparty/stb thirdparty/jsmn)
set_target_properties(gameoff2026 PROPERTIES
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
    COMPILE_WARNING_AS_ERROR YES
)
target_compile_options(gameoff2026 PRIVATE
    $<$<CXX_COMPILER_ID:Clang,AppleClang,GNU>:
        -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow
        -Wformat=2 -Wundef -Wcast-align -Wcast-qual -Wold-style-cast
        -Woverloaded-virtual -Wnon-virtual-dtor -Wnull-dereference
        -fno-exceptions -fno-rtti
    >
)

# Keep third-party implementations out of clang-tidy noise.
set_source_files_properties(src/stb_image.cpp PROPERTIES SKIP_LINTING ON)

if(EMSCRIPTEN)
    set(GAMEOFF_WEB_OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/projects/GraveyardShift")
    # Record the command that writes the development version beside index.html.
    # add_dependencies below makes it run before the game builds, for both Debug
    # and Release. A custom target runs each time even if no compile or link is
    # needed. Because this happens first, a failed build can also change the token.
    # -P runs only the version-writing block at the top of this file.
    add_custom_target(gameoff-web-version
        COMMAND "${CMAKE_COMMAND}"
            "-DGAMEOFF_VERSION_OUTPUT=${GAMEOFF_WEB_OUTPUT}/version.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
        VERBATIM
    )
    add_dependencies(gameoff2026 gameoff-web-version)
    set_target_properties(gameoff2026 PROPERTIES
        OUTPUT_NAME index
        SUFFIX ".html"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${GAMEOFF_WEB_OUTPUT}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${GAMEOFF_WEB_OUTPUT}"
    )
    set(GAMEOFF_WEB_SHELL "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html")
    set_property(TARGET gameoff2026 APPEND PROPERTY LINK_DEPENDS "${GAMEOFF_WEB_SHELL}")
    target_link_options(gameoff2026 PRIVATE
        "SHELL:--shell-file \"${GAMEOFF_WEB_SHELL}\""
        "-lembind"
        "-fno-rtti"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sFETCH=1"
        "-sSTACK_OVERFLOW_CHECK=2"
    )
    # Required because we disable RTTI.
    target_compile_definitions(gameoff2026 PRIVATE
        EMSCRIPTEN_HAS_UNBOUND_TYPE_NAMES=0
    )

    set(GAMEOFF_PAGES_OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/../gh-pages")
    # DEPENDS gameoff2026 builds the game before these commands run. Staging then
    # copies the selected configuration's files and assets and writes a separate deployment version.
    # It only prepares files: committing, pushing, and GitHub publishing come later.
    add_custom_target(stage-pages
        COMMAND "${CMAKE_COMMAND}" -E echo
            "Staging $<CONFIG> GitHub Pages files"
        COMMAND "${CMAKE_COMMAND}" -E chdir "${GAMEOFF_WEB_OUTPUT}/assets"
            "${CMAKE_COMMAND}" -E true
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${GAMEOFF_PAGES_OUTPUT}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${GAMEOFF_WEB_OUTPUT}/index.html"
            "${GAMEOFF_WEB_OUTPUT}/index.js"
            "${GAMEOFF_WEB_OUTPUT}/index.wasm"
            "${GAMEOFF_WEB_OUTPUT}/level1.json"
            "${GAMEOFF_WEB_OUTPUT}/level2.json"
            "${GAMEOFF_WEB_OUTPUT}/level3.json"
            "${GAMEOFF_WEB_OUTPUT}/level4.json"
            "${GAMEOFF_WEB_OUTPUT}/level5.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
            "${CMAKE_CURRENT_SOURCE_DIR}/Credits.md"
            "${CMAKE_CURRENT_SOURCE_DIR}/ThirdPartyLicenses.txt"
            "${GAMEOFF_PAGES_OUTPUT}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${GAMEOFF_PAGES_OUTPUT}/assets"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${GAMEOFF_WEB_OUTPUT}/assets" "${GAMEOFF_PAGES_OUTPUT}/assets"
        COMMAND "${CMAKE_COMMAND}" -E touch "${GAMEOFF_PAGES_OUTPUT}/.nojekyll"
        # After the copies succeed, call the same version-writing block again,
        # this time writing into gh-pages rather than the development directory.
        # Generate a new value instead of copying the development version so an
        # asset-only deployment also gets new download URLs in the browser.
        COMMAND "${CMAKE_COMMAND}"
            "-DGAMEOFF_VERSION_OUTPUT=${GAMEOFF_PAGES_OUTPUT}/version.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
        DEPENDS gameoff2026
        VERBATIM
    )
endif()
