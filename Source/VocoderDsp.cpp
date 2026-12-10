#include "VocoderDsp.h"

using namespace juce;

namespace
{
    float coefFor (float ms, double sr) { return (float) std::exp (-1.0 / jmax (1.0, (double) ms * 0.001 * sr)); }

    double toMel (double hz)   { return 2595.0 * std::log10 (1.0 + hz / 700.0); }
    double fromMel (double m)  { return 700.0 * (std::pow (10.0, m / 2595.0) - 1.0); }
}

void VocoderDsp::bandFrequencies (const Settings& s, double sampleRate, float* out, int count)
{
    const double lo = jlimit (20.0, sampleRate * 0.2, (double) s.lowHz);
    const double hi = jlimit (lo * 1.5, sampleRate * 0.45, (double) s.highHz);
    for (int b = 0; b < count; ++b)
    {
        const double t = count > 1 ? (double) b / (double) (count - 1) : 0.5;
        double hz = 0.0;
        switch (s.spacing)
        {
            case Spacing::log:    hz = lo * std::pow (hi / lo, t); break;
            case Spacing::mel:    hz = fromMel (toMel (lo) + (toMel (hi) - toMel (lo)) * t); break;
            case Spacing::linear: hz = lo + (hi - lo) * t; break;
        }
        out[b] = (float) hz;
    }
}

void VocoderDsp::bandEdges (const Settings& s, double sampleRate, float* out, int count)
{
    const double lo = jlimit (20.0, sampleRate * 0.2, (double) s.lowHz);
    const double hi = jlimit (lo * 1.5, sampleRate * 0.45, (double) s.highHz);
    for (int k = 0; k <= count; ++k)
    {
        const double t = count > 1 ? ((double) k - 0.5) / (double) (count - 1) : (double) k;
        double hz = 0.0;
        switch (s.spacing)
        {
            case Spacing::log:    hz = lo * std::pow (hi / lo, t); break;
            case Spacing::mel:    hz = fromMel (toMel (lo) + (toMel (hi) - toMel (lo)) * t); break;
            case Spacing::linear: hz = lo + (hi - lo) * t; break;
        }
        out[k] = (float) jmax (10.0, hz);
    }
}

void VocoderDsp::prepare (double sampleRate, int maxBlockSize, int)
{
    sr = sampleRate;
    carrierBuf.setSize (1, jmax (1, maxBlockSize), false, true, false);
    wetBuf.setSize (2, jmax (1, maxBlockSize), false, true, false);
    synth.prepare (sampleRate);
    mixSmooth.reset (sampleRate, 0.03);
    outSmooth.reset (sampleRate, 0.03);
    lastBands = -1;
    sibHp1.set (Svf::Mode::highpass, 4500.0, 0.707, 0.0, sr);
    sibHp2.set (Svf::Mode::highpass, 4500.0, 0.707, 0.0, sr);
    fullLp.set (Svf::Mode::lowpass, 2500.0, 0.707, 0.0, sr);
    reset();
}

void VocoderDsp::reset()
{
    for (auto& b : bands)
    {
        b.m1.reset(); b.m2.reset(); b.c1.reset(); b.c2.reset();
        b.modEnv = b.carEnv = 0.0f;
    }
    sibHp1.reset(); sibHp2.reset(); fullLp.reset();
    hfEnv = fullEnv = unvoiced = 0.0f;
    synth.reset();
    firstBlock = true;
    for (auto& l : modLevel) l.store (0.0f);
    for (auto& l : carLevel) l.store (0.0f);
}

void VocoderDsp::updateBands (const Settings& s)
{
    const int n = jlimit (minBands, maxBands, s.bands);
    if (n == lastBands && (int) s.spacing == lastSpacing && s.lowHz == lastLow && s.highHz == lastHigh
        && s.width == lastWidth && s.formant == lastFormant && s.spread == lastSpread)
        return;

    lastBands = n; lastSpacing = (int) s.spacing; lastLow = s.lowHz; lastHigh = s.highHz;
    lastWidth = s.width; lastFormant = s.formant; lastSpread = s.spread;

    std::array<float, maxBands> hz {};
    bandFrequencies (s, sr, hz.data(), n);
    const double shift = std::pow (2.0, s.formant / 12.0);

    for (int b = 0; b < n; ++b)
    {
        auto& band = bands[(size_t) b];
        // Bandbreite aus dem Abstand zu den Nachbarn (bei linearer Teilung unten nicht schmaler als 1/6 Oktave)
        const double below = b > 0 ? hz[(size_t) b - 1] : hz[0] * hz[0] / jmax (1.0f, hz[1]);
        const double above = b < n - 1 ? hz[(size_t) b + 1] : hz[(size_t) b] * hz[(size_t) b] / jmax (1.0f, hz[(size_t) b - 1]);
        double bw = 0.5 * (above - below) * jlimit (0.5, 2.0, (double) s.width);
        bw = jmax (bw, hz[(size_t) b] * 0.12);
        const double q = jlimit (0.7, 60.0, hz[(size_t) b] / bw / 0.64);   // zwei Stufen hintereinander: Faktor 0,64

        // Q bleibt beim Verschieben gleich: Trägerbänder skaliert (Formant)
        const double cHz = jmin (hz[(size_t) b] * shift, sr * 0.45);
        band.m1.set (Svf::Mode::bandpass, hz[(size_t) b], q, 0.0, sr);
        band.m2.set (Svf::Mode::bandpass, hz[(size_t) b], q, 0.0, sr);
        band.c1.set (Svf::Mode::bandpass, cHz, q, 0.0, sr);
        band.c2.set (Svf::Mode::bandpass, cHz, q, 0.0, sr);
        band.hz = hz[(size_t) b];

        // Stereo: abwechselnd links/rechts, gleiche Leistung
        const float p = jlimit (-1.0f, 1.0f, s.spread * ((b & 1) ? 1.0f : -1.0f));
        const float a = (p + 1.0f) * MathConstants<float>::pi * 0.25f;
        band.panL = std::cos (a) * MathConstants<float>::sqrt2;
        band.panR = std::sin (a) * MathConstants<float>::sqrt2;
        bandHzShown[(size_t) b].store (band.hz);
    }
    // neu dazugekommene Bänder still starten
    for (int b = numBands; b < n; ++b)
    {
        auto& band = bands[(size_t) b];
        band.m1.reset(); band.m2.reset(); band.c1.reset(); band.c2.reset();
        band.modEnv = band.carEnv = 0.0f;
    }
    numBands = n;
    shownBands.store (n);
}

void VocoderDsp::process (AudioBuffer<float>& io, const AudioBuffer<float>* sidechain, const MidiBuffer* midi, const Settings& s)
{
    const int n = io.getNumSamples();
    const int chans = jmin (2, io.getNumChannels());
    if (n == 0 || chans == 0)
        return;
    if (carrierBuf.getNumSamples() < n)
    {
        carrierBuf.setSize (1, n, false, true, true);   // Notfall: Host gibt größeren Block als angekündigt
        wetBuf.setSize (2, n, false, true, true);
    }

    updateBands (s);

    //--- Träger -------------------------------------------------------------------------------
    auto* car = carrierBuf.getWritePointer (0);
    // Synth läuft immer mit (MIDI wird ausgewertet), damit beim Umschalten keine Noten hängen
    synth.process (car, n, midi, s.synth);
    if (s.carrier == Carrier::sidechain)
    {
        FloatVectorOperations::clear (car, n);
        if (sidechain != nullptr && sidechain->getNumChannels() > 0 && sidechain->getNumSamples() >= n)
        {
            const int sc = jmin (2, sidechain->getNumChannels());
            for (int c = 0; c < sc; ++c)
                FloatVectorOperations::addWithMultiply (car, sidechain->getReadPointer (c), 1.0f / (float) sc, n);
        }
    }

    // gehaltene Noten für die Anzeige
    {
        std::array<uint32, 4> mask {};
        for (int note : synth.heldNotes())
            mask[(size_t) (note >> 5)] |= 1u << (note & 31);
        for (size_t w = 0; w < 4; ++w)
            heldMask[w].store (mask[w]);
    }

    //--- Bänder -------------------------------------------------------------------------------
    const float aM = coefFor (s.attackMs, sr), rM = coefFor (s.releaseMs, sr);
    const float aC = coefFor (2.0f, sr), rC = coefFor (40.0f, sr);
    const float envDetect = coefFor (8.0f, sr);
    const float sib = jlimit (0.0f, 1.0f, s.sibilance);

    if (firstBlock)
    {
        // erster Block nach prepare/reset: ohne Rampe auf die Einstellung (Mix 0 bleibt von Anfang an bitgenau trocken)
        mixSmooth.setCurrentAndTargetValue (jlimit (0.0f, 1.0f, s.mix));
        outSmooth.setCurrentAndTargetValue (Decibels::decibelsToGain (s.outputDb));
        firstBlock = false;
    }
    mixSmooth.setTargetValue (jlimit (0.0f, 1.0f, s.mix));
    outSmooth.setTargetValue (Decibels::decibelsToGain (s.outputDb));

    auto* wl = wetBuf.getWritePointer (0);
    auto* wr = wetBuf.getWritePointer (1);
    const auto* inL = io.getReadPointer (0);
    const auto* inR = io.getReadPointer (chans > 1 ? 1 : 0);

    float peakCar = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float mod = 0.5f * (inL[i] + inR[i]);

        // stimmlos (S, T, F): Anteil der Höhen an der Gesamtenergie
        const float hp = sibHp2.process (sibHp1.process (mod));
        const float lp = fullLp.process (mod);
        hfEnv = envDetect * hfEnv + (1.0f - envDetect) * std::abs (hp);
        fullEnv = envDetect * fullEnv + (1.0f - envDetect) * std::abs (lp);
        const float ratio = hfEnv / (hfEnv + fullEnv + 1.0e-6f);
        const float target = jlimit (0.0f, 1.0f, (ratio - 0.25f) / 0.4f);
        unvoiced += (target - unvoiced) * 0.002f;

        float c = car[i];
        peakCar = jmax (peakCar, std::abs (c));
        // Rauschen in den Träger, solange die Stimme stimmlos ist (sonst klingen S/T nach Ton)
        const float nz = (noise.nextFloat() * 2.0f - 1.0f);
        c += nz * sib * unvoiced * (std::abs (c) * 0.5f + 0.02f) * 2.0f;

        // Glättungs-Untergrenze: 5 % des stärksten Trägerbands (vom letzten Sample)
        float maxCar = 0.0f;
        for (int b = 0; b < numBands; ++b)
            maxCar = jmax (maxCar, bands[(size_t) b].carEnv);
        const float floorCar = maxCar * 0.05f + 1.0e-5f;

        float l = 0.0f, r = 0.0f;
        for (int b = 0; b < numBands; ++b)
        {
            auto& band = bands[(size_t) b];
            const float m = std::abs (band.m2.process (band.m1.process (mod)));
            band.modEnv = m > band.modEnv ? aM * band.modEnv + (1.0f - aM) * m : rM * band.modEnv + (1.0f - rM) * m;

            const float cb = band.c2.process (band.c1.process (c));
            const float ca = std::abs (cb);
            band.carEnv = ca > band.carEnv ? aC * band.carEnv + (1.0f - aC) * ca : rC * band.carEnv + (1.0f - rC) * ca;

            const float v = cb / jmax (band.carEnv, floorCar) * band.modEnv;
            l += v * band.panL;
            r += v * band.panR;
        }

        // Höhen der Stimme direkt dazu (Zischlaute bleiben verständlich)
        const float pass = hp * sib * (0.35f + 0.65f * unvoiced) * 0.8f;
        l += pass;
        r += pass;

        const float g = outSmooth.getNextValue() * 2.3f;   // +7 dB: Pegel etwa wie die Stimme
        wl[i] = l * g;
        wr[i] = r * g;
    }

    carrierSilent.store (peakCar < 1.0e-4f);
    unvoicedShown.store (unvoiced);
    for (int b = 0; b < numBands; ++b)
    {
        modLevel[(size_t) b].store (bands[(size_t) b].modEnv);
        carLevel[(size_t) b].store (bands[(size_t) b].carEnv);
    }

    //--- Mischung (Mix 0 = trocken, bitgenau) --------------------------------------------------
    for (int i = 0; i < n; ++i)
    {
        const float w = mixSmooth.getNextValue();
        for (int ch = 0; ch < chans; ++ch)
        {
            auto* d = io.getWritePointer (ch);
            const float wet = chans == 1 ? 0.5f * (wl[i] + wr[i]) : (ch == 0 ? wl[i] : wr[i]);
            d[i] = w <= 0.0f ? d[i] : (w >= 1.0f ? wet : d[i] + (wet - d[i]) * w);
        }
    }
}
