# ZL Compressor as a WCLAP, see circuit-forge/cmake/circuit-forge.cmake for the two configurations. It needs the submodules
# highway and zldsp_fft.
cmake_minimum_required(VERSION 3.25)
project(zl-compressor-wclap VERSION 0.6.1 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CIRCUIT_FORGE "${CMAKE_CURRENT_LIST_DIR}/../../circuit-forge" CACHE PATH "circuit-forge checkout")

# Name and manufacturer as in the original's release. The name is also the folder of the user's files
set(CIRCUIT_FORGE_JUCE_DEFINITIONS
    JucePlugin_Name="ZL Compressor" JucePlugin_Desc="ZL Compressor" JucePlugin_Manufacturer="ZL"
    JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=0
    JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0)
include("${CIRCUIT_FORGE}/cmake/circuit-forge-juce.cmake")

set(ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(SRC "${ROOT}/source")
set(BUNDLE "${CMAKE_BINARY_DIR}/zl-compressor.wclap")

set(BINARY_DATA)
if(CIRCUIT_FORGE_VARIANT STREQUAL "editor") # only the editor has fonts and icons. The two logos aren't under the licence
    file(GLOB_RECURSE ICONS CONFIGURE_DEPENDS "${ROOT}/assets/icons/*.svg")
    circuit_forge_binary_data(BINARY_DATA BinaryData ${ICONS} "${ROOT}/assets/font/Inter-Subset-Medium.ttf"
        "${CMAKE_CURRENT_LIST_DIR}/fonts/NotoSansSC-Medium-Subset.otf")
endif()

# Highway's functions are in its headers, but for the few that allocate and stop
add_library(highway STATIC "${ROOT}/highway/hwy/aligned_allocator.cc" "${ROOT}/highway/hwy/abort.cc"
    "${ROOT}/highway/hwy/per_target.cc" "${ROOT}/highway/hwy/targets.cc")
target_include_directories(highway PUBLIC "${ROOT}/highway")
target_compile_definitions(highway PUBLIC HWY_COMPILE_ONLY_STATIC HWY_STATIC_DEFINE)
target_compile_options(highway PRIVATE ${CIRCUIT_FORGE_COMPILE_OPTIONS} -w)

file(GLOB_RECURSE DSP_SOURCES CONFIGURE_DEPENDS "${SRC}/dsp/*.cpp" "${SRC}/zlp/*.cpp" "${SRC}/state/*.cpp")
add_library(zl_compressor_processor OBJECT "${SRC}/PluginProcessor.cpp" ${DSP_SOURCES} ${BINARY_DATA})
target_include_directories(zl_compressor_processor PUBLIC "${SRC}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(zl_compressor_processor PUBLIC
    ZL_MAX_OVERSAMPLE_RATE=3 # up to 8x, as in the original's release
    ZL_PLUGIN_CURRENT_VERSION="${PROJECT_VERSION}" ZL_PLUGIN_CURRENT_HASH="6d8c79c")
target_compile_options(zl_compressor_processor PRIVATE -w)
target_link_libraries(zl_compressor_processor PUBLIC circuit_forge_juce highway)

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    file(GLOB_RECURSE UI_SOURCES CONFIGURE_DEPENDS "${SRC}/panel/*.cpp" "${SRC}/gui/*.cpp")
    add_executable(zl_compressor_editor editor.cpp "${SRC}/PluginEditor.cpp" ${UI_SOURCES})
    target_compile_definitions(zl_compressor_processor PUBLIC # its createEditor() includes the panels
        ZLCOMPRESSOR_NO_THREADS=1     # the curves and meters run from the page's message loop
        ZLCOMPRESSOR_STOCK_JUCE=1     # not the author's fork
        ZLCOMPRESSOR_TEXT_LOGO=1      # the logos aren't under the licence
        ZLCOMPRESSOR_IMPORT_PRESETS=1) # there is no folder to open
    target_compile_options(zl_compressor_editor PRIVATE -w)
    target_link_libraries(zl_compressor_editor PRIVATE zl_compressor_processor)
    circuit_forge_editor(zl_compressor_editor BUNDLE "${BUNDLE}" PAGE "${CMAKE_CURRENT_LIST_DIR}/index.html")
else()
    target_compile_definitions(zl_compressor_processor PUBLIC ZLCOMPRESSOR_HEADLESS=1)
    add_executable(zl_compressor_module module.cpp "${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp")
    target_link_libraries(zl_compressor_module PRIVATE zl_compressor_processor)
    circuit_forge_module(zl_compressor_module BUNDLE "${BUNDLE}")
endif()
