# Processor-level integration tests. Links against the plugin's shared code target
# (`BusComp`), which already contains the JUCE modules compiled with the plugin config.
add_executable(BusCompTests BusCompTests.cpp)
target_link_libraries(BusCompTests PRIVATE BusComp analog::dsp)
# Same include paths and JUCE module config as the plugin, without compiling the modules twice.
target_include_directories(BusCompTests PRIVATE $<TARGET_PROPERTY:BusComp,INCLUDE_DIRECTORIES>)
target_compile_definitions(BusCompTests PRIVATE $<TARGET_PROPERTY:BusComp,COMPILE_DEFINITIONS>)
add_test(NAME BusCompTests COMMAND BusCompTests)

# Loads the built VST3 bundle like a DAW would, and checks maker, suite version and the
# plugin's ID. The ID (last argument) is what saved sessions use to find the plugin: never change it.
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
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:BusComp_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 7d2b1c0e)

# FlowVocalStrip
add_executable(FlowVocalStripTests FlowVocalStripTests.cpp)
target_link_libraries(FlowVocalStripTests PRIVATE FlowVocalStrip analog::dsp)
target_include_directories(FlowVocalStripTests PRIVATE $<TARGET_PROPERTY:FlowVocalStrip,INCLUDE_DIRECTORIES>)
target_compile_definitions(FlowVocalStripTests PRIVATE $<TARGET_PROPERTY:FlowVocalStrip,COMPILE_DEFINITIONS>)
add_test(NAME FlowVocalStripTests COMMAND FlowVocalStripTests)

add_dependencies(HostCheck FlowVocalStrip_VST3)
add_test(NAME FlowVocalStrip_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:FlowVocalStrip_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 813e220e)

# EchoDeck
add_executable(EchoDeckTests EchoDeckTests.cpp)
target_link_libraries(EchoDeckTests PRIVATE EchoDeck analog::dsp)
target_include_directories(EchoDeckTests PRIVATE $<TARGET_PROPERTY:EchoDeck,INCLUDE_DIRECTORIES>)
target_compile_definitions(EchoDeckTests PRIVATE $<TARGET_PROPERTY:EchoDeck,COMPILE_DEFINITIONS>)
add_test(NAME EchoDeckTests COMMAND EchoDeckTests)

add_dependencies(HostCheck EchoDeck_VST3)
add_test(NAME EchoDeck_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:EchoDeck_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 802b1309)

# WaterVerb
add_executable(WaterVerbTests WaterVerbTests.cpp)
target_link_libraries(WaterVerbTests PRIVATE WaterVerb analog::dsp)
target_include_directories(WaterVerbTests PRIVATE $<TARGET_PROPERTY:WaterVerb,INCLUDE_DIRECTORIES>)
target_compile_definitions(WaterVerbTests PRIVATE $<TARGET_PROPERTY:WaterVerb,COMPILE_DEFINITIONS>)
add_test(NAME WaterVerbTests COMMAND WaterVerbTests)

add_dependencies(HostCheck WaterVerb_VST3)
add_test(NAME WaterVerb_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:WaterVerb_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 923c2500)

# MasterStrip
add_executable(MasterStripTests MasterStripTests.cpp)
target_link_libraries(MasterStripTests PRIVATE MasterStrip analog::dsp)
target_include_directories(MasterStripTests PRIVATE $<TARGET_PROPERTY:MasterStrip,INCLUDE_DIRECTORIES>)
target_compile_definitions(MasterStripTests PRIVATE $<TARGET_PROPERTY:MasterStrip,COMPILE_DEFINITIONS>)
add_test(NAME MasterStripTests COMMAND MasterStripTests)

add_dependencies(HostCheck MasterStrip_VST3)
add_test(NAME MasterStrip_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:MasterStrip_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 883b230e)

# ReelDrive
add_executable(ReelDriveTests ReelDriveTests.cpp)
target_link_libraries(ReelDriveTests PRIVATE ReelDrive analog::dsp)
target_include_directories(ReelDriveTests PRIVATE $<TARGET_PROPERTY:ReelDrive,INCLUDE_DIRECTORIES>)
target_compile_definitions(ReelDriveTests PRIVATE $<TARGET_PROPERTY:ReelDrive,COMPILE_DEFINITIONS>)
add_test(NAME ReelDriveTests COMMAND ReelDriveTests)

add_dependencies(HostCheck ReelDrive_VST3)
add_test(NAME ReelDrive_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:ReelDrive_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 8d341310)

# TwinTrack
add_executable(TwinTrackTests TwinTrackTests.cpp)
target_link_libraries(TwinTrackTests PRIVATE TwinTrack analog::dsp)
target_include_directories(TwinTrackTests PRIVATE $<TARGET_PROPERTY:TwinTrack,INCLUDE_DIRECTORIES>)
target_compile_definitions(TwinTrackTests PRIVATE $<TARGET_PROPERTY:TwinTrack,COMPILE_DEFINITIONS>)
add_test(NAME TwinTrackTests COMMAND TwinTrackTests)

add_dependencies(HostCheck TwinTrack_VST3)
add_test(NAME TwinTrack_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:TwinTrack_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 8f3f2309)

# SubVolt
add_executable(SubVoltTests SubVoltTests.cpp)
target_link_libraries(SubVoltTests PRIVATE SubVolt analog::dsp)
target_include_directories(SubVoltTests PRIVATE $<TARGET_PROPERTY:SubVolt,INCLUDE_DIRECTORIES>)
target_compile_definitions(SubVoltTests PRIVATE $<TARGET_PROPERTY:SubVolt,COMPILE_DEFINITIONS>)
add_test(NAME SubVoltTests COMMAND SubVoltTests)

add_dependencies(HostCheck SubVolt_VST3)
add_test(NAME SubVolt_HostCheck
    COMMAND HostCheck "$<GENEX_EVAL:$<TARGET_PROPERTY:SubVolt_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            Flow ${PROJECT_VERSION} 8e2a2512)
