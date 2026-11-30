#pragma once
// Full 128-key piano (C-2 .. G8) for selecting output notes, with a velocity lane above it.
//  - Click / drag on keys: toggle selection (drag paints the same on/off state).
//  - Drag in the velocity lane: set velocity of selected keys under the mouse.
//  - Right-click a key: deselect.
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

class KeyboardSelector : public juce::Component
{
public:
    static constexpr int kKeys = 128;
    static constexpr float kWhiteW = 16.0f, kBlackW = 10.0f;
    static constexpr int kLaneH = 96, kWhiteH = 76, kBlackH = 46;

    std::function<int (int)> getVel;          // note -> velocity (0 = off)
    std::function<void (int, int)> setVel;    // note, velocity
    std::function<int()> getDefaultVel;
    std::function<void (int)> onHover;        // note or -1

    int referenceNote = -1;  // marked (Relative mode reference, C2)
    int inputNote = -1;      // last input note (Relative mode)

    juce::Colour accent { 0xffffa53d }, bg { 0xff22252b };

    KeyboardSelector() { setSize ((int) (whiteIndex (kKeys - 1) + 1) * (int) kWhiteW, kLaneH + kWhiteH); }

    static bool isBlack (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

    static int whiteIndex (int n)
    {
        static const int idx[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        return (n / 12) * 7 + idx[n % 12];
    }

    static juce::Rectangle<float> keyColumn (int n)
    {
        if (isBlack (n))
            return { (whiteIndex (n) + 1) * kWhiteW - kBlackW * 0.5f, 0.0f, kBlackW, 1.0f };
        return { whiteIndex (n) * kWhiteW, 0.0f, kWhiteW, 1.0f };
    }

    void paint (juce::Graphics& g) override
    {
        const float laneTop = 0.0f, laneH = (float) kLaneH, kbTop = (float) kLaneH;

        // --- velocity lane
        g.setColour (bg);
        g.fillRect (0.0f, laneTop, (float) getWidth(), laneH);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        for (int v : { 32, 64, 96, 127 })
        {
            const float y = laneTop + laneH - 4.0f - (laneH - 8.0f) * v / 127.0f;
            g.drawHorizontalLine ((int) y, 0.0f, (float) getWidth());
        }
        for (int pass = 0; pass < 2; ++pass)          // whites first, blacks on top
            for (int n = 0; n < kKeys; ++n)
            {
                if (isBlack (n) != (pass == 1)) continue;
                const int v = getVel ? getVel (n) : 0;
                if (v <= 0) continue;
                auto c = keyColumn (n);
                const float h = (laneH - 8.0f) * v / 127.0f;
                const float inset = isBlack (n) ? 1.5f : 3.0f;
                juce::Rectangle<float> bar (c.getX() + inset, laneTop + laneH - 4.0f - h, c.getWidth() - inset * 2, h);
                g.setColour (isBlack (n) ? accent.darker (0.25f) : accent);
                g.fillRect (bar);
            }

        // --- keys
        const float W = kWhiteW;
        for (int n = 0; n < kKeys; ++n)
        {
            if (isBlack (n)) continue;
            juce::Rectangle<float> r ((float) whiteIndex (n) * W, kbTop, W, (float) kWhiteH);
            const bool sel = getVel && getVel (n) > 0;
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
            juce::Rectangle<float> r ((whiteIndex (n) + 1) * W - kBlackW * 0.5f, kbTop, kBlackW, (float) kBlackH);
            const bool sel = getVel && getVel (n) > 0;
            g.setColour (sel ? accent.darker (0.25f) : juce::Colour (0xff15161a));
            g.fillRect (r);
            marks (g, n, r);
        }

        if (hoverNote >= 0)
        {
            auto c = keyColumn (hoverNote);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (c.getX(), laneTop, c.getWidth(), laneH);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.y < kLaneH)
        {
            draggingLane = true;
            laneEdit (e);
            return;
        }
        draggingLane = false;
        const int n = keyAt (e.position);
        if (n < 0) return;
        const bool selected = getVel (n) > 0;
        paintOn = e.mods.isPopupMenu() ? false : ! selected;
        applyPaint (n);
        lastPainted = n;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggingLane) { laneEdit (e); return; }
        const int n = keyAt (e.position);
        if (n >= 0 && n != lastPainted) { applyPaint (n); lastPainted = n; }
    }

    void mouseUp (const juce::MouseEvent&) override { lastPainted = -1; }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.y < kLaneH ? laneKeyAt ((float) e.x) : keyAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }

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

private:
    // In the lane, prefer a selected key under x (black first, since its bar sits on top).
    int laneKeyAt (float x) const
    {
        int white = -1, black = -1;
        for (int n = 0; n < kKeys; ++n)
            if (keyColumn (n).getHorizontalRange().contains (x)) (isBlack (n) ? black : white) = n;
        if (black >= 0 && getVel (black) > 0) return black;
        if (white >= 0 && getVel (white) > 0) return white;
        return -1;
    }

    void laneEdit (const juce::MouseEvent& e)
    {
        const int n = laneKeyAt (e.position.x);
        if (n < 0) return;
        const float h = (float) kLaneH - 8.0f;
        const int v = juce::jlimit (1, 127, (int) std::lround ((kLaneH - 4.0f - e.position.y) / h * 127.0f));
        setVel (n, v);
        setHover (n);
        repaint();
    }

    void applyPaint (int n)
    {
        const bool selected = getVel (n) > 0;
        if (paintOn && ! selected) setVel (n, getDefaultVel ? getDefaultVel() : 100);
        if (! paintOn && selected) setVel (n, 0);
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
    }

    void setHover (int n)
    {
        if (n == hoverNote) return;
        hoverNote = n;
        if (onHover) onHover (n);
        repaint();
    }

    bool draggingLane = false, paintOn = true;
    int lastPainted = -1, hoverNote = -1;
};
