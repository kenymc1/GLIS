#pragma once
// GLIS - turns a drag-out take into a WAV file your DAW can take.
#include <juce_audio_formats/juce_audio_formats.h>
#include "Recorder.h"

namespace glis
{
/** Where drag-outs are kept: Music/McEastlandAudio/GLIS Bounces (so a DAW set that uses one still finds it later). */
juce::File bounceFolder();

/** "GLIS Scratch Hands 128bpm 2 bars 143205.wav" */
juce::String bounceFileName (const juce::String& presetName, const Recorder::Take& take, juce::Time when);

/** Writes the take as a 24-bit stereo WAV. A whole pattern also gets its tempo and length in the file. */
juce::Result writeBounce (const Recorder::Take& take, const juce::File& file);
} // namespace glis
