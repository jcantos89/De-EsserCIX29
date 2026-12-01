#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Parameters.h"
#include "DSP/DeEsserEngine.h"
#include <array>
#include <atomic>

/** One column of the waveform display (produced on the audio thread). */
struct WaveFrame
{
    float peak  = 0.0f;      // linear input peak
    float detDb = -120.0f;   // max side-chain (sibilance band) level
    float grDb  = 0.0f;      // min gain change (<= 0)
};

/** Single-producer / single-consumer lock-free queue of WaveFrames. */
class WaveFrameFifo
{
public:
    static constexpr int capacity = 4096;

    void push (const WaveFrame& f) noexcept
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 > 0) data[(size_t) scope.startIndex1] = f;
        else if (scope.blockSize2 > 0) data[(size_t) scope.startIndex2] = f;
    }

    template <typename Fn>
    void popAll (Fn&& fn) noexcept
    {
        const auto scope = fifo.read (fifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) fn (data[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) fn (data[(size_t) (scope.startIndex2 + i)]);
    }

private:
    juce::AbstractFifo fifo { capacity };
    std::array<WaveFrame, capacity> data {};
};

class DeEsserAudioProcessor : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    DeEsserAudioProcessor();
    ~DeEsserAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;

    // ---- Metering (audio thread -> UI) ----
    WaveFrameFifo waveFifo;
    std::array<std::atomic<float>, 2> outputPeak { 0.0f, 0.0f };   // linear, max since last read
    std::array<std::atomic<float>, 2> gainReductionDb { 0.0f, 0.0f };
    std::atomic<float> inputPeak { 0.0f }, outputPeakAll { 0.0f };
    std::atomic<int> numMainChannels { 2 };
    std::atomic<bool> sideChainAvailable { false };
    std::atomic<float> sibilanceHz { 0.0f };      // bell centre; 0 when not applicable

    /** Reads and clears a "max since last read" atomic. */
    static float exchangeMax (std::atomic<float>& a) noexcept { return a.exchange (0.0f); }

    // ---- MIDI learn ----
    std::atomic<bool> midiLearnActive { false };
    std::atomic<int>  midiLearnTarget { -1 };          // parameter index waiting for a CC
    std::array<std::atomic<int>, 128> ccMapping;       // CC -> parameter index, -1 = none
    void clearMidiMappings() noexcept;
    juce::String getMidiMappingDescription (int paramIndex) const;
    int getParameterIndexForID (const juce::String& paramID) const;

    // ---- Non-automatable UI state (saved with the session) ----
    juce::ValueTree uiState { "UI" };

private:
    void timerCallback() override;
    int computeLatencySamples (int lookaheadBaseSamples, int osIndex) const;
    void processChunk (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sideChain, int numSamples);
    void handleMidi (const juce::MidiBuffer& midi);

    // Cached parameter pointers
    std::atomic<float>* pThreshold = nullptr;
    std::atomic<float>* pRange = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pBandType = nullptr;
    std::atomic<float>* pFreqLow = nullptr;
    std::atomic<float>* pFreqHigh = nullptr;
    std::atomic<float>* pStereoLink = nullptr;
    std::atomic<float>* pStereoLinkOn = nullptr;
    std::atomic<float>* pLookahead = nullptr;
    std::atomic<float>* pSideChain = nullptr;
    std::atomic<float>* pOversampling = nullptr;
    std::atomic<float>* pAudition = nullptr;
    std::atomic<float>* pAttack = nullptr;
    std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pBypass = nullptr;

    static constexpr int numOsFactors = 3;                     // 1x, 2x, 4x
    std::array<DeEsserEngine, numOsFactors> engines;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, numOsFactors> oversamplers;     // [0] unused
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, numOsFactors> scOversamplers;   // side chain
    int currentOs = -1;

    double baseSampleRate = 44100.0;
    int maxBlock = 512;

    std::vector<float> inputAbs, detDb, grDb;
    juce::AudioBuffer<float> sideChainScratch;

    // waveform frame accumulation
    WaveFrame pendingFrame;
    int samplesPerFrame = 256, frameCounter = 0;

    std::atomic<int> desiredLatency { 0 };

    // MIDI CC values received on the audio thread, applied on the message thread
    static constexpr int maxParams = 64;
    std::array<std::atomic<float>, maxParams> pendingMidiValue;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeEsserAudioProcessor)
};
