#pragma once
// Multi pattern editor: toolbar, layer headers (select / rename / hold-drag reorder) and a step
// timeline where blocks are drawn per layer.
//  Timeline: drag on empty cells = new block; drag a block = move; drag its right edge = resize;
//            right-click = delete. Separate blocks retrigger their notes (blinking).
//  Range:    drag on the ruler (or All) selects steps; tools act on the selected layer or on all
//            layers: Fill, Clear, Insert steps, Delete steps, Copy, Paste, Duplicate.
//            Keys: Ctrl+A all, Ctrl+C / Ctrl+V / Ctrl+D, Delete = clear, Insert = insert steps.
//  Animation layers (GIF import, + Frames): each step is a frame; click a step to edit that
//            frame in the Keys panel, right-click clears it.
#include "PluginProcessor.h"
#include "LaunchpadPalette.h"

namespace pe
{
constexpr int kRowH = 24, kCellW = 16, kHeaderW = 170, kRulerH = 18;

inline juce::Colour layerColour (int i) { return juce::Colour::fromHSV (std::fmod (0.08f + i * 0.137f, 1.0f), 0.62f, 0.95f, 1.0f); }

// Shared state between the panel's parts.
struct Ctx
{
    AbleChordProcessor& proc;
    int selected = 0;
    std::function<void()> onSelect; // selection changed -> keys panel edits that layer
    int rangeA = -1, rangeB = -1;   // selected steps (inclusive), -1 = none
    std::function<void()> onRange;
    std::function<bool (const juce::KeyPress&)> onKey;
    bool hasRange() const { return rangeA >= 0 && rangeB >= 0; }
    int lo() const { return juce::jmin (rangeA, rangeB); }
    int hi() const { return juce::jmax (rangeA, rangeB); }
    void setRange (int a, int b)
    {
        rangeA = a; rangeB = b;
        if (onRange) onRange();
    }
    int numLayers() const { return (int) proc.getPattern().layers.size(); }
    void select (int i)
    {
        i = juce::jlimit (0, juce::jmax (0, numLayers() - 1), i);
        if (i == selected) return;
        selected = i;
        if (onSelect) onSelect();
    }
};

class Timeline : public juce::Component
{
public:
    explicit Timeline (Ctx& c) : ctx (c) { setWantsKeyboardFocus (true); }

    bool keyPressed (const juce::KeyPress& k) override { return ctx.onKey && ctx.onKey (k); }

    void updateSize (int minH)
    {
        setSize (pt::kMaxSteps * kCellW, juce::jmax (minH, ctx.numLayers() * kRowH));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& p = ctx.proc.getPattern();
        g.fillAll (juce::Colour (0xff22252b));
        const int lenX = p.length * kCellW;
        g.setColour (juce::Colour (0xff17191d));
        g.fillRect (lenX, 0, getWidth() - lenX, getHeight()); // beyond the pattern length

        for (int r = 0; r < (int) p.layers.size(); ++r)
        {
            const int y = r * kRowH;
            if (r == ctx.selected)
            {
                g.setColour (juce::Colours::white.withAlpha (0.05f));
                g.fillRect (0, y, getWidth(), kRowH);
            }
            const auto& L = p.layers[(size_t) r];
            const auto col = layerColour (r);
            if (L.anim)
            {
                // each step: the average colour of its lit pads (dark = empty frame)
                for (int s = 0; s < (int) L.frames.size(); ++s)
                {
                    float rr = 0, gg = 0, bb = 0;
                    int n = 0;
                    for (auto v : L.frames[(size_t) s])
                        if (v > 0)
                        {
                            const auto c = ac::paletteColour (v);
                            rr += c.getFloatRed(); gg += c.getFloatGreen(); bb += c.getFloatBlue(); ++n;
                        }
                    if (n == 0) continue;
                    auto c = juce::Colour::fromFloatRGBA (rr / n, gg / n, bb / n, s >= p.length ? 0.25f : 1.0f);
                    g.setColour (c);
                    g.fillRect ((float) (s * kCellW) + 1.0f, (float) y + 4.0f, (float) kCellW - 2.0f, (float) kRowH - 8.0f);
                }
                g.setColour (juce::Colours::black.withAlpha (0.4f));
                g.drawHorizontalLine (y + kRowH - 1, 0.0f, (float) getWidth());
                continue;
            }
            for (int s = 0; s < pt::kMaxSteps;)
            {
                if (L.cells[(size_t) s] == 0) { ++s; continue; }
                const auto [a, b] = L.blockAt (s);
                juce::Rectangle<float> rc ((float) (a * kCellW) + 1.0f, (float) y + 3.0f, (float) ((b - a + 1) * kCellW) - 2.0f, (float) kRowH - 6.0f);
                g.setColour (a >= p.length ? col.withAlpha (0.25f) : col);
                g.fillRoundedRectangle (rc, 3.0f);
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.fillRect (rc.withWidth (3.0f)); // start marker: this step (re)triggers
                g.drawRoundedRectangle (rc, 3.0f, 1.0f);
                s = b + 1;
            }
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.drawHorizontalLine (y + kRowH - 1, 0.0f, (float) getWidth());
        }

        for (int s = 0; s <= pt::kMaxSteps; ++s)
        {
            g.setColour (juce::Colours::white.withAlpha (s % 16 == 0 ? 0.16f : s % 4 == 0 ? 0.08f : 0.03f));
            g.drawVerticalLine (s * kCellW, 0.0f, (float) getHeight());
        }
        g.setColour (juce::Colour (0xffffa53d));
        g.drawVerticalLine (lenX, 0.0f, (float) getHeight()); // end of pattern

        if (ctx.hasRange())
        {
            const int x0 = ctx.lo() * kCellW, x1 = (ctx.hi() + 1) * kCellW;
            g.setColour (juce::Colour (0xff3da5ff).withAlpha (0.13f));
            g.fillRect (x0, 0, x1 - x0, getHeight());
            g.setColour (juce::Colour (0xff3da5ff).withAlpha (0.7f));
            g.drawVerticalLine (x0, 0.0f, (float) getHeight());
            g.drawVerticalLine (x1, 0.0f, (float) getHeight());
        }

        if (playStep >= 0)
        {
            g.setColour (juce::Colours::white.withAlpha (0.18f));
            g.fillRect (playStep * kCellW, 0, kCellW, getHeight());
        }
    }

    void setPlayStep (int s)
    {
        if (s == playStep) return;
        playStep = s;
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const int r = e.y / kRowH, s = juce::jlimit (0, pt::kMaxSteps - 1, e.x / kCellW);
        if (r < 0 || r >= ctx.numLayers()) { action = Action::None; return; }
        ctx.select (r);
        row = r;
        if (e.mods.isPopupMenu())
        {
            ctx.proc.editPattern ([&] (pt::Pattern& p) {
                auto& l = p.layers[(size_t) r];
                if (l.anim) pt::clearRange (l, s, s);
                else l.removeBlock (s);
            });
            action = Action::None;
            repaint();
            return;
        }
        const auto& L = ctx.proc.getPattern().layers[(size_t) r];
        if (L.anim)
        {
            // animation rows: pick the frame to edit (drag = range)
            action = Action::Range;
            anchor = s;
            ctx.setRange (s, s);
            lastStep = s;
            repaint();
            return;
        }
        snapshot = L.cells;
        const auto [a, b] = L.blockAt (s);
        if (a >= 0)
        {
            blockA = a; blockB = b; id = L.cells[(size_t) s];
            if (s == b && e.x >= (b + 1) * kCellW - 5) action = Action::Resize;
            else { action = Action::Move; grab = s - a; }
        }
        else
        {
            action = Action::Create;
            anchor = s;
            ctx.proc.editPattern ([&] (pt::Pattern& p) {
                auto& l = p.layers[(size_t) r];
                id = l.newId();
                l.fill (s, s, id);
            });
        }
        lastStep = s;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (action == Action::None || row >= ctx.numLayers()) return;
        const int len = ctx.proc.getPattern().length;
        const int s = juce::jlimit (0, juce::jmax (0, len - 1), e.x / kCellW);
        if (s == lastStep) return;
        lastStep = s;
        if (action == Action::Range)
        {
            ctx.setRange (anchor, s);
            repaint();
            return;
        }
        ctx.proc.editPattern ([&] (pt::Pattern& p) {
            auto& l = p.layers[(size_t) row];
            l.cells = snapshot; // re-apply the gesture on the state before it started
            switch (action)
            {
                case Action::Create: l.fill (anchor, s, id); break;
                case Action::Resize: l.fill (blockA, blockB, 0); l.fill (blockA, juce::jmax (blockA, s), id); break;
                case Action::Move:
                {
                    const int n = blockB - blockA + 1;
                    const int start = juce::jlimit (0, juce::jmax (0, len - n), s - grab);
                    l.fill (blockA, blockB, 0);
                    l.fill (start, start + n - 1, id);
                    break;
                }
                case Action::None:
                case Action::Range: break;
            }
        });
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { action = Action::None; }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int r = e.y / kRowH, s = e.x / kCellW;
        bool edge = false;
        if (r >= 0 && r < ctx.numLayers())
        {
            const auto [a, b] = ctx.proc.getPattern().layers[(size_t) r].blockAt (s);
            edge = a >= 0 && s == b && e.x >= (b + 1) * kCellW - 5;
        }
        setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }

private:
    enum class Action { None, Create, Move, Resize, Range };
    Ctx& ctx;
    Action action = Action::None;
    std::array<juce::uint16, pt::kMaxSteps> snapshot {};
    int row = 0, anchor = 0, blockA = 0, blockB = 0, grab = 0, lastStep = -1, playStep = -1;
    juce::uint16 id = 0;
};

class Ruler : public juce::Component
{
public:
    explicit Ruler (Ctx& c) : ctx (c) { setMouseCursor (juce::MouseCursor::IBeamCursor); }
    int offset = 0;
    int length = 16;

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int s = stepAt (e.x);
        ctx.setRange (s, s);
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        ctx.setRange (ctx.rangeA, stepAt (e.x));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1b1d22));
        if (ctx.hasRange())
        {
            g.setColour (juce::Colour (0xff3da5ff).withAlpha (0.45f));
            g.fillRect (ctx.lo() * kCellW - offset, 0, (ctx.hi() - ctx.lo() + 1) * kCellW, getHeight());
        }
        g.setFont (juce::FontOptions (10.0f));
        for (int s = 0; s < pt::kMaxSteps; s += 4)
        {
            const int x = s * kCellW - offset;
            if (x < -40 || x > getWidth()) continue;
            g.setColour (juce::Colours::white.withAlpha (s % 16 == 0 ? 0.6f : 0.3f));
            g.drawVerticalLine (x, s % 16 == 0 ? 2.0f : 9.0f, (float) getHeight());
            g.drawText (juce::String (s + 1), x + 3, 0, 36, getHeight(), juce::Justification::centredLeft);
        }
        g.setColour (juce::Colour (0xffffa53d));
        g.drawVerticalLine (length * kCellW - offset, 0.0f, (float) getHeight());
    }

private:
    int stepAt (int x) const { return juce::jlimit (0, pt::kMaxSteps - 1, (x + offset) / kCellW); }
    Ctx& ctx;
};

class Headers : public juce::Component, private juce::Timer
{
public:
    explicit Headers (Ctx& c) : ctx (c)
    {
        rename.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff2a2e35));
        rename.setColour (juce::TextEditor::textColourId, juce::Colour (0xffd8dce2));
        rename.onReturnKey = [this] { finishRename(); };
        rename.onFocusLost = [this] { finishRename(); };
        rename.onEscapeKey = [this] { rename.setVisible (false); };
        addChildComponent (rename);
    }

    void updateSize (int minH) { setSize (kHeaderW, juce::jmax (minH, ctx.numLayers() * kRowH)); }

    void paint (juce::Graphics& g) override
    {
        const auto& p = ctx.proc.getPattern();
        g.fillAll (juce::Colour (0xff262a31));
        const int n = (int) p.layers.size();
        const int slot = lifted ? juce::jlimit (0, n - 1, (dragY - grabOffset + kRowH / 2) / kRowH) : -1;
        int row = 0;
        for (int i = 0; i < n; ++i)
        {
            if (lifted && i == pressIndex) continue;
            if (lifted && row == slot) ++row;
            drawRow (g, i, row * kRowH, false);
            ++row;
        }
        if (lifted)
            drawRow (g, pressIndex, juce::jlimit (0, juce::jmax (0, getHeight() - kRowH), dragY - grabOffset), true);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = e.y / kRowH;
        if (i < 0 || i >= ctx.numLayers()) return;
        ctx.select (i);
        pressIndex = i;
        grabOffset = e.y - i * kRowH;
        dragY = e.y;
        startTimer (250);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        dragY = e.y;
        if (lifted) repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        stopTimer();
        if (lifted)
        {
            const int n = ctx.numLayers();
            const int to = juce::jlimit (0, n - 1, (dragY - grabOffset + kRowH / 2) / kRowH);
            const int from = pressIndex;
            if (to != from)
            {
                ctx.proc.editPattern ([&] (pt::Pattern& p) {
                    auto l = p.layers[(size_t) from];
                    p.layers.erase (p.layers.begin() + from);
                    p.layers.insert (p.layers.begin() + to, l);
                });
                ctx.selected = -1;
                ctx.select (to);
            }
        }
        lifted = false;
        pressIndex = -1;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int i = e.y / kRowH;
        if (i < 0 || i >= ctx.numLayers()) return;
        stopTimer();
        renaming = i;
        rename.setBounds (22, i * kRowH + 2, kHeaderW - 60, kRowH - 4);
        rename.setText (ctx.proc.getPattern().layers[(size_t) i].name, false);
        rename.setVisible (true);
        rename.grabKeyboardFocus();
        rename.selectAll();
    }

private:
    void timerCallback() override
    {
        stopTimer();
        if (pressIndex >= 0) { lifted = true; repaint(); }
    }

    void finishRename()
    {
        if (! rename.isVisible()) return;
        rename.setVisible (false);
        const auto name = rename.getText().trim();
        if (renaming >= 0 && renaming < ctx.numLayers() && name.isNotEmpty())
            ctx.proc.editPattern ([&] (pt::Pattern& p) { p.layers[(size_t) renaming].name = name; });
        repaint();
    }

    void drawRow (juce::Graphics& g, int i, int y, bool floating)
    {
        const auto& p = ctx.proc.getPattern();
        const int n = (int) p.layers.size();
        juce::Rectangle<int> r (0, y, getWidth(), kRowH);
        g.setColour (floating ? juce::Colour (0xff3d434d) : i == ctx.selected ? juce::Colour (0xff353a43) : juce::Colour (0xff262a31));
        g.fillRect (r.reduced (0, 1));
        if (i == ctx.selected || floating)
        {
            g.setColour (floating ? juce::Colours::white : juce::Colour (0xffffa53d));
            g.drawRect (r.reduced (0, 1), 1);
        }
        g.setColour (layerColour (i));
        g.fillRoundedRectangle (8.0f, (float) y + 7.0f, 10.0f, 10.0f, 2.0f);
        g.setColour (juce::Colour (0xffd8dce2));
        g.setFont (juce::FontOptions (12.0f, i == ctx.selected ? juce::Font::bold : juce::Font::plain));
        g.drawText (p.layers[(size_t) i].name, 24, y, kHeaderW - 76, kRowH, juce::Justification::centredLeft);
        int keys = 0;
        for (auto v : p.layers[(size_t) i].keyVel) keys += v > 0;
        g.setColour (juce::Colour (0xff7d848f));
        g.setFont (juce::FontOptions (10.0f));
        g.drawText ("L" + juce::String (n - i) + (p.layers[(size_t) i].anim ? juce::String (" anim") : " " + juce::String (keys) + "k"),
                    kHeaderW - 52, y, 48, kRowH, juce::Justification::centredRight);
    }

    Ctx& ctx;
    juce::TextEditor rename;
    int renaming = -1, pressIndex = -1, grabOffset = 0, dragY = 0;
    bool lifted = false;
};

// Viewport that tells us when it scrolls, so the headers and ruler can follow.
class SyncViewport : public juce::Viewport
{
public:
    std::function<void (juce::Rectangle<int>)> onScroll;
    void visibleAreaChanged (const juce::Rectangle<int>& r) override { if (onScroll) onScroll (r); }
};
} // namespace pe

class PatternPanel : public juce::Component, private juce::Timer
{
public:
    explicit PatternPanel (AbleChordProcessor& p) : ctx { p }, timeline (ctx), ruler (ctx), headers (ctx)
    {
        setupTools();
        title.setText ("MULTI PATTERN", juce::dontSendNotification);
        title.setFont (juce::FontOptions (11.0f));
        title.setColour (juce::Label::textColourId, dim);
        addAndMakeVisible (title);

        modeBox.addItemList ({ "Hold", "Trigger Mono", "Trigger Poly" }, 1);
        modeBox.onChange = [this] {
            const auto m = (pt::PlayMode) juce::jmax (0, modeBox.getSelectedItemIndex());
            if (m != ctx.proc.getPattern().mode) ctx.proc.editPattern ([&] (pt::Pattern& pat) { pat.mode = m; });
        };
        loop.setButtonText ("Loop");
        syncBox.addItemList ({ "Start on press", "Start on next step", "Lock to song" }, 1);
        syncBox.setTooltip ("Needs Tempo Sync with Live playing. Next step: waits for Live's grid. "
                            "Lock to song: the pattern position follows the song, so it stays in phase with the bar.");
        syncAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "patSync", syncBox);
        loop.onClick = [this] {
            const bool on = loop.getToggleState();
            if (on != ctx.proc.getPattern().loop) ctx.proc.editPattern ([&] (pt::Pattern& pat) { pat.loop = on; });
        };
        lengthLbl.setText ("Steps", juce::dontSendNotification);
        lengthLbl.setColour (juce::Label::textColourId, dim);
        length.setSliderStyle (juce::Slider::IncDecButtons);
        length.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 40, 22);
        length.setRange (1, pt::kMaxSteps, 1);
        length.onValueChange = [this] {
            const int n = (int) length.getValue();
            if (n != ctx.proc.getPattern().length) ctx.proc.editPattern ([&] (pt::Pattern& pat) { pat.length = n; });
        };
        addBtn.onClick = [this] {
            if (ctx.numLayers() >= pt::kMaxLayers) return;
            const int at = juce::jlimit (0, ctx.numLayers(), ctx.selected); // new layer goes above the selected one
            ctx.proc.editPattern ([&] (pt::Pattern& pat) {
                pt::Layer l;
                l.name = "Layer " + juce::String (pat.layers.size() + 1);
                pat.layers.insert (pat.layers.begin() + at, l);
            });
            ctx.selected = -1;
            ctx.select (at);
        };
        animBtn.setTooltip ("Add an animation layer: every step is a frame you paint in the Keys panel");
        animBtn.onClick = [this] {
            if (ctx.numLayers() >= pt::kMaxLayers) return;
            const int at = juce::jlimit (0, ctx.numLayers(), ctx.selected);
            ctx.proc.editPattern ([&] (pt::Pattern& pat) {
                pt::Layer l;
                l.name = "Frames " + juce::String (pat.layers.size() + 1);
                l.makeAnim();
                pat.layers.insert (pat.layers.begin() + at, l);
            });
            ctx.selected = -1;
            ctx.select (at);
            ctx.setRange (0, 0);
        };
        gifBtn.setTooltip ("Convert an animated GIF into an animation layer (or drop a .gif on the window)");
        gifBtn.onClick = [this] { if (onImportGif) onImportGif(); };
        delBtn.onClick = [this] {
            if (ctx.numLayers() <= 1) return; // keep at least one layer
            const int at = ctx.selected;
            ctx.proc.editPattern ([&] (pt::Pattern& pat) { pat.layers.erase (pat.layers.begin() + at); });
            ctx.selected = -1;
            ctx.select (juce::jmin (at, ctx.numLayers() - 1));
        };
        info.setColour (juce::Label::textColourId, dim);
        info.setFont (juce::FontOptions (11.0f));
        info.setJustificationType (juce::Justification::centredRight);
        hint.setColour (juce::Label::textColourId, dim);
        hint.setFont (juce::FontOptions (11.0f));
        hint.setText (defaultHint, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &modeBox, &loop, &syncBox, &lengthLbl, &length, &addBtn, &animBtn, &gifBtn,
                                                                 &delBtn, &info, &hint, &ruler })
            addAndMakeVisible (*c);

        headView.setViewedComponent (&headers, false);
        headView.setScrollBarsShown (false, false);
        headView.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (headView);
        timeView.setViewedComponent (&timeline, false);
        timeView.setScrollBarsShown (true, true);
        timeView.setScrollBarThickness (9);
        timeView.onScroll = [this] (juce::Rectangle<int> r) {
            headView.setViewPosition (0, r.getY());
            ruler.offset = r.getX();
            ruler.repaint();
        };
        addAndMakeVisible (timeView);
        startTimerHz (20);
        sync();
    }

    pe::Ctx& context() { return ctx; }
    int selectedLayer() const { return ctx.selected; }

    void setStepInfo (const juce::String& s) { info.setText (s, juce::dontSendNotification); }

    // The play-mode box only applies when the main Mode is Hold (or Release without latch/fire-on-release).
    void setTriggerState (bool playModeApplies, const juce::String& why)
    {
        modeBox.setEnabled (playModeApplies);
        loop.setEnabled (playModeApplies);
        modeBox.setTooltip (playModeApplies ? juce::String() : why);
        loop.setTooltip (playModeApplies ? juce::String() : why);
        if (messageHold == 0) // the bottom line explains which rule drives the pattern
        {
            hint.setText (playModeApplies ? defaultHint : why, juce::dontSendNotification);
            hint.setColour (juce::Label::textColourId, playModeApplies ? dim : juce::Colour (0xffffa53d));
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (26);
        title.setBounds (top.removeFromLeft (92));
        modeBox.setBounds (top.removeFromLeft (116).reduced (0, 1));
        top.removeFromLeft (4);
        loop.setBounds (top.removeFromLeft (60));
        syncBox.setBounds (top.removeFromLeft (138).reduced (0, 1));
        top.removeFromLeft (4);
        lengthLbl.setBounds (top.removeFromLeft (40));
        length.setBounds (top.removeFromLeft (96).reduced (0, 1));
        top.removeFromLeft (6);
        addBtn.setBounds (top.removeFromLeft (64).reduced (0, 1));
        top.removeFromLeft (3);
        animBtn.setBounds (top.removeFromLeft (70).reduced (0, 1));
        top.removeFromLeft (3);
        gifBtn.setBounds (top.removeFromLeft (80).reduced (0, 1));
        top.removeFromLeft (3);
        delBtn.setBounds (top.removeFromLeft (84).reduced (0, 1));

        hint.setBounds (r.removeFromBottom (16));
        r.removeFromTop (4);
        {
            auto t = r.removeFromTop (24);
            rangeLbl.setBounds (t.removeFromLeft (110));
            for (auto* b : { &allBtn, &noneBtn })
                b->setBounds (t.removeFromLeft (b == &allBtn ? 40 : 46).reduced (1, 1));
            t.removeFromLeft (6);
            scopeBox.setBounds (t.removeFromLeft (124).reduced (0, 1));
            t.removeFromLeft (6);
            for (auto* b : { &fillBtn, &clrBtn, &insBtn, &delStepsBtn, &copyBtn, &pasteBtn, &dupBtn })
                b->setBounds (t.removeFromLeft (b == &delStepsBtn || b == &insBtn ? 66 : b == &dupBtn ? 74 : 50).reduced (1, 1));
            info.setBounds (t.withTrimmedLeft (6)); // step length at the end of the tools row
        }
        r.removeFromTop (4);
        auto rulerRow = r.removeFromTop (pe::kRulerH);
        rulerRow.removeFromLeft (pe::kHeaderW);
        ruler.setBounds (rulerRow);
        headView.setBounds (r.removeFromLeft (pe::kHeaderW).withTrimmedBottom (timeView.getScrollBarThickness()));
        timeView.setBounds (r);
        updateSizes();
    }

    void paint (juce::Graphics& g) override { juce::ignoreUnused (g); }

    std::function<void()> onPatternChanged; // e.g. keys panel follows layer edits
    std::function<void()> onImportGif;
    std::function<void()> onRangeChanged;   // animation layers edit the frame at the range start
    // A message in the wide bottom line for a few seconds (e.g. GIF import results).
    void setInfoMessage (const juce::String& m)
    {
        hint.setText (m, juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, juce::Colour (0xff3da5ff));
        messageHold = 120;
    }

private:
    void updateSizes()
    {
        const int h = juce::jmax (0, timeView.getHeight() - timeView.getScrollBarThickness());
        timeline.updateSize (h);
        headers.updateSize (h);
    }

    void sync()
    {
        const auto& p = ctx.proc.getPattern();
        modeBox.setSelectedItemIndex ((int) p.mode, juce::dontSendNotification);
        loop.setToggleState (p.loop, juce::dontSendNotification);
        length.setValue (p.length, juce::dontSendNotification);
        ruler.length = p.length;
        if (ctx.selected >= ctx.numLayers()) ctx.selected = juce::jmax (0, ctx.numLayers() - 1);
        updateSizes();
        delBtn.setEnabled (ctx.numLayers() > 1);
        addBtn.setEnabled (ctx.numLayers() < pt::kMaxLayers);
        timeline.repaint();
        headers.repaint();
        ruler.repaint();
        seenVersion = ctx.proc.patternVersion.load();
        if (onPatternChanged) onPatternChanged();
    }

    void timerCallback() override
    {
        if (messageHold > 0 && --messageHold == 0)
        {
            hint.setText (defaultHint, juce::dontSendNotification);
            hint.setColour (juce::Label::textColourId, dim);
        }
        if (ctx.proc.patternVersion.load() != seenVersion) sync();
        timeline.setPlayStep (ctx.proc.uiPatternStep.load());
    }

    const juce::Colour dim { 0xff7d848f };
    pe::Ctx ctx;
    pe::Timeline timeline;
    pe::Ruler ruler;
    pe::Headers headers;
    juce::Viewport headView;
    pe::SyncViewport timeView;
    juce::Label title, lengthLbl, info, hint;
    juce::ComboBox modeBox;
    juce::ToggleButton loop;
    juce::ComboBox syncBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> syncAtt;
    juce::Slider length;
    juce::TextButton addBtn { "+ Layer" }, animBtn { "+ Frames" }, gifBtn { "Import GIF" }, delBtn { "Delete layer" };
    int seenVersion = -1;
    int messageHold = 0; // timer ticks an import message stays visible
    const juce::String defaultHint { "Drag empty cells = new block | drag block = move, right edge = resize | right-click = delete | "
                                     "names: double-click rename, hold+drag reorder | animation rows: click a step to paint that frame" };

    // --- range tools
    juce::Label rangeLbl;
    juce::ComboBox scopeBox;
    juce::TextButton allBtn { "All" }, noneBtn { "None" }, fillBtn { "Fill" }, clrBtn { "Clear" }, insBtn { "Insert" },
        delStepsBtn { "Delete" }, copyBtn { "Copy" }, pasteBtn { "Paste" }, dupBtn { "Duplicate" };

    static pt::Clip& clipboard() { static pt::Clip c; return c; } // shared by all AbleChord windows
    static bool& clipboardAll() { static bool b = false; return b; }

    bool allLayers() const { return scopeBox.getSelectedItemIndex() == 1; }

    template <typename Fn> void forScope (pt::Pattern& p, Fn&& fn)
    {
        if (allLayers()) for (auto& l : p.layers) fn (l);
        else if (ctx.selected >= 0 && ctx.selected < (int) p.layers.size()) fn (p.layers[(size_t) ctx.selected]);
    }

    void setupTools()
    {
        rangeLbl.setFont (juce::FontOptions (11.0f));
        rangeLbl.setColour (juce::Label::textColourId, juce::Colour (0xff3da5ff));
        scopeBox.addItemList ({ "Selected layer", "All layers" }, 1);
        scopeBox.setSelectedItemIndex (1, juce::dontSendNotification);
        allBtn.setTooltip ("Select every step of the pattern (Ctrl+A)");
        noneBtn.setTooltip ("Clear the step selection");
        fillBtn.setTooltip ("Fill the range with one block");
        clrBtn.setTooltip ("Remove blocks inside the range (Delete)");
        insBtn.setTooltip ("Insert empty steps at the range (Insert); all layers also lengthens the pattern");
        delStepsBtn.setTooltip ("Remove the range's steps and pull later steps left");
        copyBtn.setTooltip ("Copy the range (Ctrl+C)");
        pasteBtn.setTooltip ("Paste at the start of the range (Ctrl+V)");
        dupBtn.setTooltip ("Copy the range right after itself (Ctrl+D)");
        for (auto* c : std::initializer_list<juce::Component*> { &rangeLbl, &scopeBox, &allBtn, &noneBtn, &fillBtn, &clrBtn,
                                                                 &insBtn, &delStepsBtn, &copyBtn, &pasteBtn, &dupBtn })
            addAndMakeVisible (*c);

        allBtn.onClick = [this] { selectAll(); };
        noneBtn.onClick = [this] { ctx.setRange (-1, -1); };
        fillBtn.onClick = [this] { op ([this] (pt::Pattern& p, int a, int b) { forScope (p, [&] (pt::Layer& l) { pt::fillRange (l, a, b); }); }); };
        clrBtn.onClick = [this] { op ([this] (pt::Pattern& p, int a, int b) { forScope (p, [&] (pt::Layer& l) { pt::clearRange (l, a, b); }); }); };
        insBtn.onClick = [this] { insertSteps(); };
        delStepsBtn.onClick = [this] { deleteSteps(); };
        copyBtn.onClick = [this] { copy(); };
        pasteBtn.onClick = [this] { paste (ctx.hasRange() ? ctx.lo() : 0); };
        dupBtn.onClick = [this] { duplicate(); };

        ctx.onRange = [this] { refreshRange(); };
        ctx.onKey = [this] (const juce::KeyPress& k) {
            const bool cmd = k.getModifiers().isCommandDown();
            const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter() != 0 ? k.getTextCharacter() : (juce::juce_wchar) k.getKeyCode());
            if (cmd && c == 'a') { selectAll(); return true; }
            if (cmd && c == 'c') { copy(); return true; }
            if (cmd && c == 'v') { paste (ctx.hasRange() ? ctx.lo() : 0); return true; }
            if (cmd && c == 'd') { duplicate(); return true; }
            if (k.getKeyCode() == juce::KeyPress::deleteKey || k.getKeyCode() == juce::KeyPress::backspaceKey) { clrBtn.triggerClick(); return true; }
            if (k.getKeyCode() == juce::KeyPress::insertKey) { insertSteps(); return true; }
            if (k.getKeyCode() == juce::KeyPress::escapeKey) { ctx.setRange (-1, -1); return true; }
            return false;
        };
        refreshRange();
    }

    void refreshRange()
    {
        const bool has = ctx.hasRange();
        rangeLbl.setText (has ? "Steps " + juce::String (ctx.lo() + 1) + " - " + juce::String (ctx.hi() + 1)
                                    + "  (" + juce::String (ctx.hi() - ctx.lo() + 1) + ")"
                              : juce::String ("Drag the ruler"),
                          juce::dontSendNotification);
        for (auto* b : { &fillBtn, &clrBtn, &insBtn, &delStepsBtn, &copyBtn, &dupBtn, &noneBtn }) b->setEnabled (has);
        pasteBtn.setEnabled (clipboard().length() > 0);
        timeline.repaint();
        ruler.repaint();
        if (onRangeChanged) onRangeChanged();
    }

    void selectAll() { ctx.setRange (0, ctx.proc.getPattern().length - 1); }

    template <typename Fn> void op (Fn&& fn)
    {
        if (! ctx.hasRange()) return;
        const int a = ctx.lo(), b = ctx.hi();
        ctx.proc.editPattern ([&] (pt::Pattern& p) { fn (p, a, b); });
    }

    void insertSteps()
    {
        op ([this] (pt::Pattern& p, int a, int b) {
            forScope (p, [&] (pt::Layer& l) { pt::insertSteps (l, a, b - a + 1); });
            if (allLayers()) p.length = juce::jmin (pt::kMaxSteps, p.length + (b - a + 1));
        });
    }

    void deleteSteps()
    {
        op ([this] (pt::Pattern& p, int a, int b) {
            forScope (p, [&] (pt::Layer& l) { pt::deleteSteps (l, a, b); });
            if (allLayers()) p.length = juce::jmax (1, p.length - (b - a + 1));
        });
        ctx.setRange (-1, -1);
    }

    void copy()
    {
        if (! ctx.hasRange()) return;
        auto& clip = clipboard();
        clip.rows.clear();
        clipboardAll() = allLayers();
        forScope (const_cast<pt::Pattern&> (ctx.proc.getPattern()),
                  [&] (pt::Layer& l) { clip.rows.push_back (pt::copyRow (l, ctx.lo(), ctx.hi())); });
        refreshRange();
    }

    void paste (int at)
    {
        const auto& clip = clipboard();
        if (clip.length() == 0) return;
        const int len = clip.length();
        ctx.proc.editPattern ([&] (pt::Pattern& p) {
            if (clipboardAll() && allLayers())
                for (int i = 0; i < (int) clip.rows.size() && i < (int) p.layers.size(); ++i)
                    pt::pasteRow (p.layers[(size_t) i], at, clip.rows[(size_t) i]);
            else if (ctx.selected >= 0 && ctx.selected < (int) p.layers.size())
                pt::pasteRow (p.layers[(size_t) ctx.selected], at, clip.rows[0]);
            p.length = juce::jmax (p.length, juce::jmin (pt::kMaxSteps, at + len));
        });
        ctx.setRange (at, juce::jmin (pt::kMaxSteps - 1, at + len - 1));
    }

    void duplicate()
    {
        if (! ctx.hasRange()) return;
        const int next = ctx.hi() + 1;
        copy();
        paste (next);
    }
};
