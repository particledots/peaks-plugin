# 1) upk_compare: the untouched firmware (firmware/) against the plugin's engine, sample by sample. No JUCE.
if(UPK_BUILD_TESTS)
    add_executable(upk_compare
        Compare.cpp
        firmware/peaks/resources.cc
        firmware/peaks/drums/bass_drum.cc
        firmware/peaks/drums/snare_drum.cc
        firmware/peaks/drums/high_hat.cc
        firmware/peaks/drums/fm_drum.cc
        firmware/stmlib/utils/random.cc
    )
    target_include_directories(upk_compare PRIVATE firmware)
    target_compile_definitions(upk_compare PRIVATE TEST)     # the firmware's own switch for building on a computer
    target_link_libraries(upk_compare PRIVATE upk_engine)
    add_test(NAME firmware-comparison COMMAND upk_compare)

    add_executable(upk_compare_mod
        ModCompare.cpp
        firmware/peaks/processors.cc
        firmware/peaks/resources.cc
        firmware/peaks/modulations/lfo.cc
        firmware/peaks/modulations/multistage_envelope.cc
        firmware/peaks/pulse_processor/pulse_shaper.cc
        firmware/peaks/pulse_processor/pulse_randomizer.cc
        firmware/peaks/number_station/number_station.cc
        firmware/peaks/drums/bass_drum.cc
        firmware/peaks/drums/snare_drum.cc
        firmware/peaks/drums/high_hat.cc
        firmware/peaks/drums/fm_drum.cc
        firmware/stmlib/utils/random.cc
    )
    target_include_directories(upk_compare_mod PRIVATE firmware)
    target_compile_definitions(upk_compare_mod PRIVATE TEST)
    target_link_libraries(upk_compare_mod PRIVATE upk_engine)
    add_test(NAME modulation-comparison COMMAND upk_compare_mod)

    set(frozen frozen/0.1.0)
    add_executable(upk_frozen_drums
        FrozenDrums.cpp
        ${frozen}/src/DrumEngine.cpp
        ${frozen}/src/fw/bass_drum.cpp
        ${frozen}/src/fw/snare_drum.cpp
        ${frozen}/src/fw/high_hat.cpp
        ${frozen}/src/fw/fm_drum.cpp
        ${frozen}/src/fw/resources.cpp
    )
    target_include_directories(upk_frozen_drums PRIVATE ${frozen}/include)
    target_link_libraries(upk_frozen_drums PRIVATE upk_engine)
    add_test(NAME frozen-drums COMMAND upk_frozen_drums)
endif()

# 2) UpkCheck: the plugin layer of both plugins (controls, saved state, notes, buttons, the panels) without a host.
#    It compiles the plugins' own source files, so what it checks is what Logic gets.
if(UPK_BUILD_CHECK)
    juce_add_console_app(UpkCheck PRODUCT_NAME "UpkCheck")
    target_sources(UpkCheck PRIVATE
        Check.cpp
        ../plugin/Source/Params.cpp
        ../plugin/Source/Processor.cpp
        ../plugin/Source/DrumsProcessor.cpp
        ../plugin/Source/ModProcessor.cpp
        ../plugin/Source/Controls.cpp
        ../plugin/Source/Panel.cpp
    )
    target_include_directories(UpkCheck PRIVATE ../plugin/Source)
    target_compile_definitions(UpkCheck PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_ALSA=0
        JUCE_JACK=0
        JUCE_MODAL_LOOPS_PERMITTED=0
        UPK_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
        UPK_VERSION="${PROJECT_VERSION}"
        JucePlugin_Name="Unofficial Peaks"
        JucePlugin_VersionString="${PROJECT_VERSION}"
    )
    target_link_libraries(UpkCheck
        PRIVATE
            upk_engine
            UpkFonts
            juce::juce_audio_processors
            juce::juce_gui_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()
