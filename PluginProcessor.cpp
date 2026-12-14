#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// Parameters
//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout OpenVoxAudioProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    auto add = [&p] (const char* id, const char* name, float lo, float hi, float def,
                     const char* unit = "", float skew = 1.0f)
    {
        const int dec = hi >= 100.0f ? 0 : (hi - lo >= 10.0f ? 1 : 2);
        juce::NormalisableRange<float> range (lo, hi, 0.0f, skew);
        p.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withLabel (unit)
                .withStringFromValueFunction ([dec] (float v, int) { return juce::String (v, dec); })));
    };

    add ("gate_thresh",  "Gate Threshold",  -80.f, 0.f,  -80.f, " dB");
    add ("gate_release", "Gate Release",     10.f, 500.f, 120.f, " ms", 0.5f);

    add ("hpf",          "Low Cut",          20.f, 400.f,  80.f, " Hz", 0.5f);
    add ("eq_low",       "EQ Low",          -12.f, 12.f,   0.f, " dB");
    add ("eq_pres",      "EQ Presence",     -12.f, 12.f,   0.f, " dB");
    add ("eq_air",       "EQ Air",          -12.f, 12.f,   0.f, " dB");

    add ("comp_thresh",  "Comp Threshold",  -40.f, 0.f,  -18.f, " dB");
    add ("comp_ratio",   "Comp Ratio",        1.f, 20.f,   3.f, ":1", 0.5f);
    add ("comp_attack",  "Comp Attack",       0.1f, 100.f, 8.f, " ms", 0.4f);
    add ("comp_release", "Comp Release",     10.f, 500.f, 120.f, " ms", 0.5f);
    add ("comp_makeup",  "Comp Makeup",       0.f, 18.f,   3.f, " dB");

    add ("deess_amt",    "De-ess Amount",     0.f, 1.f,    0.4f);
    add ("deess_freq",   "De-ess Frequency", 4000.f, 10000.f, 7000.f, " Hz");

    add ("drive_db",     "Drive",             0.f, 24.f,   3.f, " dB");
    add ("drive_mix",    "Drive Mix",         0.f, 1.f,    0.f);

    add ("dbl_mix",      "Double Mix",        0.f, 1.f,    0.f);

    add ("cho_mix",      "Chorus Mix",        0.f, 1.f,    0.f);
    add ("cho_rate",     "Chorus Rate",       0.1f, 5.f,   0.8f, " Hz");
    add ("cho_depth",    "Chorus Depth",      0.f, 1.f,    0.3f);

    add ("dly_time",     "Delay Time",       40.f, 1000.f, 280.f, " ms", 0.5f);
    add ("dly_fb",       "Delay Feedback",    0.f, 0.9f,   0.3f);
    add ("dly_mix",      "Delay Mix",         0.f, 1.f,    0.f);

    add ("rev_size",     "Reverb Size",       0.f, 1.f,    0.5f);
    add ("rev_damp",     "Reverb Damping",    0.f, 1.f,    0.5f);
    add ("rev_mix",      "Reverb Mix",        0.f, 1.f,    0.1f);

    add ("lim_ceil",     "Limiter Ceiling", -12.f, 0.f,   -1.f, " dB");
    add ("out_gain",     "Output Gain",     -24.f, 12.f,   0.f, " dB");

    return { p.begin(), p.end() };
}

//==============================================================================
OpenVoxAudioProcessor::OpenVoxAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "OPENVOX", createLayout())
{
}

bool OpenVoxAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == l.getMainInputChannelSet();
}

void OpenVoxAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock,
                                  (juce::uint32) juce::jmax (1, getTotalNumOutputChannels()) };

    for (auto* f : { &hpf, &lowShelf, &presence, &airShelf })
    {
        f->prepare (spec);
        f->reset();
    }
    lastHpf = -1.f; lastLow = lastPres = lastAir = 1e9f;

    comp.prepare (spec);
    makeup.prepare (spec);
    outGain.prepare (spec);
    chorus.prepare (spec);
    reverb.prepare (spec);
    limiter.prepare (spec);
    makeup.setRampDurationSeconds (0.02);
    outGain.setRampDurationSeconds (0.02);

    gateEnv = 0.f; gateGain = 1.f; dsEnv = 0.f; lastDsFreq = -1.f;
    for (auto& f : dsHp) f.reset();
    for (int c = 0; c < 2; ++c)
    {
        dbl[c].prepare ((int) (sr * 0.06));
        dly[c].prepare ((int) (sr * 1.1));
        dlyLp[c] = 0.f;
    }
    dblPhase = 0.f;
    dlyTime.reset (sr, 0.08);
    dlyTime.setCurrentAndTargetValue (get ("dly_time"));
}

//==============================================================================
void OpenVoxAudioProcessor::updateEq()
{
    const float f = get ("hpf"), l = get ("eq_low"), pr = get ("eq_pres"), a = get ("eq_air");
    if (f != lastHpf)   { *hpf.state = *Coeffs::makeHighPass (sr, f); lastHpf = f; }
    if (l != lastLow)   { *lowShelf.state = *Coeffs::makeLowShelf (sr, 200.f, 0.7f, juce::Decibels::decibelsToGain (l)); lastLow = l; }
    if (pr != lastPres) { *presence.state = *Coeffs::makePeakFilter (sr, 3500.f, 0.8f, juce::Decibels::decibelsToGain (pr)); lastPres = pr; }
    if (a != lastAir)   { *airShelf.state = *Coeffs::makeHighShelf (sr, 10000.f, 0.7f, juce::Decibels::decibelsToGain (a)); lastAir = a; }
}

void OpenVoxAudioProcessor::processGate (juce::AudioBuffer<float>& buf)
{
    const float thrDb = get ("gate_thresh");
    if (thrDb <= -79.5f) { gateGain = 1.f; return; }

    const float thr = juce::Decibels::decibelsToGain (thrDb);
    const float envRel  = std::exp (-1.0f / (0.03f * (float) sr));
    const float openCo  = 1.0f - std::exp (-1.0f / (0.002f * (float) sr));
    const float closeCo = 1.0f - std::exp (-1.0f / (get ("gate_release") * 0.001f * (float) sr));
    const int nCh = buf.getNumChannels(), n = buf.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        float peak = 0.f;
        for (int c = 0; c < nCh; ++c) peak = juce::jmax (peak, std::abs (buf.getReadPointer (c)[i]));
        gateEnv = peak > gateEnv ? peak : gateEnv * envRel;
        const float target = gateEnv > thr ? 1.f : 0.f;
        gateGain += (target - gateGain) * (target > gateGain ? openCo : closeCo);
        for (int c = 0; c < nCh; ++c) buf.getWritePointer (c)[i] *= gateGain;
    }
}

void OpenVoxAudioProcessor::processDeEss (juce::AudioBuffer<float>& buf)
{
    const float amt = get ("deess_amt");
    if (amt < 0.01f) return;

    const float freq = get ("deess_freq");
    if (freq != lastDsFreq)
    {
        for (auto& f : dsHp) f.coefficients = Coeffs::makeHighPass (sr, freq, 0.7f);
        lastDsFreq = freq;
    }

    const float thr = juce::Decibels::decibelsToGain (-30.f);
    const float atk = 1.0f - std::exp (-1.0f / (0.0005f * (float) sr));
    const float rel = 1.0f - std::exp (-1.0f / (0.04f   * (float) sr));
    const int nCh = juce::jmin (2, buf.getNumChannels()), n = buf.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        float high[2] = { 0.f, 0.f }, peak = 0.f;
        for (int c = 0; c < nCh; ++c)
        {
            high[c] = dsHp[c].processSample (buf.getReadPointer (c)[i]);
            peak = juce::jmax (peak, std::abs (high[c]));
        }
        dsEnv += (peak - dsEnv) * (peak > dsEnv ? atk : rel);
        const float gr = dsEnv > thr ? std::pow (thr / dsEnv, amt) : 1.f;
        for (int c = 0; c < nCh; ++c)
        {
            float* d = buf.getWritePointer (c);
            d[i] = (d[i] - high[c]) + high[c] * gr;   // only the sibilant band is reduced
        }
    }
}

void OpenVoxAudioProcessor::processDrive (juce::AudioBuffer<float>& buf)
{
    const float mix = get ("drive_mix");
    if (mix < 0.001f) return;
    const float g = juce::Decibels::decibelsToGain (get ("drive_db"));
    const float comp_ = 1.0f / std::sqrt (g);
    for (int c = 0; c < buf.getNumChannels(); ++c)
    {
        auto* d = buf.getWritePointer (c);
        for (int i = 0; i < buf.getNumSamples(); ++i)
            d[i] = d[i] * (1.f - mix) + std::tanh (d[i] * g) * comp_ * mix;
    }
}

void OpenVoxAudioProcessor::processDouble (juce::AudioBuffer<float>& buf)
{
    const float mix = get ("dbl_mix");
    if (mix < 0.001f) return;
    const int nCh = juce::jmin (2, buf.getNumChannels()), n = buf.getNumSamples();
    const float baseMs[2] = { 17.f, 26.f };
    const float inc = juce::MathConstants<float>::twoPi * 0.35f / (float) sr;

    for (int i = 0; i < n; ++i)
    {
        const float lfo = std::sin (dblPhase);
        dblPhase += inc; if (dblPhase > juce::MathConstants<float>::twoPi) dblPhase -= juce::MathConstants<float>::twoPi;
        for (int c = 0; c < nCh; ++c)
        {
            auto* d = buf.getWritePointer (c);
            const float ms = baseMs[c] + 1.5f * (c == 0 ? lfo : -lfo);
            const float wet = dbl[c].read (ms * 0.001f * (float) sr);
            dbl[c].write (d[i]);
            d[i] += wet * mix * 0.8f;
        }
    }
}

void OpenVoxAudioProcessor::processDelay (juce::AudioBuffer<float>& buf)
{
    const float mix = get ("dly_mix"), fb = get ("dly_fb");
    dlyTime.setTargetValue (get ("dly_time"));
    if (mix < 0.001f) { dlyTime.skip (buf.getNumSamples()); return; }

    const int nCh = juce::jmin (2, buf.getNumChannels()), n = buf.getNumSamples();
    for (int i = 0; i < n; ++i)
    {
        const float t = dlyTime.getNextValue() * 0.001f * (float) sr;
        for (int c = 0; c < nCh; ++c)
        {
            auto* d = buf.getWritePointer (c);
            const float tap = dly[c].read (c == 0 ? t : t * 1.07f);   // slight stereo offset
            dlyLp[c] += 0.35f * (tap - dlyLp[c]);                       // darker repeats
            dly[c].write (d[i] + dlyLp[c] * fb);
            d[i] += tap * mix;
        }
    }
}

//==============================================================================
void OpenVoxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    // 1. Gate
    processGate (buffer);

    // 2. EQ
    updateEq();
    hpf.process (ctx); lowShelf.process (ctx); presence.process (ctx); airShelf.process (ctx);

    // 3. Compressor
    comp.setThreshold (get ("comp_thresh"));
    comp.setRatio (get ("comp_ratio"));
    comp.setAttack (get ("comp_attack"));
    comp.setRelease (get ("comp_release"));
    comp.process (ctx);
    makeup.setGainDecibels (get ("comp_makeup"));
    makeup.process (ctx);

    // 4. De-esser, 5. Drive
    processDeEss (buffer);
    processDrive (buffer);

    // 6. Space / width
    processDouble (buffer);

    if (const float m = get ("cho_mix"); m > 0.001f)
    {
        chorus.setRate (get ("cho_rate"));
        chorus.setDepth (get ("cho_depth"));
        chorus.setCentreDelay (7.0f);
        chorus.setFeedback (0.0f);
        chorus.setMix (m * 0.6f);
        chorus.process (ctx);
    }

    processDelay (buffer);

    if (const float m = get ("rev_mix"); m > 0.001f)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = get ("rev_size");
        rp.damping  = get ("rev_damp");
        rp.wetLevel = m * 0.5f;
        rp.dryLevel = 1.0f;
        rp.width    = 1.0f;
        reverb.setParameters (rp);
        reverb.process (ctx);
    }

    // 7. Output
    outGain.setGainDecibels (get ("out_gain"));
    outGain.process (ctx);
    limiter.setThreshold (get ("lim_ceil"));
    limiter.setRelease (60.0f);
    limiter.process (ctx);

    // The JUCE limiter can overshoot slightly, so guarantee the ceiling with a final clip.
    const float ceil = juce::Decibels::decibelsToGain (get ("lim_ceil"));
    for (int c = 0; c < buffer.getNumChannels(); ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            d[i] = juce::jlimit (-ceil, ceil, d[i]);
    }
}

//==============================================================================
// Presets + text prompt
//==============================================================================
namespace
{
struct PresetDef { const char* name; std::vector<std::pair<const char*, float>> v; };

const std::vector<PresetDef>& presetTable()
{
    static const std::vector<PresetDef> t = {
        { "Init", {} },
        { "Clean Pop",      { {"eq_pres",2}, {"eq_air",3}, {"comp_ratio",3}, {"deess_amt",0.5f}, {"rev_mix",0.15f}, {"dly_mix",0.08f} } },
        { "Dark Trap",      { {"eq_low",3}, {"eq_air",-3}, {"eq_pres",1}, {"comp_ratio",4}, {"drive_db",6}, {"drive_mix",0.25f},
                              {"dbl_mix",0.3f}, {"dly_time",330}, {"dly_mix",0.15f}, {"rev_mix",0.2f} } },
        { "Wide Hyperpop",  { {"eq_air",6}, {"eq_pres",3}, {"drive_db",10}, {"drive_mix",0.4f}, {"dbl_mix",0.6f}, {"cho_mix",0.3f},
                              {"comp_ratio",5}, {"rev_mix",0.25f} } },
        { "Rage Wall",      { {"hpf",120}, {"drive_db",14}, {"drive_mix",0.6f}, {"comp_ratio",6}, {"comp_thresh",-24}, {"deess_amt",0.6f},
                              {"dbl_mix",0.2f}, {"rev_mix",0.1f}, {"out_gain",-2} } },
        { "Ballad Space",   { {"eq_air",2}, {"comp_ratio",2.5f}, {"rev_size",0.8f}, {"rev_mix",0.4f}, {"dly_time",400}, {"dly_fb",0.4f}, {"dly_mix",0.2f} } },
        { "Lo-Fi Tape",     { {"hpf",250}, {"eq_air",-8}, {"eq_pres",-2}, {"drive_db",8}, {"drive_mix",0.5f}, {"cho_mix",0.4f}, {"cho_depth",0.5f}, {"rev_mix",0.1f} } },
        { "Radio Talk",     { {"hpf",120}, {"eq_low",-2}, {"eq_pres",4}, {"comp_ratio",4}, {"deess_amt",0.5f}, {"rev_mix",0.0f} } },
    };
    return t;
}
}

int OpenVoxAudioProcessor::getNumPresets() { return (int) presetTable().size(); }
juce::String OpenVoxAudioProcessor::getPresetName (int i) { return presetTable()[(size_t) i].name; }

void OpenVoxAudioProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void OpenVoxAudioProcessor::nudge (const juce::String& id, float delta)
{
    const auto r = apvts.getParameterRange (id);
    setParam (id, juce::jlimit (r.start, r.end, apvts.getRawParameterValue (id)->load() + delta));
}

void OpenVoxAudioProcessor::loadPreset (int index)
{
    if (index < 0 || index >= getNumPresets()) return;
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, v] : presetTable()[(size_t) index].v)
        setParam (id, v);
}

// Offline, rule-based "describe the sound" helper. Starts from the current settings.
juce::String OpenVoxAudioProcessor::applyPrompt (const juce::String& text)
{
    const auto t = text.toLowerCase();
    juce::StringArray used;
    auto has = [&] (std::initializer_list<const char*> words, const char* label, auto&& fn)
    {
        for (auto* w : words)
            if (t.contains (w)) { fn(); used.add (label); return; }
    };

    has ({ "dark", "muffled" }, "dark",     [&] { nudge ("eq_air", -4); nudge ("eq_pres", -2); nudge ("eq_low", 2); });
    has ({ "bright", "air", "crisp" }, "bright", [&] { nudge ("eq_air", 4); nudge ("eq_pres", 2); });
    has ({ "warm" }, "warm",                [&] { nudge ("eq_low", 3); nudge ("eq_air", -1); nudge ("drive_mix", 0.15f); });
    has ({ "wide", "stereo", "thick" }, "wide", [&] { nudge ("dbl_mix", 0.4f); nudge ("cho_mix", 0.15f); });
    has ({ "reverb", "space", "wet", "big" }, "reverb", [&] { nudge ("rev_mix", 0.2f); nudge ("rev_size", 0.15f); });
    has ({ "echo", "delay" }, "echo",       [&] { nudge ("dly_mix", 0.2f); });
    has ({ "dirty", "gritty", "distort", "crunch" }, "gritty", [&] { nudge ("drive_db", 8); nudge ("drive_mix", 0.3f); });
    has ({ "tight", "punch" }, "tight",     [&] { nudge ("comp_ratio", 3); nudge ("comp_thresh", -4); nudge ("gate_thresh", 12); });
    has ({ "smooth", "silky" }, "smooth",   [&] { nudge ("deess_amt", 0.2f); nudge ("comp_ratio", 1); });
    has ({ "loud" }, "loud",                [&] { nudge ("comp_makeup", 3); nudge ("out_gain", 2); });
    has ({ "lofi", "lo-fi", "tape" }, "lo-fi", [&] { nudge ("hpf", 150); nudge ("eq_air", -6); nudge ("drive_mix", 0.3f); });
    has ({ "dry", "clean" }, "dry",         [&] { setParam ("rev_mix", 0.f); setParam ("dly_mix", 0.f); setParam ("drive_mix", 0.f); });

    return used.isEmpty() ? "No keywords recognised" : "Applied: " + used.joinIntoString (", ");
}

//==============================================================================
juce::AudioProcessorEditor* OpenVoxAudioProcessor::createEditor() { return new OpenVoxAudioProcessorEditor (*this); }

void OpenVoxAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void OpenVoxAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OpenVoxAudioProcessor(); }
