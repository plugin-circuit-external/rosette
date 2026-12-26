# rosette as a WCLAP, see circuit-forge/cmake/circuit-forge.cmake for the two configurations. Submodule: vendor/farbot.
cmake_minimum_required(VERSION 3.25)
project(rosette-wclap VERSION 0.0.1 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CIRCUIT_FORGE "${CMAKE_CURRENT_LIST_DIR}/../../circuit-forge" CACHE PATH "circuit-forge checkout")

set(CIRCUIT_FORGE_JUCE_DEFINITIONS
    JucePlugin_Name="rosette" JucePlugin_Desc="rosette" JucePlugin_Manufacturer="Roses System"
    JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=1
    JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=1 JucePlugin_EditorRequiresKeyboardFocus=1)
include("${CIRCUIT_FORGE}/cmake/circuit-forge-juce.cmake")

set(ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(BUNDLE "${CMAKE_BINARY_DIR}/rosette.wclap")

set(SOURCES "${ROOT}/Source/PluginProcessor.cpp")
foreach(name address channel column common event playback rational savedata sheet)
    list(APPEND SOURCES "${ROOT}/Source/rosette/${name}.cpp")
endforeach()

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    set(FONTS "${CIRCUIT_FORGE}/.toolchains/fonts/DejaVuSans.ttf" "${CIRCUIT_FORGE}/.toolchains/fonts/DejaVuSans-Bold.ttf"
        "${CMAKE_CURRENT_LIST_DIR}/fonts/NotoMusic-Accidentals.ttf")
    circuit_forge_binary_data(WEB_FONTS WebFonts ${FONTS})
    circuit_forge_binary_data(BINARY_DATA BinaryData "${ROOT}/vendor/fantasque-sans-mono/FantasqueSansMono-Regular.ttf")
    add_executable(rosette_editor editor.cpp ${SOURCES} "${ROOT}/Source/PluginEditor.cpp" "${ROOT}/Source/rosette/drawing.cpp"
        "${ROOT}/Source/rosette/presentation.cpp" "${ROOT}/Source/rosette/ui.cpp" ${WEB_FONTS} ${BINARY_DATA})
    set(TARGET rosette_editor)
else()
    add_executable(rosette_module module.cpp "${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp" ${SOURCES})
    target_compile_definitions(rosette_module PRIVATE ROSETTE_HEADLESS=1)
    set(TARGET rosette_module)
endif()
target_include_directories(${TARGET} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" "${ROOT}/Source" "${ROOT}/vendor/farbot/include"
    shim)
target_compile_options(${TARGET} PRIVATE -w)
target_link_libraries(${TARGET} PRIVATE circuit_forge_juce)

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    circuit_forge_editor(${TARGET} BUNDLE "${BUNDLE}" PAGE "${CMAKE_CURRENT_LIST_DIR}/index.html")
else()
    circuit_forge_module(${TARGET} BUNDLE "${BUNDLE}")
    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${ROOT}/LICENSE" "${BUNDLE}/LICENSE" VERBATIM)
endif()
