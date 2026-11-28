#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr int kChunk = 2048;
}

HarmoniqhordAudioProcessor::HarmoniqhordAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", HqhParams::createLayout()),
      mono ((size_t) kChunk, 0.0f)
{
    using namespace HqhParams;
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pVolume = p (volume); pTune = p (tune); pVoice1 = p (voice1Level); pVoice2 = p (voice2Level); pSustain = p (sustain);
    pChordVol = p (chordVolume); pRoot = p (chordRoot); pMajor = p (chordMajor); pMinor = p (chordMinor);
    pSeventh = p (chordSeventh); pHold = p (chordHold); pInstantOff = p (instantOff); pHeld = p (heldNote);
    pVelocity = p (velocity); pOctave = p (plateOctave); pTilt = p (decayTilt); pSmear = p (plateSmear);
    pVibRate = p (vibratoRate); pVibDepth = p (vibratoDepth); pBright = p (brightness); pChordNotes = p (chordNotes);
    pQuality = p (quality);
    pMode = p (mode); pRhythm27 = p (rhythm27); pRhythm27b = p (rhythm27b);
    pRhythmVol = p (rhythmVolume); pTempo = p (tempo); pTempoSync = p (tempoSync); pRhythm84 = p (rhythm84);
    pRun = p (rhythmRun); pSyncStart = p (syncStart); pAutoBass = p (autoBass); pBassVol = p (bassVolume);
    pBassVary = p (bassVary); pBassDirection = p (bassDirection); pBassScale = p (bassScale); pBassNotes = p (bassNotes); pBassSeed = p (bassSeed);
    pBassSeqOn = p (bassSeqOn); pBassRoot = p (bassRoot); pBassPattern = p (bassPattern);
    pBassProb = p (bassProb); pBassGate = p (bassGate); pBassAccent = p (bassAccent);
    resetSeqData();
    resetChainData();
    engine.setParams (readParams());
    engine.prepare (48000.0);
}

hqh::Params HarmoniqhordAudioProcessor::readParams() const
{
    auto f = [] (const std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    auto i = [] (const std::atomic<float>* a) { return juce::roundToInt (a->load (std::memory_order_relaxed)); };
    hqh::Params P;
    P.volume = f (pVolume); P.tuneCents = f (pTune); P.voice1 = f (pVoice1); P.voice2 = f (pVoice2);
    P.sustain = f (pSustain); P.chordVolume = f (pChordVol); P.velocity = f (pVelocity); P.decayTilt = f (pTilt);
    P.smear = f (pSmear); P.vibratoRate = f (pVibRate); P.vibratoDepth = f (pVibDepth); P.brightness = f (pBright);
    P.rhythmVolume = f (pRhythmVol); P.bassVolume = f (pBassVol);
    P.mode27 = i (pMode) == 1 ? 1 : 0;
    P.heldNote = i (pHeld); P.plateOctave = i (pOctave); P.chordNotes = i (pChordNotes); P.quality = i (pQuality);
    return P;
}

bool HarmoniqhordAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void HarmoniqhordAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateNow = sampleRate;
    engine.setParams (readParams());
    engine.prepare (sampleRate);                     // allocates here, never on the audio thread
    engine.snapSmoothers();
    lastParamChord = -1;                              // the controls' chord is read at the first block
    lastModeSeen = -1;
    rowKeys = 0;
    rootCount = 0;
    guiChordIsDown = false;
    lastInstantOff = pInstantOff->load() > 0.5f;
    const auto c = getChord();
    engine.setChord (c.root, c.rows);
    updateChordState();
}

// ------------------------------------------------------------------------------------------------ step lanes

void HarmoniqhordAudioProcessor::resetSeqData()
{
    for (int pat = 0; pat < hqh::kSeqPatterns; ++pat)
    {
        const hqh::SeqPattern d (pat);
        for (int l = 0; l < hqh::kSeqLanes; ++l)
            for (int st = 0; st < hqh::kSeqSteps; ++st)
                seqData[(size_t) hqh::seqIndex (pat, l, st)].store (d.v[l][st], std::memory_order_relaxed);
    }
}

int HarmoniqhordAudioProcessor::getSeqValue (int pattern, int lane, int step) const
{
    if (pattern < 0 || pattern >= hqh::kSeqPatterns || lane < 0 || lane >= hqh::kSeqLanes || step < 0 || step >= hqh::kSeqSteps) return 0;
    return seqData[(size_t) hqh::seqIndex (pattern, lane, step)].load (std::memory_order_relaxed);
}

void HarmoniqhordAudioProcessor::setSeqValue (int pattern, int lane, int step, int value)
{
    if (pattern < 0 || pattern >= hqh::kSeqPatterns || lane < 0 || lane >= hqh::kSeqLanes || step < 0 || step >= hqh::kSeqSteps) return;
    seqData[(size_t) hqh::seqIndex (pattern, lane, step)].store ((std::uint8_t) hqh::seqClamp (lane, value), std::memory_order_relaxed);
}

void HarmoniqhordAudioProcessor::resetSeqStep (int pattern, int lane, int step)
{
    if (pattern < 0 || pattern >= hqh::kSeqPatterns || lane < 0 || lane >= hqh::kSeqLanes || step < 0 || step >= hqh::kSeqSteps) return;
    setSeqValue (pattern, lane, step, hqh::SeqPattern (pattern).v[lane][step]);
}

hqh::SeqPattern HarmoniqhordAudioProcessor::copySeqPattern (int pattern) const
{
    hqh::SeqPattern out;
    const int p = juce::jlimit (0, hqh::kSeqPatterns - 1, pattern);
    for (int l = 0; l < hqh::kSeqLanes; ++l)
        for (int st = 0; st < hqh::kSeqSteps; ++st)
            out.v[l][st] = seqData[(size_t) hqh::seqIndex (p, l, st)].load (std::memory_order_relaxed);
    return out;
}

void HarmoniqhordAudioProcessor::applySeqEdit (int edit)
{
    if (edit < 0 || edit >= hqh::kSeqNumEdits) return;
    const int pat = getSeqPattern();
    auto p = copySeqPattern (pat);
    seqUndo = p; seqUndoPattern = pat; seqUndoValid = true;
    // how many notes the PITCH bar can land on: 7 for the chord, more for a scale (the same pool the bass line reads)
    int pool[25];
    const auto c = getChord();
    const bool useScale = juce::roundToInt (pBassNotes->load (std::memory_order_relaxed)) == 1;
    const int n = hqh::seqPitchPool (c.rows, useScale, juce::jlimit (0, hqh::kNumScales - 1, juce::roundToInt (pBassScale->load (std::memory_order_relaxed))), pool);
    hqh::seqApplyEdit (p, edit, seqStepsNow(), n, (std::uint64_t) juce::Time::getMillisecondCounterHiRes() * 7919ULL + (++seqEditCounter) * 104729ULL);
    for (int l = 0; l < hqh::kSeqLanes; ++l)
        for (int st = 0; st < hqh::kSeqSteps; ++st)
            setSeqValue (pat, l, st, p.v[l][st]);
}

void HarmoniqhordAudioProcessor::undoSeqEdit()
{
    if (! seqUndoValid.load()) return;
    for (int l = 0; l < hqh::kSeqLanes; ++l)
        for (int st = 0; st < hqh::kSeqSteps; ++st)
            setSeqValue (seqUndoPattern, l, st, seqUndo.v[l][st]);
    seqUndoValid = false;
}

void HarmoniqhordAudioProcessor::resetChainData()
{
    chainOn = false;
    for (auto& c : chainPlays) c.store (0, std::memory_order_relaxed);
}

int HarmoniqhordAudioProcessor::getChainPlays (int pattern) const
{
    if (pattern < 0 || pattern >= hqh::kSeqPatterns) return 0;
    return chainPlays[(size_t) pattern].load (std::memory_order_relaxed);
}

void HarmoniqhordAudioProcessor::setChainPlays (int pattern, int plays)
{
    if (pattern < 0 || pattern >= hqh::kSeqPatterns) return;
    chainPlays[(size_t) pattern].store ((std::uint8_t) juce::jlimit (0, hqh::kChainMaxPlays, plays), std::memory_order_relaxed);
}

juce::String HarmoniqhordAudioProcessor::chainOrderText() const
{
    juce::StringArray parts;
    for (int i = 0; i < hqh::kSeqPatterns; ++i)
        for (int n = 0; n < getChainPlays (i); ++n) parts.add (juce::String (i + 1));
    return parts.isEmpty() ? juce::String ("-") : parts.joinIntoString (juce::String::fromUTF8 ("\xc2\xb7"));
}

int HarmoniqhordAudioProcessor::getSeqPattern() const
{
    return juce::jlimit (0, hqh::kSeqPatterns - 1, juce::roundToInt (pBassPattern->load (std::memory_order_relaxed)));
}

int HarmoniqhordAudioProcessor::seqPitchNow (int value) const
{
    const auto c = getChord();
    const int root = juce::roundToInt (pBassRoot->load (std::memory_order_relaxed)) - 1;       // the control's 0 = follows the chord
    return hqh::seqPitchMidi (value, c.root, c.rows, juce::roundToInt (pBassNotes->load (std::memory_order_relaxed)) == 1,
                              juce::jlimit (0, hqh::kNumScales - 1, juce::roundToInt (pBassScale->load (std::memory_order_relaxed))),
                              juce::jlimit (-1, 11, root));
}

int HarmoniqhordAudioProcessor::seqStepsNow() const
{
    const bool m27 = isMode27();
    const int n = m27 ? hqh::kNumRhythms27 : hqh::kNumRhythms84;
    const int a = juce::jlimit (0, n - 1, juce::roundToInt ((m27 ? pRhythm27 : pRhythm84)->load (std::memory_order_relaxed)));
    return juce::jlimit (1, hqh::kSeqSteps, hqh::patternDef (m27, a).steps);
}

// ------------------------------------------------------------------------------------------------ rhythm

// The tempo is the Tempo knob, or the host's tempo when "Follow host tempo" is on and the host gives one. When the host is
// also playing and gives its position, the rhythm is locked to that position (its beats are the host's beats); otherwise it
// runs free from the moment Start is pressed.
void HarmoniqhordAudioProcessor::updateRhythm()
{
    double hostBpm = 0.0, ppq = 0.0;
    bool havePpq = false, playing = false;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto b = pos->getBpm()) hostBpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; havePpq = true; }
            playing = pos->getIsPlaying();
        }
    const bool follow = pTempoSync->load() > 0.5f;
    const bool haveTempo = hostBpm >= 1.0 && hostBpm <= 1000.0;
    hostBpmShown.store (haveTempo ? (float) hostBpm : 0.0f, std::memory_order_relaxed);

    hqh::RhythmSettings s;
    s.mode27 = isMode27();
    if (s.mode27)
    {
        s.pattern = juce::jlimit (0, hqh::kNumRhythms27 - 1, juce::roundToInt (pRhythm27->load()));
        s.pattern2 = juce::jlimit (0, hqh::kNumRhythms27, juce::roundToInt (pRhythm27b->load())) - 1;      // 0 = None
    }
    else
        s.pattern = juce::jlimit (0, hqh::kNumRhythms84 - 1, juce::roundToInt (pRhythm84->load()));
    s.run = pRun->load() > 0.5f;
    s.syncStart = pSyncStart->load() > 0.5f;
    s.autoBass = pAutoBass->load() > 0.5f;
    s.bass.vary = juce::jlimit (0.0f, 1.0f, pBassVary->load());
    s.bass.direction = juce::jlimit (0, hqh::kNumDirections - 1, juce::roundToInt (pBassDirection->load()));
    s.bass.scale = juce::jlimit (0, hqh::kNumScales - 1, juce::roundToInt (pBassScale->load()));
    s.bass.notes = juce::roundToInt (pBassNotes->load()) == 1 ? hqh::BassNotesScale : hqh::BassNotesChord;
    s.bass.seed = juce::jlimit (0, hqh::kBassSeedMax, juce::roundToInt (pBassSeed->load()));
    s.bass.scaleRoot = juce::jlimit (-1, 11, juce::roundToInt (pBassRoot->load()) - 1);          // the control's 0 = follows the chord
    s.bass.seqOn = pBassSeqOn->load() > 0.5f;
    s.bass.prob = juce::jlimit (0.0f, 1.0f, pBassProb->load());
    s.bass.gateAmt = juce::jlimit (0.0f, 1.0f, pBassGate->load());
    s.bass.accentAmt = juce::jlimit (0.0f, 1.0f, pBassAccent->load());
    if (s.bass.seqOn) s.bass.seq = copySeqPattern (getSeqPattern());                              // (112 values, once per block)
    {
        std::uint8_t total = 0;
        for (int i = 0; i < hqh::kSeqPatterns; ++i) { s.bass.chainPlays[i] = (std::uint8_t) getChainPlays (i); total = (std::uint8_t) juce::jmin (255, total + s.bass.chainPlays[i]); }
        s.bass.chainOn = s.bass.seqOn && chainOn.load() && total > 0;
        if (s.bass.chainOn)                                                                       // (all 16 patterns, only while the chain is on)
            for (int i = 0; i < hqh::kSeqPatterns; ++i) if (s.bass.chainPlays[i] > 0) s.bass.chainPats[i] = copySeqPattern (i);
    }
    s.bpm = (follow && haveTempo) ? hostBpm : (double) pTempo->load();
    engine.setHostTransport (follow && playing && havePpq, ppq * 4.0);      // (ppq counts quarter notes; steps are sixteenths)
    engine.setRhythm (s);
}

// ------------------------------------------------------------------------------------------------ chord

void HarmoniqhordAudioProcessor::setEffectiveChord (int root, int rows)
{
    root = ((root % 12) + 12) % 12;
    rows = hqh::normaliseRows (rows);
    if (isMode27())
    {
        if (! hqh::root27Available (root)) return;       // the OM-27 has no such button: nothing changes
        rows = hqh::single27 (rows);                      // one button type at a time
    }
    chordPacked.store (root | (rows << 4));
    engine.setChord (root, rows);
}

void HarmoniqhordAudioProcessor::updateChordState()
{
    const bool held = guiChordIsDown || rootCount > 0;
    const bool active = held || pHold->load() > 0.5f;       // Chord hold off: a chord counts only while a button or key is down
    chordHeldFlag.store (held);
    engine.setChordState (held, active);
}

void HarmoniqhordAudioProcessor::allOff()
{
    engine.instantOff();
}

// ------------------------------------------------------------------------------------------------ panel events

void HarmoniqhordAudioProcessor::pushEvent (const GuiEvent& e)
{
    const auto w = fifo.write (1);
    if (w.blockSize1 > 0)      queue[w.startIndex1] = e;
    else if (w.blockSize2 > 0) queue[w.startIndex2] = e;       // (full: the event is dropped, never blocks)
}

void HarmoniqhordAudioProcessor::guiChordDown (int root, int rows)
{
    root = ((root % 12) + 12) % 12;
    rows = hqh::normaliseRows (rows);
    if (isMode27())
    {
        if (! hqh::root27Available (root)) return;
        rows = hqh::single27 (rows);
    }
    chordPacked.store (root | (rows << 4));                    // the panel shows it at once
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    };
    set (HqhParams::chordRoot, (float) root);
    set (HqhParams::chordMajor, (rows & hqh::RowMajor) ? 1.0f : 0.0f);
    set (HqhParams::chordMinor, (rows & hqh::RowMinor) ? 1.0f : 0.0f);
    set (HqhParams::chordSeventh, (rows & hqh::RowSeventh) ? 1.0f : 0.0f);
    GuiEvent e; e.type = GuiEvent::ChordDown; e.a = root; e.b = rows;
    pushEvent (e);
}

void HarmoniqhordAudioProcessor::guiChordUp()          { GuiEvent e; e.type = GuiEvent::ChordUp; pushEvent (e); }
void HarmoniqhordAudioProcessor::guiPlateOn (int gate)  { GuiEvent e; e.type = GuiEvent::PlateOn;  e.a = gate; pushEvent (e); }
void HarmoniqhordAudioProcessor::guiPlateOff (int gate) { GuiEvent e; e.type = GuiEvent::PlateOff; e.a = gate; pushEvent (e); }
void HarmoniqhordAudioProcessor::guiInstantOff()        { GuiEvent e; e.type = GuiEvent::InstantOff; pushEvent (e); }

void HarmoniqhordAudioProcessor::handleGuiEvent (const GuiEvent& e)
{
    switch (e.type)
    {
        case GuiEvent::PlateOn:    engine.gateOn (e.a, kMouseVelocity); break;
        case GuiEvent::PlateOff:   engine.gateOff (e.a); break;
        case GuiEvent::ChordDown:  guiChordIsDown = true; setEffectiveChord (e.a, e.b); updateChordState(); engine.chordPressed(); break;
        case GuiEvent::ChordUp:    guiChordIsDown = false; updateChordState(); break;
        case GuiEvent::InstantOff: allOff(); break;
    }
}

// ------------------------------------------------------------------------------------------------ MIDI

namespace
{
    int rowsOf (int keys) { return hqh::normaliseRows (keys); }
}

void HarmoniqhordAudioProcessor::midiNoteOn (int note, float velocity)
{
    using namespace HqhMidi;
    if (note >= kPlateFirst && note <= kPlateLast)
    {
        engine.gateOn (note - kPlateFirst, velocity);
    }
    else if (note >= kRootFirst && note <= kRootLast)
    {
        const int root = note - kRootFirst;
        if (isMode27() && ! hqh::root27Available (root)) return;   // no such button on the OM-27
        for (int i = 0; i < rootCount; ++i)                       // pressed again without a release: move it to the top
            if (rootStack[i] == root) { for (int j = i; j + 1 < rootCount; ++j) rootStack[j] = rootStack[j + 1]; --rootCount; break; }
        rootStack[rootCount++] = root;
        setEffectiveChord (root, rowsOf (rowKeys));
        updateChordState();
        engine.chordPressed();                                    // a Sync start begins with the chord
    }
    else if (note == kRowMajor || note == kRowMinor || note == kRowSeventh)
    {
        rowKeys |= note == kRowMajor ? hqh::RowMajor : (note == kRowMinor ? hqh::RowMinor : hqh::RowSeventh);
        if (rootCount > 0) setEffectiveChord (rootStack[rootCount - 1], rowsOf (rowKeys));
    }
    else if (note == kInstantOff)
    {
        allOff();
    }
}

void HarmoniqhordAudioProcessor::midiNoteOff (int note)
{
    using namespace HqhMidi;
    if (note >= kPlateFirst && note <= kPlateLast)
    {
        engine.gateOff (note - kPlateFirst);
    }
    else if (note >= kRootFirst && note <= kRootLast)
    {
        const int root = note - kRootFirst;
        for (int i = 0; i < rootCount; ++i)
            if (rootStack[i] == root) { for (int j = i; j + 1 < rootCount; ++j) rootStack[j] = rootStack[j + 1]; --rootCount; break; }
        if (rootCount > 0) setEffectiveChord (rootStack[rootCount - 1], rowsOf (rowKeys));    // another root key is still down
        updateChordState();                                       // (with none left the chord stays; Chord hold decides)
    }
    else if (note == kRowMajor || note == kRowMinor || note == kRowSeventh)
    {
        rowKeys &= ~(note == kRowMajor ? hqh::RowMajor : (note == kRowMinor ? hqh::RowMinor : hqh::RowSeventh));
        if (rootCount > 0) setEffectiveChord (rootStack[rootCount - 1], rowsOf (rowKeys));
    }
}

void HarmoniqhordAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                         midiNoteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                   midiNoteOff (m.getNoteNumber());     // (a note-on with velocity 0 is a note-off)
    else if (m.isAllNotesOff() || m.isAllSoundOff()) allOff();
}

// ------------------------------------------------------------------------------------------------ audio

void HarmoniqhordAudioProcessor::render (juce::AudioBuffer<float>& buffer, int start, int count)
{
    const int channels = buffer.getNumChannels();
    while (count > 0)
    {
        const int n = juce::jmin (count, kChunk);
        engine.process (mono.data(), n);
        for (int c = 0; c < channels; ++c)
            juce::FloatVectorOperations::copy (buffer.getWritePointer (c) + start, mono.data(), n);
        start += n;
        count -= n;
    }
}

void HarmoniqhordAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() == 0 || numSamples == 0) { midi.clear(); return; }

    engine.setParams (readParams());

    // A change of mode: the chord is read again in the new mode's terms (nine roots and one type at a time in the 27 mode).
    {
        const int m = isMode27() ? 1 : 0;
        if (m != lastModeSeen)
        {
            if (lastModeSeen != -1)
            {
                const auto c = getChord();
                setEffectiveChord (c.root, c.rows);
            }
            lastModeSeen = m;
        }
    }

    // The chord controls (automation, a loaded project, the panel): when they change, the plate follows them.
    {
        const int root = juce::jlimit (0, 11, juce::roundToInt (pRoot->load()));
        int rows = 0;
        if (pMajor->load() > 0.5f)   rows |= hqh::RowMajor;
        if (pMinor->load() > 0.5f)   rows |= hqh::RowMinor;
        if (pSeventh->load() > 0.5f) rows |= hqh::RowSeventh;
        const int packed = root | (hqh::normaliseRows (rows) << 4);
        if (packed != lastParamChord.load())
        {
            lastParamChord.store (packed);
            setEffectiveChord (root, rows);
        }
    }
    updateRhythm();                                                    // (before the events: a chord press may start a Sync start)
    const bool instantNow = pInstantOff->load() > 0.5f;
    if (instantNow && ! lastInstantOff) allOff();
    lastInstantOff = instantNow;

    // the panel's mouse
    {
        const auto r = fifo.read (fifo.getNumReady());
        for (int i = 0; i < r.blockSize1; ++i) handleGuiEvent (queue[r.startIndex1 + i]);
        for (int i = 0; i < r.blockSize2; ++i) handleGuiEvent (queue[r.startIndex2 + i]);
    }
    updateChordState();                                                // (Chord hold may have changed)

    // MIDI, sample-accurate: render up to each event, then apply it
    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (pos, numSamples, meta.samplePosition);
        if (t > pos) { render (buffer, pos, t - pos); pos = t; }
        handleMidi (meta.getMessage());
    }
    render (buffer, pos, numSamples - pos);
    midi.clear();
    // where the Sequenced bass is on its lanes (for the panel's marker)
    {
        const bool playing = pBassSeqOn->load() > 0.5f && pAutoBass->load() > 0.5f && engine.rhythmState().running();
        const int chainPat = playing ? engine.rhythmState().stats().lastBassPat : -1;
        chainNow.store (chainPat, std::memory_order_relaxed);
        // the marker only shows on the lanes of the pattern that is playing (with the chain on, that may not be the chosen one)
        seqPlayStep.store (playing && (chainPat < 0 || chainPat == getSeqPattern()) ? engine.rhythmState().stats().lastBassIdx : -1, std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* HarmoniqhordAudioProcessor::createEditor()
{
    return new HarmoniqhordAudioProcessorEditor (*this);
}

// ------------------------------------------------------------------------------------------------ saved projects

void HarmoniqhordAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("bassSeqShown", seqShown.load() ? 1 : 0, nullptr);
    {
        // the step lanes of the 16 patterns: 1792 bytes as hex text (not controls, so not in the parameter list)
        std::uint8_t bytes[hqh::kSeqBytes];
        for (int i = 0; i < hqh::kSeqBytes; ++i) bytes[i] = seqData[(size_t) i].load (std::memory_order_relaxed);
        state.setProperty ("bassSeqData", "2:" + juce::String::toHexString (bytes, hqh::kSeqBytes, 0), nullptr);
        std::uint8_t plays[hqh::kSeqPatterns];
        for (int i = 0; i < hqh::kSeqPatterns; ++i) plays[i] = (std::uint8_t) getChainPlays (i);
        state.setProperty ("bassChainOn", chainOn.load() ? 1 : 0, nullptr);
        state.setProperty ("bassChainPlays", juce::String::toHexString (plays, hqh::kSeqPatterns, 0), nullptr);
    }
    // the chord as it is now (a chord played from MIDI keys is kept), and Instant off is never saved
    const auto c = getChord();
    const bool useEffective = lastParamChord.load() != -1;       // (before the first block the controls are the truth)
    for (int i = state.getNumChildren(); --i >= 0;)
    {
        auto child = state.getChild (i);
        const auto id = child["id"].toString();
        auto put = [&] (float v) { child.setProperty ("value", (double) v, nullptr); };
        if (id == HqhParams::instantOff || id == HqhParams::rhythmRun) state.removeChild (i, nullptr);   // momentary: never saved
        else if (! useEffective) {}
        else if (id == HqhParams::chordRoot)     put ((float) c.root);
        else if (id == HqhParams::chordMajor)    put ((c.rows & hqh::RowMajor) ? 1.0f : 0.0f);
        else if (id == HqhParams::chordMinor)    put ((c.rows & hqh::RowMinor) ? 1.0f : 0.0f);
        else if (id == HqhParams::chordSeventh)  put ((c.rows & hqh::RowSeventh) ? 1.0f : 0.0f);
    }
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void HarmoniqhordAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            setSeqShown (tree.hasProperty ("bassSeqShown") ? ((int) tree["bassSeqShown"] != 0) : true);       // (projects from before milestone 4: shown)
            // the step lanes: a project from before the second slice has none (the starting patterns); anything unreadable is ignored
            resetSeqData();
            if (tree.hasProperty ("bassSeqData"))
            {
                const auto text = tree["bassSeqData"].toString();
                juce::MemoryBlock mb;
                if (text.startsWith ("2:"))
                {
                    mb.loadFromHexString (text.substring (2));
                    if ((int) mb.getSize() == hqh::kSeqBytes)
                        for (int i = 0; i < hqh::kSeqBytes; ++i)
                            seqData[(size_t) i].store ((std::uint8_t) hqh::seqClamp (i / hqh::kSeqSteps % hqh::kSeqLanes, (int) ((const std::uint8_t*) mb.getData())[i]), std::memory_order_relaxed);
                }
                else if (text.startsWith ("1:"))           // a project from 0.5.0: four lanes; the new lanes start at their defaults
                {
                    mb.loadFromHexString (text.substring (2));
                    if ((int) mb.getSize() == hqh::kSeqBytesV1)
                    {
                        std::uint8_t out[hqh::kSeqBytes];
                        hqh::seqUpgradeV1 ((const std::uint8_t*) mb.getData(), out);
                        for (int i = 0; i < hqh::kSeqBytes; ++i) seqData[(size_t) i].store (out[i], std::memory_order_relaxed);
                    }
                }
            }
            // the chain: a project from before 0.7.0 has none (off, no plays)
            resetChainData();
            if (tree.hasProperty ("bassChainOn")) chainOn = (int) tree["bassChainOn"] != 0;
            if (tree.hasProperty ("bassChainPlays"))
            {
                juce::MemoryBlock mb;
                mb.loadFromHexString (tree["bassChainPlays"].toString());
                if ((int) mb.getSize() == hqh::kSeqPatterns)
                    for (int i = 0; i < hqh::kSeqPatterns; ++i) setChainPlays (i, (int) ((const std::uint8_t*) mb.getData())[i]);
            }
            if (auto* prm = apvts.getParameter (HqhParams::instantOff)) prm->setValueNotifyingHost (0.0f);
            if (auto* prm = apvts.getParameter (HqhParams::rhythmRun)) prm->setValueNotifyingHost (0.0f);      // a project never opens with the drums running
            // the plate follows the chord that was saved
            const int root = juce::jlimit (0, 11, juce::roundToInt (pRoot->load()));
            int rows = 0;
            if (pMajor->load() > 0.5f)   rows |= hqh::RowMajor;
            if (pMinor->load() > 0.5f)   rows |= hqh::RowMinor;
            if (pSeventh->load() > 0.5f) rows |= hqh::RowSeventh;
            chordPacked.store (root | (hqh::normaliseRows (rows) << 4));
            lastParamChord.store (-1);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HarmoniqhordAudioProcessor();
}
