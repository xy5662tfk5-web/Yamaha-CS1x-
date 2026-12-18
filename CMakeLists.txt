cmake_minimum_required(VERSION 3.20)
project(YamahaCS1xEmulator VERSION 0.2.0 LANGUAGES CXX)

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
