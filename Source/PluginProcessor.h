#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "dsp/Recorder.h"
#include "ParamDefs.h"

class GlisAudioProcessor final : public juce::AudioProcessor,
                                 private juce::AudioProcessorParameter::Listener,
                                 private juce::Timer
{
public:
    GlisAudioProcessor();
    ~GlisAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    glis::Engine& getEngine() { return engine; }

    float getPlain (const std::string& id) const { return paramMap.at (id)->load(); }
    /** Sets a parameter as one complete move (the host sees it, undo records it). */
    void setParamPlain (const juce::String& id, float plain);
    /** Sets many parameters as one step: one undo entry, and the host sees each change. */
    void setParamsAsOne (const std::vector<std::pair<juce::String, float>>& values);

    /** Wraps many small changes (a drag across the time lane) into one undo step. */
    void beginEdit();
    void endEdit();

    // ---- the time lane
    /** The lane as nodes. A set made before 0.4 has none, so its 32 points come back as the fewest nodes that
        play them exactly (nothing is written until you edit). */
    glis::LaneNodes getNodes() const;
    bool hasNodes() const { return getPlain ("nodes") > 0.5f; }
    /** Writes the lane's nodes (only what changed). Wrap a drag in beginEdit()/endEdit() for one undo step. */
    void writeNodes (const glis::LaneNodes& nodes);
    /** Every node parameter for these nodes, for one-step changes (RANDOMISE, SHAPES). */
    static std::vector<std::pair<juce::String, float>> nodePairs (const glis::LaneNodes& nodes);
    void clearLane();
    void flipLane();
    /** Puts a curve from the SHAPES library on the lane (one undo step). */
    void loadShape (int index);
    void clearChops();
    int getShapeIndex() const;

    // ---- 0.5: the FAST, SLOW, STOP and REVERSE lanes (lane 0 to 3). Heights: 0 does nothing, 1 is all of it.
    glis::LaneNodes getFxNodes (int lane) const;
    void writeFxNodes (int lane, const glis::LaneNodes& nodes);
    static std::vector<std::pair<juce::String, float>> fxNodePairs (int lane, const glis::LaneNodes& nodes);
    void clearFxLane (int lane);
    void flipFxLane (int lane);

    // ---- 0.5: chop steps. A cell past the steps there are plays them again; changing one past 32 makes 64.
    int chopLength() const;
    int chopAt (int cell) const;
    void setChop (int cell, int kind);

    // ---- 0.5: pad rows, one 1/8 step at a time
    bool padStep (int move, int step) const;
    void setPadStep (int move, int step, bool on);
    int padHits() const;
    void clearPadRows();
    /** Writes the pad rows as a MIDI clip on the pad keys, for dragging into your DAW. */
    juce::Result writePadRowsMidi (juce::File& made);
    /** A new seed for the GLITCH. */
    void rollGlitch();

    // ---- 0.5: SIMPLE or FULL. Each set remembers its view; sets made before 0.5 open in FULL.
    bool isSimpleView() const { return apvts.state.getProperty ("view", "full").toString() == "simple"; }
    void setSimpleView (bool simple) { apvts.state.setProperty ("view", simple ? "simple" : "full", nullptr); }
    /** A pad on the screen: down or up (in LATCH mode a press toggles it). */
    void padPress (int move, bool down);

    // ---- presets
    struct PresetInfo { juce::String name, category, tag; int factoryIndex = -1; juce::File file; };
    const std::vector<PresetInfo>& getPresets() const { return presets; }
    void refreshUserPresets();
    void loadPreset (int index);
    void stepPreset (int delta);
    /** Saves the current settings as your own preset. Returns an empty string, or what went wrong. */
    juce::String saveUserPreset (const juce::String& name);
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "Init").toString(); }
    juce::String getPresetTag() const;
    int getPresetIndex() const;
    static juce::File presetFolder();

    // ---- RANDOMISE, which leaves the locked parts alone
    void randomise();
    bool isLocked (int group) const { return (bool) apvts.state.getProperty (juce::Identifier (juce::String ("lock_") + glis::lockName (group)), false); }
    void setLocked (int group, bool b) { apvts.state.setProperty (juce::Identifier (juce::String ("lock_") + glis::lockName (group)), b, nullptr); }

    // ---- snapshots A to D
    int getActiveSnapshot() const { return juce::jlimit (0, 3, (int) apvts.state.getProperty ("snapshot", 0)); }
    bool snapshotHasData (int i) const;
    void selectSnapshot (int i);
    void copySnapshotTo (int i);

    // ---- undo and redo
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo();
    void redo();

    // ---- MIDI learn: press LEARN, move a control on the screen, then turn a knob on your keyboard
    void setLearning (bool on);
    bool isLearning() const { return learning.load(); }
    /** The control waiting for a knob, or -1. */
    int getLearnTarget() const { return learnTarget.load(); }
    /** Arms one control for MIDI learn (from its right-click menu). */
    void learnFor (const juce::String& paramId);
    void forget (const juce::String& paramId);
    void clearMidiMap();
    /** The CC number that moves a control, or -1. */
    int ccFor (const juce::String& paramId) const;
    /** The next key you play becomes the first pad key (SPINBACK). */
    void learnPadKey (bool on) { learningKey = on; }
    bool isLearningKey() const { return learningKey.load(); }
    /** Goes up whenever a key plays a move, for the screen. */
    int getKeyHits() const { return keyHits.load(); }
    /** Goes up with every note that reaches GLIS, pad key or not, so the screen can show MIDI is arriving. */
    int getNoteHits() const { return noteHits.load(); }
    int getLastNote() const { return lastNote.load(); }

    glis::EngineParams readParams() const;

    // ---- drag-out: the last pattern you heard, as a WAV file for your DAW
    /** Writes the last whole pattern (or the last stretch of sound) to a WAV in bounceFolder(). Message thread. */
    juce::Result bounceForDrag (juce::File& made);
    const glis::Recorder& getRecorder() const { return recorder; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    using Values = std::vector<float>;   // every parameter's plain value, in paramDefs() order
    using Pairs = std::vector<std::pair<std::string, float>>;
    Values captureValues() const;
    void applyValues (const Values& v, bool keepSession);
    void applyPresetValues (const Pairs& v);
    void pushUndo (Values before, juce::String beforeName = {});
    juce::ValueTree snapshotTree (int i, bool create);
    void saveMidiMap();
    void loadMidiMap();

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override;
    void timerCallback() override;

    glis::Engine engine;
    glis::Recorder recorder;
    std::unordered_map<std::string, std::atomic<float>*> paramMap;
    std::atomic<float>* p (const std::string& id) const { return paramMap.at (id); }
    juce::Array<juce::RangedAudioParameter*> params;

    std::vector<PresetInfo> presets;
    struct UndoEntry { Values values; juce::String name; };
    std::vector<UndoEntry> undoStack, redoStack;
    Values gestureStart;
    int gestureDepth = 0;
    bool applyingBulk = false;
    juce::Random random;
    std::array<bool, glis::kNumMoves> padTouching {};
    float proc_chopCopy (int i) const;

    // MIDI learn (the audio thread reads the map and queues moves; the message thread applies them)
    std::atomic<bool> learning { false }, learningKey { false };
    std::atomic<int> learnTarget { -1 }, learnedCc { -1 }, learnedKey { -1 }, keyHits { 0 }, noteHits { 0 }, lastNote { -1 };
    std::array<std::atomic<int>, 128> ccToParam;
    struct CcMove { int param; float value; };
    std::array<CcMove, 256> ccQueue {};
    juce::AbstractFifo ccFifo { 256 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlisAudioProcessor)
};
