#include "VocoderEditor.h"

using namespace juce;
using namespace fx;

namespace
{
    void setPalette()
    {
        palette().a = { Colour (0xff3FE0C5), Colour (0xff16917C), Colour (0xff137867) };
        palette().b = { Colour (0xffFF4FB4), Colour (0xffD4157F), Colour (0xffC2106F) };
    }

    constexpr float SX = 16, SY = 60, SW = 928, SH = 262;
    constexpr float PX = SX + 14, PW = SW - 28, PY = SY + 40, PH = 188, BASE = PY + PH;
    constexpr float F_MIN = 30.0f, F_MAX = 18000.0f;
    float freqX (float f) { return PX + PW * std::log (f / F_MIN) / std::log (F_MAX / F_MIN); }
    float fromX (float x) { return F_MIN * std::pow (F_MAX / F_MIN, (x - PX) / PW); }

    const StringArray& spacingKeys()
    {
        static const StringArray k { "choice.spacing.log", "choice.spacing.mel", "choice.spacing.linear" };
        return k;
    }
}

//==============================================================================
class VocoderPage : public Page
{
public:
    explicit VocoderPage (VocoderProcessor& p) : proc (p), presets (p), bypass (p.params)
    {
        auto& st = p.params;
        demo = SystemStats::getEnvironmentVariable ("FH_SNAPSHOT", {}).isNotEmpty();
        if (demo) p.presets().loadFactory (0);   // Vorschaubild: Classic Robot
        setPalette();

        source = add (std::make_unique<Pills> (st, "carrier", StringArray { "choice.carrier.synth", "choice.carrier.sidechain" }));
        wave = add (std::make_unique<Pills> (st, "wave", StringArray { "choice.wave.saw", "choice.wave.square", "choice.wave.noise", "choice.wave.supersaw" }));
        wave->size = 11.5f;
        spacing = add (std::make_unique<Pills> (st, "spacing", spacingKeys()));
        spacing->size = 11.5f;
        octave = add (std::make_unique<Stepper> (st, "octave", "param.octave"));
        octave->format = [] (float v) { const auto s = sgn (v, 0); return s.isEmpty() ? String ("0") : s; };

        detune = add (std::make_unique<ArcSlider> (st, "detune", "param.detune", 90.0f));
        detune->format = [] (float v) { return pct (v * 100); };
        detune->isActive = [this] { return roundToInt (proc.param ("wave")) == 3; };

        bands = add (std::make_unique<Ring> (st, "bands", "param.bands"));
        bands->format = [] (float v) { return String (roundToInt (v)); };
        bands->activity = [this] { return meanVoice; };
        low = add (std::make_unique<ArcSlider> (st, "low", "param.low", 72.0f));
        low->format = [] (float v) { return hz (v); };
        high = add (std::make_unique<ArcSlider> (st, "high", "param.high", 72.0f));
        high->format = [] (float v) { return hz (v); };
        formant = add (std::make_unique<Knob> (st, "formant", "param.formant", 44.0f, true));
        formant->format = [] (float v) { return fx::st (v); };
        width = add (std::make_unique<Knob> (st, "width", "param.width", 44.0f));
        width->format = [] (float v) { return pct (v); };

        attack = add (std::make_unique<ArcSlider> (st, "attack", "param.attack", 88.0f));
        attack->format = [] (float v) { return ms (v); };
        release = add (std::make_unique<ArcSlider> (st, "release", "param.release", 88.0f));
        release->format = [] (float v) { return ms (v); };
        sibilance = add (std::make_unique<ArcSlider> (st, "sibilance", "param.sibilance", 88.0f));
        sibilance->format = [] (float v) { return pct (v * 100); };
        spread = add (std::make_unique<Knob> (st, "spread", "param.spread", 44.0f));
        spread->format = [] (float v) { return pct (v * 100); };
        mix = add (std::make_unique<Knob> (st, "mix", "param.mix", 44.0f));
        mix->format = [] (float v) { return pct (v * 100); };
        output = add (std::make_unique<Knob> (st, "output", "param.output", 44.0f, true));
        output->format = [] (float v) { return db (v); };

        addAndMakeVisible (presets);
        addAndMakeVisible (bypass);
        lowParam = st.getParameter ("low");
        highParam = st.getParameter ("high");
        bandsParam = st.getParameter ("bands");

        const float GY = 346, KY = 462;
        source->place (16, GY + 32);
        wave->place (16, GY + 82);
        octave->place (16, GY + 134);
        detune->place (190, GY + 128);
        spacing->place (320, GY + 32);
        bands->place (378, KY);
        low->place (476, GY + 22);
        high->place (556, GY + 22);
        formant->place (512, KY);
        width->place (592, KY);
        attack->place (652, GY + 22);
        release->place (754, GY + 22);
        sibilance->place (856, GY + 22);
        spread->place (698, KY);
        mix->place (798, KY);
        output->place (898, KY);
    }

    void refresh() override
    {
        setPalette();
        const auto& d = proc.getDsp();
        inMeter.push (demo ? 0.4f : proc.getAndResetInputPeak());
        outMeter.push (demo ? 0.5f : proc.getAndResetOutputPeak());
        const int n = demo ? 20 : d.getNumBands();
        float sum = 0.0f, maxCar = 1.0e-9f;
        for (int b = 0; b < n; ++b) maxCar = jmax (maxCar, demo ? 1.0f : d.getCarrierLevel (b));
        auto smooth = [] (float& s, float v) { s = v > s ? s + (v - s) * 0.95f : s + (v - s) * 0.105f; };
        for (int b = 0; b < VocoderDsp::maxBands; ++b)
        {
            float mod = 0.0f, car = 0.0f;
            if (demo && b < n)
            {
                const float t = (float) b / (float) (n - 1);
                mod = jmax (.06f, .92f * std::exp (-std::pow ((t - .32f) / .22f, 2.0f)) + .55f * std::exp (-std::pow ((t - .62f) / .12f, 2.0f)) + .05f);
                car = jmin (.96f, .58f + .09f * std::sin ((float) b * 0.9f) + .25f * (1.0f - t));
            }
            else if (b < n)
            {
                mod = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (d.getBandLevel (b) * 2.5f, -48.0f) + 48.0f) / 48.0f);
                car = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (d.getCarrierLevel (b) / maxCar, -36.0f) + 36.0f) / 36.0f);
            }
            if (demo) { shownMod[(size_t) b] = mod; shownCar[(size_t) b] = car; }
            else { smooth (shownMod[(size_t) b], mod); smooth (shownCar[(size_t) b], car); }
            if (b < n) sum += shownMod[(size_t) b];
        }
        meanVoice = n > 0 ? sum / (float) n : 0.0f;

        bool anyNote = demo;
        for (int note = 0; note < 128 && ! anyNote; ++note) anyNote = d.isNoteHeld (note);
        voiceHold.push (demo || inMeter.value > 0.0f);
        midiHold.push (anyNote);
        scHold.push (proc.hasSidechainSignal());
        const bool sc = roundToInt (proc.param ("carrier")) == 1;
        const bool noise = roundToInt (proc.param ("wave")) == 2;
        emptyMidi.push (! demo && ! sc && ! noise && ! anyNote);
        emptySc.push (! demo && sc && ! proc.hasSidechainSignal());
        unvoiced = demo ? 0.6f : d.getUnvoiced();
        repaint();
    }

    void paint (Graphics& g) override
    {
        paintHeader (g, "Vocoder", bypass.bypassed() ? 0.0f : outMeter.value, {});
        paintStage (g);
        const float GY = 346;
        groupHead (g, 16, GY, 284, T ("ui.carrier"));
        fx::label (g, 16, GY + 24, T ("ui.source"));
        fx::label (g, 16, GY + 74, T ("param.wave"));
        groupHead (g, 320, GY, 308, T ("ui.filterbank"));
        fx::label (g, 320, GY + 24, T ("param.spacing"));
        groupHead (g, 652, GY, 292, T ("ui.envelope"));
        paintFooter (g, { { "voice", voiceHold.on() }, { "midi", midiHold.on() }, { "sc", scHold.on() } }, T ("ui.hint"),
                     inMeter.value, outMeter.value);
    }

    void paintOverChildren (Graphics& g) override
    {
        if (bypass.bypassed())   // Bypass: Inhalt gedämpft (Profi §3)
        {
            g.setColour (tok().bgBottom.withAlpha (0.6f));
            g.fillRect (0, 50, 960, 520);
        }
    }

    //--- Maus in der Filterbank: Low/High ziehen, Mausrad = Bänder ---------------------------
    void mouseDown (const MouseEvent& e) override
    {
        dragEdge = 0;
        if (! plotArea().contains (e.position)) return;
        const float xl = freqX (proc.param ("low")), xh = freqX (proc.param ("high"));
        if (std::abs (e.position.x - xl) < 12) dragEdge = 1;
        else if (std::abs (e.position.x - xh) < 12) dragEdge = 2;
        if (dragEdge != 0) (dragEdge == 1 ? lowParam : highParam)->beginChangeGesture();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (dragEdge == 0) return;
        auto* p = dragEdge == 1 ? lowParam : highParam;
        const auto r = p->getNormalisableRange();
        p->setValueNotifyingHost (p->convertTo0to1 (jlimit (r.start, r.end, fromX (e.position.x))));
    }
    void mouseUp (const MouseEvent&) override
    {
        if (dragEdge != 0) (dragEdge == 1 ? lowParam : highParam)->endChangeGesture();
        dragEdge = 0;
    }
    void mouseMove (const MouseEvent& e) override
    {
        const float xl = freqX (proc.param ("low")), xh = freqX (proc.param ("high"));
        const bool near = plotArea().contains (e.position) && (std::abs (e.position.x - xl) < 12 || std::abs (e.position.x - xh) < 12);
        setMouseCursor (near ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (! plotArea().contains (e.position)) return;
        const float v = jlimit (8.0f, 40.0f, std::round (proc.param ("bands")) + (w.deltaY > 0 ? 1.0f : -1.0f));
        bandsParam->beginChangeGesture();
        bandsParam->setValueNotifyingHost (bandsParam->convertTo0to1 (v));
        bandsParam->endChangeGesture();
    }

private:
    template <typename C> C* add (std::unique_ptr<C> c) { addAndMakeVisible (*c); auto* raw = c.get(); owned.emplace_back (std::move (c)); return raw; }
    static Rectangle<float> plotArea() { return { PX, PY, PW, PH }; }

    void paintStage (Graphics& g)
    {
        const auto& t = tok();
        const auto& d = proc.getDsp();
        stage (g, { SX, SY, SW, SH }, T ("ui.filterbank"));
        const int n = jlimit (VocoderDsp::minBands, VocoderDsp::maxBands, roundToInt (proc.param ("bands")));
        const int spacingIdx = jlimit (0, 2, roundToInt (proc.param ("spacing")));
        const String info = String (n) + " " + T ("ui.bandsWord") + " " + dot() + " " + T (spacingKeys()[spacingIdx]);
        text (g, info, SX + 14 + tw (T ("ui.filterbank"), 10.5f, 700, .16f, true) + 12, SY + 19, 12, 600, t.text);

        // rechts im Bühnenkopf: S/T-Schild, gehaltene Noten, Legende
        const String stLabel ("S / T");
        float rx = SX + SW - 14 - lampWidth (stLabel);
        lamp (g, rx, SY + 6, stLabel, unvoiced > 0.3f, 20, ACC2());
        rx -= 18;
        StringArray notes;
        if (demo) notes = { "C3", "E3", "G3", "B3" };
        else for (int note = 0; note < 128; ++note) if (d.isNoteHeld (note)) notes.add (noteName (note));
        if (notes.size() > 6) { const int extra = notes.size() - 6; notes.removeRange (6, notes.size()); notes.add ("+" + String (extra)); }
        float notesW = 0;
        for (auto& s : notes) notesW += tw (s, 11.5f, 700) + 20 + 4;
        rx -= notesW;
        float cx = rx;
        for (auto& s : notes) cx += chip (g, cx, SY + 6, s, Anchor::start, 20, 11.5f, ACC2()) + 4;
        const char* lg[] { "ui.lgVoice", "ui.lgCarrier", "ui.lgOut" };
        float legW = 0;
        for (auto* k : lg) legW += 14 + tw (T (k), 12, 600) + 16;
        float lx = rx - 20 - legW;
        for (int i = 0; i < 3; ++i)
        {
            if (i == 0) { g.setColour (ACC().withAlpha (.55f)); g.fillRoundedRectangle (lx, SY + 14.5f, 10, 3, 1.5f); }
            if (i == 1) { g.setColour (A2 (.18f)); g.fillRoundedRectangle (lx, SY + 11, 10, 10, 2); g.setColour (ACC2()); g.fillRect (lx, SY + 11, 10.0f, 2.0f); }
            if (i == 2) { g.setColour (ACC()); g.fillRoundedRectangle (lx + 2, SY + 10, 6, 11, 1.5f); }
            text (g, T (lg[i]), lx + 14, SY + 20, 12, 600, t.muted);
            lx += 14 + tw (T (lg[i]), 12, 600) + 16;
        }

        // Raster und Frequenzachse
        for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
        {
            g.setColour (t.grid);
            g.fillRect (freqX (f), PY, 1.0f, PH);
            text (g, f < 1000 ? String ((int) f) : String ((int) (f / 1000)) + "k", freqX (f), BASE + 18, 11, 600, t.faint, Anchor::middle);
        }
        for (float q : { .25f, .5f, .75f }) { g.setColour (t.grid); g.fillRect (PX, BASE - PH * q, PW, 1.0f); }
        g.setColour (t.line2);
        g.fillRect (PX, BASE, PW, 1.0f);

        // Bänder mit den echten Kanten aus dem DSP (Offener Punkt 4)
        const auto s = proc.settings();
        std::array<float, VocoderDsp::maxBands + 1> edges {};
        const double sr = proc.getProcessingSampleRate() > 0.0 ? proc.getProcessingSampleRate() : 48000.0;
        VocoderDsp::bandEdges (s, sr, edges.data(), n);
        Path contour;
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (Rectangle<float> (PX, PY - 4, PW, PH + 4).toNearestInt());
            for (int b = 0; b < n; ++b)
            {
                const float x0 = freqX (jlimit (F_MIN, F_MAX, edges[(size_t) b])) + 1.5f;
                const float x1 = freqX (jlimit (F_MIN, F_MAX, edges[(size_t) b + 1])) - 1.5f;
                const float w = jmax (1.0f, x1 - x0), cxm = (x0 + x1) / 2;
                const float car = jmin (.96f, shownCar[(size_t) b]), mod = jmin (.98f, shownMod[(size_t) b]);
                g.setColour (A2 (t.dark ? .13f : .12f));
                g.fillRoundedRectangle (x0, BASE - PH * car, w, PH * car, jmin (3.0f, w / 2));
                g.setColour (A2 (.85f));
                g.drawLine (x0 + 1, BASE - PH * car + .75f, x1 - 1, BASE - PH * car + .75f, 1.5f);
                const float vw = w * .62f, vx = cxm - vw / 2, vh = PH * mod * car;
                if (vh > 0.5f)
                {
                    g.setGradientFill (ColourGradient (A (.95f), 0, BASE - vh, A (.30f), 0, BASE, false));
                    g.fillRoundedRectangle (vx, BASE - vh, vw, vh, jmin (2.5f, vw / 2));
                }
                g.setColour (ACC().withAlpha (.55f));
                g.fillRoundedRectangle (vx, BASE - PH * mod - 1.5f, vw, 3, 1.5f);
                if (b == 0) contour.startNewSubPath (cxm, BASE - PH * mod); else contour.lineTo (cxm, BASE - PH * mod);
            }
        }
        Path dashed;
        const float dashes[] { 3.0f, 3.0f };
        PathStrokeType (1.25f).createDashedStroke (dashed, contour, dashes, 2);
        g.setColour (A (.45f));
        g.fillPath (dashed);

        // Low / High: abgedunkelt außerhalb, Linie, Griff, Chip
        const float lo = proc.param ("low"), hi = proc.param ("high");
        const float xl = freqX (lo), xh = freqX (hi);
        g.setColour (t.dim);
        g.fillRect (PX, PY, xl - PX, PH);
        g.fillRect (xh, PY, PX + PW - xh, PH);
        for (int k = 0; k < 2; ++k)
        {
            const float x = k == 0 ? xl : xh;
            g.setColour (ACC());
            g.fillRect (x - 0.75f, PY, 1.5f, PH);
            g.setColour (t.thumb);
            g.fillRoundedRectangle (x - 4, PY + PH / 2 - 14, 8, 28, 4);
            g.setColour (ACC());
            g.drawRoundedRectangle (x - 4, PY + PH / 2 - 14, 8, 28, 4, 1.5f);
            g.drawLine (x - 1.2f, PY + PH / 2 - 6, x - 1.2f, PY + PH / 2 + 6, 1.0f);
            g.drawLine (x + 1.2f, PY + PH / 2 - 6, x + 1.2f, PY + PH / 2 + 6, 1.0f);
            const String label = k == 0 ? T ("param.low") + " " + hz (lo) : T ("param.high") + " " + hz (hi);
            chip (g, k == 0 ? x + 8 : x - 8, PY + 6, label, k == 0 ? Anchor::start : Anchor::end);
        }
        const float formantSt = proc.param ("formant");
        if (std::abs (formantSt) >= 0.05f)
            chip (g, PX + 6, BASE - 30, T ("param.formant") + " " + fx::st (formantSt));

        emptyState (g, { 30, 96, 900, 190 }, 480, 196, "midi", T ("ui.eMidiTitle"), T ("ui.eMidiSub"), emptyMidi.alpha);
        emptyState (g, { 30, 96, 900, 190 }, 480, 196, "sc", T ("ui.eScTitle"), T ("ui.eScSub"), emptySc.alpha);
    }

    VocoderProcessor& proc;
    bool demo = false;
    PresetBar presets;
    Bypass bypass;
    std::vector<std::unique_ptr<Component>> owned;
    Pills *source = nullptr, *wave = nullptr, *spacing = nullptr;
    Stepper* octave = nullptr;
    ArcSlider *detune = nullptr, *low = nullptr, *high = nullptr, *attack = nullptr, *release = nullptr, *sibilance = nullptr;
    Ring* bands = nullptr;
    Knob *formant = nullptr, *width = nullptr, *spread = nullptr, *mix = nullptr, *output = nullptr;
    RangedAudioParameter *lowParam = nullptr, *highParam = nullptr, *bandsParam = nullptr;
    int dragEdge = 0;

    std::array<float, VocoderDsp::maxBands> shownMod {}, shownCar {};
    float meanVoice = 0.0f, unvoiced = 0.0f;
    Meter inMeter, outMeter;
    Hold voiceHold, midiHold, scHold;
    EmptyFade emptyMidi, emptySc;
};

AudioProcessorEditor* createVocoderEditor (VocoderProcessor& p) { return new Editor (p, std::make_unique<VocoderPage> (p)); }
AudioProcessorEditor* VocoderProcessor::createEditor() { return createVocoderEditor (*this); }
