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

    /** Wraps many small changes (painting a row of blocks) into one undo step. */
    void beginEdit();
    void endEdit();

    // ---- 0.6: the SEQUENCER's painted blocks
    /** The blocks as they are now (message thread). */
    const glis::Blocks& getBlocks() const { return blocksMsg; }
    /** Puts new blocks in place. Outside beginEdit()/endEdit() it is one undo step of its own. */
    void setBlocks (const glis::Blocks& b);
    void clearBlocks();
    /** Mutes or unmutes an effect's row (its blocks stay, they just don't play). */
    void toggleRowMute (int row);
    /** The SEQUENCER's dice: two to four new blocks, as one undo step. */
    void newBlocks();

    // ---- the PADS
    /** A pad on the screen: down or up (in LATCH mode a press switches it on or off). */
    void padPress (int fx, bool down);
    /** New dice for the GLITCH and the SHUFFLE: a new seed, with LOCK on so you hear it every time. */
    void rollGlitch();
    void rollShuffle();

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

    // ---- 0.7: REC, your pad pushes recorded into the SEQUENCER
    bool isRecArmed() const { return getPlain ("act_rec") > 0.5f; }
    void toggleRec();
    /** 0 off, 1 waiting for the top of the pattern, 2 recording. */
    int getRecState() const { return engine.recStateNow.load(); }
    /** Where a held pad's block began in this pass (in 1/32 cells), or -1. */
    float recOpenCell (int row) const { return row >= 0 && row < glis::kNumFx ? recOpen[(size_t) row] : -1.0f; }
    /** Which pass of the pattern REC is on (1, 2, ...), or 0. */
    int getRecPass() const { return recPassNo; }
    /** Turns what the engine heard into blocks. The timer calls it; tests call it straight. */
    void pollRecording();
    /** Takes the last recorded pass back out (the pass you're in, if it has anything yet). */
    void undoTake();
    bool canUndoTake() const { return (recInPass && blocksMsg != passBefore) || ! takes.empty(); }

    glis::EngineParams readParams() const;

    // ---- drag-out: the last pattern you heard, as a WAV file for your DAW
    /** Writes the last whole pattern (or the last stretch of sound) to a WAV in bounceFolder(). Message thread. */
    juce::Result bounceForDrag (juce::File& made);
    const glis::Recorder& getRecorder() const { return recorder; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    using Values = std::vector<float>;   // every parameter's plain value, in paramDefs() order
    using Pairs = std::vector<std::pair<std::string, float>>;
    /** Everything a sound is: its settings and its blocks. */
    struct Snap { Values values; std::string blocks; bool operator== (const Snap& o) const { return values == o.values && blocks == o.blocks; } };
    glis::Blocks randomBlocks();
    Values captureValues() const;
    Snap captureAll() const { return { captureValues(), blocksMsg.toString() }; }
    void applyValues (const Values& v, bool keepSession);
    void applyAll (const Snap& s, bool keepSession);
    void applyPresetValues (const Pairs& v, const std::string& blocks);
    /** Puts blocks in place for the screen, the saved state and the audio thread, without an undo step. */
    void putBlocks (const glis::Blocks& b);
    /** Turns a set made before 0.6 into blocks (its snapshots too) and drops the old settings. */
    static void convertOldState (juce::ValueTree& tree);
    void pushUndo (Snap before, juce::String beforeName = {});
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
    struct UndoEntry { Snap snap; juce::String name; };
    std::vector<UndoEntry> undoStack, redoStack;
    Snap gestureStart;
    int gestureDepth = 0;
    bool applyingBulk = false;
    juce::Random random;
    std::array<bool, glis::kNumFx> padTouching {};

    // the blocks: the screen's copy, and the audio thread's, handed over under a lock the audio thread never waits on
    glis::Blocks blocksMsg, blocksShared, blocksAudio;
    juce::SpinLock blocksLock;
    std::atomic<bool> blocksDirty { false };

    // REC
    void finishPass();
    void forgetTakes();
    void commitRec (int row, float from, float to, int cells);
    std::array<float, glis::kNumFx> recOpen {};
    std::array<bool, glis::kNumFx> recTouched {};
    bool recInPass = false;
    int recPassNo = 0;
    glis::Blocks passBefore;
    struct Take { glis::Blocks before, after; };
    std::vector<Take> takes;
    int recIndex = -1, undoTakeIndex = -1;
    std::vector<float> ccLast;

    // MIDI learn (the audio thread reads the map and queues moves; the message thread applies them)
    std::atomic<bool> learning { false };
    std::atomic<int> learnTarget { -1 }, learnedCc { -1 };
    std::array<std::atomic<int>, 128> ccToParam;
    struct CcMove { int param; float value; };
    std::array<CcMove, 256> ccQueue {};
    juce::AbstractFifo ccFifo { 256 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlisAudioProcessor)
};
