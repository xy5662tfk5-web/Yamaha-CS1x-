cmake_minimum_required(VERSION 3.22)
project(YamahaCS1xEmulator VERSION 0.2.0 LANGUAGES C CXX)

option(CS1X_BUILD_TESTS "Build the portable core tests" ON)

add_library(cs1x_core STATIC
    src/rom_image.cpp
    src/cs1x_wave_rom_set.cpp
    src/swp00_wave_bus_map.cpp
    src/awm2_sample_map.cpp
    src/awm2_voice_map.cpp
    src/swp00_voice_dispatcher.cpp
    src/swp00_midi_event_queue.cpp
    src/swp00_midi_block_processor.cpp
    src/swp00_pitch.cpp
    src/swp00_mixer_calibration.cpp
    src/swp00_portamento_calibration.cpp
    src/swp00_meg_effect_calibration.cpp
    src/sysex.cpp
    src/performance.cpp
    src/arpeggiator_type.cpp
    src/arpeggiator_clock.cpp
    src/arpeggiator_input_state.cpp
    src/arpeggiator_engine.cpp
    src/multi.cpp
    src/voice_map.cpp
    src/swp00.cpp
)
target_include_directories(cs1x_core PUBLIC include)
target_compile_features(cs1x_core PUBLIC cxx_std_17)
set_target_properties(cs1x_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(cs1x_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(cs1x_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(cs1x_inspect tools/cs1x_inspect.cpp)
target_link_libraries(cs1x_inspect PRIVATE cs1x_core)

if(CS1X_BUILD_TESTS)
    enable_testing()
    add_executable(cs1x_smoke_test tests/smoke_test.cpp)
    target_link_libraries(cs1x_smoke_test PRIVATE cs1x_core)
    add_test(NAME cs1x_smoke_test COMMAND cs1x_smoke_test)

    add_executable(cs1x_swp00_test tests/swp00_smoke_test.cpp)
    target_link_libraries(cs1x_swp00_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_test COMMAND cs1x_swp00_test)

    add_executable(cs1x_performance_test tests/performance_test.cpp)
    target_link_libraries(cs1x_performance_test PRIVATE cs1x_core)
    add_test(NAME cs1x_performance_test COMMAND cs1x_performance_test)

    add_executable(cs1x_arpeggiator_type_test tests/arpeggiator_type_test.cpp)
    target_link_libraries(cs1x_arpeggiator_type_test PRIVATE cs1x_core)
    add_test(NAME cs1x_arpeggiator_type_test COMMAND cs1x_arpeggiator_type_test)

    add_executable(cs1x_arpeggiator_clock_test tests/arpeggiator_clock_test.cpp)
    target_link_libraries(cs1x_arpeggiator_clock_test PRIVATE cs1x_core)
    add_test(NAME cs1x_arpeggiator_clock_test COMMAND cs1x_arpeggiator_clock_test)

    add_executable(cs1x_arpeggiator_input_state_test tests/arpeggiator_input_state_test.cpp)
    target_link_libraries(cs1x_arpeggiator_input_state_test PRIVATE cs1x_core)
    add_test(NAME cs1x_arpeggiator_input_state_test COMMAND cs1x_arpeggiator_input_state_test)

    add_executable(cs1x_arpeggiator_engine_test tests/arpeggiator_engine_test.cpp)
    target_link_libraries(cs1x_arpeggiator_engine_test PRIVATE cs1x_core)
    add_test(NAME cs1x_arpeggiator_engine_test COMMAND cs1x_arpeggiator_engine_test)

    add_executable(cs1x_voice_map_test tests/voice_map_test.cpp)
    target_link_libraries(cs1x_voice_map_test PRIVATE cs1x_core)
    add_test(NAME cs1x_voice_map_test COMMAND cs1x_voice_map_test)

    add_executable(cs1x_wave_rom_set_test tests/cs1x_wave_rom_set_test.cpp)
    target_link_libraries(cs1x_wave_rom_set_test PRIVATE cs1x_core)
    add_test(NAME cs1x_wave_rom_set_test COMMAND cs1x_wave_rom_set_test)

    add_executable(cs1x_sample_map_test tests/sample_map_test.cpp)
    target_link_libraries(cs1x_sample_map_test PRIVATE cs1x_core)
    add_test(NAME cs1x_sample_map_test COMMAND cs1x_sample_map_test)

    add_executable(cs1x_voice_prepare_test tests/voice_prepare_test.cpp)
    target_link_libraries(cs1x_voice_prepare_test PRIVATE cs1x_core)
    add_test(NAME cs1x_voice_prepare_test COMMAND cs1x_voice_prepare_test)

    add_executable(cs1x_voice_dispatcher_test tests/voice_dispatcher_test.cpp)
    target_link_libraries(cs1x_voice_dispatcher_test PRIVATE cs1x_core)
    add_test(NAME cs1x_voice_dispatcher_test COMMAND cs1x_voice_dispatcher_test)

    add_executable(cs1x_midi_block_processor_test tests/midi_block_processor_test.cpp)
    target_link_libraries(cs1x_midi_block_processor_test PRIVATE cs1x_core)
    add_test(NAME cs1x_midi_block_processor_test COMMAND cs1x_midi_block_processor_test)

    add_executable(cs1x_midi_event_queue_test tests/midi_event_queue_test.cpp)
    target_link_libraries(cs1x_midi_event_queue_test PRIVATE cs1x_core)
    add_test(NAME cs1x_midi_event_queue_test COMMAND cs1x_midi_event_queue_test)

    add_executable(cs1x_multi_part_test tests/multi_part_test.cpp)
    target_link_libraries(cs1x_multi_part_test PRIVATE cs1x_core)
    add_test(NAME cs1x_multi_part_test COMMAND cs1x_multi_part_test)

    add_executable(cs1x_multi_part_dispatcher_test tests/multi_part_dispatcher_test.cpp)
    target_link_libraries(cs1x_multi_part_dispatcher_test PRIVATE cs1x_core)
    add_test(NAME cs1x_multi_part_dispatcher_test COMMAND cs1x_multi_part_dispatcher_test)

    add_executable(cs1x_swp00_pitch_test tests/swp00_pitch_test.cpp)
    target_link_libraries(cs1x_swp00_pitch_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_pitch_test COMMAND cs1x_swp00_pitch_test)

    add_executable(cs1x_swp00_portamento_calibration_test tests/swp00_portamento_calibration_test.cpp)
    target_link_libraries(cs1x_swp00_portamento_calibration_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_portamento_calibration_test COMMAND cs1x_swp00_portamento_calibration_test)

    add_executable(cs1x_swp00_mixer_calibration_test tests/swp00_mixer_calibration_test.cpp)
    target_link_libraries(cs1x_swp00_mixer_calibration_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_mixer_calibration_test COMMAND cs1x_swp00_mixer_calibration_test)

    add_executable(cs1x_swp00_meg_effect_calibration_test tests/swp00_meg_effect_calibration_test.cpp)
    target_link_libraries(cs1x_swp00_meg_effect_calibration_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_meg_effect_calibration_test COMMAND cs1x_swp00_meg_effect_calibration_test)

    # Tests currently use assert() as both checks and fixture operations. Keep
    # assertions enabled in Release as well so those test operations execute.
    set(CS1X_TEST_TARGETS
        cs1x_smoke_test
        cs1x_swp00_test
        cs1x_performance_test
        cs1x_arpeggiator_type_test
        cs1x_arpeggiator_clock_test
        cs1x_arpeggiator_input_state_test
        cs1x_arpeggiator_engine_test
        cs1x_voice_map_test
        cs1x_wave_rom_set_test
        cs1x_sample_map_test
        cs1x_voice_prepare_test
        cs1x_voice_dispatcher_test
        cs1x_midi_block_processor_test
        cs1x_midi_event_queue_test
        cs1x_multi_part_test
        cs1x_multi_part_dispatcher_test
        cs1x_swp00_pitch_test
        cs1x_swp00_portamento_calibration_test
        cs1x_swp00_mixer_calibration_test
        cs1x_swp00_meg_effect_calibration_test
    )
    if(MSVC)
        foreach(test_target IN LISTS CS1X_TEST_TARGETS)
            target_compile_options(${test_target} PRIVATE /UNDEBUG)
        endforeach()
    else()
        foreach(test_target IN LISTS CS1X_TEST_TARGETS)
            target_compile_options(${test_target} PRIVATE -UNDEBUG)
        endforeach()
    endif()
endif()


option(CS1X_BUILD_PLUGINS "Build JUCE AU and Standalone plugin targets" OFF)

if(CS1X_BUILD_PLUGINS)
    include(FetchContent)
    set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "Do not build JUCE extras" FORCE)
    set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "Do not build JUCE examples" FORCE)
    set(JUCE_ENABLE_MODULE_SOURCE_GROUPS OFF CACHE BOOL "Keep JUCE source groups disabled" FORCE)

    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(CS1xPlugin
        COMPANY_NAME "CS1x Research Project"
        BUNDLE_ID org.cs1x.research.instrument
        PLUGIN_MANUFACTURER_CODE YCSX
        PLUGIN_CODE Csx1
        PRODUCT_NAME "Yamaha CS1x Research"
        PLUGIN_NAME "Yamaha CS1x Research"
        VERSION 1.0.0
        BUILD_VERSION 1.0.0
        DESCRIPTION "CS1x research instrument shell with MIDI input monitor"
        FORMATS AU Standalone
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Synth
    )

    target_sources(CS1xPlugin PRIVATE
        plugin/PluginProcessor.h
        plugin/PluginProcessor.cpp
        plugin/PluginEditor.h
        plugin/PluginEditor.cpp
    )
    target_include_directories(CS1xPlugin PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/plugin
    )
    target_compile_features(CS1xPlugin PRIVATE cxx_std_17)
    target_compile_definitions(CS1xPlugin PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
    )
    target_link_libraries(CS1xPlugin PRIVATE
        cs1x_core
        juce::juce_audio_utils
        juce::juce_audio_processors
    )
    juce_generate_juce_header(CS1xPlugin)
endif()
