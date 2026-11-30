#pragma once
// Launchpad-style pad grid for selecting output notes by pad position.
//  Session / Programmer and User 2: note = 10 * row + col (row 1 = bottom), right column = x9.
//  User 1 (drum) layout: two 4x8 halves, left 36..67 and right 68..99, 4 notes per row upward;
//  right column 100..107 from the bottom (not confirmed against Novation's note chart).
// Same mouse/keyboard rules as the keyboard view; mouse wheel on a selected pad nudges velocity.
#include "KeyModel.h"

class LaunchpadGrid : public juce::Component
{
public:
    enum class Layout { Session = 0, Drum = 1, User2 = 2 };

    juce::Colour accent { 0xffffa53d }, bg { 0xff22252b };

    explicit LaunchpadGrid (KeyModel& m) : model (m) { setWantsKeyboardFocus (true); }

    void setLayout (Layout l)
    {
        if (l == layout) return;
        layout = l;
        repaint();
    }
    Layout getLayout() const { return layout; }

    static int noteFor (Layout l, int col, int rowFromBottom) // col 0..8, row 0..7
    {
        if (l != Layout::Drum) // Session and User 2 share the same note numbers
            return 10 * (rowFromBottom + 1) + (col + 1);
        if (col > 7) return 100 + rowFromBottom; // side buttons
        return (col < 4 ? 36 : 68) + rowFromBottom * 4 + (col % 4);
    }

    int numCols() const { return 9; }

    void paint (juce::Graphics& g) override
    {
        const auto area = gridArea();
        const float cell = cellSize();
        g.setColour (bg);
        g.fillRoundedRectangle (area.expanded (6.0f), 6.0f);

        for (int c = 0; c < numCols(); ++c)
            for (int r = 0; r < 8; ++r)
            {
                const int n = noteFor (layout, c, r);
                auto pad = padRect (c, r);
                const bool side = c == 8;
                const bool on = model.isOn (n);
                const int v = on ? model.getVel (n) : 0;

                if (on)
                    g.setColour (accent.withMultipliedBrightness (0.45f + 0.55f * v / 127.0f));
                else
                    g.setColour (juce::Colour (0xff3a3f48));
                if (side) g.fillEllipse (pad.reduced (cell * 0.12f));
                else g.fillRoundedRectangle (pad, 4.0f);

                if (n == model.focused)
                {
                    g.setColour (juce::Colours::white);
                    if (side) g.drawEllipse (pad.reduced (cell * 0.12f - 1.0f), 2.0f);
                    else g.drawRoundedRectangle (pad.expanded (1.0f), 4.0f, 2.0f);
                }
                if (n == hoverNote && ! on)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.12f));
                    g.fillRoundedRectangle (pad, 4.0f);
                }

                g.setColour (on ? juce::Colours::black : juce::Colour (0xff9aa1ab));
                g.setFont (juce::FontOptions (juce::jmin (11.0f, cell * 0.32f)));
                if (on)
                {
                    g.drawText (juce::String (n), pad.removeFromTop (pad.getHeight() * 0.5f), juce::Justification::centredBottom);
                    g.setFont (juce::FontOptions (juce::jmin (11.0f, cell * 0.32f), juce::Font::bold));
                    g.drawText (juce::String (v), pad, juce::Justification::centredTop);
                }
                else
                    g.drawText (juce::String (n), pad, juce::Justification::centred);
            }

        // legend to the right of the grid
        g.setColour (juce::Colour (0xff7d848f));
        g.setFont (juce::FontOptions (12.0f));
        auto legend = juce::Rectangle<float> (area.getRight() + 24.0f, area.getY(), (float) getWidth() - area.getRight() - 30.0f, area.getHeight());
        const juce::String text = layout == Layout::Session
            ? "Session / Programmer layout\n\nnote = 10 x row + column\n(row 1 = bottom, column 1 = left)\nRound pads on the right = scene buttons (x9)\n\nPad: note number / velocity\nOn the Launchpad, velocity = colour index."
            : layout == Layout::User2
            ? "User 2 layout\n\nSame note numbers as Session:\nnote = 10 x row + column, scene buttons x9.\nAbleton's MK2 guide lists User 2 on MIDI channel 14.\n\nPad: note number / velocity\nOn the Launchpad, velocity = colour index."
            : "User 1 (drum) layout, MIDI channel 6\n\nLeft half 36-67, right half 68-99,\n4 notes per row, counting upward.\nRound buttons on the right: 100-107 from the\nbottom (not confirmed - check it).\n\nPad: note number / velocity\nOn the Launchpad, velocity = colour index.\n\nCheck against your device with MIDI Monitor:\nbottom-left pad should read 36 (C1).";
        g.drawFittedText (text + "\n\nKeys: 0-9 type velocity, Up/Down +-1 (Shift +-10),\nLeft/Right next pad, Delete removes.",
                          legend.toNearestInt(), juce::Justification::topLeft, 20);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const int n = padAt (e.position);
        lastPainted = n;
        if (n < 0) { painting = Paint::None; return; }
        if (e.mods.isPopupMenu()) { painting = Paint::Off; model.deselect (n); }
        else if (model.isOn (n))  { painting = Paint::None; model.focus (n); }
        else                      { painting = Paint::On; model.select (n); }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int n = padAt (e.position);
        if (n < 0 || n == lastPainted || painting == Paint::None) return;
        if (painting == Paint::On) model.select (n);
        else model.deselect (n);
        lastPainted = n;
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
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
        if (! model.handleKey (k)) return false;
        repaint();
        return true;
    }

    std::function<void (int)> onHover;

private:
    enum class Paint { None, On, Off };

    float cellSize() const { return juce::jmin (34.0f, (getHeight() - 12.0f) / 8.0f); }

    juce::Rectangle<float> gridArea() const
    {
        const float c = cellSize();
        return { 8.0f, 6.0f, c * 9.0f, c * 8.0f }; // always reserve 9 columns so the legend doesn't jump
    }

    juce::Rectangle<float> padRect (int col, int rowFromBottom) const
    {
        const float c = cellSize();
        const auto a = gridArea();
        const float gap = (layout == Layout::Drum && col >= 4) ? 6.0f : 0.0f; // split the two drum halves
        return { a.getX() + col * c + gap, a.getY() + (7 - rowFromBottom) * c, c - 4.0f, c - 4.0f };
    }

    int padAt (juce::Point<float> p) const
    {
        for (int c = 0; c < numCols(); ++c)
            for (int r = 0; r < 8; ++r)
                if (padRect (c, r).expanded (2.0f).contains (p)) return noteFor (layout, c, r);
        return -1;
    }

    KeyModel& model;
    Layout layout = Layout::Session;
    Paint painting = Paint::None;
    int lastPainted = -1, hoverNote = -1;
};
