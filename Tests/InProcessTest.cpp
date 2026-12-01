/*
    In-process checks that need direct access to the processor/editor:
      - host blocks larger than the size given to prepareToPlay (internal slicing)
      - renders the real editor (with a vocal-like test signal) to a PNG

    Usage: DeEsserInProcessTest [screenshot.png] [state: split|allround|learn]
*/

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    int failures = 0;
    auto check = [&failures] (bool ok, const String& what)
    {
        std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    };

    auto proc = std::make_unique<DeEsserAudioProcessor>();
    const double sr = 48000.0;

    // ---- oversized blocks ----
    for (int os = 0; os < 3; ++os)
    {
        proc->apvts.getParameter (ParamIDs::oversampling)->setValueNotifyingHost ((float) os / 2.0f);
        proc->apvts.getParameter (ParamIDs::threshold)->setValueNotifyingHost (0.0f);  // -20 dB, range 12 => ~7 dB on a -6 dBFS tone
        proc->prepareToPlay (sr, 64);
        AudioBuffer<float> buf (4, 8192);
        MidiBuffer midi;
        bool finite = true;
        double inE = 0, outE = 0;
        for (int b = 0; b < 6; ++b)
        {
            for (int ch = 0; ch < 4; ++ch)
                for (int i = 0; i < buf.getNumSamples(); ++i)
                    buf.setSample (ch, i, ch < 2 ? 0.5f * (float) std::sin (2.0 * MathConstants<double>::pi * 10000.0 * (b * 8192 + i) / sr) : 0.0f);
            if (b > 2) for (int i = 0; i < 8192; ++i) inE += buf.getSample (0, i) * buf.getSample (0, i);
            proc->processBlock (buf, midi);
            for (int i = 0; i < 8192; ++i)
            {
                finite &= std::isfinite (buf.getSample (0, i));
                if (b > 2) outE += buf.getSample (0, i) * buf.getSample (0, i);
            }
        }
        const auto red = 10.0 * std::log10 (inE / jmax (1.0e-20, outE));
        check (finite && red > 6.0 && red < 8.0, "8192-sample blocks after prepare(64), OS " + String (1 << os) + "x: reduction " + String (red, 1) + " dB");
    }

    // ---- MIDI learn: CC -> parameter, applied on the message thread, saved in state ----
    {
        proc->prepareToPlay (sr, 512);
        const int rangeIdx = proc->getParameterIndexForID (ParamIDs::range);
        proc->midiLearnActive = true;
        proc->midiLearnTarget = rangeIdx;

        AudioBuffer<float> buf (4, 512);
        buf.clear();
        MidiBuffer midi;
        midi.addEvent (MidiMessage::controllerEvent (1, 20, 127), 10);
        proc->processBlock (buf, midi);
        check (proc->ccMapping[20].load() == rangeIdx && proc->midiLearnTarget.load() == -1, "CC 20 learned for Range");

        MessageManager::getInstance()->runDispatchLoopUntil (100);
        check (std::abs (proc->apvts.getRawParameterValue (ParamIDs::range)->load() - 24.0f) < 0.01f, "CC 20 = 127 sets Range to 24 dB");

        proc->midiLearnActive = false;
        midi.clear();
        midi.addEvent (MidiMessage::controllerEvent (1, 20, 0), 0);
        proc->processBlock (buf, midi);
        MessageManager::getInstance()->runDispatchLoopUntil (100);
        check (proc->apvts.getRawParameterValue (ParamIDs::range)->load() < 0.01f, "CC 20 = 0 sets Range to 0 dB (learn mode off)");

        MemoryBlock state;
        proc->getStateInformation (state);
        DeEsserAudioProcessor other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        check (other.ccMapping[20].load() == rangeIdx, "MIDI mapping restored from state");

        proc->clearMidiMappings();
        proc->apvts.getParameter (ParamIDs::range)->setValueNotifyingHost (0.5f);
    }

    if (argc < 2)
        return failures;

    // ---- editor snapshot ----
    proc->apvts.getParameter (ParamIDs::oversampling)->setValueNotifyingHost (0.0f);
    auto setPlain = [&] (const char* id, float v) { auto* p = proc->apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    setPlain (ParamIDs::threshold, -14.0f);
    const String variant = argc > 2 ? String (argv[2]) : String();
    if (variant == "split")    setPlain (ParamIDs::bandType, 1.0f);
    if (variant == "allround") { setPlain (ParamIDs::mode, 1.0f); setPlain (ParamIDs::sideChain, 1.0f); setPlain (ParamIDs::oversampling, 2.0f); setPlain (ParamIDs::audition, 1.0f); }

    proc->prepareToPlay (sr, 512);
    std::unique_ptr<AudioProcessorEditor> editor (proc->createEditor());
    editor->setVisible (true);

    if (variant == "learn")
    {
        if (auto* ed = dynamic_cast<DeEsserAudioProcessorEditor*> (editor.get()))
        {
            // simulate the "MIDI Learn" click
            for (auto* c : ed->getChildren())
                if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == "MIDI Learn")
                    b->triggerClick();
            MessageManager::getInstance()->runDispatchLoopUntil (50);
            // simulate clicking the RANGE knob to arm it
            for (auto* c : ed->getChildren())
                if (auto* k = dynamic_cast<KnobComponent*> (c); k != nullptr && k->getSlider().getProperties()["paramID"] == "range")
                {
                    auto& sl = k->getSlider();
                    const auto pos = sl.getLocalBounds().getCentre().toFloat();
                    MouseEvent e (Desktop::getInstance().getMainMouseSource(), pos, {}, MouseInputSource::defaultPressure,
                                  0.0f, 0.0f, 0.0f, 0.0f, &sl, &sl, Time::getCurrentTime(), pos, Time::getCurrentTime(), 1, false);
                    ed->mouseDown (e);
                }
        }
    }

    Random rng (3);
    AudioBuffer<float> buf (4, 512);
    MidiBuffer midi;
    long n = 0;
    for (int block = 0; block < 400; ++block)
    {
        for (int i = 0; i < 512; ++i, ++n)
        {
            const auto t = (double) n / sr;
            const auto syll = std::fmod (t, 0.7);
            const auto env = (float) std::sin (MathConstants<double>::pi * jmin (1.0, syll / 0.45));
            const auto voiced = syll < 0.45 ? 0.3f * env * (float) (std::sin (2.0 * MathConstants<double>::pi * 160.0 * t)
                                                                    + 0.5 * std::sin (2.0 * MathConstants<double>::pi * 320.0 * t)
                                                                    + 0.25 * std::sin (2.0 * MathConstants<double>::pi * 640.0 * t)) : 0.0f;
            const bool sOn = syll > 0.48 && syll < 0.62;
            const auto sEnv = sOn ? (float) std::sin (MathConstants<double>::pi * (syll - 0.48) / 0.14) : 0.0f;
            const auto s = sEnv * 0.5f * (rng.nextFloat() * 2.0f - 1.0f) * (float) std::sin (2.0 * MathConstants<double>::pi * 8200.0 * t);
            for (int ch = 0; ch < 4; ++ch)
                buf.setSample (ch, i, (voiced + s) * (ch == 1 ? 0.9f : 1.0f));
        }
        proc->processBlock (buf, midi);
        if (block % 3 == 0)
            MessageManager::getInstance()->runDispatchLoopUntil (10);
    }
    MessageManager::getInstance()->runDispatchLoopUntil (60);

    auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    File out (File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    out.deleteFile();
    FileOutputStream os (out);
    PNGImageFormat png;
    check (os.openedOk() && png.writeImageToStream (img, os), "editor snapshot: " + out.getFullPathName());

    editor.reset();
    proc.reset();
    return failures;
}
