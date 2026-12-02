#include "Bounce.h"

namespace glis
{
juce::File bounceFolder()
{
    auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    if (! music.isDirectory()) music = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    auto dir = music.getChildFile ("McEastlandAudio").getChildFile ("GLIS Bounces");
    if (dir.createDirectory().wasOk() && dir.hasWriteAccess()) return dir;
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GLIS Bounces");
    tmp.createDirectory();
    return tmp;
}

juce::String bounceFileName (const juce::String& presetName, const Recorder::Take& take, juce::Time when)
{
    juce::String name = "GLIS";
    const auto preset = presetName.trim();
    if (preset.isNotEmpty() && preset != "Init") name << " " << preset;
    const double rounded = std::round (take.bpm * 10.0) / 10.0;
    name << " " << (std::abs (rounded - std::round (rounded)) < 0.01 ? juce::String ((int) std::round (rounded)) : juce::String (rounded, 1)) << "bpm";
    if (take.wholePattern) name << " " << take.bars << (take.bars == 1 ? " bar" : " bars");
    name << " " << when.formatted ("%H%M%S");
    return juce::File::createLegalFileName (name) + ".wav";
}

juce::Result writeBounce (const Recorder::Take& take, const juce::File& file)
{
    if (take.empty()) return juce::Result::fail ("Nothing has played through GLIS yet.");
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> out = file.createOutputStream();
    if (out == nullptr) return juce::Result::fail ("Couldn't write to " + file.getParentDirectory().getFullPathName());

    auto options = juce::AudioFormatWriterOptions{}
                       .withSampleRate (take.sampleRate)
                       .withNumChannels (2)
                       .withBitsPerSample (24);
    if (take.wholePattern)
    {
        // tempo and length in the file's loop info, for apps that read it
        const double beats = (double) take.length() / take.sampleRate * take.bpm / 60.0;
        options = options.withMetadata (juce::WavAudioFormat::acidTempo, juce::String (take.bpm, 3))
                         .withMetadata (juce::WavAudioFormat::acidBeats, juce::String ((int) std::lround (beats)))
                         .withMetadata (juce::WavAudioFormat::acidNumerator, juce::String (take.numerator))
                         .withMetadata (juce::WavAudioFormat::acidDenominator, juce::String (take.denominator))
                         .withMetadata (juce::WavAudioFormat::acidStretch, "1")
                         .withMetadata (juce::WavAudioFormat::acidOneShot, "0");
    }
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (out, options);
    if (writer == nullptr) return juce::Result::fail ("Couldn't make a WAV file.");
    const float* chans[] = { take.left.data(), take.right.data() };
    if (! writer->writeFromFloatArrays (chans, 2, take.length())) return juce::Result::fail ("Couldn't finish writing the WAV file.");
    writer.reset();
    return juce::Result::ok();
}
} // namespace glis
