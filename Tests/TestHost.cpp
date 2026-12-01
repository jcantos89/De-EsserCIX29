/*
    Headless test host for De-EsserCIX29.

    Loads the built VST3 through JUCE's VST3 hosting code (the same path a DAW uses)
    and exercises it: parameter set-up, gain reduction on sibilant test signals,
    passthrough null test, latency reporting, all oversampling factors, sample rates
    44.1 .. 192 kHz, odd/huge buffer sizes, external side chain, state round trip,
    and (when a display is available) renders the editor to a PNG.

    Usage: DeEsserTestHost <path/to/De-EsserCIX29.vst3> [screenshot.png]
*/

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <cmath>

using namespace juce;

namespace
{
    int failures = 0;

    void check (bool ok, const String& what)
    {
        std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    AudioProcessorParameter* findParam (AudioPluginInstance& p, const String& name)
    {
        for (auto* param : p.getParameters())
            if (param->getName (64) == name)
                return param;
        return nullptr;
    }

    void pump (int ms)
    {
        MessageManager::getInstance()->runDispatchLoopUntil (ms);
    }

    void setParam (AudioPluginInstance& p, const String& name, float plainValue)
    {
        auto* param = findParam (p, name);
        if (param == nullptr) { check (false, "parameter exists: " + name); return; }

        // convert plain -> normalised via the parameter's own text conversion range
        if (auto* ranged = dynamic_cast<RangedAudioParameter*> (param))
            param->setValueNotifyingHost (ranged->convertTo0to1 (plainValue));
        else
        {
            // hosted parameters: search the normalised value whose text matches best
            float best = 0.0f, bestErr = 1.0e9f;
            const int steps = param->getNumSteps() > 1 && param->getNumSteps() < 100000 ? param->getNumSteps() - 1 : 2000;
            for (int i = 0; i <= steps; ++i)
            {
                const auto v = (float) i / (float) steps;
                const auto txt = param->getText (v, 64).retainCharacters ("-0123456789.");
                const auto err = std::abs (txt.getFloatValue() - plainValue);
                if (err < bestErr) { bestErr = err; best = v; }
            }
            param->setValueNotifyingHost (best);
        }
    }

    void setChoice (AudioPluginInstance& p, const String& name, int index, int numChoices)
    {
        if (auto* param = findParam (p, name))
            param->setValueNotifyingHost (numChoices > 1 ? (float) index / (float) (numChoices - 1) : 0.0f);
        else
            check (false, "parameter exists: " + name);
    }

    struct Result { float inDb, outDb; bool finite; };

    /** Runs a signal through the plugin; returns RMS in/out over the second half. */
    Result run (AudioPluginInstance& p, double sr, int block, float seconds,
                std::function<float (int ch, int n)> gen,
                std::function<float (int ch, int n)> scGen = nullptr)
    {
        const int total = (int) (seconds * sr);
        const int numIn = p.getTotalNumInputChannels();
        const int numOut = p.getTotalNumOutputChannels();
        AudioBuffer<float> buf (jmax (numIn, numOut), block);
        MidiBuffer midi;

        double inSum = 0.0, outSum = 0.0;
        int counted = 0;
        bool finite = true;
        const int latency = p.getLatencySamples();

        std::vector<float> inputHistory;
        inputHistory.reserve ((size_t) total);

        for (int pos = 0; pos < total; pos += block)
        {
            const int n = jmin (block, total - pos);
            AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), n);
            view.clear();
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < n; ++i)
                    view.setSample (ch, i, gen (ch, pos + i));
            if (scGen != nullptr && numIn >= 4)
                for (int ch = 2; ch < 4; ++ch)
                    for (int i = 0; i < n; ++i)
                        view.setSample (ch, i, scGen (ch - 2, pos + i));

            for (int i = 0; i < n; ++i)
                inputHistory.push_back (view.getSample (0, i));

            p.processBlock (view, midi);

            for (int i = 0; i < n; ++i)
            {
                const auto y = view.getSample (0, i);
                if (! std::isfinite (y)) finite = false;
                const int idx = pos + i;
                if (idx > total / 2 && idx - latency >= 0)
                {
                    const auto x = inputHistory[(size_t) (idx - latency)];
                    inSum += x * x;
                    outSum += y * y;
                    ++counted;
                }
            }
        }

        auto toDb = [counted] (double s) { return (float) (10.0 * std::log10 (s / jmax (1, counted) + 1.0e-20)); };
        return { toDb (inSum), toDb (outSum), finite };
    }

    /** Max |output - delayed input| for a signal that should pass unchanged. */
    float nullTest (AudioPluginInstance& p, double sr, int block, std::function<float (int, int)> gen)
    {
        const int total = (int) (0.5 * sr);
        AudioBuffer<float> buf (jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
        MidiBuffer midi;
        std::vector<float> in, out;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = jmin (block, total - pos);
            AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), n);
            view.clear();
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < n; ++i)
                    view.setSample (ch, i, gen (ch, pos + i));
            for (int i = 0; i < n; ++i) in.push_back (view.getSample (0, i));
            p.processBlock (view, midi);
            for (int i = 0; i < n; ++i) out.push_back (view.getSample (0, i));
        }
        const int lat = p.getLatencySamples();
        float maxErr = 0.0f;
        for (int i = total / 4; i < total; ++i)
            if (i - lat >= 0)
                maxErr = jmax (maxErr, std::abs (out[(size_t) i] - in[(size_t) (i - lat)]));
        return maxErr;
    }

    std::unique_ptr<AudioPluginInstance> load (AudioPluginFormatManager& fm, const PluginDescription& d, double sr, int block)
    {
        String err;
        auto inst = fm.createPluginInstance (d, sr, block, err);
        if (inst == nullptr)
            std::cout << "  load error: " << err << std::endl;
        return inst;
    }

    void prepare (AudioPluginInstance& p, double sr, int block)
    {
        p.releaseResources();
        p.setRateAndBufferSizeDetails (sr, block);
        p.prepareToPlay (sr, block);
        pump (150);  // let latency updates (message thread) go through
    }
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;

    if (argc < 2)
    {
        std::cout << "usage: DeEsserTestHost <plugin.vst3> [screenshot.png]" << std::endl;
        return 2;
    }

    AudioPluginFormatManager fm;
    fm.addFormat (new VST3PluginFormat());

    OwnedArray<PluginDescription> types;
    VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    check (types.size() == 1, "VST3 scanned: " + String (types.size()) + " type(s)");
    if (types.isEmpty()) return 1;

    const auto& desc = *types[0];
    std::cout << "Plugin: " << desc.name << " by " << desc.manufacturerName
              << " ins=" << desc.numInputChannels << " outs=" << desc.numOutputChannels << std::endl;

    // ---------------------------------------------------------------- parameters
    std::cout << "\n== Parameters" << std::endl;
    auto plugin = load (fm, desc, 48000.0, 512);
    check (plugin != nullptr, "instance created");
    if (plugin == nullptr) return 1;

    for (auto* param : plugin->getParameters())
        std::cout << "    " << param->getName (64) << " = " << param->getCurrentValueAsText() << std::endl;

    for (auto name : { "Threshold", "Range", "Mode", "Band Type", "Frequency Low", "Frequency High", "Stereo Link",
                       "Lookahead", "Side Chain", "Oversampling", "Audition" })
        check (findParam (*plugin, name) != nullptr, String ("has parameter ") + name);

    // stereo main bus + stereo side chain
    {
        auto layout = plugin->getBusesLayout();
        if (layout.inputBuses.size() > 1)
            layout.inputBuses.getReference (1) = AudioChannelSet::stereo();
        check (plugin->setBusesLayout (layout), "stereo + side-chain layout accepted");
    }

    prepare (*plugin, 48000.0, 512);

    const double sr = 48000.0;
    auto sibCont = [sr] (int, int n) { return 0.5f * (float) std::sin (2.0 * MathConstants<double>::pi * 10000.0 * n / sr); };
    auto lowTone = [sr] (int, int n) { return 0.5f * (float) std::sin (2.0 * MathConstants<double>::pi * 220.0 * n / sr); };

    // ---------------------------------------------------------------- DSP behaviour
    std::cout << "\n== Gain reduction (48 kHz, 512)" << std::endl;
    {
        setParam (*plugin, "Lookahead", 0.0f);
        prepare (*plugin, sr, 512);
        check (plugin->getLatencySamples() == 0, "latency 0 with lookahead 0 / OS off: " + String (plugin->getLatencySamples()));

        auto r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    defaults (thr -12, range 12, single vocal, wide): in " << r.inDb << " dB  out " << r.outDb << " dB" << std::endl;
        check (r.finite, "output finite");
        // envelope ~ -6 dB RMS(+3) => ~6 dB over threshold, slope 12/24 => ~3 dB reduction
        check (r.inDb - r.outDb > 2.0f && r.inDb - r.outDb < 4.5f, "~3 dB reduction on a continuous -6 dBFS 10 kHz tone");

        auto low = run (*plugin, sr, 512, 1.0f, lowTone);
        std::cout << "    220 Hz tone: in " << low.inDb << " out " << low.outDb << std::endl;
        check (std::abs (low.inDb - low.outDb) < 0.1f, "low-frequency content untouched");

        setParam (*plugin, "Threshold", -20.0f);
        setParam (*plugin, "Range", 24.0f);
        r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    thr -20, range 24: reduction " << (r.inDb - r.outDb) << " dB" << std::endl;
        check (r.inDb - r.outDb > 10.0f, "heavy settings reduce > 10 dB");

        setParam (*plugin, "Range", 6.0f);
        r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    thr -20, range 6: reduction " << (r.inDb - r.outDb) << " dB" << std::endl;
        check (r.inDb - r.outDb < 6.3f, "range limits reduction to <= 6 dB");

        setParam (*plugin, "Range", 24.0f);
        setChoice (*plugin, "Band Type", 1, 2);
        r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    split band: reduction " << (r.inDb - r.outDb) << " dB" << std::endl;
        check (r.inDb - r.outDb > 10.0f, "split band reduces high band");
        low = run (*plugin, sr, 512, 1.0f, lowTone);
        check (std::abs (low.inDb - low.outDb) < 0.1f, "split band: low band level untouched");

        setChoice (*plugin, "Mode", 1, 2);
        r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    allround split: reduction " << (r.inDb - r.outDb) << " dB" << std::endl;
        check (r.inDb - r.outDb > 3.0f, "allround reduces (gentler)");

        setChoice (*plugin, "Audition", 1, 2);
        r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    audition: removed signal level " << r.outDb << " dB" << std::endl;
        check (r.outDb > -30.0f && r.outDb < r.inDb, "audition outputs the removed part");
        setChoice (*plugin, "Audition", 0, 2);

        setChoice (*plugin, "Bypass", 1, 2);
        r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    bypass: reduction " << (r.inDb - r.outDb) << " dB" << std::endl;
        check (std::abs (r.inDb - r.outDb) < 0.2f, "bypass parameter passes signal");
        setChoice (*plugin, "Bypass", 0, 2);
    }

    // ---------------------------------------------------------------- null test
    std::cout << "\n== Transparency below threshold (wide band)" << std::endl;
    {
        setChoice (*plugin, "Mode", 0, 2);
        setChoice (*plugin, "Band Type", 0, 2);
        setParam (*plugin, "Threshold", 0.0f);
        setParam (*plugin, "Lookahead", 5.0f);
        prepare (*plugin, sr, 512);
        check (plugin->getLatencySamples() == 240, "lookahead 5 ms @ 48 kHz => 240 samples latency: " + String (plugin->getLatencySamples()));

        Random rng (1);
        auto quietNoise = [&rng] (int, int) { return (rng.nextFloat() * 2.0f - 1.0f) * 0.05f; };
        const auto err = nullTest (*plugin, sr, 512, quietNoise);
        std::cout << "    max error vs. delayed input " << err << std::endl;
        check (err < 1.0e-6f, "below threshold: output == input delayed by reported latency (bit-exact)");

        auto r = run (*plugin, sr, 512, 1.0f, quietNoise);
        std::cout << "    white noise level change " << (r.outDb - r.inDb) << " dB" << std::endl;
        check (std::abs (r.outDb - r.inDb) < 0.1f, "below threshold: broadband level unchanged");
    }

    // ---------------------------------------------------------------- oversampling
    std::cout << "\n== Oversampling" << std::endl;
    for (int os = 0; os < 3; ++os)
    {
        setChoice (*plugin, "Oversampling", os, 3);
        setParam (*plugin, "Threshold", -20.0f);
        prepare (*plugin, sr, 512);
        auto r = run (*plugin, sr, 512, 1.0f, sibCont);
        std::cout << "    OS " << (1 << os) << "x: latency " << plugin->getLatencySamples()
                  << ", reduction " << (r.inDb - r.outDb) << " dB" << std::endl;
        check (r.finite && r.inDb - r.outDb > 10.0f, "OS " + String (1 << os) + "x works and latency-aligned");

        // passthrough level when nothing exceeds threshold
        setParam (*plugin, "Threshold", 0.0f);
        auto lt = run (*plugin, sr, 512, 0.5f, lowTone);
        check (std::abs (lt.inDb - lt.outDb) < 0.05f, "OS " + String (1 << os) + "x: unity gain + correct latency compensation ("
                                                         + String (lt.inDb - lt.outDb, 3) + " dB)");
    }
    setChoice (*plugin, "Oversampling", 0, 3);

    // ---------------------------------------------------------------- sample rates / block sizes
    std::cout << "\n== Sample rates & block sizes" << std::endl;
    setParam (*plugin, "Threshold", -20.0f);
    for (double rate : { 44100.0, 88200.0, 96000.0, 192000.0 })
        for (int block : { 1, 7, 64, 512, 8192 })
            for (int os : { 0, 2 })
            {
                setChoice (*plugin, "Oversampling", os, 3);
                prepare (*plugin, rate, block);
                auto gen = [rate] (int, int n) { return 0.5f * (float) std::sin (2.0 * MathConstants<double>::pi * 10000.0 * n / rate); };
                auto r = run (*plugin, rate, block, block == 1 ? 0.2f : 0.5f, gen);
                const bool ok = r.finite && r.inDb - r.outDb > 6.0f;
                if (! ok || block == 512)
                    check (ok, String (rate / 1000.0, 1) + " kHz, block " + String (block) + ", OS " + String (1 << os)
                                   + "x: reduction " + String (r.inDb - r.outDb, 1) + " dB");
                else if (! ok) ++failures;
            }

    setChoice (*plugin, "Oversampling", 0, 3);

    // ---------------------------------------------------------------- side chain
    std::cout << "\n== External side chain" << std::endl;
    if (plugin->getTotalNumInputChannels() >= 4)
    {
        prepare (*plugin, sr, 512);
        setParam (*plugin, "Threshold", -20.0f);
        auto quietSib = [sr] (int, int n) { return 0.03f * (float) std::sin (2.0 * MathConstants<double>::pi * 10000.0 * n / sr); };
        setChoice (*plugin, "Side Chain", 0, 2);
        auto rIn = run (*plugin, sr, 512, 1.0f, quietSib, sibCont);
        setChoice (*plugin, "Side Chain", 1, 2);
        auto rExt = run (*plugin, sr, 512, 1.0f, quietSib, sibCont);
        std::cout << "    In: " << (rIn.inDb - rIn.outDb) << " dB, Ext: " << (rExt.inDb - rExt.outDb) << " dB" << std::endl;
        check (rIn.inDb - rIn.outDb < 0.5f, "In: quiet main signal not reduced");
        check (rExt.inDb - rExt.outDb > 6.0f, "Ext: loud side chain triggers reduction");
        setChoice (*plugin, "Side Chain", 0, 2);
    }
    else
    {
        check (false, "side-chain bus available");
    }

    // ---------------------------------------------------------------- stereo link
    std::cout << "\n== Stereo link" << std::endl;
    {
        prepare (*plugin, sr, 512);
        setParam (*plugin, "Threshold", -20.0f);
        // left: silence-ish quiet sibilance, right: loud -> left's reduction depends on link
        auto lr = [sr] (int ch, int n) { return (ch == 0 ? 0.02f : 0.5f) * (float) std::sin (2.0 * MathConstants<double>::pi * 10000.0 * n / sr); };
        setParam (*plugin, "Stereo Link", 100.0f);
        auto linked = run (*plugin, sr, 512, 1.0f, lr);
        setParam (*plugin, "Stereo Link", 0.0f);
        auto unlinked = run (*plugin, sr, 512, 1.0f, lr);
        std::cout << "    left channel reduction linked " << (linked.inDb - linked.outDb)
                  << " dB, unlinked " << (unlinked.inDb - unlinked.outDb) << " dB" << std::endl;
        check (linked.inDb - linked.outDb > 6.0f && unlinked.inDb - unlinked.outDb < 0.5f, "stereo link controls detector sharing");
        setParam (*plugin, "Stereo Link", 100.0f);
    }

    // ---------------------------------------------------------------- state
    std::cout << "\n== State save/restore" << std::endl;
    {
        setParam (*plugin, "Threshold", -7.5f);
        setParam (*plugin, "Frequency Low", 6.2f);   // text is in kHz
        setChoice (*plugin, "Mode", 1, 2);
        MemoryBlock state;
        plugin->getStateInformation (state);

        auto second = load (fm, desc, 48000.0, 512);
        second->setStateInformation (state.getData(), (int) state.getSize());
        pump (100);
        const auto t1 = findParam (*plugin, "Threshold")->getCurrentValueAsText();
        const auto t2 = findParam (*second, "Threshold")->getCurrentValueAsText();
        const auto f2 = findParam (*second, "Frequency Low")->getCurrentValueAsText();
        const auto m2 = findParam (*second, "Mode")->getCurrentValueAsText();
        std::cout << "    restored: threshold " << t2 << ", freq low " << f2 << ", mode " << m2 << std::endl;
        check (t1 == t2 && f2.contains ("6.2") && m2 == "Allround", "parameters restored");
    }

    // ---------------------------------------------------------------- editor
    std::cout << "\n== Editor" << std::endl;
    if (SystemStats::getEnvironmentVariable ("DISPLAY", {}).isNotEmpty())
    {
        setParam (*plugin, "Threshold", -14.0f);
        setChoice (*plugin, "Mode", 0, 2);
        prepare (*plugin, sr, 512);

        std::unique_ptr<AudioProcessorEditor> editor (plugin->createEditorIfNeeded());
        check (editor != nullptr, "editor created");
        if (editor != nullptr)
        {
            std::cout << "    size " << editor->getWidth() << " x " << editor->getHeight() << std::endl;
            editor->setVisible (true);

            // feed a vocal-like signal so the meters/waveform have something to show
            Random rng (3);
            auto vocal = [sr, &rng] (int ch, int n)
            {
                const auto t = n / sr;
                const auto syll = std::fmod (t, 0.6);
                const auto voiced = 0.35f * (float) (std::sin (2.0 * MathConstants<double>::pi * 180.0 * t)
                                                     + 0.4 * std::sin (2.0 * MathConstants<double>::pi * 360.0 * t))
                                  * (float) std::sin (MathConstants<double>::pi * jmin (1.0, syll / 0.4));
                const bool sOn = syll > 0.42 && syll < 0.55;
                const auto noise = sOn ? (rng.nextFloat() * 2.0f - 1.0f) * 0.45f * (float) std::sin (2.0 * MathConstants<double>::pi * 7200.0 * t) : 0.0f;
                return (syll < 0.4 ? voiced : 0.0f) + noise + (ch == 1 ? 0.0f : 0.0f);
            };
            for (int i = 0; i < 25; ++i)
            {
                run (*plugin, sr, 512, 0.16f, [&, i] (int ch, int n) { return vocal (ch, n + i * (int) (0.16 * sr)); });
                pump (33);
            }

            if (argc > 2)
            {
                auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
                File out (File::getCurrentWorkingDirectory().getChildFile (argv[2]));
                out.deleteFile();
                FileOutputStream os (out);
                PNGImageFormat png;
                check (os.openedOk() && png.writeImageToStream (img, os), "screenshot written: " + out.getFullPathName());
            }
            plugin->editorBeingDeleted (editor.get());
            editor.reset();
        }
    }
    else
    {
        std::cout << "    (no DISPLAY - skipped)" << std::endl;
    }

    plugin->releaseResources();
    plugin.reset();

    std::cout << "\n" << (failures == 0 ? "ALL TESTS PASSED" : String (failures) + " FAILURE(S)") << std::endl;
    return failures == 0 ? 0 : 1;
}
