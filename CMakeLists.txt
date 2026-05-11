cmake_minimum_required(VERSION 3.21)

# =====================================================================
# Platform detection MUST come before project() — CMake locks in toolchain
# settings (deployment target, system name, etc.) at project() time.
# =====================================================================
option(BUILD_FOR_IOS "Build for iOS/iPadOS" OFF)

if(BUILD_FOR_IOS)
    set(CMAKE_SYSTEM_NAME iOS)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum iOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64")
else()
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
endif()

# =====================================================================
# Version. Build number is auto-incrementing from git commit count.
# =====================================================================
set(JUCETEMPLATE_VERSION_MAJOR 0)
set(JUCETEMPLATE_VERSION_MINOR 1)
set(JUCETEMPLATE_VERSION_PATCH 0)
set(JUCETEMPLATE_VERSION
    "${JUCETEMPLATE_VERSION_MAJOR}.${JUCETEMPLATE_VERSION_MINOR}.${JUCETEMPLATE_VERSION_PATCH}")

execute_process(
    COMMAND git rev-list --count HEAD
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE JUCETEMPLATE_BUILD_NUMBER
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
if(NOT JUCETEMPLATE_BUILD_NUMBER)
    set(JUCETEMPLATE_BUILD_NUMBER "1")
endif()

project(JuceTemplate VERSION ${JUCETEMPLATE_VERSION})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Silence the JUCE-on-macOS deprecation noise so warnings stay actionable.
if(APPLE)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-deprecated-declarations")
    set(CMAKE_C_FLAGS   "${CMAKE_C_FLAGS}   -Wno-deprecated-declarations")
endif()

if(BUILD_FOR_IOS)
    # TODO: Replace with your Apple Developer Team ID
    # (Xcode → Settings → Accounts shows it under your team name).
    set(DEVELOPMENT_TEAM_ID "XXXXXXXXXX" CACHE STRING "Apple Developer Team ID")
    set(CMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${DEVELOPMENT_TEAM_ID}")
    set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE  "Automatic")
    set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "iPhone Developer")
    set(CMAKE_XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
    set(CMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH "NO")
endif()

# =====================================================================
# JUCE — checked in at ./JUCE (or via your own submodule mechanism).
# =====================================================================
add_subdirectory(JUCE)

# =====================================================================
# Binary data — factory presets compiled into the plugin.
# Access at runtime via:
#     int size; const char* data = BinaryData::getNamedResource("InitPreset_preset", size);
# =====================================================================
juce_add_binary_data(TemplateResources
    HEADER_NAME BinaryData.h
    NAMESPACE   BinaryData
    SOURCES
        Resources/Presets/InitPreset.preset)

# =====================================================================
# Plugin formats: AUv3+Standalone on iOS, VST3+Standalone on desktop.
# =====================================================================
if(BUILD_FOR_IOS)
    set(PLUGIN_FORMATS AUv3 Standalone)
else()
    set(PLUGIN_FORMATS VST3 Standalone)
endif()

juce_add_plugin(JuceTemplate
    VERSION ${JUCETEMPLATE_VERSION}
    # TODO: Replace with your company name (appears in DAW menus).
    COMPANY_NAME            "Your Company"
    IS_SYNTH                TRUE
    NEEDS_MIDI_INPUT        TRUE
    NEEDS_MIDI_OUTPUT       TRUE
    IS_MIDI_EFFECT          FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    # TODO: Replace with unique 4-character codes. Apple/Steinberg use these
    # to identify your manufacturer / plugin. Must be unique across plugins.
    PLUGIN_MANUFACTURER_CODE Yurc
    PLUGIN_CODE              Jtmp
    FORMATS                 ${PLUGIN_FORMATS}
    PRODUCT_NAME            "JuceTemplate"
    # TODO: Replace with your reverse-DNS bundle ID.
    BUNDLE_ID               com.yourcompany.jucetemplate
    VST3_CATEGORIES         "Instrument|Synth"
    AU_MAIN_TYPE            "kAudioUnitType_MusicDevice"
    # Landscape-only on iOS (the template plugin assumes wide layouts).
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    IPAD_SCREEN_ORIENTATIONS   UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    REQUIRES_FULL_SCREEN     TRUE
    BACKGROUND_AUDIO_ENABLED TRUE)

juce_generate_juce_header(JuceTemplate)

# =====================================================================
# Source files. Add new .cpp / .h here as you grow the project.
# =====================================================================
target_sources(JuceTemplate PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h

    Source/StateManager.cpp
    Source/StateManager.h
    Source/DeviceManager.cpp
    Source/DeviceManager.h
    Source/Device.h

    Source/ExampleSynth.cpp
    Source/ExampleSynth.h

    Source/PresetManager.cpp
    Source/PresetManager.h

    Source/MidiLearnManager.cpp
    Source/MidiLearnManager.h
    Source/MidiMappingManager.cpp
    Source/MidiMappingManager.h
    Source/MidiCCFeedbackManager.cpp
    Source/MidiCCFeedbackManager.h

    Source/ParameterFormatter.cpp
    Source/ParameterFormatter.h
    Source/ParameterBehaviorRegistry.cpp
    Source/ParameterBehaviorRegistry.h

    Source/SmoothedParam.h
    Source/AudioSafetyUtils.h
    Source/DebugLogger.h
    Source/VarParsingHelpers.h
    Source/TimestampedCommand.h
    Source/AudioCommandQueue.h
    Source/iOSCompatibleComboBox.h)

target_include_directories(JuceTemplate PRIVATE Source)

target_compile_definitions(JuceTemplate PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_compile_definitions(JuceTemplate PRIVATE
    JUCETEMPLATE_VERSION_STRING="${JUCETEMPLATE_VERSION}"
    JUCETEMPLATE_BUILD_NUMBER="${JUCETEMPLATE_BUILD_NUMBER}")

target_link_libraries(JuceTemplate
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
        TemplateResources
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(BUILD_FOR_IOS)
    set_target_properties(JuceTemplate PROPERTIES
        XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${DEVELOPMENT_TEAM_ID}"
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE  "Automatic"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "iPhone Developer")
endif()
