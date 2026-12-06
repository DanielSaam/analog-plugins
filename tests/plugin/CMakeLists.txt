# Processor-level integration tests. Links against the plugin's shared code target
# (`BusComp`), which already contains the JUCE modules compiled with the plugin config.
add_executable(BusCompTests BusCompTests.cpp)
target_link_libraries(BusCompTests PRIVATE BusComp analog::dsp)
# Same include paths and JUCE module config as the plugin, without compiling the modules twice.
target_include_directories(BusCompTests PRIVATE $<TARGET_PROPERTY:BusComp,INCLUDE_DIRECTORIES>)
target_compile_definitions(BusCompTests PRIVATE $<TARGET_PROPERTY:BusComp,COMPILE_DEFINITIONS>)
add_test(NAME BusCompTests COMMAND BusCompTests)

# Loads the built VST3 bundle like a DAW would.
juce_add_console_app(HostCheck PRODUCT_NAME "HostCheck")
target_sources(HostCheck PRIVATE HostCheck.cpp)
target_compile_definitions(HostCheck PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
target_link_libraries(HostCheck PRIVATE
    juce::juce_audio_processors
    juce::juce_gui_basics
    juce::juce_recommended_config_flags)

add_dependencies(HostCheck BusComp_VST3)
add_test(NAME BusComp_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:BusComp_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")

# FlowVocalStrip
add_executable(FlowVocalStripTests FlowVocalStripTests.cpp)
target_link_libraries(FlowVocalStripTests PRIVATE FlowVocalStrip analog::dsp)
target_include_directories(FlowVocalStripTests PRIVATE $<TARGET_PROPERTY:FlowVocalStrip,INCLUDE_DIRECTORIES>)
target_compile_definitions(FlowVocalStripTests PRIVATE $<TARGET_PROPERTY:FlowVocalStrip,COMPILE_DEFINITIONS>)
add_test(NAME FlowVocalStripTests COMMAND FlowVocalStripTests)

add_dependencies(HostCheck FlowVocalStrip_VST3)
add_test(NAME FlowVocalStrip_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:FlowVocalStrip_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")

# EchoDeck
add_executable(EchoDeckTests EchoDeckTests.cpp)
target_link_libraries(EchoDeckTests PRIVATE EchoDeck analog::dsp)
target_include_directories(EchoDeckTests PRIVATE $<TARGET_PROPERTY:EchoDeck,INCLUDE_DIRECTORIES>)
target_compile_definitions(EchoDeckTests PRIVATE $<TARGET_PROPERTY:EchoDeck,COMPILE_DEFINITIONS>)
add_test(NAME EchoDeckTests COMMAND EchoDeckTests)

add_dependencies(HostCheck EchoDeck_VST3)
add_test(NAME EchoDeck_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:EchoDeck_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")

# VerbTank
add_executable(VerbTankTests VerbTankTests.cpp)
target_link_libraries(VerbTankTests PRIVATE VerbTank analog::dsp)
target_include_directories(VerbTankTests PRIVATE $<TARGET_PROPERTY:VerbTank,INCLUDE_DIRECTORIES>)
target_compile_definitions(VerbTankTests PRIVATE $<TARGET_PROPERTY:VerbTank,COMPILE_DEFINITIONS>)
add_test(NAME VerbTankTests COMMAND VerbTankTests)

add_dependencies(HostCheck VerbTank_VST3)
add_test(NAME VerbTank_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:VerbTank_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")

# MasterStrip
add_executable(MasterStripTests MasterStripTests.cpp)
target_link_libraries(MasterStripTests PRIVATE MasterStrip analog::dsp)
target_include_directories(MasterStripTests PRIVATE $<TARGET_PROPERTY:MasterStrip,INCLUDE_DIRECTORIES>)
target_compile_definitions(MasterStripTests PRIVATE $<TARGET_PROPERTY:MasterStrip,COMPILE_DEFINITIONS>)
add_test(NAME MasterStripTests COMMAND MasterStripTests)

add_dependencies(HostCheck MasterStrip_VST3)
add_test(NAME MasterStrip_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:MasterStrip_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
