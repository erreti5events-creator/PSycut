#include "PluginEditor.h"

using namespace juce;
using APVTS = AudioProcessorValueTreeState;

namespace
{
    Font fnt (float h, bool bold = false)
    {
        return Font (FontOptions (h, bold ? Font::bold : Font::plain));
    }

    void styleLabel (Label& l, const String& text, float size = 12.0f, Colour c = theme::dim,
                     Justification j = Justification::centred)
    {
        l.setText (text, dontSendNotification);
        l.setJustificationType (j);
        l.setColour (Label::textColourId, c);
        l.setFont (fnt (size));
    }

    // ------------------------------------------------------------------------------
    class Knob : public Component
    {
    public:
        Knob (APVTS& s, const String& id, const String& title)
        {
            slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (Slider::TextBoxBelow, false, 74, 16);
            addAndMakeVisible (slider);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            label.setBounds (r.removeFromTop (16));
            slider.setBounds (r);
        }
        Slider slider;
        Label label;
    private:
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    class Choice : public Component
    {
    public:
        Choice (APVTS& s, const String& id, const String& title)
        {
            if (auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (id)))
                box.addItemList (p->choices, 1);
            addAndMakeVisible (box);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 0);
            label.setBounds (r.removeFromTop (16));
            box.setBounds (r.withSizeKeepingCentre (r.getWidth(), 28));
        }
        ComboBox box;
        Label label;
    private:
        std::unique_ptr<APVTS::ComboBoxAttachment> att;
    };

    class Toggle : public Component
    {
    public:
        Toggle (APVTS& s, const String& id, const String& title, const String& buttonText)
        {
            button.setButtonText (buttonText);
            button.setClickingTogglesState (true);
            addAndMakeVisible (button);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::ButtonAttachment> (s, id, button);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 0);
            label.setBounds (r.removeFromTop (16));
            button.setBounds (r.withSizeKeepingCentre (jmin (96, r.getWidth()), 32));
        }
        TextButton button;
        Label label;
    private:
        std::unique_ptr<APVTS::ButtonAttachment> att;
    };

    class HSlider : public Component
    {
    public:
        HSlider (APVTS& s, const String& id, const String& title)
        {
            slider.setSliderStyle (Slider::LinearHorizontal);
            slider.setTextBoxStyle (Slider::TextBoxRight, false, 44, 22);
            addAndMakeVisible (slider);
            styleLabel (label, title);
            addAndMakeVisible (label);
            att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 0);
            label.setBounds (r.removeFromTop (16));
            slider.setBounds (r.withSizeKeepingCentre (r.getWidth(), 28));
        }
        Slider slider;
        Label label;
    private:
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    void layoutRow (Rectangle<int> area, const std::vector<Component*>& items)
    {
        if (items.empty()) return;
        const int w = area.getWidth() / (int) items.size();
        for (auto* c : items)
            c->setBounds (area.removeFromLeft (w));
    }

    void drawGroup (Graphics& g, Rectangle<int> r, const String& title)
    {
        g.setColour (theme::panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (theme::line);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (theme::accent);
        g.setFont (fnt (11.0f, true));
        g.drawText (title, r.getX() + 14, r.getY() + 6, 300, 16, Justification::centredLeft);
    }

    // ------------------------------------------------------------------------------
    class MainPage : public Component
    {
    public:
        explicit MainPage (PsyCutProcessor& p)
            : phrase (p.apvts, "phrase", "PHRASE"), algo (p.apvts, "algo", "RANDOM ALGORITHM"),
              source (p.apvts, "seqMode", "SOURCE"), seed (p.apvts, "seed", "SEED"),
              hits (p.apvts, "euclidHits", "EUCLID HITS"), rot (p.apvts, "euclidRot", "EUCLID ROTATE"),
              bmin (p.apvts, "blockMin", "BLOCK MIN"), bmax (p.apvts, "blockMax", "BLOCK MAX"),
              cut (p.apvts, "cut", "CUT AMOUNT"), reps (p.apvts, "repeats", "MAX REPEATS"),
              shuf (p.apvts, "shuffle", "SHUFFLE"), reach (p.apvts, "reach", "REACH"),
              rev (p.apvts, "reverse", "REVERSE"),
              fillP (p.apvts, "fillProb", "FILL PROB"), fillL (p.apvts, "fillLen", "FILL LENGTH"),
              hold (p.apvts, "hold", "MANUAL STUTTER", "HOLD"), holdR (p.apvts, "holdRate", "HOLD RATE"),
              mix (p.apvts, "mix", "MIX"), fade (p.apvts, "fade", "DECLICK")
        {
            for (auto* c : std::initializer_list<Component*> { &phrase, &algo, &source, &seed, &hits, &rot,
                                                              &bmin, &bmax, &cut, &reps, &shuf, &reach, &rev,
                                                              &fillP, &fillL, &hold, &holdR, &mix, &fade })
                addAndMakeVisible (c);
        }

        void paint (Graphics& g) override
        {
            drawGroup (g, r1, "STRUCTURE");
            drawGroup (g, r2, "CUTS");
            drawGroup (g, r3, "FILL  /  HOLD  /  OUTPUT");
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (4);
            const int h = (a.getHeight() - 20) / 3;
            r1 = a.removeFromTop (h); a.removeFromTop (10);
            r2 = a.removeFromTop (h); a.removeFromTop (10);
            r3 = a;
            layoutRow (r1.reduced (8, 0).withTrimmedTop (24).withTrimmedBottom (6), { &phrase, &algo, &source, &seed, &hits, &rot });
            layoutRow (r2.reduced (8, 0).withTrimmedTop (24).withTrimmedBottom (6), { &bmin, &bmax, &cut, &reps, &shuf, &reach, &rev });
            layoutRow (r3.reduced (8, 0).withTrimmedTop (24).withTrimmedBottom (6), { &fillP, &fillL, &hold, &holdR, &mix, &fade });
        }

    private:
        Rectangle<int> r1, r2, r3;
        Choice phrase, algo, source;
        Knob seed, hits, rot, bmin, bmax, cut, reps, shuf, reach, rev, fillP;
        Choice fillL;
        Toggle hold;
        Choice holdR;
        Knob mix, fade;
    };

    // ------------------------------------------------------------------------------
    class LfoScope : public Component, private Timer
    {
    public:
        LfoScope (PsyCutProcessor& p, int index) : proc (p), idx (index) { startTimerHz (30); }

        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (theme::panel2);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (theme::line);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);

            const auto L = readLfo();
            const int seed = (int) proc.apvts.getRawParameterValue ("seed")->load();
            const double bar16 = proc.uiBar16.load(), bpm = proc.uiBpm.load(), cur = proc.uiPos16.load();
            const double len = psycut::cycleLen16 (L, bar16, bpm);
            const double startPos = (std::floor (cur / len + L.phase) - L.phase) * len;
            const bool active = L.dest != psycut::DestOff && L.depth != 0.0f;

            const float cy = r.getCentreY(), amp = r.getHeight() * 0.38f;
            g.setColour (theme::line);
            g.drawHorizontalLine ((int) cy, r.getX() + 4, r.getRight() - 4);

            Path path;
            const int N = jmax (2, (int) r.getWidth() - 8);
            for (int x = 0; x <= N; ++x)
            {
                const double pos = startPos + (double) x / N * 2.0 * len;
                const float v = (float) psycut::lfoValue (L, idx, seed, pos, bar16, bpm);
                const float px = r.getX() + 4.0f + (r.getWidth() - 8.0f) * (float) x / (float) N;
                const float py = cy - v * amp;
                if (x == 0) path.startNewSubPath (px, py); else path.lineTo (px, py);
            }
            g.setColour (active ? theme::accent : theme::dim);
            g.strokePath (path, PathStrokeType (1.6f));

            if (proc.uiPlaying.load())
            {
                const float v = (float) psycut::lfoValue (L, idx, seed, cur, bar16, bpm);
                const float xn = (float) ((cur - startPos) / (2.0 * len));
                const float px = r.getX() + 4.0f + (r.getWidth() - 8.0f) * jlimit (0.0f, 1.0f, xn);
                g.setColour (theme::accent2);
                g.fillEllipse (px - 4.0f, cy - v * amp - 4.0f, 8.0f, 8.0f);
            }
        }

    private:
        psycut::LfoParams readLfo() const
        {
            const String pre = "lfo" + String (idx + 1);
            auto get = [this] (const String& id) { return proc.apvts.getRawParameterValue (id)->load(); };
            psycut::LfoParams L;
            L.dest = (int) get (pre + "dest");   L.shape = (int) get (pre + "shape");
            L.sync = get (pre + "sync") > 0.5f;  L.rateIdx = (int) get (pre + "rate");
            L.freqHz = get (pre + "hz");         L.phase = get (pre + "phase") * 0.01f;
            L.depth = get (pre + "depth") * 0.01f;
            return L;
        }
        void timerCallback() override { repaint(); }

        PsyCutProcessor& proc;
        int idx;
    };

    class ModPage : public Component, private Timer
    {
    public:
        explicit ModPage (PsyCutProcessor& p) : proc (p)
        {
            for (int i = 0; i < psycut::kNumLfos; ++i)
            {
                const String pre = "lfo" + String (i + 1);
                auto& r = rows[(size_t) i];
                styleLabel (r.title, "LFO " + String (i + 1), 15.0f, theme::accent, Justification::centredLeft);
                r.title.setFont (fnt (15.0f, true));
                r.dest  = std::make_unique<Choice> (p.apvts, pre + "dest", "TARGET");
                r.shape = std::make_unique<Choice> (p.apvts, pre + "shape", "SHAPE");
                r.sync  = std::make_unique<Toggle> (p.apvts, pre + "sync", "TEMPO", "SYNC");
                r.rate  = std::make_unique<Choice> (p.apvts, pre + "rate", "RATE");
                r.hz    = std::make_unique<Knob> (p.apvts, pre + "hz", "FREE HZ");
                r.phase = std::make_unique<Knob> (p.apvts, pre + "phase", "PHASE");
                r.depth = std::make_unique<Knob> (p.apvts, pre + "depth", "DEPTH");
                r.scope = std::make_unique<LfoScope> (p, i);
                addAndMakeVisible (r.title);
                for (auto* c : std::initializer_list<Component*> { r.dest.get(), r.shape.get(), r.sync.get(), r.rate.get(),
                                                                  r.hz.get(), r.phase.get(), r.depth.get(), r.scope.get() })
                    addAndMakeVisible (c);
            }
            startTimerHz (8);
            timerCallback();
        }

        void paint (Graphics& g) override
        {
            for (int i = 0; i < psycut::kNumLfos; ++i)
                drawGroup (g, rects[(size_t) i], "");
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (4);
            const int h = (a.getHeight() - 3 * 8) / psycut::kNumLfos;
            for (int i = 0; i < psycut::kNumLfos; ++i)
            {
                auto row = a.removeFromTop (h); a.removeFromTop (8);
                rects[(size_t) i] = row;
                auto r = row.reduced (10, 6);
                auto& w = rows[(size_t) i];
                w.title.setBounds (r.removeFromLeft (58));
                w.dest->setBounds (r.removeFromLeft (130));
                w.shape->setBounds (r.removeFromLeft (130));
                w.sync->setBounds (r.removeFromLeft (84));
                w.rate->setBounds (r.removeFromLeft (92));
                w.hz->setBounds (r.removeFromLeft (84));
                w.phase->setBounds (r.removeFromLeft (84));
                w.depth->setBounds (r.removeFromLeft (84));
                w.scope->setBounds (r.reduced (6, 4));
            }
        }

    private:
        void timerCallback() override
        {
            for (int i = 0; i < psycut::kNumLfos; ++i)
            {
                const bool sync = proc.apvts.getRawParameterValue ("lfo" + String (i + 1) + "sync")->load() > 0.5f;
                auto& r = rows[(size_t) i];
                r.rate->setAlpha (sync ? 1.0f : 0.35f);
                r.hz->setAlpha (sync ? 0.35f : 1.0f);
            }
        }

        struct Row
        {
            Label title;
            std::unique_ptr<Choice> dest, shape, rate;
            std::unique_ptr<Toggle> sync;
            std::unique_ptr<Knob> hz, phase, depth;
            std::unique_ptr<LfoScope> scope;
        };
        PsyCutProcessor& proc;
        std::array<Row, psycut::kNumLfos> rows;
        std::array<Rectangle<int>, psycut::kNumLfos> rects;
    };

    // ------------------------------------------------------------------------------
    class StepGrid : public Component, private Timer
    {
    public:
        explicit StepGrid (PsyCutProcessor& p) : proc (p) { startTimerHz (30); }

        void paint (Graphics& g) override
        {
            const int n = steps();
            const float cw = cellW (n);
            const float sl = stepLen();
            const bool playing = proc.uiPlaying.load();
            const int cur = playing ? (int) (((int64_t) std::floor (proc.uiPhrasePos16.load() / sl) % n + n) % n) : -1;
            const int beatSteps = jmax (1, (int) std::lround (4.0f / sl));

            static const char* names[kLanes] = { "TYPE", "REPEATS", "BACK", "REVERSE", "PROB %", "LEVEL %" };
            g.setFont (fnt (11.0f, true));
            for (int l = 0; l < kLanes; ++l)
            {
                g.setColour (theme::dim);
                g.drawText (names[l], 4, laneTop (l), kLabelW - 8, kLaneH[l], Justification::centredLeft);
            }

            for (int i = 0; i < n; ++i)
            {
                const auto s = proc.getStep (i);
                const float x = kLabelW + cw * (float) i;

                // step number / beat marker
                g.setColour ((i % beatSteps) == 0 ? theme::accent : theme::dim);
                g.setFont (fnt (10.0f, (i % beatSteps) == 0));
                g.drawText (String (i + 1), Rectangle<float> (x, 0.0f, cw, (float) kTopPad).toNearestInt(), Justification::centred);

                const bool on = s.type == 1;
                const Colour barCol = on ? theme::accent : (s.type == 2 ? theme::warn.withAlpha (0.5f) : theme::dim.withAlpha (0.45f));

                for (int l = 0; l < kLanes; ++l)
                {
                    auto cell = cellRect (l, i, n).reduced (1.5f);
                    g.setColour (((i / beatSteps) % 2 == 0) ? theme::panel2 : theme::panel2.brighter (0.06f));
                    g.fillRoundedRectangle (cell, 3.0f);

                    if (l == 0)
                    {
                        if (s.type == 1)      g.setColour (theme::accent);
                        else if (s.type == 2) g.setColour (theme::warn);
                        else                  g.setColour (Colours::transparentBlack);
                        g.fillRoundedRectangle (cell, 3.0f);
                        g.setColour (s.type == 0 ? theme::dim : theme::bg);
                        g.setFont (fnt (cw >= 30.0f ? 11.0f : 10.0f, true));
                        const String t = s.type == 0 ? String ("-") : (cw >= 30.0f ? (s.type == 1 ? "CUT" : "DRY") : (s.type == 1 ? "C" : "D"));
                        g.drawText (t, cell.toNearestInt(), Justification::centred);
                    }
                    else if (l == 3)
                    {
                        if (s.reverse) { g.setColour (theme::accent2); g.fillRoundedRectangle (cell, 3.0f); g.setColour (theme::bg); g.setFont (fnt (10.0f, true)); g.drawText ("R", cell.toNearestInt(), Justification::centred); }
                    }
                    else
                    {
                        int v = 0, lo = 0, hi = 1;
                        if (l == 1) { v = s.repeats; lo = 1; hi = 16; }
                        if (l == 2) { v = s.back;    lo = 0; hi = 16; }
                        if (l == 4) { v = s.prob;    lo = 0; hi = 100; }
                        if (l == 5) { v = s.level;   lo = 0; hi = 100; }
                        const float frac = (float) (v - lo) / (float) (hi - lo);
                        auto bar = cell.withTrimmedTop (cell.getHeight() * (1.0f - frac));
                        g.setColour (barCol);
                        g.fillRoundedRectangle (bar, 3.0f);
                        if (cw >= 21.0f)
                        {
                            g.setColour (theme::text.withAlpha (on ? 0.95f : 0.55f));
                            g.setFont (fnt (10.0f));
                            g.drawText (String (v), cell.toNearestInt().withHeight (14), Justification::centred);
                        }
                    }
                }

                if (i == cur)
                {
                    g.setColour (Colours::white.withAlpha (0.85f));
                    g.drawRoundedRectangle (Rectangle<float> (x, (float) kTopPad - 1, cw, (float) (laneTop (kLanes - 1) + kLaneH[kLanes - 1] - kTopPad + 2)).reduced (0.5f), 3.0f, 1.5f);
                }
            }
        }

        void mouseDown (const MouseEvent& e) override { dragLane = -1; apply (e, true); }
        void mouseDrag (const MouseEvent& e) override { apply (e, false); }

    private:
        static constexpr int kLanes = 6;
        static constexpr int kLaneH[kLanes] = { 40, 84, 72, 30, 72, 72 };
        static constexpr int kGap = 6, kLabelW = 78, kTopPad = 18;

        int steps() const { return jlimit (1, psycut::kMaxSteps, (int) proc.apvts.getRawParameterValue ("stepCount")->load()); }
        float stepLen() const
        {
            static const float v[] = { 0.5f, 1.0f, 2.0f, 4.0f };
            return v[jlimit (0, 3, (int) proc.apvts.getRawParameterValue ("stepRes")->load())];
        }
        int laneTop (int lane) const { int y = kTopPad; for (int i = 0; i < lane; ++i) y += kLaneH[i] + kGap; return y; }
        float cellW (int n) const { return ((float) getWidth() - kLabelW - 4.0f) / (float) n; }
        Rectangle<float> cellRect (int lane, int step, int n) const
        {
            const float cw = cellW (n);
            return { kLabelW + cw * (float) step, (float) laneTop (lane), cw, (float) kLaneH[lane] };
        }
        int laneAt (float y) const
        {
            for (int l = 0; l < kLanes; ++l)
                if (y >= laneTop (l) && y < laneTop (l) + kLaneH[l]) return l;
            return -1;
        }
        int valueFromY (int lane, float y, int lo, int hi, bool snap5) const
        {
            const float t = 1.0f - jlimit (0.0f, 1.0f, (y - (float) laneTop (lane)) / (float) kLaneH[lane]);
            int v = lo + (int) std::lround (t * (float) (hi - lo));
            if (snap5) v = jlimit (lo, hi, ((v + 2) / 5) * 5);
            return v;
        }

        void apply (const MouseEvent& e, bool first)
        {
            const int n = steps();
            const auto pt = e.position;
            int lane = first ? laneAt (pt.y) : dragLane;
            if (lane < 0) return;
            const int i = (int) std::floor ((pt.x - kLabelW) / cellW (n));
            if (first && (i < 0 || i >= n)) return;
            if (first) dragLane = lane;
            const int idx = jlimit (0, n - 1, i);

            auto s = proc.getStep (idx);
            const bool secondary = e.mods.isPopupMenu();
            switch (lane)
            {
                case 0:
                    if (first) paintType = (s.type + (secondary ? 2 : 1)) % 3;
                    s.type = (uint8_t) paintType;
                    break;
                case 1: s.repeats = (uint8_t) (secondary ? 2 : valueFromY (lane, pt.y, 1, 16, false)); if (s.type == 0) s.type = 1; break;
                case 2: s.back = (uint8_t) (secondary ? 0 : valueFromY (lane, pt.y, 0, 16, false)); if (s.type == 0) s.type = 1; break;
                case 3:
                    if (first) paintRev = secondary ? false : ! s.reverse;
                    s.reverse = paintRev;
                    if (s.reverse && s.type == 0) s.type = 1;
                    break;
                case 4: s.prob = (uint8_t) (secondary ? 100 : valueFromY (lane, pt.y, 0, 100, ! e.mods.isShiftDown())); break;
                case 5: s.level = (uint8_t) (secondary ? 100 : valueFromY (lane, pt.y, 0, 100, ! e.mods.isShiftDown())); break;
                default: break;
            }
            proc.setStep (idx, s);
            repaint();
        }

        void timerCallback() override { repaint(); }

        PsyCutProcessor& proc;
        int dragLane = -1, paintType = 1;
        bool paintRev = true;
    };

    class StepsPage : public Component
    {
    public:
        explicit StepsPage (PsyCutProcessor& p)
            : proc (p), source (p.apvts, "seqMode", "SOURCE"), count (p.apvts, "stepCount", "STEPS"),
              res (p.apvts, "stepRes", "STEP SIZE"), grid (p)
        {
            for (auto* b : { &bRandom, &bClear, &bDefault, &bLeft, &bRight })
                addAndMakeVisible (b);
            for (auto* c : std::initializer_list<Component*> { &source, &count, &res, &grid, &hint })
                addAndMakeVisible (c);
            bRandom.onClick  = [this] { proc.randomizeSteps(); grid.repaint(); };
            bClear.onClick   = [this] { proc.clearSteps(); grid.repaint(); };
            bDefault.onClick = [this] { proc.resetStepsToDefault(); grid.repaint(); };
            bLeft.onClick    = [this] { proc.rotateSteps (-1); grid.repaint(); };
            bRight.onClick   = [this] { proc.rotateSteps (+1); grid.repaint(); };
            styleLabel (hint, "Click = change type (CUT / DRY / off)  |  drag on the bars to set values  |  right-click = reset  |  Shift = fine values.   "
                              "Off lets the random engine play (in 'Steps + Random'), DRY forces clean audio.",
                        11.0f, theme::dim, Justification::centredLeft);
        }

        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().reduced (4);
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r.toFloat(), 8.0f);
            g.setColour (theme::line);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (12, 10);
            auto top = a.removeFromTop (58);
            source.setBounds (top.removeFromLeft (150));
            count.setBounds (top.removeFromLeft (240));
            res.setBounds (top.removeFromLeft (120));
            top.removeFromLeft (10);
            auto btns = top.withSizeKeepingCentre (top.getWidth(), 30).translated (0, 8);
            for (auto* b : { &bRandom, &bClear, &bDefault })
                b->setBounds (btns.removeFromLeft (92).reduced (3, 0));
            for (auto* b : { &bLeft, &bRight })
                b->setBounds (btns.removeFromLeft (44).reduced (3, 0));
            hint.setBounds (a.removeFromBottom (34));
            grid.setBounds (a);
        }

    private:
        PsyCutProcessor& proc;
        Choice source;
        HSlider count;
        Choice res;
        StepGrid grid;
        TextButton bRandom { "RANDOMIZE" }, bClear { "CLEAR" }, bDefault { "DEFAULT" }, bLeft { "<" }, bRight { ">" };
        Label hint;
    };
}

// ----------------------------------------------------------------------------------
PsyLookAndFeel::PsyLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, theme::bg);
    setColour (Slider::rotarySliderFillColourId, theme::accent);
    setColour (Slider::rotarySliderOutlineColourId, theme::line);
    setColour (Slider::thumbColourId, theme::text);
    setColour (Slider::trackColourId, theme::accent);
    setColour (Slider::backgroundColourId, theme::line);
    setColour (Slider::textBoxTextColourId, theme::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Label::textColourId, theme::text);
    setColour (ComboBox::backgroundColourId, theme::panel2);
    setColour (ComboBox::textColourId, theme::text);
    setColour (ComboBox::outlineColourId, theme::line);
    setColour (ComboBox::arrowColourId, theme::dim);
    setColour (PopupMenu::backgroundColourId, theme::panel);
    setColour (PopupMenu::textColourId, theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, theme::accent2.darker (0.3f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (TextButton::buttonColourId, theme::panel2);
    setColour (TextButton::buttonOnColourId, theme::accent);
    setColour (TextButton::textColourOffId, theme::text);
    setColour (TextButton::textColourOnId, theme::bg);
}

PsyCutEditor::PsyCutEditor (PsyCutProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);

    pageMain  = std::make_unique<MainPage> (p);
    pageMod   = std::make_unique<ModPage> (p);
    pageSteps = std::make_unique<StepsPage> (p);
    addAndMakeVisible (*pageMain);
    addAndMakeVisible (*pageMod);
    addAndMakeVisible (*pageSteps);

    int i = 0;
    for (auto* b : { &tabMain, &tabMod, &tabSteps })
    {
        b->setRadioGroupId (1);
        b->setClickingTogglesState (true);
        const int idx = i++;
        b->onClick = [this, idx] { showPage (idx); };
        addAndMakeVisible (*b);
    }
    tabMain.setToggleState (true, dontSendNotification);
    showPage (0);

    setSize (980, 660);
}

PsyCutEditor::~PsyCutEditor()
{
    setLookAndFeel (nullptr);
}

void PsyCutEditor::showPage (int index)
{
    pageMain->setVisible (index == 0);
    pageMod->setVisible (index == 1);
    pageSteps->setVisible (index == 2);
}

void PsyCutEditor::paint (Graphics& g)
{
    g.fillAll (theme::bg);
    g.setColour (theme::text);
    g.setFont (fnt (26.0f, true));
    g.drawText ("PsyCut", 20, 10, 200, 34, Justification::centredLeft);
    g.setColour (theme::accent);
    g.fillRoundedRectangle (20.0f, 44.0f, 58.0f, 3.0f, 1.5f);
    g.setColour (theme::dim);
    g.setFont (fnt (12.0f));
    g.drawText ("tempo-synced cutter / stutter   |   v0.2", 150, 18, 400, 20, Justification::centredLeft);

    const bool playing = proc.uiPlaying.load();
    g.setColour (playing ? theme::accent : theme::dim);
    g.setFont (fnt (12.0f, true));
    g.drawText (playing ? "PLAYING" : "STOPPED  (audio passes through)", getWidth() - 320, 18, 300, 20, Justification::centredRight);
}

void PsyCutEditor::resized()
{
    auto a = getLocalBounds().reduced (12, 0);
    a.removeFromTop (58);
    auto tabs = a.removeFromTop (34);
    tabMain.setBounds (tabs.removeFromLeft (130).reduced (2));
    tabMod.setBounds (tabs.removeFromLeft (150).reduced (2));
    tabSteps.setBounds (tabs.removeFromLeft (170).reduced (2));
    a.removeFromTop (6);
    a.removeFromBottom (10);
    pageMain->setBounds (a);
    pageMod->setBounds (a);
    pageSteps->setBounds (a);
}
