// Messprogramm für FH Vocoder - prüft die DSP-Klasse direkt (ohne Host).
#include "VocoderDsp.h"
#include "PbTest.h"

using namespace juce;

namespace
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;

    /** Verarbeitet io blockweise; sc (optional) läuft mit, midi wird im ersten Block übergeben.
        perBlock: nach jedem Block aufgerufen (Startsample). */
    void run (VocoderDsp& dsp, pbtest::Buffer& io, const pbtest::Buffer* sc, const MidiBuffer& midi,
              const VocoderDsp::Settings& s, std::function<void (int)> perBlock = {})
    {
        const int n = io.getNumSamples();
        for (int start = 0; start < n; start += block)
        {
            const int len = jmin (block, n - start);
            AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), start, len);
            AudioBuffer<float> scView;
            if (sc != nullptr)
                scView.setDataToReferTo (const_cast<float**> (sc->getArrayOfReadPointers()), sc->getNumChannels(), start, len);
            MidiBuffer empty;
            dsp.process (view, sc != nullptr ? &scView : nullptr, start == 0 ? &midi : &empty, s);
            if (perBlock)
                perBlock (start);
        }
    }

    MidiBuffer chord (std::initializer_list<int> notes)
    {
        MidiBuffer m;
        for (int n : notes)
            m.addEvent (MidiMessage::noteOn (1, n, 0.8f), 0);
        return m;
    }

    float hz (int note) { return (float) (440.0 * std::pow (2.0, (note - 69) / 12.0)); }

    float sumMag (const pbtest::Buffer& b, double f, int start)
    {
        return pbtest::magnitudeAt (b, f, sr, 0, start) + pbtest::magnitudeAt (b, f, sr, 1, start);
    }
}

int main()
{
    pbtest::Report r ("FH Vocoder");

    //--- 1. keine NaN/Inf bei extremen Einstellungen ------------------------------------------
    {
        bool finite = true;
        for (int bands : { 8, 13, 20, 33, 40 })
            for (int spacing = 0; spacing < 3; ++spacing)
                for (float formant : { -12.0f, 0.0f, 12.0f })
                {
                    VocoderDsp dsp;
                    dsp.prepare (sr, block, 2);
                    VocoderDsp::Settings s;
                    s.bands = bands;
                    s.spacing = (VocoderDsp::Spacing) spacing;
                    s.formant = formant;
                    s.sibilance = 1.0f;
                    s.attackMs = 0.5f;
                    s.releaseMs = 5.0f;
                    s.synth.wave = (fhvox::Wave) ((bands + spacing) % 5);
                    s.mix = 0.6f;
                    s.outputDb = 12.0f;
                    auto x = pbtest::noise (0.4, sr, 1.0f, 2, bands + spacing);
                    run (dsp, x, nullptr, chord ({ 36, 60, 64, 67, 72, 96, 120, 127 }), s);
                    finite = finite && pbtest::allFinite (x);

                    s.carrier = VocoderDsp::Carrier::sidechain;
                    auto sc = pbtest::noise (0.4, sr, 1.0f, 2, 99);
                    auto y = pbtest::noise (0.4, sr, 1.0f, 2, 3);
                    run (dsp, y, &sc, {}, s);
                    finite = finite && pbtest::allFinite (y);
                }
        r.check (finite, "keine NaN/Inf: 45 Einstellungen (Bänder 8-40, Teilung, Formant ±12, Synth und Sidechain)");
    }

    //--- 2. Stille bleibt still -------------------------------------------------------------
    {
        VocoderDsp dsp;
        dsp.prepare (sr, block, 2);
        VocoderDsp::Settings s;
        auto x = pbtest::silence (0.5, sr);
        run (dsp, x, nullptr, chord ({ 60, 64, 67 }), s);
        r.check (pbtest::peak (x) < 1.0e-5f, "Stimme still + Akkord gehalten: Ausgang still (" + pbtest::fmt (pbtest::peakDb (x), 1) + " dB)");
    }

    //--- 3. Bänder folgen der Hüllkurve des Modulators ------------------------------------
    {
        VocoderDsp dsp;
        dsp.prepare (sr, block, 2);
        VocoderDsp::Settings s;
        s.bands = 20;
        // Sinus 1 kHz: 0,2 s still, 0,3 s laut, 0,5 s still
        auto x = pbtest::silence (1.0, sr);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = (int) (0.2 * sr); i < (int) (0.5 * sr); ++i)
                x.setSample (ch, i, 0.5f * std::sin (MathConstants<float>::twoPi * 1000.0f * (float) i / (float) sr));

        float f[VocoderDsp::maxBands];
        VocoderDsp::bandFrequencies (s, sr, f, 20);
        int near1k = 0;
        for (int b = 1; b < 20; ++b)
            if (std::abs (std::log (f[b] / 1000.0f)) < std::abs (std::log (f[near1k] / 1000.0f)))
                near1k = b;
        float before = 0.0f, during = 0.0f, farDuring = 0.0f, after = 0.0f;
        run (dsp, x, nullptr, chord ({ 48 }), s, [&] (int start)
        {
            const double t = (double) (start + block) / sr;
            if (t > 0.15 && t < 0.2)   before = jmax (before, dsp.getBandLevel (near1k));
            if (t > 0.4 && t < 0.5)  { during = jmax (during, dsp.getBandLevel (near1k)); farDuring = jmax (farDuring, dsp.getBandLevel (0)); }
            if (t > 0.9)               after = jmax (after, dsp.getBandLevel (near1k));
        });
        r.check (before < 1.0e-4f, "Band bei 1 kHz vor dem Ton still (" + pbtest::fmt (before, 5) + ")");
        r.check (during > 0.1f, "Band bei 1 kHz folgt dem Ton (" + pbtest::fmt (during, 3) + ")");
        r.check (farDuring < during * 0.05f, "Band bei 90 Hz bleibt unten (" + pbtest::fmt (farDuring, 4) + " gegen " + pbtest::fmt (during, 3) + ")");
        r.check (after < during * 0.01f, "Band fällt nach dem Ton mit dem Release ab (" + pbtest::fmt (after, 5) + ")");
    }

    //--- 4. MIDI-Akkord ergibt die erwarteten Tonhöhen --------------------------------------
    {
        VocoderDsp dsp;
        dsp.prepare (sr, block, 2);
        VocoderDsp::Settings s;
        s.bands = 40;
        s.spread = 0.0f;
        s.sibilance = 0.0f;
        auto x = pbtest::noise (1.5, sr, 0.3f);
        run (dsp, x, nullptr, chord ({ 60, 64, 67 }), s);
        const int start = (int) (0.5 * sr);
        float onMin = 1.0e9f, offMax = 0.0f;
        for (int n : { 60, 64, 67 })
            onMin = jmin (onMin, sumMag (x, hz (n), start));
        for (int n : { 61, 62, 63, 65, 66, 68, 69 })
            offMax = jmax (offMax, sumMag (x, hz (n), start));
        r.check (onMin > offMax * 6.0f, "C-Dur-Akkord (60/64/67): Töne " + pbtest::fmt (pbtest::toDb (onMin), 1)
                                             + " dB, Nachbarn höchstens " + pbtest::fmt (pbtest::toDb (offMax), 1) + " dB");
        // Oktave +1 verdoppelt die Frequenzen
        VocoderDsp up;
        up.prepare (sr, block, 2);
        s.synth.octave = 1;
        auto y = pbtest::noise (1.5, sr, 0.3f);
        run (up, y, nullptr, chord ({ 57 }), s);
        r.check (sumMag (y, 440.0, start) > 6.0f * sumMag (y, 220.0, start), "Oktave +1: A3 klingt als A4 (440 Hz)");
        r.check (pbtest::rms (x, start) > 0.01f, "Vocoder-Ausgang hat Pegel (" + pbtest::fmt (pbtest::rmsDb (x, start), 1) + " dB RMS)");
    }

    //--- 5. Sidechain als Träger --------------------------------------------------------------
    {
        VocoderDsp dsp;
        dsp.prepare (sr, block, 2);
        VocoderDsp::Settings s;
        s.carrier = VocoderDsp::Carrier::sidechain;
        s.bands = 32;
        s.spread = 0.0f;
        s.sibilance = 0.0f;
        auto sc = pbtest::sine (440.0, 1.0, sr, 0.5f);
        auto x = pbtest::noise (1.0, sr, 0.3f);
        run (dsp, x, &sc, chord ({ 72 }), s);   // MIDI darf am Sidechain nichts ausmachen
        const int start = (int) (0.4 * sr);
        r.check (sumMag (x, 440.0, start) > 10.0f * sumMag (x, 523.25, start), "Sidechain-Sinus 440 Hz kommt durch, Synth-Note C5 nicht");

        VocoderDsp quiet;
        quiet.prepare (sr, block, 2);
        auto silentSc = pbtest::silence (1.0, sr);
        auto y = pbtest::noise (1.0, sr, 0.3f);
        run (quiet, y, &silentSc, chord ({ 60 }), s);
        r.check (pbtest::peak (y, start) < 1.0e-4f, "Sidechain still: Ausgang still (" + pbtest::fmt (pbtest::peakDb (y, start), 1) + " dB)");

        VocoderDsp none;
        none.prepare (sr, block, 2);
        auto z = pbtest::noise (0.5, sr, 0.3f);
        run (none, z, nullptr, {}, s);
        r.check (pbtest::allFinite (z) && pbtest::peak (z) < 1.0e-4f, "kein Sidechain verbunden: still, keine ungültigen Werte");
    }

    //--- 6. Dry/Wet: Mix 0 ist bitgenau trocken -----------------------------------------------
    {
        VocoderDsp dsp;
        dsp.prepare (sr, block, 2);
        VocoderDsp::Settings s;
        s.mix = 0.0f;
        auto x = pbtest::noise (0.5, sr, 0.5f);
        const auto ref = x;
        run (dsp, x, nullptr, chord ({ 60, 64, 67 }), s);
        float diff = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < x.getNumSamples(); ++i)
                diff = jmax (diff, std::abs (x.getSample (ch, i) - ref.getSample (ch, i)));
        r.check (diff == 0.0f, "Mix 0: Ausgang = Eingang (Nulltest, Abweichung " + pbtest::fmt (diff, 9) + ")");

        // Mix 50 %: Ausgang = (trocken + nass) / 2
        VocoderDsp wetDsp, halfDsp;
        wetDsp.prepare (sr, block, 2);
        halfDsp.prepare (sr, block, 2);
        auto wet = pbtest::noise (0.5, sr, 0.5f);
        auto half = wet;
        const auto dry = wet;
        s.mix = 1.0f;
        run (wetDsp, wet, nullptr, chord ({ 60 }), s);
        s.mix = 0.5f;
        run (halfDsp, half, nullptr, chord ({ 60 }), s);
        float err = 0.0f;
        for (int i = 4800; i < half.getNumSamples(); ++i)
            err = jmax (err, std::abs (half.getSample (0, i) - 0.5f * (dry.getSample (0, i) + wet.getSample (0, i))));
        r.check (err < 1.0e-5f, "Mix 50 %: Mitte zwischen trocken und nass (Abweichung " + pbtest::fmt (err, 7) + ")");
    }

    return r.finish();
}
