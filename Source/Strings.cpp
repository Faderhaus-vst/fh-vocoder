// FH Vocoder: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: PB Kit\I18N.md.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Oberfläche)
        { "param.carrier",   "Carrier",       "Träger" },
        { "param.wave",      "Wave",          "Welle" },
        { "param.octave",    "Octave",        "Oktave" },
        { "param.detune",    "Detune",        "Verstimmung" },
        { "param.bands",     "Bands",         "Bänder" },
        { "param.spacing",   "Spacing",       "Verteilung" },
        { "param.low",       "Low",           "Tief" },
        { "param.high",      "High",          "Hoch" },
        { "param.width",     "Width",         "Breite" },
        { "param.formant",   "Formant",       "Formant" },
        { "param.attack",    "Attack",        "Attack" },
        { "param.release",   "Release",       "Release" },
        { "param.sibilance", "Sibilance",     "Zischlaute" },
        { "param.spread",    "Spread",        "Stereo" },
        { "param.mix",       "Mix",           "Mix" },
        { "param.output",    "Output",        "Ausgang" },

        // Auswahl
        { "choice.carrier.synth",     "Synth",      "Synth" },
        { "choice.carrier.sidechain", "Sidechain",  "Sidechain" },
        { "choice.wave.saw",          "Saw",        "Sägezahn" },
        { "choice.wave.square",       "Square",     "Rechteck" },
        { "choice.wave.noise",        "Noise",      "Rauschen" },
        { "choice.wave.supersaw",     "Supersaw",   "Supersaw" },
        { "choice.wave.saw.short",    "Saw",        "Säge" },
        { "choice.wave.square.short", "Square",     "Rechteck" },
        { "choice.wave.noise.short",  "Noise",      "Rauschen" },
        { "choice.wave.supersaw.short", "Super",    "Super" },
        { "choice.spacing.log",       "Log",        "Log" },
        { "choice.spacing.mel",       "Mel",        "Mel" },
        { "choice.spacing.linear",    "Linear",     "Linear" },

        // Oberfläche (Handoff Voice FX)
        { "ui.source",       "Source",            "Quelle" },
        { "ui.carrier",      "Carrier",           "Träger" },
        { "ui.filterbank",   "Filter bank",       "Filterbank" },
        { "ui.envelope",     "Envelope & output", "Hüllkurve & Ausgang" },
        { "ui.bandsWord",    "bands",             "Bänder" },
        { "ui.lgVoice",      "Voice",             "Stimme" },
        { "ui.lgCarrier",    "Carrier",           "Träger" },
        { "ui.lgOut",        "Result",            "Ergebnis" },
        { "ui.hint",         "Drag Low and High in the filter bank · scroll over it for Bands",
                             "Tief und Hoch in der Filterbank ziehen · Mausrad dort = Bänder" },
        { "ui.eMidiTitle",   "Play MIDI notes or chords", "MIDI-Noten oder Akkorde spielen" },
        { "ui.eMidiSub",     "MIDI Out channel in the Channel Rack → port of the plugin wrapper",
                             "MIDI-Out-Kanal im Channel Rack → Port des Plugin-Wrappers" },
        { "ui.eScTitle",     "No sidechain signal", "Kein Sidechain-Signal" },
        { "ui.eScSub",       "Route an instrument to the sidechain input, then pick it as input 2",
                             "Instrument auf den Sidechain-Eingang routen, dann als Eingang 2 wählen" },
        { "route.voice",     "Voice",             "Stimme" },
        { "route.midi",      "MIDI",              "MIDI" },
        { "route.sc",        "Sidechain",         "Sidechain" },
        { "inout",           "In · Out",          "Ein · Aus" },

        // Presets
        { "cat.robot",            "Robot",          "Roboter" },
        { "cat.pad",              "Pads & choirs",  "Flächen & Chöre" },
        { "cat.texture",          "Textures",       "Texturen" },
        { "preset.classicRobot",  "Classic Robot",  "Klassischer Roboter" },
        { "preset.deepRobot",     "Deep Robot",     "Tiefer Roboter" },
        { "preset.daftStyle",     "French Touch",   "French Touch" },
        { "preset.choirPad",      "Choir Pad",      "Chor-Fläche" },
        { "preset.glassChoir",    "Glass Choir",    "Glaschor" },
        { "preset.sidechainPad",  "Sidechain Pad",  "Sidechain-Fläche" },
        { "preset.whisper",       "Whisper",        "Flüstern" },
        { "preset.radioVoice",    "Radio Robot",    "Radio-Roboter" },
    };
    return table;
}
