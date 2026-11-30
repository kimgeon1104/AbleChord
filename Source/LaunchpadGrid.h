#pragma once
// Launchpad-style pad grid for selecting output notes by pad position, for several Launchpad
// models and layouts (see LaunchpadLayouts.h). Pads are drawn in the colour their velocity
// lights on the device. Same mouse/keyboard rules as the keyboard view; mouse wheel on a
// selected pad nudges its velocity.
#include "KeyModel.h"
#include "LaunchpadLayouts.h"

class LaunchpadGrid : public juce::Component
{
public:
    juce::Colour accent { 0xffffa53d }, bg { 0xff22252b };

    explicit LaunchpadGrid (KeyModel& m) : model (m) { setWantsKeyboardFocus (true); }

    // The grid shows a copy of a layout (built-in or custom).
    void setLayoutData (const ac::LpLayout& l)
    {
        current = l;
        if (editCol >= current.numCols() || editRow >= current.numRows()) editCol = editRow = -1;
        repaint();
    }
    const ac::LpLayout& layout() const { return current; }

    // --- layout edit mode: clicks select cells instead of keys
    bool editMode = false;
    int editCol = -1, editRow = -1;
    std::function<void (int, int)> onCellSelect;    // col, row-from-top
    std::function<void (int)> onCellWheel;          // +1 / -1 on the selected cell's note

    void setEditMode (bool on)
    {
        editMode = on;
        if (! on) editCol = editRow = -1;
        repaint();
    }

    juce::String layoutHint() const { return layout().hint; }

    void paint (juce::Graphics& g) override
    {
        const auto& L = layout();
        const float cell = cellSize();
        g.setColour (bg);
        g.fillRoundedRectangle (gridArea().expanded (6.0f), 6.0f);

        for (int rt = 0; rt < L.numRows(); ++rt)
            for (int c = 0; c < L.numCols(); ++c)
            {
                const auto lc = L.at (c, rt);
                if (editMode)
                {
                    drawEditCell (g, c, rt, lc);
                    continue;
                }
                if (lc.note < 0) continue;
                const int n = lc.note;
                auto pad = padRect (c, rt);
                const bool on = model.isOn (n);
                const int v = on ? model.getVel (n) : 0;
                const auto lit = ac::velocityColour (L.palette, v);

                g.setColour (on ? lit : juce::Colour (0xff3a3f48));
                if (lc.round) g.fillEllipse (pad.reduced (cell * 0.08f));
                else g.fillRoundedRectangle (pad, 4.0f);

                if (n == model.focused)
                {
                    g.setColour (juce::Colours::white);
                    if (lc.round) g.drawEllipse (pad.reduced (cell * 0.08f - 1.0f), 2.0f);
                    else g.drawRoundedRectangle (pad.expanded (1.0f), 4.0f, 2.0f);
                }
                if (n == hoverNote && ! on)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.12f));
                    g.fillRoundedRectangle (pad, 4.0f);
                }

                g.setColour (on ? (lit.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white)
                                : juce::Colour (0xff9aa1ab));
                const float fs = juce::jmin (11.0f, cell * 0.34f);
                g.setFont (juce::FontOptions (fs));
                if (on)
                {
                    g.drawText (juce::String (n), pad.removeFromTop (pad.getHeight() * 0.5f), juce::Justification::centredBottom);
                    g.setFont (juce::FontOptions (fs, juce::Font::bold));
                    g.drawText (juce::String (v), pad, juce::Justification::centredTop);
                }
                else
                    g.drawText (juce::String (n), pad, juce::Justification::centred);
            }
    }

    // Brush painting. The first pad decides the stroke:
    //   empty pad, or a pad in another colour -> paint stroke: every pad touched gets the brush colour
    //   pad already in the brush colour        -> erase stroke: every pad touched is removed
    //   right-click -> erase stroke; Alt+click -> pick that pad's colour as the brush.
    std::function<int()> getBrush;          // brush velocity (colour index)
    std::function<void (int)> onEyedrop;    // Alt+click on a lit pad

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (editMode)
        {
            int c = -1, r = -1;
            if (cellAt (e.position, c, r))
            {
                editCol = c; editRow = r;
                if (onCellSelect) onCellSelect (c, r);
                repaint();
            }
            return;
        }
        const int n = padAt (e.position);
        lastPainted = n;
        if (n < 0) { painting = Paint::None; return; }
        const int brush = getBrush ? getBrush() : 100;
        if (e.mods.isPopupMenu())  { painting = Paint::Off; model.deselect (n); }
        else if (e.mods.isAltDown())
        {
            painting = Paint::None;
            if (model.isOn (n) && onEyedrop) onEyedrop (model.getVel (n));
            model.focus (n);
        }
        else if (! model.isOn (n) || model.getVel (n) != brush) { painting = Paint::On; model.paint (n, brush); }
        else { painting = Paint::Off; model.deselect (n); }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (editMode) return;
        const int n = padAt (e.position);
        if (n < 0 || n == lastPainted || painting == Paint::None) return;
        if (painting == Paint::On)
        {
            const int brush = getBrush ? getBrush() : 100;
            if (model.getVel (n) != brush) model.paint (n, brush);
        }
        else model.deselect (n);
        lastPainted = n;
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (editMode)
        {
            if (editCol >= 0 && onCellWheel) onCellWheel (w.deltaY > 0 ? 1 : -1);
            return;
        }
        const int n = padAt (e.position);
        if (! model.isOn (n)) return;
        model.focused = n;
        const int step = e.mods.isShiftDown() ? 10 : 1;
        model.setFocusedVel (model.getVel (n) + (w.deltaY > 0 ? step : -step));
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int n = padAt (e.position);
        if (n == hoverNote) return;
        hoverNote = n;
        if (onHover) onHover (n);
        repaint();
    }
    void mouseExit (const juce::MouseEvent&) override { hoverNote = -1; if (onHover) onHover (-1); repaint(); }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (editMode) return false;
        if (! model.handleKey (k)) return false;
        repaint();
        return true;
    }

    std::function<void (int)> onHover;

private:
    enum class Paint { None, On, Off };

    float cellSize() const
    {
        const auto& L = layout();
        return juce::jmin (34.0f, (getHeight() - 12.0f) / (float) L.numRows(), (getWidth() - 22.0f) / (float) L.numCols());
    }

    juce::Rectangle<float> gridArea() const
    {
        const auto& L = layout();
        const float c = cellSize();
        return { 8.0f, 6.0f, c * L.numCols() + 6.0f, c * L.numRows() };
    }

    // Drum layouts get a small gap between the two 4-column halves.
    bool splitHalves() const
    {
        const auto& L = layout();
        return L.numCols() >= 8 && L.at (0, L.numRows() - 1).note == 36;
    }

    juce::Rectangle<float> padRect (int col, int rowFromTop) const
    {
        const float c = cellSize();
        const auto a = gridArea();
        const float gap = (splitHalves() && col >= 4) ? 6.0f : 0.0f;
        return { a.getX() + col * c + gap, a.getY() + rowFromTop * c, c - 4.0f, c - 4.0f };
    }

    bool cellAt (juce::Point<float> p, int& col, int& row) const
    {
        const auto& L = layout();
        for (int rt = 0; rt < L.numRows(); ++rt)
            for (int c = 0; c < L.numCols(); ++c)
                if (padRect (c, rt).expanded (2.0f).contains (p)) { col = c; row = rt; return true; }
        return false;
    }

    void drawEditCell (juce::Graphics& g, int c, int rt, ac::LpCell lc)
    {
        auto pad = padRect (c, rt);
        const float cell = cellSize();
        const bool sel = c == editCol && rt == editRow;
        if (lc.note >= 0)
        {
            g.setColour (juce::Colour (0xff3a3f48));
            if (lc.round) g.fillEllipse (pad.reduced (cell * 0.08f));
            else g.fillRoundedRectangle (pad, 4.0f);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (0.15f));
            g.drawRoundedRectangle (pad.reduced (1.0f), 4.0f, 1.0f);
        }
        if (sel)
        {
            g.setColour (juce::Colour (0xff3da5ff));
            g.drawRoundedRectangle (pad.expanded (1.0f), 4.0f, 2.5f);
        }
        g.setColour (lc.note >= 0 ? juce::Colour (0xffd8dce2) : juce::Colours::white.withAlpha (0.3f));
        g.setFont (juce::FontOptions (juce::jmin (11.0f, cell * 0.34f)));
        g.drawText (lc.note >= 0 ? juce::String (lc.note) : juce::String ("-"), pad, juce::Justification::centred);
    }

    int padAt (juce::Point<float> p) const
    {
        const auto& L = layout();
        for (int rt = 0; rt < L.numRows(); ++rt)
            for (int c = 0; c < L.numCols(); ++c)
                if (L.at (c, rt).note >= 0 && padRect (c, rt).expanded (2.0f).contains (p)) return L.at (c, rt).note;
        return -1;
    }

    KeyModel& model;
    ac::LpLayout current = ac::launchpadLayout (0);
    Paint painting = Paint::None;
    int lastPainted = -1, hoverNote = -1;
};
