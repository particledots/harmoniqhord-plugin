# The HarmoniQhord plugin wrapper: what Logic sees (AU / VST3 / Standalone), the controls and the panel.
# The sound itself lives in ../engine.
#
# The identifiers below were chosen once, for the first build, and must never change
# (Logic finds saved projects' plugins by them).

juce_add_plugin(Harmoniqhord
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.harmoniqhord
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Hqhd
    FORMATS                     AU VST3 Standalone
    PRODUCT_NAME                "HarmoniQhord"
    PLUGIN_NAME                 "HarmoniQhord"
    DESCRIPTION                 "Strum-and-chord instrument (inspired by an early-1980s touch-plate instrument; original sound, not affiliated)"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Synth
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
)

target_sources(Harmoniqhord PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(Harmoniqhord PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Harmoniqhord
    PRIVATE
        harmoniqhord_engine
        HarmoniqhordFonts
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
