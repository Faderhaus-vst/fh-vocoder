#pragma once

// FH Vocoder: klassischer Kanal-Vocoder. Die Stimme (Haupteingang) ist der Modulator, der Träger kommt aus dem
// eingebauten Synth (MIDI, polyfon) oder vom Sidechain. Je Band: Bandpass 4. Ordnung auf Modulator und Träger,
// Hüllkurve des Modulators steuert das Trägerband. Der Träger wird je Band geglättet (Pegel unabhängig vom
// Trägerspektrum), damit auch Pads und Gitarren am Sidechain verständlich klingen.
// Ohne JUCE-Processor - das Messprogramm prüft die Klasse direkt.

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "VoiceSynth.h"
#include "Svf.h"

class VocoderDsp
{
public:
    static constexpr int minBands = 8, maxBands = 40;

    enum class Carrier { synth = 0, sidechain };
    enum class Spacing { log = 0, mel, linear };

    struct Settings
    {
        Carrier carrier = Carrier::synth;
        fhvox::SynthSettings synth;
        int bands = 20;
        Spacing spacing = Spacing::log;
        float lowHz = 90.0f, highHz = 11000.0f;
        float width = 1.0f;           // Bandbreite relativ zum Bandabstand (0,5 .. 2)
        float attackMs = 4.0f, releaseMs = 60.0f;
        float formant = 0.0f;         // Halbtöne, verschiebt die Trägerbänder gegen die Modulatorbänder
        float sibilance = 0.35f;      // S/T: Höhen der Stimme durchlassen + Rauschen im Träger (0..1)
        float spread = 0.5f;          // Stereo: Bänder abwechselnd links/rechts (0..1)
        float mix = 1.0f;             // 0 = nur trocken (bitgenau), 1 = nur Vocoder
        float outputDb = 0.0f;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** io: Stimme rein, Ergebnis raus (1 oder 2 Kanäle). sidechain: Träger (darf nullptr sein). midi: Noten für den Synth. */
    void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* sidechain,
                  const juce::MidiBuffer* midi, const Settings&);

    //--- Anzeige (Audio-Thread schreibt, Editor liest) -----------------------------------------
    int getNumBands() const noexcept                 { return shownBands.load(); }
    float getBandLevel (int band) const noexcept     { return modLevel[(size_t) juce::jlimit (0, maxBands - 1, band)].load(); }
    float getCarrierLevel (int band) const noexcept  { return carLevel[(size_t) juce::jlimit (0, maxBands - 1, band)].load(); }
    float getBandHz (int band) const noexcept        { return bandHzShown[(size_t) juce::jlimit (0, maxBands - 1, band)].load(); }
    float getUnvoiced() const noexcept               { return unvoicedShown.load(); }
    bool isCarrierSilent() const noexcept            { return carrierSilent.load(); }
    /** Gehaltene Noten als Bitmaske (128 Bit in 4 Wörtern). */
    bool isNoteHeld (int note) const noexcept
    {
        note = juce::jlimit (0, 127, note);
        return (heldMask[(size_t) (note >> 5)].load() >> (note & 31)) & 1u;
    }

    /** Bandmitten für eine Einstellung (auch für die Anzeige). */
    static void bandFrequencies (const Settings&, double sampleRate, float* out, int count);
    /** Bandkanten (count + 1 Werte): dieselbe Teilung wie die Mitten, je eine halbe Stufe daneben. */
    static void bandEdges (const Settings&, double sampleRate, float* out, int count);

    const fhvox::VoiceSynth& getSynth() const noexcept { return synth; }

private:
    void updateBands (const Settings&);

    struct Band
    {
        Svf m1, m2, c1, c2;
        float modEnv = 0.0f, carEnv = 0.0f, panL = 1.0f, panR = 1.0f;
        float hz = 1000.0f;
    };

    double sr = 48000.0;
    int numBands = 0;
    std::array<Band, maxBands> bands {};
    juce::AudioBuffer<float> carrierBuf, wetBuf;
    fhvox::VoiceSynth synth;

    // Kennung der aktuellen Band-Einstellung (neu rechnen nur bei Änderung)
    int lastBands = -1, lastSpacing = -1;
    float lastLow = -1.0f, lastHigh = -1.0f, lastWidth = -1.0f, lastFormant = -100.0f, lastSpread = -1.0f;

    Svf sibHp1, sibHp2, fullLp;
    float hfEnv = 0.0f, fullEnv = 0.0f, unvoiced = 0.0f;
    juce::Random noise { 77 };

    juce::SmoothedValue<float> mixSmooth { 1.0f }, outSmooth { 1.0f };
    bool firstBlock = true;

    std::array<std::atomic<float>, maxBands> modLevel {}, carLevel {}, bandHzShown {};
    std::atomic<int> shownBands { 0 };
    std::atomic<float> unvoicedShown { 0.0f };
    std::atomic<bool> carrierSilent { true };
    std::array<std::atomic<juce::uint32>, 4> heldMask {};
};
