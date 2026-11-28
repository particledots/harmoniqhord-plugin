// The plugin wrapper. It talks to Logic, reads the control values, turns MIDI and panel events into engine events and hands
// the engine its blocks. It contains no sound-making code.
//
// MIDI map (Logic naming, middle C = C3 = MIDI 60; every channel):
//   C3 .. C4  (60 .. 72)  the 13 bars of the strum plate (velocity set by the Velocity control); in the 27 mode C4 does nothing
//   C1 .. B1  (36 .. 47)  chord root; a held root key plays the organ (27 mode: only Eb Bb F C G D A E B; the others do nothing)
//   C2, D2, E2 (48, 50, 52)  row keys Major, Minor, 7th (hold together for the other four chord types; none = major)
//   F2 (53), CC 123, CC 120  Instant off
// Anything else is ignored.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <harmoniqhord/Engine.h>
#include <harmoniqhord/SeqBass.h>
#include <array>
#include "Parameters.h"

namespace HqhMidi
{
    inline constexpr int kPlateFirst = 60, kPlateLast = 72;
    inline constexpr int kRootFirst = 36, kRootLast = 47;
    inline constexpr int kRowMajor = 48, kRowMinor = 50, kRowSeventh = 52;
    inline constexpr int kInstantOff = 53;
}

class HarmoniqhordAudioProcessor : public juce::AudioProcessor
{
public:
    HarmoniqhordAudioProcessor();
    ~HarmoniqhordAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return engine.tailSeconds(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    hqh::Params readParams() const;                              // what the engine is given
    const hqh::Engine& getEngine() const { return engine; }
    // The host's tempo when it gives one (0 when it does not: the Standalone, or a host without a tempo). The panel shows it
    // on the Tempo knob while "Follow host tempo" is on.
    float getHostBpm() const { return hostBpmShown.load (std::memory_order_relaxed); }

    // ---- the chord (what the plate and the organ follow) -------------------------------------------------------
    struct Chord { int root = 0; int rows = hqh::RowMajor; };
    Chord getChord() const { const int v = chordPacked.load(); return { v & 15, v >> 4 }; }
    bool isChordHeld() const { return chordHeldFlag.load(); }    // a chord button or chord key is down
    // The 27-chord mode (milestone 3): 12 bars, nine roots, one chord type at a time, one voice, chord memory.
    bool isMode27() const { return pMode != nullptr && pMode->load (std::memory_order_relaxed) > 0.5f; }

    // ---- panel events (message thread) -------------------------------------------------------------------------
    // The mouse. They reach the audio thread through a lock-free queue; the audio thread never waits.
    void guiChordDown (int root, int rows);                       // also writes the chord controls
    void guiChordUp();
    void guiPlateOn (int gate);
    void guiPlateOff (int gate);
    void guiInstantOff();
    static constexpr float kMouseVelocity = 100.0f / 127.0f;

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

    // Whether the Bass sequencer section is shown on the panel (milestone 4). A panel setting only: it is saved with the project
    // but is not a control, so it cannot be automated, and it does not decide whether the bass plays.
    bool isSeqShown() const { return seqShown.load(); }
    void setSeqShown (bool b) { seqShown = b; }

    // ---- the Sequenced bass's step lanes (milestone 4, second slice) ----------------------------------------------
    // 16 patterns of seven lanes of 16 steps (hqh::SeqPattern), each value 0 to 100. They are saved with the project (property
    // "bassSeqData") but are not controls, so they cannot be automated; the pattern that plays IS a control (Bass pattern).
    // The panel writes them on the message thread; the audio thread copies the chosen pattern once per block.
    int getSeqValue (int pattern, int lane, int step) const;
    void setSeqValue (int pattern, int lane, int step, int value);
    void resetSeqStep (int pattern, int lane, int step);              // back to the starting value of that step
    // The four edit buttons (Reverse, Inverse, Transpose, Mutate) act on the chosen pattern, once, for good; the pattern as it was is
    // kept for one Undo. (Panel only: not controls, not saved.)
    void applySeqEdit (int edit);
    void undoSeqEdit();
    bool canUndoSeqEdit() const { return seqUndoValid.load(); }
    hqh::SeqPattern copySeqPattern (int pattern) const;
    // ---- Chain (fourth slice): the patterns play one after another. Saved with the project, not controls (so not automatable).
    // plays 0 = the pattern is left out, 1 to 8 = how many bars it plays.
    bool isChainOn() const { return chainOn.load(); }
    void setChainOn (bool b) { chainOn = b; }
    int getChainPlays (int pattern) const;
    void setChainPlays (int pattern, int plays);
    int getChainNow() const { return chainNow.load (std::memory_order_relaxed); }     // the pattern the chain is playing now (-1: none)
    juce::String chainOrderText() const;                                               // for example "1·3·3·6"
    int getSeqPattern() const;                                        // the chosen pattern (the Bass pattern control), 0 to 15
    // The lane step the Sequenced bass read last, for the panel's play marker (-1: nothing is playing from the lanes).
    int getSeqPlayStep() const { return seqPlayStep.load (std::memory_order_relaxed); }
    // The notes the PITCH lane gives right now (for the panel: the note name in each step).
    int seqPitchNow (int value) const;
    int seqStepsNow() const;                                          // how many lane steps the chosen rhythm uses (16, 12 or 8)

private:
    struct GuiEvent { enum Type { PlateOn, PlateOff, ChordDown, ChordUp, InstantOff } type = PlateOn; int a = 0, b = 0; };
    void pushEvent (const GuiEvent&);
    void handleGuiEvent (const GuiEvent&);
    void handleMidi (const juce::MidiMessage&);
    void midiNoteOn (int note, float velocity);
    void midiNoteOff (int note);
    void setEffectiveChord (int root, int rows);
    void updateChordState();
    void render (juce::AudioBuffer<float>&, int start, int count);
    void allOff();

    juce::AudioProcessorValueTreeState apvts;
    hqh::Engine engine;
    std::atomic<int> zoom { kDefaultZoom };
    std::atomic<bool> seqShown { true };

    std::atomic<float> *pVolume {}, *pTune {}, *pVoice1 {}, *pVoice2 {}, *pSustain {}, *pChordVol {}, *pRoot {}, *pMajor {}, *pMinor {},
                       *pSeventh {}, *pHold {}, *pInstantOff {}, *pHeld {}, *pVelocity {}, *pOctave {}, *pTilt {}, *pSmear {},
                       *pVibRate {}, *pVibDepth {}, *pBright {}, *pChordNotes {}, *pQuality {};
    std::atomic<float> *pMode {}, *pRhythm27 {}, *pRhythm27b {};
    std::atomic<float> *pRhythmVol {}, *pTempo {}, *pTempoSync {}, *pRhythm84 {}, *pRun {}, *pSyncStart {}, *pAutoBass {}, *pBassVol {};
    std::atomic<float> *pBassVary {}, *pBassDirection {}, *pBassScale {}, *pBassNotes {}, *pBassSeed {};
    std::atomic<float> *pBassSeqOn {}, *pBassRoot {}, *pBassPattern {}, *pBassProb {}, *pBassGate {}, *pBassAccent {};
    std::array<std::atomic<std::uint8_t>, hqh::kSeqBytes> seqData;
    std::atomic<int> seqPlayStep { -1 };
    std::atomic<bool> chainOn { false };
    std::array<std::atomic<std::uint8_t>, hqh::kSeqPatterns> chainPlays;
    std::atomic<int> chainNow { -1 };
    void resetChainData();
    hqh::SeqPattern seqUndo;                       // message thread only
    int seqUndoPattern = 0;
    std::atomic<bool> seqUndoValid { false };
    std::uint64_t seqEditCounter = 0;
    void resetSeqData();
    std::atomic<float> hostBpmShown { 0.0f };
    void updateRhythm();                              // tempo, the host's position, the rhythm controls: once per block

    // audio-thread state
    std::atomic<int> chordPacked { 0 | (hqh::RowMajor << 4) };
    std::atomic<bool> chordHeldFlag { false };
    std::atomic<int> lastParamChord { -1 };           // -1: read the controls at the next block
    bool lastInstantOff = false;
    int lastModeSeen = -1;
    bool guiChordIsDown = false;
    int rowKeys = 0;
    int rootStack[12] = {};
    int rootCount = 0;
    std::vector<float> mono;
    double sampleRateNow = 48000.0;

    // panel -> audio queue
    static constexpr int kQueue = 512;
    juce::AbstractFifo fifo { kQueue };
    GuiEvent queue[kQueue];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmoniqhordAudioProcessor)
};
