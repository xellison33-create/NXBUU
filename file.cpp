#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

class NXBUAudioProcessor : public juce::AudioProcessor
{
public:
    NXBUAudioProcessor();
    ~NXBUAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NXBU"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // voice morph pad position (0..1), shared with the editor
    std::atomic<float> xyX { 0.5f }, xyY { 0.5f };

private:
    using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                                  juce::dsp::IIR::Coefficients<float>>;
    juce::dsp::Compressor<float> glue;
    Filter tiltLow, tiltHigh, airShelf;
    juce::dsp::Reverb reverb;

    double sr = 44100.0;
    float ringPhase = 0.0f, alienPhase = 0.0f, wobble = 0.0f;
    float lp[2] { 0.0f, 0.0f };
    float prev[2] { 0.0f, 0.0f };
    float flip[2] { 1.0f, 1.0f };
    float hold[2] { 0.0f, 0.0f };
    int holdCount = 0;

    void processVoice (juce::AudioBuffer<float>&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NXBUAudioProcessor)
};
