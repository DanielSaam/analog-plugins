add_executable(analog_dsp_tests
    TestMain.cpp
    SvfTests.cpp
    CompressorTests.cpp
    SaturationTests.cpp
    GateClipperTests.cpp
    VocalChainTests.cpp
    VuBallisticsTests.cpp
    TapeDelayTests.cpp
    PlateReverbTests.cpp
    MasteringTests.cpp
    TapeMachineTests.cpp
    DoublerTests.cpp
    SynthTests.cpp)

target_link_libraries(analog_dsp_tests PRIVATE analog::dsp)

if(MSVC)
    target_compile_options(analog_dsp_tests PRIVATE /W4 /permissive-)
else()
    target_compile_options(analog_dsp_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

add_test(NAME analog_dsp_tests COMMAND analog_dsp_tests)
