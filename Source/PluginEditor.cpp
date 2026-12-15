#include "PluginEditor.h"

namespace
{
const juce::Colour kBg      { 0xff0f0f0f };
const juce::Colour kPanel   { 0xff181818 };
const juce::Colour kAccent  { 0xffff8a3d };
}

OpenVoxAudioProcessorEditor::OpenVoxAudioProcessorEditor (OpenVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    laf.setColour (juce::Slider::rotarySliderFillColourId, kAccent);
    laf.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2c2c2c));
    laf.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    laf.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    laf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    laf.setColour (juce::Label::textColourId, juce::Colour (0xffaaaaaa));
    laf.setColour (juce::TextButton::buttonColourId, kAccent);
    laf.setColour (juce::TextButton::textColourOffId, juce::Colours::black);
    setLookAndFeel (&laf);

    struct Def { const char* section; int row; std::vector<std::pair<const char*, const char*>> knobs; };
    const std::vector<Def> defs = {
        { "Gate", 0, { {"gate_thresh","Thresh"}, {"gate_release","Release"} } },
        { "EQ", 0, { {"hpf","Low cut"}, {"eq_low","Low"}, {"eq_pres","Presence"}, {"eq_air","Air"} } },
        { "Compressor", 0, { {"comp_thresh","Thresh"}, {"comp_ratio","Ratio"}, {"comp_attack","Attack"},
                             {"comp_release","Release"}, {"comp_makeup","Makeup"} } },
        { "De-ess", 0, { {"deess_amt","Amount"}, {"deess_freq","Freq"} } },
        { "Drive", 0, { {"drive_db","Drive"}, {"drive_mix","Mix"} } },
        { "Double", 1, { {"dbl_mix","Mix"} } },
        { "Chorus", 1, { {"cho_mix","Mix"}, {"cho_rate","Rate"}, {"cho_depth","Depth"} } },
        { "Delay", 1, { {"dly_time","Time"}, {"dly_fb","Feedback"}, {"dly_mix","Mix"} } },
        { "Reverb", 1, { {"rev_size","Size"}, {"rev_damp","Damp"}, {"rev_mix","Mix"} } },
        { "Output", 1, { {"lim_ceil","Ceiling"}, {"out_gain","Gain"} } },
    };

    for (auto& d : defs)
    {
        auto s = std::make_unique<Section>();
        s->name = d.section; s->row = d.row;
        for (auto& [id, text] : d.knobs)
        {
            auto k = std::make_unique<Knob>();
            k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 16);
            k->label.setText (text, juce::dontSendNotification);
            k->label.setJustificationType (juce::Justification::centred);
            k->label.setFont (juce::FontOptions (12.0f));
            k->attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
            addAndMakeVisible (k->slider);
            addAndMakeVisible (k->label);
            s->knobs.push_back (std::move (k));
        }
        sections.push_back (std::move (s));
    }

    for (int i = 0; i < OpenVoxAudioProcessor::getNumPresets(); ++i)
        presetBox.addItem (OpenVoxAudioProcessor::getPresetName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this] { proc.loadPreset (presetBox.getSelectedId() - 1); status.setText ({}, juce::dontSendNotification); };
    addAndMakeVisible (presetBox);

    promptBox.setTextToShowWhenEmpty ("Describe the sound: dark, wide, lots of reverb, gritty...", juce::Colours::grey);
    promptBox.setColour (juce::TextEditor::backgroundColourId, kPanel);
    promptBox.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff333333));
    promptBox.onReturnKey = [this] { runPrompt(); };
    addAndMakeVisible (promptBox);

    buildButton.onClick = [this] { runPrompt(); };
    addAndMakeVisible (buildButton);

    status.setColour (juce::Label::textColourId, kAccent);
    addAndMakeVisible (status);

    setSize (1180, 480);
}

OpenVoxAudioProcessorEditor::~OpenVoxAudioProcessorEditor() { setLookAndFeel (nullptr); }

void OpenVoxAudioProcessorEditor::runPrompt()
{
    status.setText (proc.applyPrompt (promptBox.getText()), juce::dontSendNotification);
}

void OpenVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kAccent);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("OpenVox", 18, 12, 160, 36, juce::Justification::centredLeft);

    for (auto& s : sections)
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (s->bounds.toFloat(), 8.0f);
        g.setColour (juce::Colour (0xff2c2c2c));
        g.drawRoundedRectangle (s->bounds.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (juce::Colour (0xff888888));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (s->name.toUpperCase(), s->bounds.withHeight (24).reduced (10, 0), juce::Justification::centredLeft);
    }
}

void OpenVoxAudioProcessorEditor::resized()
{
    auto r = getLocalBounds().reduced (14);

    auto top = r.removeFromTop (40);
    top.removeFromLeft (170);
    presetBox.setBounds (top.removeFromLeft (180).reduced (0, 6));
    top.removeFromLeft (10);
    buildButton.setBounds (top.removeFromRight (80).reduced (0, 6));
    top.removeFromRight (8);
    promptBox.setBounds (top.reduced (0, 6));

    status.setBounds (r.removeFromBottom (22));
    r.removeFromTop (6);

    const int rowH = r.getHeight() / 2;
    for (int row = 0; row < 2; ++row)
    {
        auto rowR = row == 0 ? r.removeFromTop (rowH) : r;
        rowR = rowR.reduced (0, 4);

        int total = 0;
        for (auto& s : sections) if (s->row == row) total += (int) s->knobs.size();

        int x = rowR.getX();
        for (auto& s : sections)
        {
            if (s->row != row) continue;
            const int w = rowR.getWidth() * (int) s->knobs.size() / total;
            s->bounds = { x, rowR.getY(), w, rowR.getHeight() };
            auto inner = s->bounds.reduced (6, 0);
            inner.removeFromTop (26);
            inner.removeFromBottom (6);
            const int kw = inner.getWidth() / (int) s->knobs.size();
            for (auto& k : s->knobs)
            {
                auto cell = inner.removeFromLeft (kw);
                k->label.setBounds (cell.removeFromBottom (16));
                k->slider.setBounds (cell);
            }
            x += w + 0;
        }
    }
    // small gaps between panels
    for (auto& s : sections) s->bounds = s->bounds.reduced (3, 0);
    repaint();
}
