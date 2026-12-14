#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

// Small circular delay line with linear interpolation.
struct DelayBuf
{
    std::vector<float> buf;
    int w = 0;
    void prepare (int maxSamples) { buf.assign ((size_t) maxSamples + 4, 0.0f); w = 0; }
    void write (float x) { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    float read (float d) const
    {
        const int n = (int) buf.size();
        float rp = (float) w - d;
        while (rp < 0.0f) rp += (float) n;
        int i0 = (int) rp; float f = rp - (float) i0;
        if (i0 >= n) i0 -= n;
        int i1 = i0 + 1; if (i1 >= n) i1 = 0;
        return buf[(size_t) i0] * (1.0f - f) + buf[(size_t) i1] * f;
    }
};

class OpenVoxAudioProcessor : public juce::AudioProcessor
{
public:
    OpenVoxAudioProcessor();
    ~OpenVoxAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "OpenVox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Presets and the text prompt ("dark wide reverb")
    static int getNumPresets();
    static juce::String getPresetName (int index);
    void loadPreset (int index);
    juce::String applyPrompt (const juce::String& text);

private:
    float get (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float value);
    void nudge (const juce::String& id, float delta);

    using Filter = juce::dsp::IIR::Filter<float>;
    using Coeffs = juce::dsp::IIR::Coefficients<float>;

    void processGate (juce::AudioBuffer<float>&);
    void processDeEss (juce::AudioBuffer<float>&);
    void processDrive (juce::AudioBuffer<float>&);
    void processDouble (juce::AudioBuffer<float>&);
    void processDelay (juce::AudioBuffer<float>&);
    void updateEq();

    double sr = 44100.0;

    juce::dsp::ProcessorDuplicator<Filter, Coeffs> hpf, lowShelf, presence, airShelf;
    float lastHpf = -1.f, lastLow = 1e9f, lastPres = 1e9f, lastAir = 1e9f;

    juce::dsp::Compressor<float> comp;
    juce::dsp::Gain<float> makeup, outGain;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Reverb reverb;
    juce::dsp::Limiter<float> limiter;

    // gate
    float gateEnv = 0.f, gateGain = 1.f;
    // de-esser
    Filter dsHp[2];
    float dsEnv = 0.f, lastDsFreq = -1.f;
    // doubler
    DelayBuf dbl[2];
    float dblPhase = 0.f;
    // delay
    DelayBuf dly[2];
    float dlyLp[2] { 0.f, 0.f };
    juce::SmoothedValue<float> dlyTime;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OpenVoxAudioProcessor)
};
