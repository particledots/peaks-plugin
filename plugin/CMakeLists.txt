# The two plugins Logic sees, from one engine and one panel:
#   Unofficial Peaks      an AU instrument (type aumu): the drum voices
#   Unofficial Peaks Mod  an AU MIDI effect (type aumi): the modulation functions
#
# The identifiers below were chosen once, for the first build, and must never change
# (Logic finds saved projects' plugins by them).

set(UPK_SOURCES
    Source/Params.cpp
    Source/Processor.cpp
    Source/DrumsProcessor.cpp
    Source/ModProcessor.cpp
    Source/Controls.cpp
    Source/Panel.cpp
)

juce_add_plugin(UnofficialPeaks
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.unofficialpeaks
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 PkDr
    FORMATS                     AU VST3
    PRODUCT_NAME                "Unofficial Peaks"
    PLUGIN_NAME                 "Unofficial Peaks"
    DESCRIPTION                 "Two drum voices (from the open-source Peaks firmware; not affiliated)"
    IS_SYNTH                    TRUE
    IS_MIDI_EFFECT              FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Drum
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
)

juce_add_plugin(UnofficialPeaksMod
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.unofficialpeaksmod
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 PkMd
    FORMATS                     AU
    PRODUCT_NAME                "Unofficial Peaks Mod"
    PLUGIN_NAME                 "Unofficial Peaks Mod"
    DESCRIPTION                 "Modulation MIDI effect (from the open-source Peaks firmware; not affiliated)"
    IS_SYNTH                    FALSE
    IS_MIDI_EFFECT              TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    AU_MAIN_TYPE                kAudioUnitType_MIDIProcessor
)

target_sources(UnofficialPeaks    PRIVATE ${UPK_SOURCES} Source/DrumsPlugin.cpp)
target_sources(UnofficialPeaksMod PRIVATE ${UPK_SOURCES} Source/ModPlugin.cpp)

foreach(target UnofficialPeaks UnofficialPeaksMod)
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
    )
    target_compile_definitions(${target} PRIVATE UPK_VERSION="${PROJECT_VERSION}")
    target_link_libraries(${target}
        PRIVATE
            upk_engine
            UpkFonts
            juce::juce_audio_processors
            juce::juce_gui_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endforeach()
