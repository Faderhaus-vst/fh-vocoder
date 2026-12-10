#pragma once

// Oberfläche von FH Vocoder nach dem Claude-Design-Handoff „Weiteres · Voice FX“ (vocoder.html): 960 × 600, skalierbar.
// Bühne „Filterbank“ in drei Ebenen (Träger, Ergebnis, Stimme) mit ziehbaren Low/High-Kanten, Konsole Träger /
// Filterbank / Hüllkurve & Ausgang, Fuß mit Signalweg-Chips. Gemeinsame Bausteine: FxUi.h.

#include "VocoderProcessor.h"
#include "FxUi.h"

juce::AudioProcessorEditor* createVocoderEditor (VocoderProcessor&);
