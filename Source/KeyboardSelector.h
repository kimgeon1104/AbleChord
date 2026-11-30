#pragma once
// Full 128-key piano (C-2 .. G8) for selecting output notes, with a velocity lane above it.
//  - Click an unselected key: select it (drag to select more). Click a selected key: focus it.
//  - Right-click (drag): deselect.
//  - Drag in the velocity lane: set velocity of selected keys under the mouse.
//  - Keyboard: see KeyModel::handleKey.
#include "KeyModel.h"

class KeyboardSelector : public juce::Component
{
public:
    static constexpr int kKeys = 128;
    static constexpr float kWhiteW = 16.0f, kBlackW = 10.0f;
    static constexpr int kLaneH = 196, kWhiteH = 76, kBlackH = 46;

    int referenceNote = -1;  // marked (Relative mode reference, C2)
    int inputNote = -1;      // last input note (Relative mode)

    juce::Colour accent { 0xffffa53d }, bg { 0xff22252b };

    explicit KeyboardSelector (KeyModel& m) : model (m)
    {
        setSize ((whiteIndex (kKeys - 1) + 1) * (int) kWhiteW, kLaneH + kWhiteH);
        setWantsKeyboardFocus (true);
    }

    static bool isBlack (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

    static int whiteIndex (int n)
    {
        static const int idx[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        return (n / 12) * 7 + idx[n % 12];
    }

    static juce::Rectangle<float> keyColumn (int n)
    {
        if (isBlack (n))
            return { (float) (whiteIndex (n) + 1) * kWhiteW - kBlackW * 0.5f, 0.0f, kBlackW, 1.0f };
        return { (float) whiteIndex (n) * kWhiteW, 0.0f, kWhiteW, 1.0f };
    }

    void paint (juce::Graphics& g) override
    {
        const float laneH = (float) kLaneH, kbTop = (float) kLaneH;

        // --- velocity lane
        g.setColour (bg);
        g.fillRect (0.0f, 0.0f, (float) getWidth(), laneH);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        for (int v : { 32, 64, 96, 127 })
            g.drawHorizontalLine ((int) (laneH - 4.0f - (laneH - 8.0f) * v / 127.0f), 0.0f, (float) getWidth());

        for (int pass = 0; pass < 2; ++pass)          // whites first, blacks on top
            for (int n = 0; n < kKeys; ++n)
            {
                if (isBlack (n) != (pass == 1)) continue;
                const int v = model.getVel (n);
                if (v <= 0) continue;
                auto c = keyColumn (n);
                const float h = (laneH - 8.0f) * v / 127.0f;
                const float inset = isBlack (n) ? 1.5f : 3.0f;
                juce::Rectangle<float> bar (c.getX() + inset, laneH - 4.0f - h, c.getWidth() - inset * 2, h);
                g.setColour (isBlack (n) ? accent.darker (0.25f) : accent);
                g.fillRect (bar);
                if (n == model.focused)
                {
                    g.setColour (juce::Colours::white);
                    g.drawRect (bar.expanded (1.0f), 1.5f);
                }
            }

        // --- keys
        for (int n = 0; n < kKeys; ++n)
        {
            if (isBlack (n)) continue;
            juce::Rectangle<float> r ((float) whiteIndex (n) * kWhiteW, kbTop, kWhiteW, (float) kWhiteH);
            const bool sel = model.isOn (n);
            g.setColour (sel ? accent : juce::Colour (0xffe9e9e9));
            g.fillRect (r.reduced (0.5f, 0.0f));
            if (n % 12 == 0)
            {
                g.setColour (sel ? juce::Colours::black : juce::Colour (0xff666666));
                g.setFont (juce::FontOptions (9.0f));
                g.drawText (juce::MidiMessage::getMidiNoteName (n, true, true, 3), r.withTrimmedTop (r.getHeight() - 14.0f),
                            juce::Justification::centred);
            }
            marks (g, n, r);
        }
        for (int n = 0; n < kKeys; ++n)
        {
            if (! isBlack (n)) continue;
            juce::Rectangle<float> r ((float) (whiteIndex (n) + 1) * kWhiteW - kBlackW * 0.5f, kbTop, kBlackW, (float) kBlackH);
            g.setColour (model.isOn (n) ? accent.darker (0.25f) : juce::Colour (0xff15161a));
            g.fillRect (r);
            marks (g, n, r);
        }

        if (hoverNote >= 0)
        {
            auto c = keyColumn (hoverNote);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (c.getX(), 0.0f, c.getWidth(), laneH);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        lastPainted = -1;
        if (e.y < kLaneH)
        {
            draggingLane = true;
            laneEdit (e);
            return;
        }
        draggingLane = false;
        const int n = keyAt (e.position);
        if (n < 0) return;

        if (e.mods.isPopupMenu()) { painting = Paint::Off; model.deselect (n); }
        else if (model.isOn (n))  { painting = Paint::None; model.focus (n); }
        else                      { painting = Paint::On; model.select (n); }
        lastPainted = n;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggingLane) { laneEdit (e); return; }
        const int n = keyAt (e.position);
        if (n < 0 || n == lastPainted || painting == Paint::None) return;
        if (painting == Paint::On) model.select (n);
        else model.deselect (n);
        lastPainted = n;
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.y < kLaneH ? laneKeyAt ((float) e.x) : keyAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (! model.handleKey (k)) return false;
        scrollToFocused();
        repaint();
        return true;
    }

    int keyAt (juce::Point<float> p) const
    {
        const float y = p.y - kLaneH;
        if (y < 0 || y > kWhiteH) return -1;
        if (y < kBlackH)
            for (int n = 0; n < kKeys; ++n)
                if (isBlack (n) && keyColumn (n).getHorizontalRange().contains (p.x)) return n;
        for (int n = 0; n < kKeys; ++n)
            if (! isBlack (n) && keyColumn (n).getHorizontalRange().contains (p.x)) return n;
        return -1;
    }

    void scrollToFocused()
    {
        auto* vp = findParentComponentOfClass<juce::Viewport>();
        if (vp == nullptr || model.focused < 0) return;
        const auto c = keyColumn (model.focused);
        const int x = vp->getViewPositionX(), w = vp->getViewWidth();
        if (c.getX() < x + 20 || c.getRight() > x + w - 20)
            vp->setViewPosition (juce::jmax (0, (int) c.getCentreX() - w / 2), 0);
    }

    int hoverNote = -1;
    std::function<void (int)> onHover;

private:
    enum class Paint { None, On, Off };

    // In the lane, prefer a selected key under x (black first, since its bar sits on top).
    int laneKeyAt (float x) const
    {
        int white = -1, black = -1;
        for (int n = 0; n < kKeys; ++n)
            if (keyColumn (n).getHorizontalRange().contains (x)) (isBlack (n) ? black : white) = n;
        if (model.isOn (black)) return black;
        if (model.isOn (white)) return white;
        return -1;
    }

    void laneEdit (const juce::MouseEvent& e)
    {
        const int n = laneKeyAt (e.position.x);
        if (n < 0) return;
        const float h = (float) kLaneH - 8.0f;
        model.focused = n;
        model.setFocusedVel ((int) std::lround ((kLaneH - 4.0f - e.position.y) / h * 127.0f));
        setHover (n);
        repaint();
    }

    void marks (juce::Graphics& g, int n, juce::Rectangle<float> r)
    {
        // markers sit low on the key so black keys never cover them
        const float bottom = r.getBottom() - (isBlack (n) ? 4.0f : 16.0f);
        if (n == referenceNote)
        {
            g.setColour (juce::Colour (0xff3da5ff));
            g.fillRect (r.getX() + 1.5f, bottom - 4.0f, r.getWidth() - 3.0f, 4.0f);
        }
        if (n == inputNote)
        {
            g.setColour (juce::Colour (0xff2ecc55));
            const float d = juce::jmin (8.0f, r.getWidth() - 4.0f);
            g.fillEllipse (r.getCentreX() - d * 0.5f, bottom - 6.0f - d, d, d);
        }
        if (n == model.focused)
        {
            g.setColour (isBlack (n) ? juce::Colours::white : juce::Colours::black);
            g.drawRect (r.reduced (1.0f), 2.0f);
        }
    }

    void setHover (int n)
    {
        if (n == hoverNote) return;
        hoverNote = n;
        if (onHover) onHover (n);
        repaint();
    }

    KeyModel& model;
    bool draggingLane = false;
    Paint painting = Paint::None;
    int lastPainted = -1;
};
