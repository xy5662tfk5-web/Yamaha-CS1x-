cmake_minimum_required(VERSION 3.20)
project(YamahaCS1xEmulator VERSION 0.2.0 LANGUAGES CXX)

option(CS1X_BUILD_TESTS "Build the portable core tests" ON)

add_library(cs1x_core STATIC
    src/rom_image.cpp
    src/cs1x_wave_rom_set.cpp
    src/dsp_preview_processor.cpp
    src/swp00_wave_bus_map.cpp
    src/awm2_sample_map.cpp
    src/awm2_voice_map.cpp
    src/swp00_voice_dispatcher.cpp
    src/swp00_midi_event_queue.cpp
    src/swp00_midi_block_processor.cpp
    src/swp00_audio_host.cpp
    src/cs1x_runtime_session.cpp
    src/swp00_pitch.cpp
    src/swp00_mixer_calibration.cpp
    src/swp00_performance_control_calibration.cpp
    src/swp00_multi_part_control_calibration.cpp
    src/swp00_portamento_calibration.cpp
    src/swp00_meg_effect_calibration.cpp
    src/sysex.cpp
    src/performance.cpp
    src/panel_binding.cpp
    src/multi.cpp
    src/voice_map.cpp
    src/swp00.cpp
    src/swp00_host_bus.cpp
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

add_executable(cs1x_wave_rom_audit tools/cs1x_wave_rom_audit.cpp)
target_link_libraries(cs1x_wave_rom_audit PRIVATE cs1x_core)

if(CS1X_BUILD_TESTS)
    enable_testing()
    add_executable(cs1x_smoke_test tests/smoke_test.cpp)
    target_link_libraries(cs1x_smoke_test PRIVATE cs1x_core)
    add_test(NAME cs1x_smoke_test COMMAND cs1x_smoke_test)
    add_test(NAME cs1x_wave_rom_audit_help COMMAND cs1x_wave_rom_audit --help)
    add_test(NAME cs1x_wave_rom_audit_requires_image COMMAND cs1x_wave_rom_audit)
    set_tests_properties(cs1x_wave_rom_audit_requires_image PROPERTIES WILL_FAIL TRUE)

    add_executable(cs1x_swp00_test tests/swp00_smoke_test.cpp)
    target_link_libraries(cs1x_swp00_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_test COMMAND cs1x_swp00_test)

    add_executable(cs1x_dsp_preview_test tests/dsp_preview_processor_test.cpp)
    target_link_libraries(cs1x_dsp_preview_test PRIVATE cs1x_core)
    add_test(NAME cs1x_dsp_preview_test COMMAND cs1x_dsp_preview_test)

    add_executable(cs1x_swp00_host_bus_test tests/swp00_host_bus_test.cpp)
    target_link_libraries(cs1x_swp00_host_bus_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_host_bus_test COMMAND cs1x_swp00_host_bus_test)

    add_executable(cs1x_performance_test tests/performance_test.cpp)
    target_link_libraries(cs1x_performance_test PRIVATE cs1x_core)
    add_test(NAME cs1x_performance_test COMMAND cs1x_performance_test)

    add_executable(cs1x_panel_binding_test tests/panel_binding_test.cpp)
    target_link_libraries(cs1x_panel_binding_test PRIVATE cs1x_core)
    add_test(NAME cs1x_panel_binding_test COMMAND cs1x_panel_binding_test)

    add_executable(cs1x_voice_map_test tests/voice_map_test.cpp)
    target_link_libraries(cs1x_voice_map_test PRIVATE cs1x_core)
    add_test(NAME cs1x_voice_map_test COMMAND cs1x_voice_map_test)

    add_executable(cs1x_wave_rom_set_test tests/cs1x_wave_rom_set_test.cpp)
    target_link_libraries(cs1x_wave_rom_set_test PRIVATE cs1x_core)
    add_test(NAME cs1x_wave_rom_set_test COMMAND cs1x_wave_rom_set_test)

    add_executable(cs1x_board_decoder_test tests/cs1x_board_decoder_test.cpp)
    target_link_libraries(cs1x_board_decoder_test PRIVATE cs1x_core)
    add_test(NAME cs1x_board_decoder_test COMMAND cs1x_board_decoder_test)

    add_executable(cs1x_wave_rom_pinout_test tests/cs1x_wave_rom_pinout_test.cpp)
    target_link_libraries(cs1x_wave_rom_pinout_test PRIVATE cs1x_core)
    add_test(NAME cs1x_wave_rom_pinout_test COMMAND cs1x_wave_rom_pinout_test)

    add_executable(cs1x_wave1_qy700_comparison_test tests/cs1x_wave1_qy700_comparison_test.cpp)
    target_link_libraries(cs1x_wave1_qy700_comparison_test PRIVATE cs1x_core)
    add_test(NAME cs1x_wave1_qy700_comparison_test COMMAND cs1x_wave1_qy700_comparison_test)

    add_executable(cs1x_wave_row_net_labels_test tests/cs1x_wave_row_net_labels_test.cpp)
    target_link_libraries(cs1x_wave_row_net_labels_test PRIVATE cs1x_core)
    add_test(NAME cs1x_wave_row_net_labels_test COMMAND cs1x_wave_row_net_labels_test)

    add_executable(cs1x_ic21_pinout_candidate_test tests/cs1x_ic21_pinout_candidate_test.cpp)
    target_link_libraries(cs1x_ic21_pinout_candidate_test PRIVATE cs1x_core)
    add_test(NAME cs1x_ic21_pinout_candidate_test COMMAND cs1x_ic21_pinout_candidate_test)

    add_executable(cs1x_ic22_pinout_test tests/cs1x_ic22_pinout_test.cpp)
    target_link_libraries(cs1x_ic22_pinout_test PRIVATE cs1x_core)
    add_test(NAME cs1x_ic22_pinout_test COMMAND cs1x_ic22_pinout_test)

    add_executable(cs1x_swp00_wave_memory_bus_pinout_test tests/swp00_wave_memory_bus_pinout_test.cpp)
    target_link_libraries(cs1x_swp00_wave_memory_bus_pinout_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_wave_memory_bus_pinout_test COMMAND cs1x_swp00_wave_memory_bus_pinout_test)

    add_executable(cs1x_swp00_wave_rom_read_port_test tests/swp00_wave_rom_read_port_test.cpp)
    target_link_libraries(cs1x_swp00_wave_rom_read_port_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_wave_rom_read_port_test COMMAND cs1x_swp00_wave_rom_read_port_test)

    add_executable(cs1x_wave_bus_hypothesis_test tests/cs1x_wave_bus_hypothesis_test.cpp)
    target_link_libraries(cs1x_wave_bus_hypothesis_test PRIVATE cs1x_core)
    add_test(NAME cs1x_wave_bus_hypothesis_test COMMAND cs1x_wave_bus_hypothesis_test)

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

    find_package(Threads REQUIRED)
    add_executable(cs1x_swp00_audio_host_test tests/swp00_audio_host_test.cpp)
    target_link_libraries(cs1x_swp00_audio_host_test PRIVATE cs1x_core Threads::Threads)
    add_test(NAME cs1x_swp00_audio_host_test COMMAND cs1x_swp00_audio_host_test)

    add_executable(cs1x_runtime_session_test tests/runtime_session_test.cpp)
    target_link_libraries(cs1x_runtime_session_test PRIVATE cs1x_core)
    add_test(NAME cs1x_runtime_session_test COMMAND cs1x_runtime_session_test)
    add_executable(cs1x_midi_event_queue_test tests/midi_event_queue_test.cpp)
    target_link_libraries(cs1x_midi_event_queue_test PRIVATE cs1x_core Threads::Threads)
    add_test(NAME cs1x_midi_event_queue_test COMMAND cs1x_midi_event_queue_test)

    add_executable(cs1x_midi1_stream_parser_test tests/midi1_stream_parser_test.cpp)
    target_link_libraries(cs1x_midi1_stream_parser_test PRIVATE cs1x_core)
    add_test(NAME cs1x_midi1_stream_parser_test COMMAND cs1x_midi1_stream_parser_test)

    add_executable(cs1x_midi_keyboard_state_test tests/midi_keyboard_state_test.cpp)
    target_link_libraries(cs1x_midi_keyboard_state_test PRIVATE cs1x_core)
    add_test(NAME cs1x_midi_keyboard_state_test COMMAND cs1x_midi_keyboard_state_test)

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

    add_executable(cs1x_swp00_performance_control_calibration_test tests/swp00_performance_control_calibration_test.cpp)
    target_link_libraries(cs1x_swp00_performance_control_calibration_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_performance_control_calibration_test COMMAND cs1x_swp00_performance_control_calibration_test)

    add_executable(cs1x_swp00_multi_part_control_calibration_test tests/swp00_multi_part_control_calibration_test.cpp)
    target_link_libraries(cs1x_swp00_multi_part_control_calibration_test PRIVATE cs1x_core)
    add_test(NAME cs1x_swp00_multi_part_control_calibration_test COMMAND cs1x_swp00_multi_part_control_calibration_test)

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
        cs1x_panel_binding_test
        cs1x_voice_map_test
        cs1x_wave_rom_set_test
        cs1x_board_decoder_test
        cs1x_wave_rom_pinout_test
        cs1x_wave1_qy700_comparison_test
        cs1x_wave_row_net_labels_test
        cs1x_ic21_pinout_candidate_test
        cs1x_ic22_pinout_test
        cs1x_swp00_wave_memory_bus_pinout_test
        cs1x_swp00_wave_rom_read_port_test
        cs1x_wave_bus_hypothesis_test
        cs1x_sample_map_test
        cs1x_voice_prepare_test
        cs1x_voice_dispatcher_test
        cs1x_midi_block_processor_test
        cs1x_swp00_audio_host_test
        cs1x_runtime_session_test
        cs1x_midi_event_queue_test
        cs1x_midi1_stream_parser_test
        cs1x_midi_keyboard_state_test
        cs1x_multi_part_test
        cs1x_multi_part_dispatcher_test
        cs1x_swp00_pitch_test
        cs1x_swp00_portamento_calibration_test
        cs1x_swp00_mixer_calibration_test
        cs1x_swp00_performance_control_calibration_test
        cs1x_swp00_multi_part_control_calibration_test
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


option(CS1X_BUILD_AU "Build the macOS AUv2 development instrument and Cocoa editor" OFF)
if(CS1X_BUILD_AU)
    if(NOT APPLE)
        message(FATAL_ERROR "CS1X_BUILD_AU requires macOS and Apple audio frameworks")
    endif()
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 17)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)
    include(FetchContent)
    if(POLICY CMP0169)
        cmake_policy(SET CMP0169 OLD)
    endif()
    FetchContent_Declare(apple_audio_unit_sdk
        GIT_REPOSITORY https://github.com/apple/AudioUnitSDK.git
        GIT_TAG bd98b31feff57a15989fcfab4cd86dc63382b1ac
        GIT_SHALLOW FALSE
    )
    FetchContent_GetProperties(apple_audio_unit_sdk)
    if(NOT apple_audio_unit_sdk_POPULATED)
        FetchContent_Populate(apple_audio_unit_sdk)
    endif()
    set(CS1X_AUDIO_UNIT_SDK_DIR "${apple_audio_unit_sdk_SOURCE_DIR}")
    add_library(cs1x_audio_unit_sdk STATIC
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUBase.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUBuffer.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUBufferAllocator.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUEffectBase.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUInputElement.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUMIDIBase.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUMIDIEffectBase.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUOutputElement.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUPlugInDispatch.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/AUScopeElement.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/ComponentBase.cpp"
        "${CS1X_AUDIO_UNIT_SDK_DIR}/src/AudioUnitSDK/MusicDeviceBase.cpp"
    )
    target_include_directories(cs1x_audio_unit_sdk PUBLIC "${CS1X_AUDIO_UNIT_SDK_DIR}/include")
    target_compile_features(cs1x_audio_unit_sdk PUBLIC cxx_std_23)
    set_target_properties(cs1x_audio_unit_sdk PROPERTIES POSITION_INDEPENDENT_CODE ON)
    find_library(AUDIOTOOLBOX_FRAMEWORK AudioToolbox REQUIRED)
    find_library(AUDIOUNIT_FRAMEWORK AudioUnit REQUIRED)
    find_library(COREAUDIO_FRAMEWORK CoreAudio REQUIRED)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    find_library(WEBKIT_FRAMEWORK WebKit REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    target_link_libraries(cs1x_audio_unit_sdk PUBLIC
        "${AUDIOTOOLBOX_FRAMEWORK}" "${AUDIOUNIT_FRAMEWORK}"
        "${COREAUDIO_FRAMEWORK}" "${COREFOUNDATION_FRAMEWORK}")
    set(CS1X_AU_COMPONENT_DIR "${CMAKE_BINARY_DIR}/CS1x.component")
    set(CS1X_AU_VIEW_BUNDLE_DIR
        "${CS1X_AU_COMPONENT_DIR}/Contents/Resources/CS1xAUView.bundle")
    add_library(CS1xAUView MODULE plugin/CS1xAUView.mm)
    set_target_properties(CS1xAUView PROPERTIES PREFIX "" SUFFIX ""
        OUTPUT_NAME "CS1xAUView" OSX_ARCHITECTURES "${CMAKE_OSX_ARCHITECTURES}")
    target_include_directories(CS1xAUView PRIVATE include)
    target_compile_features(CS1xAUView PRIVATE cxx_std_23)
    target_link_libraries(CS1xAUView PRIVATE
        "${APPKIT_FRAMEWORK}" "${WEBKIT_FRAMEWORK}" "${QUARTZCORE_FRAMEWORK}"
        "${AUDIOTOOLBOX_FRAMEWORK}" "${AUDIOUNIT_FRAMEWORK}")
    add_custom_command(TARGET CS1xAUView POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory
            "${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/MacOS"
            "${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/Resources"
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:CS1xAUView>"
            "${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/MacOS/CS1xAUView"
        COMMAND "${CMAKE_COMMAND}" -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/plugin/CS1xAUView-Info.plist"
            "${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/Info.plist"
        COMMAND "${CMAKE_COMMAND}" -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/ui/cs1x-plugin-editor.html"
            "${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/Resources/cs1x-plugin-editor.html"
        COMMAND "${CMAKE_COMMAND}" -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/ui/cs1x-front-panel.svg.gz"
            "${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/Resources/cs1x-front-panel.svg.gz"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT=${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/Resources/cs1x-front-panel.svg.gz"
            "-DOUTPUT=${CS1X_AU_VIEW_BUNDLE_DIR}/Contents/Resources/cs1x-front-panel.svg"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DecompressGzip.cmake"
        VERBATIM)
    add_library(CS1xAU MODULE plugin/CS1xAudioUnit.cpp)
    set_target_properties(CS1xAU PROPERTIES PREFIX "" SUFFIX ""
        OUTPUT_NAME "CS1xAU" OSX_ARCHITECTURES "${CMAKE_OSX_ARCHITECTURES}")
    target_include_directories(CS1xAU PRIVATE "${CS1X_AUDIO_UNIT_SDK_DIR}/include")
    target_compile_features(CS1xAU PRIVATE cxx_std_23)
    target_link_libraries(CS1xAU PRIVATE cs1x_audio_unit_sdk cs1x_core)
    add_dependencies(CS1xAU CS1xAUView)
    add_custom_command(TARGET CS1xAU POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory
            "${CS1X_AU_COMPONENT_DIR}/Contents/MacOS"
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:CS1xAU>"
            "${CS1X_AU_COMPONENT_DIR}/Contents/MacOS/CS1xAU"
        COMMAND "${CMAKE_COMMAND}" -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/plugin/CS1xAU-Info.plist"
            "${CS1X_AU_COMPONENT_DIR}/Contents/Info.plist"
        COMMAND "${CMAKE_COMMAND}" -E copy
            "${CS1X_AUDIO_UNIT_SDK_DIR}/LICENSE.txt"
            "${CS1X_AU_COMPONENT_DIR}/Contents/Resources/AudioUnitSDK-Apache-2.0.txt"
        VERBATIM)

    # Host-level integration test: instantiate two independent instances of
    # the built AUv2 component, initialize both, and verify MIDI/render state
    # does not leak from the first track into the second.
    add_executable(cs1x_au_multi_instance_smoke
        tools/au_multi_instance_smoke.cpp)
    target_compile_features(cs1x_au_multi_instance_smoke PRIVATE cxx_std_17)
    target_include_directories(cs1x_au_multi_instance_smoke PRIVATE include)
    target_link_libraries(cs1x_au_multi_instance_smoke PRIVATE
        "${AUDIOTOOLBOX_FRAMEWORK}"
        "${AUDIOUNIT_FRAMEWORK}"
        "${COREFOUNDATION_FRAMEWORK}"
    )
endif()


option(CS1X_BUILD_STANDALONE "Build the native macOS Standalone instrument app" OFF)
if(CS1X_BUILD_STANDALONE)
    if(NOT APPLE)
        message(FATAL_ERROR "CS1X_BUILD_STANDALONE requires macOS and Apple frameworks")
    endif()
    if(NOT CMAKE_OBJCXX_COMPILER_LOADED)
        enable_language(OBJCXX)
    endif()
    set(CMAKE_OBJCXX_STANDARD 17)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)

    find_library(STANDALONE_APPKIT_FRAMEWORK AppKit REQUIRED)
    find_library(STANDALONE_WEBKIT_FRAMEWORK WebKit REQUIRED)
    find_library(STANDALONE_AUDIOTOOLBOX_FRAMEWORK AudioToolbox REQUIRED)
    find_library(STANDALONE_AUDIOUNIT_FRAMEWORK AudioUnit REQUIRED)
    find_library(STANDALONE_COREAUDIO_FRAMEWORK CoreAudio REQUIRED)
    find_library(STANDALONE_COREMIDI_FRAMEWORK CoreMIDI REQUIRED)
    find_library(STANDALONE_COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)

    add_executable(CS1xStandalone MACOSX_BUNDLE plugin/CS1xStandalone.mm)
    set_target_properties(CS1xStandalone PROPERTIES
        OUTPUT_NAME "Yamaha CS1x Standalone"
        OSX_ARCHITECTURES "${CMAKE_OSX_ARCHITECTURES}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/plugin/CS1xStandalone-Info.plist"
        MACOSX_BUNDLE_BUNDLE_NAME "Yamaha CS1x Standalone"
    )
    target_compile_features(CS1xStandalone PRIVATE cxx_std_17)
    target_link_libraries(CS1xStandalone PRIVATE
        "${STANDALONE_APPKIT_FRAMEWORK}"
        "${STANDALONE_WEBKIT_FRAMEWORK}"
        "${STANDALONE_AUDIOTOOLBOX_FRAMEWORK}"
        "${STANDALONE_AUDIOUNIT_FRAMEWORK}"
        "${STANDALONE_COREAUDIO_FRAMEWORK}"
        "${STANDALONE_COREMIDI_FRAMEWORK}"
        "${STANDALONE_COREFOUNDATION_FRAMEWORK}"
        cs1x_core
    )

    set(CS1X_STANDALONE_APP "${CMAKE_BINARY_DIR}/Yamaha CS1x Standalone.app")
    set(CS1X_STANDALONE_RESOURCES "${CS1X_STANDALONE_APP}/Contents/Resources")
    add_custom_command(TARGET CS1xStandalone POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CS1X_STANDALONE_RESOURCES}"
        COMMAND "${CMAKE_COMMAND}" -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/ui/cs1x-plugin-editor.html"
            "${CS1X_STANDALONE_RESOURCES}/cs1x-plugin-editor.html"
        COMMAND "${CMAKE_COMMAND}" -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/ui/cs1x-front-panel.svg.gz"
            "${CS1X_STANDALONE_RESOURCES}/cs1x-front-panel.svg.gz"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT=${CS1X_STANDALONE_RESOURCES}/cs1x-front-panel.svg.gz"
            "-DOUTPUT=${CS1X_STANDALONE_RESOURCES}/cs1x-front-panel.svg"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DecompressGzip.cmake"
        VERBATIM
    )
endif()
