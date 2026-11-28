// Every control of HarmoniQhord, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0, milestone 1) and must never
// change. Saved projects and automation refer to them. Controls for later milestones are already here (they are stored,
// and shown dimmed on the panel) so nothing has to be added in between. If something must be added one day, add it at
// the END with ParameterID version 2.
//
// Panel-only actions that are not controls: Zoom, the chord buttons' mouse down / up, the strum plate.
// Instant off is a momentary control: it is not saved with the project.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <harmoniqhord/ParamIds.h>

namespace HqhParams
{
    using namespace hqh::id;
    inline constexpr int kNumControls = hqh::kNumParams;      // 47 (45 are saved: Instant off and Start / stop are momentary)

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // The menus (shared with the panel)
    juce::StringArray rootNames();
    juce::StringArray rhythm84Names();
    juce::StringArray rhythm27Names();
    juce::StringArray directionNames();
    juce::StringArray scaleNames();
    juce::StringArray bassNotesNames();
    juce::StringArray bassRootNames();       // "Follows chord", then the twelve notes
    juce::StringArray bassPatternNames();    // "1" to "16"
}
