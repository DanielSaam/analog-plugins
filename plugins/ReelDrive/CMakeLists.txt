juce_add_plugin(ReelDrive
    # COMPANY_NAME ("Flow") and VERSION come from the top-level CMakeLists.txt.
    DESCRIPTION "Flow Suite tape machine"
    BUNDLE_ID "com.analogplugins.reeldrive"   # macOS only; kept as is
    PLUGIN_MANUFACTURER_CODE Anpl   # shared by all our plugins
    PLUGIN_CODE Rldr                # unique per plugin, never change after release
    FORMATS VST3 Standalone
    PRODUCT_NAME "ReelDrive"
    VST3_CATEGORIES Fx Distortion
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Pre-rendered GUI images (tools/gui-render/flow_assets.py): the panel, the hero
# knob and the switches in this plugin's colour, plus the knobs and typeface it
# shares with FlowVocalStrip (same design family, rendered once).
set(FLOW_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../FlowVocalStrip/Assets")
file(GLOB REELDRIVE_ASSETS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.jpg")
foreach(style alu_dark black_dark copper_dark)
    list(APPEND REELDRIVE_ASSETS "${FLOW_ASSET_DIR}/knob_${style}.jpg" "${FLOW_ASSET_DIR}/knob_${style}_alpha.png")
endforeach()
list(APPEND REELDRIVE_ASSETS "${FLOW_ASSET_DIR}/DejaVuSansCondensed-Bold.ttf")
juce_add_binary_data(ReelDriveAssets SOURCES ${REELDRIVE_ASSETS})
set_target_properties(ReelDriveAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(ReelDrive
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

target_compile_definitions(ReelDrive
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ReelDrive
    PRIVATE
        analog::dsp
        analog::gui
        analog::plugin
        ReelDriveAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
