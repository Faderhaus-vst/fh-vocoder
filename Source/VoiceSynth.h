#pragma once

// Träger-Synth der FH-Stimmeffekte (FH Vocoder, FH Talk Box): polyfon bis 8 Stimmen oder mono mit Glide,
// bandbegrenzte Wellen (PolyBLEP), Supersaw aus 7 verstimmten Sägezähnen, Rauschen.
// Ohne JUCE-Processor - das Messprogramm prüft ihn direkt. In beiden Repos gleich (Source/VoiceSynth.h).

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace fhvox
{
    enum class Wave { saw = 0, square, pulse, noise, supersaw, brass };

    struct SynthSettings
    {
        Wave wave = Wave::saw;
        int octave = 0;            // -2 .. +2
        float detune = 0.3f;       // Supersaw: Verstimmung 0..1 (bis ±45 Cent)
        bool mono = false;         // mono: letzte Note, legato mit Glide
        float glideMs = 0.0f;      // Glide (mono), 0 = aus
        float attackMs = 4.0f, releaseMs = 90.0f;
        bool freeNoise = true;     // Rauschen läuft ohne MIDI-Noten (Flüstern)
    };

    class VoiceSynth
    {
    public:
        static constexpr int maxVoices = 8;
        static constexpr int unison = 7;

        void prepare (double newSampleRate)
        {
            sampleRate = newSampleRate;
            held.reserve (128);
            reset();
        }

        void reset()
        {
            for (auto& v : voices)
                v = Voice {};
            held.clear();
            bend = 0.0f;
            monoFreq = 0.0;
            noiseLevel = 0.0f;
            counter = 0;
        }

        void noteOn (int note, float velocity)
        {
            note = juce::jlimit (0, 127, note);
            removeHeld (note);
            held.push_back (note);

            if (monoMode)
            {
                auto& v = voices[0];
                const bool legato = v.gate && v.env > 0.0f;
                v.note = note;
                v.gate = true;
                v.velocity = velocity;
                v.target = noteHz (note);
                if (! legato || monoFreq <= 0.0)
                    monoFreq = v.target;
                if (! legato)
                    v.age = ++counter;
                return;
            }

            // gleiche Note neu anschlagen, sonst freie oder älteste Stimme
            Voice* pick = nullptr;
            for (auto& v : voices)
                if (v.note == note && (v.gate || v.env > 0.0f)) { pick = &v; break; }
            if (pick == nullptr)
                for (auto& v : voices)
                    if (! v.gate && v.env <= 0.0f) { pick = &v; break; }
            if (pick == nullptr)
            {
                pick = &voices[0];
                for (auto& v : voices)
                    if (v.age < pick->age) pick = &v;
            }
            const bool fresh = pick->env <= 0.0f;
            pick->note = note;
            pick->gate = true;
            pick->velocity = velocity;
            pick->target = pick->freq = noteHz (note);
            pick->age = ++counter;
            if (fresh)
                randomisePhases (*pick);
        }

        void noteOff (int note)
        {
            removeHeld (note);
            if (monoMode)
            {
                auto& v = voices[0];
                if (! held.empty())
                {
                    v.note = held.back();
                    v.target = noteHz (v.note);
                }
                else if (v.note == note)
                    v.gate = false;
                return;
            }
            for (auto& v : voices)
                if (v.note == note)
                    v.gate = false;
        }

        void allNotesOff()
        {
            held.clear();
            for (auto& v : voices)
                v.gate = false;
        }

        void handle (const juce::MidiMessage& m)
        {
            if (m.isNoteOn())
                noteOn (m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff())
                noteOff (m.getNoteNumber());
            else if (m.isAllNotesOff() || m.isAllSoundOff())
                allNotesOff();
            else if (m.isPitchWheel())
                bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;   // ±2 Halbtöne
        }

        /** Rendert n Samples (mono, überschreibt out) und wertet die MIDI-Ereignisse samplegenau aus. */
        void process (float* out, int n, const juce::MidiBuffer* midi, const SynthSettings& s)
        {
            setMono (s.mono);
            int pos = 0;
            if (midi != nullptr)
                for (const auto meta : *midi)
                {
                    const int at = juce::jlimit (0, n, meta.samplePosition);
                    if (at > pos)
                        render (out + pos, at - pos, s);
                    pos = juce::jmax (pos, at);
                    handle (meta.getMessage());
                }
            if (n > pos)
                render (out + pos, n - pos, s);
        }

        /** Gehaltene Noten (für die Anzeige), älteste zuerst. */
        const std::vector<int>& heldNotes() const noexcept { return held; }
        bool isSounding() const noexcept
        {
            for (auto& v : voices)
                if (v.gate || v.env > 0.0f) return true;
            return false;
        }

        static double noteHz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

    private:
        struct Voice
        {
            int note = -1;
            bool gate = false;
            float velocity = 1.0f, env = 0.0f;
            double freq = 0.0, target = 0.0;
            std::array<double, unison> phase {};
            juce::uint32 age = 0;
        };

        void setMono (bool m)
        {
            if (m == monoMode)
                return;
            monoMode = m;
            allNotesOff();
        }

        void removeHeld (int note)
        {
            held.erase (std::remove (held.begin(), held.end(), note), held.end());
        }

        void randomisePhases (Voice& v)
        {
            for (int u = 0; u < unison; ++u)
                v.phase[(size_t) u] = u == unison / 2 ? 0.0 : rng.nextDouble();
        }

        static float blep (double t, double dt) noexcept
        {
            if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
            if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
            return 0.0f;
        }

        static float saw (double ph, double dt) noexcept   { return (float) (2.0 * ph - 1.0) - blep (ph, dt); }

        static float pulse (double ph, double dt, double width) noexcept
        {
            float v = ph < width ? 1.0f : -1.0f;
            v += blep (ph, dt);
            double p2 = ph + (1.0 - width);
            if (p2 >= 1.0) p2 -= 1.0;
            v -= blep (p2, dt);
            return v - (float) (2.0 * width - 1.0);   // ohne Gleichanteil
        }

        static void advance (double& ph, double dt) noexcept
        {
            ph += dt;
            if (ph >= 1.0) ph -= 1.0;
        }

        void render (float* out, int n, const SynthSettings& s)
        {
            const float attackStep = 1.0f / (float) juce::jmax (1.0, s.attackMs * 0.001 * sampleRate);
            const float releaseCoef = (float) std::exp (-1.0 / juce::jmax (1.0, s.releaseMs * 0.001 * sampleRate / 4.6));
            const double glideCoef = s.glideMs > 0.5f ? std::exp (-1.0 / (s.glideMs * 0.001 * sampleRate / 4.6)) : 0.0;
            const double pitchMul = std::pow (2.0, s.octave + bend / 12.0);
            const double nyq = 0.45 * sampleRate;

            std::array<double, unison> detuneMul {};
            for (int u = 0; u < unison; ++u)
            {
                const double off = (u - unison / 2) / (double) (unison / 2);   // -1..1
                detuneMul[(size_t) u] = std::pow (2.0, off * s.detune * 45.0 / 1200.0);
            }

            const bool noiseFree = s.wave == Wave::noise && s.freeNoise;
            const float noiseTarget = noiseFree ? 1.0f : 0.0f;

            for (int i = 0; i < n; ++i)
            {
                float sum = 0.0f;
                const int count = monoMode ? 1 : maxVoices;
                for (int k = 0; k < count; ++k)
                {
                    auto& v = voices[(size_t) k];
                    if (! v.gate && v.env <= 0.0f)
                        continue;

                    if (v.gate) v.env = juce::jmin (1.0f, v.env + attackStep);
                    else
                    {
                        v.env *= releaseCoef;
                        if (v.env < 1.0e-4f) { v.env = 0.0f; continue; }
                    }

                    if (monoMode)
                    {
                        monoFreq = glideCoef > 0.0 ? v.target + (monoFreq - v.target) * glideCoef : v.target;
                        v.freq = monoFreq;
                    }
                    const double hz = juce::jmin (nyq, v.freq * pitchMul);
                    const double dt = hz / sampleRate;
                    float x = 0.0f;
                    switch (s.wave)
                    {
                        case Wave::saw:    x = saw (v.phase[0], dt); advance (v.phase[0], dt); break;
                        case Wave::square: x = pulse (v.phase[0], dt, 0.5); advance (v.phase[0], dt); break;
                        case Wave::pulse:  x = pulse (v.phase[0], dt, 0.14) * 1.4f; advance (v.phase[0], dt); break;
                        case Wave::noise:  x = rng.nextFloat() * 2.0f - 1.0f; break;
                        case Wave::brass:
                        {
                            // Sägezahn + Rechteck eine Oktave tiefer: voll, mit Grundton (Funk-Lead)
                            const double dt2 = dt * 0.5;
                            x = 0.65f * saw (v.phase[0], dt) + 0.45f * pulse (v.phase[1], dt2, 0.5);
                            advance (v.phase[0], dt);
                            advance (v.phase[1], dt2);
                            break;
                        }
                        case Wave::supersaw:
                        {
                            for (int u = 0; u < unison; ++u)
                            {
                                const double du = juce::jmin (0.45, dt * detuneMul[(size_t) u]);
                                x += saw (v.phase[(size_t) u], du) * (u == unison / 2 ? 0.5f : 0.32f);
                                advance (v.phase[(size_t) u], du);
                            }
                            break;
                        }
                    }
                    sum += x * v.env * (0.55f + 0.45f * v.velocity);
                }

                // freies Rauschen (Flüstern): ohne Noten
                noiseLevel += (noiseTarget - noiseLevel) * 0.001f;
                if (noiseLevel > 1.0e-4f)
                    sum += (rng.nextFloat() * 2.0f - 1.0f) * noiseLevel * 0.6f;

                out[i] = sum * 0.35f;
            }
        }

        double sampleRate = 48000.0;
        std::array<Voice, maxVoices> voices {};
        std::vector<int> held;
        bool monoMode = false;
        double monoFreq = 0.0;
        float bend = 0.0f, noiseLevel = 0.0f;
        juce::uint32 counter = 0;
        juce::Random rng { 1234 };
    };
}
