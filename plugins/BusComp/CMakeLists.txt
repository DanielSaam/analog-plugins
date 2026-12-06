juce_add_plugin(BusComp
    # COMPANY_NAME ("Flow") and VERSION come from the top-level CMakeLists.txt.
    DESCRIPTION "Flow Suite bus compressor"
    BUNDLE_ID "com.analogplugins.buscomp"   # macOS only; kept as is
    PLUGIN_MANUFACTURER_CODE Anpl   # 4 chars, at least one upper-case; shared by all our plugins
    PLUGIN_CODE Bcmp                # 4 chars, exactly one upper-case; unique per plugin
    FORMATS VST3 Standalone
    PRODUCT_NAME "BusComp"
    VST3_CATEGORIES Fx Dynamics
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Pre-rendered GUI images (tools/gui-render/flow_assets.py): the panel and the
# hero knob in this plugin's colour, plus the knobs and typeface it shares with
# FlowVocalStrip (same design family, rendered once).
set(FLOW_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../FlowVocalStrip/Assets")
file(GLOB BUSCOMP_ASSETS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.jpg")
foreach(style alu_dark black_dark red_dark gold_dark copper_dark)
    list(APPEND BUSCOMP_ASSETS "${FLOW_ASSET_DIR}/knob_${style}.jpg" "${FLOW_ASSET_DIR}/knob_${style}_alpha.png")
endforeach()
list(APPEND BUSCOMP_ASSETS "${FLOW_ASSET_DIR}/DejaVuSansCondensed-Bold.ttf")
juce_add_binary_data(BusCompAssets SOURCES ${BUSCOMP_ASSETS})
set_target_properties(BusCompAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(BusComp
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

target_compile_definitions(BusComp
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(BusComp
    PRIVATE
        analog::dsp
        analog::gui
        analog::plugin
        BusCompAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
