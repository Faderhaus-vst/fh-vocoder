#pragma once

#include "SidechainProcessor.h"
#include "VocoderDsp.h"

/** FH Vocoder: Stimme am Haupteingang, Träger aus dem Synth (MIDI) oder vom Sidechain. */
class VocoderProcessor : public vox::SidechainProcessor
{
public:
    VocoderProcessor() : vox::SidechainProcessor (createLayout()) {}

    static const juce::StringArray& waveKeys()
    {
        static const juce::StringArray k { "choice.wave.saw", "choice.wave.square", "choice.wave.noise", "choice.wave.supersaw" };
        return k;
    }

    static pb::Layout createLayout()
    {
        pb::Layout l;
        l.add (pb::choiceParam ("carrier", "param.carrier", { "choice.carrier.synth", "choice.carrier.sidechain" }, 0));
        l.add (pb::choiceParam ("wave", "param.wave", waveKeys(), 0));
        l.add (pb::floatParam ("octave", "param.octave", -2.0f, 2.0f, 0.0f, {}, 0.0f, 0));
        l.add (pb::percentParam ("detune", "param.detune", 0.35f));
        l.add (pb::floatParam ("bands", "param.bands", (float) VocoderDsp::minBands, (float) VocoderDsp::maxBands, 20.0f, {}, 0.0f, 0));
        l.add (pb::choiceParam ("spacing", "param.spacing", { "choice.spacing.log", "choice.spacing.mel", "choice.spacing.linear" }, 0));
        l.add (pb::hzParam ("low", "param.low", 40.0f, 500.0f, 90.0f));
        l.add (pb::hzParam ("high", "param.high", 2000.0f, 16000.0f, 11000.0f));
        l.add (pb::floatParam ("width", "param.width", 50.0f, 200.0f, 100.0f, "%", 100.0f, 0));
        l.add (pb::floatParam ("formant", "param.formant", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1));
        l.add (pb::msParam ("attack", "param.attack", 0.5f, 100.0f, 4.0f));
        l.add (pb::msParam ("release", "param.release", 5.0f, 1000.0f, 60.0f));
        l.add (pb::percentParam ("sibilance", "param.sibilance", 0.35f));
        l.add (pb::percentParam ("spread", "param.spread", 0.5f));
        l.add (pb::percentParam ("mix", "param.mix", 1.0f));
        l.add (pb::dbParam ("output", "param.output", -24.0f, 12.0f, 0.0f));
        return l;
    }

    juce::StringArray getEditorParameters() const override { return { "mix" }; }
    juce::Colour getPluginColour() const override { return juce::Colour (0xff3fe0c5); }
    juce::AudioProcessorEditor* createEditor() override;

    /** Werks-Presets: Prozent als 0..100, Auswahl als Index. */
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "cat.robot",  "preset.classicRobot", { { "wave", 0 }, { "bands", 16 }, { "release", 40 }, { "sibilance", 30 }, { "spread", 20 } } },
            { "cat.robot",  "preset.deepRobot",    { { "wave", 1 }, { "octave", -1 }, { "bands", 12 }, { "formant", -4 }, { "release", 35 }, { "spread", 10 } } },
            { "cat.robot",  "preset.daftStyle",    { { "wave", 0 }, { "bands", 32 }, { "spacing", 1 }, { "attack", 2 }, { "release", 30 }, { "sibilance", 45 }, { "spread", 35 } } },
            { "cat.pad",    "preset.choirPad",     { { "wave", 3 }, { "detune", 55 }, { "bands", 28 }, { "attack", 18 }, { "release", 260 }, { "formant", 2 }, { "spread", 90 }, { "sibilance", 20 } } },
            { "cat.pad",    "preset.glassChoir",   { { "wave", 3 }, { "detune", 30 }, { "octave", 1 }, { "bands", 40 }, { "width", 70 }, { "release", 180 }, { "spread", 100 } } },
            { "cat.pad",    "preset.sidechainPad", { { "carrier", 1 }, { "bands", 24 }, { "release", 120 }, { "spread", 70 } } },
            { "cat.texture", "preset.whisper",     { { "wave", 2 }, { "bands", 32 }, { "sibilance", 70 }, { "release", 50 }, { "spread", 60 } } },
            { "cat.texture", "preset.radioVoice",  { { "wave", 1 }, { "bands", 10 }, { "low", 300 }, { "high", 4000 }, { "release", 25 }, { "spread", 0 } } },
        };
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }
    void resetDsp() override { dsp.reset(); }

    void processDsp (juce::AudioBuffer<float>& buffer) override
    {
        noteSidechain();
        dsp.process (buffer, sidechain, midiIn, settings());
    }

    VocoderDsp::Settings settings() const
    {
        static const fhvox::Wave waves[] { fhvox::Wave::saw, fhvox::Wave::square, fhvox::Wave::noise, fhvox::Wave::supersaw };
        VocoderDsp::Settings s;
        s.carrier = juce::roundToInt (param ("carrier")) == 1 ? VocoderDsp::Carrier::sidechain : VocoderDsp::Carrier::synth;
        s.synth.wave = waves[juce::jlimit (0, 3, juce::roundToInt (param ("wave")))];
        s.synth.octave = juce::roundToInt (param ("octave"));
        s.synth.detune = param ("detune");
        s.bands = juce::roundToInt (param ("bands"));
        s.spacing = (VocoderDsp::Spacing) juce::jlimit (0, 2, juce::roundToInt (param ("spacing")));
        s.lowHz = param ("low");
        s.highHz = param ("high");
        s.width = param ("width") / 100.0f;
        s.formant = param ("formant");
        s.attackMs = param ("attack");
        s.releaseMs = param ("release");
        s.sibilance = param ("sibilance");
        s.spread = param ("spread");
        s.mix = param ("mix");
        s.outputDb = param ("output");
        return s;
    }

    const VocoderDsp& getDsp() const noexcept { return dsp; }

private:
    VocoderDsp dsp;
};
