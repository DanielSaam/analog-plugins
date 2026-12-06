juce_add_plugin(FlowVocalStrip
    COMPANY_NAME "Analog Plugins"
    BUNDLE_ID "com.analogplugins.flowvocalstrip"
    PLUGIN_MANUFACTURER_CODE Anpl   # shared by all our plugins
    PLUGIN_CODE Fvsp                # unique per plugin, never change after release
    FORMATS VST3 Standalone
    PRODUCT_NAME "FlowVocalStrip"
    VST3_CATEGORIES Fx Dynamics EQ
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(FlowVocalStrip
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

target_compile_definitions(FlowVocalStrip
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(FlowVocalStrip
    PRIVATE
        analog::dsp
        analog::gui
        analog::plugin
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
