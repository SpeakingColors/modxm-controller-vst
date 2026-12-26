cmake_minimum_required(VERSION 3.22)
project(ModxMController VERSION 0.3.9 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The sound model, the logic and the window are pure C++; their tests need no JUCE: ctest, or `sh tests/run.sh`
enable_testing()
add_executable(model_test tests/test_model.cpp)
add_test(NAME model COMMAND model_test ${CMAKE_SOURCE_DIR}/data)
add_executable(ui_test tests/test_ui.cpp)
add_test(NAME ui COMMAND ui_test ${CMAKE_SOURCE_DIR}/data 3000)
add_executable(resampler_test tests/test_resampler.cpp)
add_test(NAME resampler COMMAND resampler_test)

# The plugin needs JUCE. CI clones it into third_party/JUCE.
if(EXISTS ${CMAKE_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt)
    add_subdirectory(third_party/JUCE)
    include(cmake/HostKeys.cmake)   # the DAW keeps the computer keyboard on Linux
    s87_host_keys(${CMAKE_SOURCE_DIR}/third_party/JUCE)
    include(FetchContent)
    # CLAP version of the plugin (MIT licensed wrapper), pinned to one commit
    FetchContent_Declare(clap_juce GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions GIT_TAG cacbc07d54a86f35c2c4430ab37cdb57b6b746da)
    FetchContent_MakeAvailable(clap_juce)

    file(GLOB MODXM_DATA ${CMAKE_SOURCE_DIR}/data/*.tsv ${CMAKE_SOURCE_DIR}/assets/fonts/*.ttf ${CMAKE_SOURCE_DIR}/assets/wood/*.jpg)
    juce_add_binary_data(ModxMControllerData SOURCES ${MODXM_DATA} assets/cat-head.svg)
    set_target_properties(ModxMControllerData PROPERTIES POSITION_INDEPENDENT_CODE ON)

    juce_add_plugin(ModxMController
        COMPANY_NAME "Studio 87"
        PLUGIN_MANUFACTURER_CODE Stu8
        PLUGIN_CODE Mx01
        BUNDLE_ID com.studio87.modxmcontroller
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
        FORMATS VST3 Standalone
        PRODUCT_NAME "MODX M Controller"
        IS_SYNTH TRUE
        IS_MIDI_EFFECT FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        VST3_CATEGORIES Instrument External
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(ModxMController PRIVATE src/Plugin.cpp)
    target_include_directories(ModxMController PRIVATE src)
    target_compile_definitions(ModxMController PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(ModxMController PRIVATE ModxMControllerData juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
    clap_juce_extensions_plugin(TARGET ModxMController CLAP_ID "com.studio87.modxmcontroller" CLAP_FEATURES instrument synthesizer)

    # The real plugin and window against the pretend synth: build with --target plugin_test, run with xvfb-run
    juce_add_console_app(plugin_test PRODUCT_NAME plugin_test NEEDS_CURL FALSE)
    target_sources(plugin_test PRIVATE tests/test_plugin.cpp)
    target_include_directories(plugin_test PRIVATE src)
    target_compile_definitions(plugin_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="MODX M Controller" JucePlugin_VersionString="test" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=1)
    target_link_libraries(plugin_test PRIVATE ModxMControllerData juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
    if(UNIX AND NOT APPLE)      # who gets the computer keyboard while the plugin window is used, with real clicks and keys: build with --target keys_test, run with xvfb-run
        juce_add_console_app(keys_test PRODUCT_NAME keys_test)
        target_sources(keys_test PRIVATE tests/linux_keys.cpp)
        target_include_directories(keys_test PRIVATE src)
        target_compile_definitions(keys_test PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="MODX M Controller" JucePlugin_VersionString="test" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=1)
        target_link_libraries(keys_test PRIVATE ModxMControllerData juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags X11 Xtst)
        set_target_properties(keys_test PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()
endif()
