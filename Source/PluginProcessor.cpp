#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr float maxLookaheadMs = ParamRanges::lookaheadMax;
    constexpr double waveFramesPerSecond = 150.0;

    inline void storeMax (std::atomic<float>& a, float v) noexcept
    {
        if (v > a.load (std::memory_order_relaxed))
            a.store (v, std::memory_order_relaxed);
    }

    inline void storeMin (std::atomic<float>& a, float v) noexcept
    {
        if (v < a.load (std::memory_order_relaxed))
            a.store (v, std::memory_order_relaxed);
    }
}

//==============================================================================
DeEsserAudioProcessor::DeEsserAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    pThreshold    = apvts.getRawParameterValue (ParamIDs::threshold);
    pRange        = apvts.getRawParameterValue (ParamIDs::range);
    pMode         = apvts.getRawParameterValue (ParamIDs::mode);
    pBandType     = apvts.getRawParameterValue (ParamIDs::bandType);
    pFreqLow      = apvts.getRawParameterValue (ParamIDs::freqLow);
    pFreqHigh     = apvts.getRawParameterValue (ParamIDs::freqHigh);
    pStereoLink   = apvts.getRawParameterValue (ParamIDs::stereoLink);
    pStereoLinkOn = apvts.getRawParameterValue (ParamIDs::stereoLinkOn);
    pLookahead    = apvts.getRawParameterValue (ParamIDs::lookahead);
    pSideChain    = apvts.getRawParameterValue (ParamIDs::sideChain);
    pOversampling = apvts.getRawParameterValue (ParamIDs::oversampling);
    pAudition     = apvts.getRawParameterValue (ParamIDs::audition);
    pAttack       = apvts.getRawParameterValue (ParamIDs::attack);
    pRelease      = apvts.getRawParameterValue (ParamIDs::release);
    pBypass       = apvts.getRawParameterValue (ParamIDs::bypass);

    for (auto& m : ccMapping)        m.store (-1);
    for (auto& v : pendingMidiValue) v.store (-1.0f);

    jassert (getParameters().size() <= maxParams);

    startTimerHz (30);
}

DeEsserAudioProcessor::~DeEsserAudioProcessor()
{
    stopTimer();
}

//==============================================================================
bool DeEsserAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainIn  = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn != mainOut)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

//==============================================================================
void DeEsserAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseSampleRate = sampleRate;
    maxBlock = juce::jmax (32, samplesPerBlock);

    const int numCh = juce::jlimit (1, 2, getMainBusNumInputChannels());
    numMainChannels = numCh;

    for (int os = 0; os < numOsFactors; ++os)
    {
        const int factor = 1 << os;

        if (os > 0)
        {
            using OS = juce::dsp::Oversampling<float>;
            oversamplers[(size_t) os] = std::make_unique<OS> (2, (size_t) os, OS::filterHalfBandFIREquiripple, true, true);
            oversamplers[(size_t) os]->initProcessing ((size_t) maxBlock);
            scOversamplers[(size_t) os] = std::make_unique<OS> (2, (size_t) os, OS::filterHalfBandFIREquiripple, true, true);
            scOversamplers[(size_t) os]->initProcessing ((size_t) maxBlock);
        }

        engines[(size_t) os].prepare (sampleRate * factor, maxBlock * factor, numCh, maxLookaheadMs);
    }

    const auto scratchSize = (size_t) (maxBlock * (1 << (numOsFactors - 1)));
    inputAbs.assign ((size_t) maxBlock, 0.0f);
    detDb.assign (scratchSize, -120.0f);
    grDb.assign (scratchSize, 0.0f);

    samplesPerFrame = juce::jmax (1, (int) std::round (sampleRate / waveFramesPerSecond));
    frameCounter = 0;
    pendingFrame = {};
    currentOs = -1;

    const auto laBase = (int) std::round (pLookahead->load() * 0.001 * sampleRate);
    const auto osIndex = juce::jlimit (0, numOsFactors - 1, (int) pOversampling->load());
    desiredLatency = computeLatencySamples (laBase, osIndex);
    setLatencySamples (desiredLatency.load());
}

void DeEsserAudioProcessor::releaseResources()
{
    for (auto& e : engines) e.reset();
}

int DeEsserAudioProcessor::computeLatencySamples (int lookaheadBaseSamples, int osIndex) const
{
    int latency = lookaheadBaseSamples;
    if (osIndex > 0 && oversamplers[(size_t) osIndex] != nullptr)
        latency += (int) std::round (oversamplers[(size_t) osIndex]->getLatencyInSamples());
    return latency;
}

//==============================================================================
void DeEsserAudioProcessor::handleMidi (const juce::MidiBuffer& midi)
{
    const auto& params = getParameters();

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isController())
            continue;

        const int cc = msg.getControllerNumber();
        if (! juce::isPositiveAndBelow (cc, 128))
            continue;

        if (midiLearnActive.load())
        {
            const int target = midiLearnTarget.exchange (-1);
            if (target >= 0)
            {
                for (auto& m : ccMapping)
                    if (m.load() == target) m.store (-1);
                ccMapping[(size_t) cc].store (target);
            }
        }

        const int idx = ccMapping[(size_t) cc].load();
        if (juce::isPositiveAndBelow (idx, juce::jmin (params.size(), maxParams)))
            pendingMidiValue[(size_t) idx].store ((float) msg.getControllerValue() / 127.0f);
    }
}

void DeEsserAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    handleMidi (midi);

    const auto numSamples = buffer.getNumSamples();
    auto main = getBusBuffer (buffer, true, 0);
    const auto numCh = juce::jmin (2, main.getNumChannels());

    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numCh == 0 || numSamples == 0)
        return;

    // External side chain, if the host connected one
    juce::AudioBuffer<float> sc;
    bool scAvailable = false;
    if (getBusCount (true) > 1)
    {
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
        {
            sc = getBusBuffer (buffer, true, 1);
            scAvailable = sc.getNumChannels() > 0;
        }
    }
    sideChainAvailable = scAvailable;
    const bool useExt = scAvailable && pSideChain->load() > 0.5f;

    // Split oversized host blocks into chunks the oversamplers were prepared for.
    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, numSamples - start);
        juce::AudioBuffer<float> mainSlice (main.getArrayOfWritePointers(), numCh, start, len);

        if (useExt)
        {
            juce::AudioBuffer<float> scSlice (sc.getArrayOfWritePointers(), juce::jmin (2, sc.getNumChannels()), start, len);
            processChunk (mainSlice, &scSlice, len);
        }
        else
        {
            processChunk (mainSlice, nullptr, len);
        }
    }
}

void DeEsserAudioProcessor::processChunk (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sideChain, int n)
{
    const int numCh = main.getNumChannels();
    const int os = juce::jlimit (0, numOsFactors - 1, (int) pOversampling->load());
    const int factor = 1 << os;
    auto& engine = engines[(size_t) os];

    if (os != currentOs)
    {
        engine.reset();
        if (os > 0)
        {
            oversamplers[(size_t) os]->reset();
            scOversamplers[(size_t) os]->reset();
        }
        currentOs = os;
    }

    // ---- parameters ----
    DeEsserEngine::Parameters p;
    p.thresholdDb = pThreshold->load();
    p.rangeDb     = pRange->load();
    p.freqLowHz   = pFreqLow->load();
    p.freqHighHz  = pFreqHigh->load();
    p.stereoLink  = pStereoLinkOn->load() > 0.5f ? pStereoLink->load() * 0.01f : 0.0f;
    p.attackMs    = pAttack->load();
    p.releaseMs   = pRelease->load();
    p.lookaheadMs = pLookahead->load();
    p.mode        = pMode->load() > 0.5f ? DeEsserEngine::Mode::allround : DeEsserEngine::Mode::singleVocal;
    p.bandType    = pBandType->load() > 0.5f ? DeEsserEngine::BandType::split : DeEsserEngine::BandType::wide;
    p.bypassed    = pBypass->load() > 0.5f;
    p.audition    = pAudition->load() > 0.5f && ! p.bypassed;

    const int laBase = (int) std::round (p.lookaheadMs * 0.001 * baseSampleRate);
    engine.setParameters (p, laBase * factor);
    desiredLatency = computeLatencySamples (laBase, os);

    // ---- input metering ----
    float inPk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float m = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            m = juce::jmax (m, std::abs (main.getSample (ch, i)));
        inputAbs[(size_t) i] = m;
        inPk = juce::jmax (inPk, m);
    }
    storeMax (inputPeak, inPk);

    // ---- processing ----
    if (os == 0)
    {
        const float* const* det = sideChain != nullptr ? sideChain->getArrayOfReadPointers() : main.getArrayOfReadPointers();
        const int numDet = sideChain != nullptr ? sideChain->getNumChannels() : numCh;
        engine.process (main.getArrayOfWritePointers(), numCh, det, numDet, n, detDb.data(), grDb.data());
    }
    else
    {
        juce::dsp::AudioBlock<float> block (main);
        auto up = oversamplers[(size_t) os]->processSamplesUp (block);

        float* audioPtrs[2] = { nullptr, nullptr };
        const int upCh = juce::jmin (numCh, (int) up.getNumChannels());
        for (int ch = 0; ch < upCh; ++ch)
            audioPtrs[ch] = up.getChannelPointer ((size_t) ch);

        const float* detPtrs[2] = { audioPtrs[0], audioPtrs[1] };
        int numDet = upCh;

        if (sideChain != nullptr)
        {
            juce::dsp::AudioBlock<const float> scBlock (sideChain->getArrayOfReadPointers(),
                                                        (size_t) sideChain->getNumChannels(), (size_t) n);
            auto scUp = scOversamplers[(size_t) os]->processSamplesUp (scBlock);
            numDet = juce::jmin (2, sideChain->getNumChannels(), (int) scUp.getNumChannels());
            for (int ch = 0; ch < numDet; ++ch)
                detPtrs[ch] = scUp.getChannelPointer ((size_t) ch);
        }

        engine.process (audioPtrs, upCh, detPtrs, numDet, n * factor, detDb.data(), grDb.data());
        oversamplers[(size_t) os]->processSamplesDown (block);
    }

    // ---- output / GR metering ----
    float outAll = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        const auto pk = main.getMagnitude (ch, 0, n);
        storeMax (outputPeak[(size_t) ch], pk);
        outAll = juce::jmax (outAll, pk);
        storeMin (gainReductionDb[(size_t) ch], engine.getAndResetMaxGainReductionDb (ch));
    }
    if (numCh == 1)
    {
        storeMax (outputPeak[1], outputPeak[0].load());
        storeMin (gainReductionDb[1], gainReductionDb[0].load());
    }
    storeMax (outputPeakAll, outAll);
    sibilanceHz = (p.bandType == DeEsserEngine::BandType::wide && p.mode == DeEsserEngine::Mode::singleVocal)
                      ? engine.getBellCentreHz() : 0.0f;

    // ---- waveform frames ----
    for (int i = 0; i < n; ++i)
    {
        pendingFrame.peak = juce::jmax (pendingFrame.peak, inputAbs[(size_t) i]);
        for (int j = i * factor; j < (i + 1) * factor; ++j)
        {
            pendingFrame.detDb = juce::jmax (pendingFrame.detDb, detDb[(size_t) j]);
            pendingFrame.grDb  = juce::jmin (pendingFrame.grDb,  grDb[(size_t) j]);
        }

        if (++frameCounter >= samplesPerFrame)
        {
            waveFifo.push (pendingFrame);
            pendingFrame = {};
            frameCounter = 0;
        }
    }
}

//==============================================================================
void DeEsserAudioProcessor::timerCallback()
{
    // Latency changes (lookahead / oversampling) are reported from the message thread.
    const auto lat = desiredLatency.load();
    if (lat != getLatencySamples())
        setLatencySamples (lat);

    // Apply MIDI-learned CC values
    const auto& params = getParameters();
    for (int i = 0; i < juce::jmin (params.size(), maxParams); ++i)
    {
        const auto v = pendingMidiValue[(size_t) i].exchange (-1.0f);
        if (v >= 0.0f)
        {
            auto* param = params[i];
            if (std::abs (param->getValue() - v) > 1.0e-6f)
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (v);
                param->endChangeGesture();
            }
        }
    }
}

void DeEsserAudioProcessor::clearMidiMappings() noexcept
{
    for (auto& m : ccMapping) m.store (-1);
    midiLearnTarget = -1;
}

int DeEsserAudioProcessor::getParameterIndexForID (const juce::String& paramID) const
{
    const auto& params = getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[i]))
            if (withID->paramID == paramID)
                return i;
    return -1;
}

juce::String DeEsserAudioProcessor::getMidiMappingDescription (int paramIndex) const
{
    juce::StringArray ccs;
    for (int cc = 0; cc < 128; ++cc)
        if (ccMapping[(size_t) cc].load() == paramIndex)
            ccs.add ("CC " + juce::String (cc));
    return ccs.joinIntoString (", ");
}

//==============================================================================
juce::AudioProcessorParameter* DeEsserAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter (ParamIDs::bypass);
}

void DeEsserAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    juce::ValueTree midiTree ("MIDI");
    for (int cc = 0; cc < 128; ++cc)
    {
        const auto idx = ccMapping[(size_t) cc].load();
        if (idx >= 0)
            if (auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (getParameters()[idx]))
            {
                juce::ValueTree m ("MAP");
                m.setProperty ("cc", cc, nullptr);
                m.setProperty ("param", withID->paramID, nullptr);
                midiTree.appendChild (m, nullptr);
            }
    }

    juce::ValueTree root ("DeEsserCIX29");
    root.setProperty ("version", 1, nullptr);
    root.appendChild (state, nullptr);
    root.appendChild (midiTree, nullptr);
    root.appendChild (uiState.createCopy(), nullptr);

    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void DeEsserAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    auto root = juce::ValueTree::fromXml (*xml);

    // Accept both the wrapped format and a bare APVTS tree.
    auto params = root.hasType (apvts.state.getType()) ? root : root.getChildWithName (apvts.state.getType());
    if (params.isValid())
        apvts.replaceState (params);

    if (auto midiTree = root.getChildWithName ("MIDI"); midiTree.isValid())
    {
        clearMidiMappings();
        for (const auto& m : midiTree)
        {
            const int cc = m.getProperty ("cc", -1);
            const int idx = getParameterIndexForID (m.getProperty ("param").toString());
            if (juce::isPositiveAndBelow (cc, 128) && idx >= 0)
                ccMapping[(size_t) cc].store (idx);
        }
    }

    if (auto ui = root.getChildWithName ("UI"); ui.isValid())
        uiState.copyPropertiesFrom (ui, nullptr);
}

//==============================================================================
juce::AudioProcessorEditor* DeEsserAudioProcessor::createEditor()
{
    return new DeEsserAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DeEsserAudioProcessor();
}
