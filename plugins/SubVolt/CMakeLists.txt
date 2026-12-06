juce_add_plugin(SubVolt
    # COMPANY_NAME ("Flow") and VERSION come from the top-level CMakeLists.txt.
    DESCRIPTION "Flow Suite analog synthesizer"
    BUNDLE_ID "com.analogplugins.subvolt"   # macOS only
    PLUGIN_MANUFACTURER_CODE Anpl   # shared by all our plugins
    PLUGIN_CODE Sbvt                # unique per plugin, never change after release
    FORMATS VST3 Standalone
    PRODUCT_NAME "SubVolt"
    VST3_CATEGORIES Instrument Synth
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Pre-rendered GUI images (tools/gui-render/flow_assets.py): the panel, the hero
# knob and the switches in this plugin's colour, plus the knobs and typeface it
# shares with FlowVocalStrip (same design family, rendered once).
set(FLOW_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../FlowVocalStrip/Assets")
file(GLOB SUBVOLT_ASSETS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.jpg")
foreach(style alu_dark black_dark)
    list(APPEND SUBVOLT_ASSETS "${FLOW_ASSET_DIR}/knob_${style}.jpg" "${FLOW_ASSET_DIR}/knob_${style}_alpha.png")
endforeach()
list(APPEND SUBVOLT_ASSETS "${FLOW_ASSET_DIR}/DejaVuSansCondensed-Bold.ttf")
juce_add_binary_data(SubVoltAssets SOURCES ${SUBVOLT_ASSETS})
set_target_properties(SubVoltAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(SubVolt
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

target_compile_definitions(SubVolt
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(SubVolt
    PRIVATE
        analog::dsp
        analog::gui
        analog::plugin
        SubVoltAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
