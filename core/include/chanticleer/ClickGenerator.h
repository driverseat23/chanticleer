#pragma once

// A metronome click: a short pitched blip on every beat, higher on the first beat of
// each bar. This is the Phase 0 placeholder sound that proves audio reaches the
// speakers in both the standalone app and the VST3 plugin.
//
// Real-time safe (CLAUDE.md rule 4): process() never allocates, locks, logs or
// touches files. All set-up happens in prepare().

namespace chanticleer
{

class ClickGenerator
{
public:
    // Call before playback, and again whenever the sample rate changes.
    void prepare (double sampleRate) noexcept;

    void setTempo (double beatsPerMinute) noexcept;
    void setBeatsPerBar (int beats) noexcept;     // clicks from one accent to the next
    void setClicksPerBeat (int clicks) noexcept;  // of the tempo's beats

    // Starts the next click immediately (beat 1 of a bar).
    void reset() noexcept;

    // Adds the click into a mono buffer of numSamples samples.
    void process (float* output, int numSamples) noexcept;

    // For a click driven by the step sequencer: start one click now, then render
    // only the sounding click (no beats of its own).
    void trigger (bool accented) noexcept { startClick (accented); }
    void render (float* output, int numSamples) noexcept;

    double getSampleRate() const noexcept { return sampleRate; }
    double getSamplesPerBeat() const noexcept { return samplesPerBeat; } // from click to click

private:
    void updateBeatLength() noexcept;
    void startClick (bool accented) noexcept;

    double sampleRate = 48000.0;
    double tempo = 120.0;
    int beatsPerBar = 4;
    int clicksPerBeat = 1;

    double samplesPerBeat = 24000.0;
    double samplesUntilNextBeat = 0.0;
    int beatInBar = 0;

    // The click currently sounding.
    int clickSamplesLeft = 0;
    int clickLengthSamples = 0;
    double phase = 0.0;
    double phaseIncrement = 0.0;
    double envelope = 0.0;
    double envelopeDecay = 0.0;
    float clickGain = 0.0f;
};

} // namespace chanticleer
