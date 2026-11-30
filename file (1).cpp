#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout NXBUAudioProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto add = [&] (const char* id, const char* name, float def)
    {
        p.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 1.0f), def));
    };
    add ("warmth",  "Warmth",  0.0f);
    add ("exciter", "Exciter", 0.0f);
    add ("air",     "Air",     0.0f);
    add ("glue",    "Glue",    0.3f);
    add ("width",   "Width",   0.5f);
    add ("tilt",    "Tilt",    0.5f);
    add ("space",   "Space",   0.0f);
    add ("voice",   "Voice FX", 1.0f);
    return { p.begin(), p.end() };
}

NXBUAudioProcessor::NXBUAudioProcessor()
    : AudioProcessor (BusesProperties()
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "NXBU", createLayout())
{
}

void NXBUAudioProcessor::prepareToPlay (double sampleRate, int block)
{
    sr = sampleRate;
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) block, 2 };

    glue.prepare (spec);
    glue.setThreshold (-18.0f);
    glue.setAttack (30.0f);
    glue.setRelease (200.0f);

    tiltLow.prepare (spec);
    tiltHigh.prepare (spec);
    airShelf.prepare (spec);
    reverb.prepare (spec);
    reverb.reset();

    for (int c = 0; c < 2; ++c) { lp[c] = 0; prev[c] = 0; flip[c] = 1; hold[c] = 0; }
}

bool NXBUAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
}

// Four engines sit in the corners of the pad. Weights fall off with distance.
void NXBUAudioProcessor::processVoice (juce::AudioBuffer<float>& buf)
{
    const float x = xyX.load(), y = xyY.load();
    const float cx[4] { 0.0f, 1.0f, 0.0f, 1.0f };   // deep, robotic, under, alien
    const float cy[4] { 0.0f, 0.0f, 1.0f, 1.0f };
    float w[4], sum = 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        w[i] = juce::jmax (0.0f, 1.0f - std::hypot (x - cx[i], y - cy[i]) * 1.1f);
        w[i] *= w[i];
        sum += w[i];
    }
    if (sum > 1.0f) for (auto& v : w) v /= sum;
    if (sum < 0.001f) return;

    const float amount = apvts.getRawParameterValue ("voice")->load();
    const float twoPi = juce::MathConstants<float>::twoPi;
    const int n = buf.getNumSamples();
    const int channels = juce::jmin (2, buf.getNumChannels());

    const float cutoff = juce::jmap (w[2], 18000.0f, 400.0f);
    const float a = 1.0f - std::exp (-twoPi * cutoff / (float) sr);
    const int holdLen = juce::jmax (1, (int) juce::jmap (w[1], 1.0f, 12.0f));

    for (int i = 0; i < n; ++i)
    {
        ringPhase  += twoPi * 50.0f / (float) sr;   if (ringPhase  > twoPi) ringPhase  -= twoPi;
        wobble     += twoPi * 0.7f  / (float) sr;   if (wobble     > twoPi) wobble     -= twoPi;
        alienPhase += twoPi * (220.0f + 80.0f * std::sin (wobble)) / (float) sr;
        if (alienPhase > twoPi) alienPhase -= twoPi;
        if (++holdCount >= holdLen) holdCount = 0;

        for (int c = 0; c < channels; ++c)
        {
            auto* d = buf.getWritePointer (c);
            const float in = d[i];

            // DEEP: sign-flip octave down + low-passed body
            if (in > 0.0f && prev[c] <= 0.0f) flip[c] = -flip[c];
            prev[c] = in;
            const float deep = std::tanh (1.6f * (0.6f * in + 0.7f * std::abs (in) * flip[c]));

            // ROBOTIC: ring mod + sample-and-hold crush
            if (holdCount == 0) hold[c] = in;
            const float robo = hold[c] * (0.5f + 0.5f * std::sin (ringPhase * 2.0f)) * 1.4f;

            // UNDERWATER: heavy low-pass with slow wobble
            const float aw = a * (0.85f + 0.15f * std::sin (wobble + (float) c));
            lp[c] += aw * (in - lp[c]);
            const float under = lp[c] * 1.4f;

            // ALIEN: wobbling ring modulator
            const float alien = in * std::sin (alienPhase);

            const float wet = in + w[0] * (deep - in) + w[1] * (robo - in)
                                 + w[2] * (under - in) + w[3] * (alien - in);
            d[i] = in + amount * (wet - in);
        }
    }
}

void NXBUAudioProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto get = [&] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const float warmth = get ("warmth"), exciter = get ("exciter"), air = get ("air"),
                glueAmt = get ("glue"), width = get ("width"), tilt = get ("tilt"),
                space = get ("space");

    const int n = buf.getNumSamples();
    const int channels = buf.getNumChannels();

    // warmth: soft saturation
    if (warmth > 0.0f)
        for (int c = 0; c < channels; ++c)
        {
            auto* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
                d[i] = std::tanh (d[i] * (1.0f + 3.0f * warmth)) / (1.0f + 0.6f * warmth);
        }

    // exciter: add harmonics
    if (exciter > 0.0f)
        for (int c = 0; c < channels; ++c)
        {
            auto* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
                d[i] += exciter * 0.5f * (d[i] - std::tanh (d[i] * 2.0f) * 0.5f);
        }

    juce::dsp::AudioBlock<float> block (buf);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    // tilt EQ
    const float tg = juce::Decibels::decibelsToGain ((tilt - 0.5f) * 12.0f);
    *tiltLow.state  = *juce::dsp::IIR::Coefficients<float>::makeLowShelf  (sr, 250.0f, 0.7f, 1.0f / tg);
    *tiltHigh.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, 3500.0f, 0.7f, tg);
    tiltLow.process (ctx);
    tiltHigh.process (ctx);

    // air shelf
    *airShelf.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf (
        sr, 11000.0f, 0.6f, juce::Decibels::decibelsToGain (air * 9.0f));
    airShelf.process (ctx);

    // stereo width
    if (channels >= 2 && std::abs (width - 0.5f) > 0.001f)
    {
        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        const float wd = width * 2.0f;
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            const float s = 0.5f * (L[i] - R[i]) * wd;
            L[i] = m + s;
            R[i] = m - s;
        }
    }

    // glue compressor
    if (glueAmt > 0.01f)
    {
        glue.setRatio (1.0f + glueAmt * 3.0f);
        glue.process (ctx);
    }

    // voice morph
    processVoice (buf);

    // space
    if (space > 0.0f)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.5f + 0.4f * space;
        rp.damping  = 0.5f;
        rp.wetLevel = space * 0.35f;
        rp.dryLevel = 1.0f;
        reverb.setParameters (rp);
        reverb.process (ctx);
    }
}

void NXBUAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("xyX", xyX.load(), nullptr);
    state.setProperty ("xyY", xyY.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void NXBUAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto vt = juce::ValueTree::fromXml (*xml);
        xyX = (float) vt.getProperty ("xyX", 0.5f);
        xyY = (float) vt.getProperty ("xyY", 0.5f);
        apvts.replaceState (vt);
    }
}

juce::AudioProcessorEditor* NXBUAudioProcessor::createEditor()
{
    return new NXBUAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NXBUAudioProcessor();
}
