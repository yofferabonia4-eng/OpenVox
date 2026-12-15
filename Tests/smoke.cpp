#include "../Source/PluginProcessor.h"
#include <cstdio>
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    OpenVoxAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    int bad = 0;
    for (int preset = 0; preset < OpenVoxAudioProcessor::getNumPresets(); ++preset)
    {
        p.loadPreset (preset);
        double phase = 0; float peak = 0;
        for (int b = 0; b < 400; ++b)
        {
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer m;
            for (int i = 0; i < 512; ++i)
            {
                float env = (b % 100 < 60) ? 0.5f : 0.0f;
                float s = env * (std::sin (phase) + 0.4f * std::sin (phase * 7.3));
                float noise = (b % 100 > 20 && b % 100 < 30) ? 0.2f * (float) (rand() / (double) RAND_MAX - 0.5) : 0.f;
                phase += 2 * 3.14159265 * 220.0 / 48000.0;
                buf.setSample (0, i, s + noise); buf.setSample (1, i, s + noise);
            }
            p.processBlock (buf, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i)
            {
                float v = buf.getSample (c, i);
                if (! std::isfinite (v)) ++bad;
                peak = std::max (peak, std::abs (v));
            }
        }
        std::printf ("%-15s peak=%.3f\n", OpenVoxAudioProcessor::getPresetName (preset).toRawUTF8(), peak);
    }
    std::printf ("prompt: %s\n", p.applyPrompt ("dark wide gritty with reverb").toRawUTF8());
    std::printf ("non-finite samples: %d\n", bad);
    return bad;
}
