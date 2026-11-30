#pragma once
// Photoshop-style colour picker for the Launchpad view: hue ring + saturation/brightness
// triangle, H/S/B readout, and the 128-colour Launchpad palette. A picked colour is mapped to
// the nearest palette index, which is the note velocity that lights a pad in that colour.
#include "LaunchpadLayouts.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

// Hue ring with a fixed triangle: pure hue on the right, white top-left, black bottom-left.
class ColourWheel : public juce::Component
{
public:
    std::function<void()> onChange;

    float hue = 0.0f, sat = 1.0f, bri = 1.0f; // HSB, 0..1

    void setHSB (float h, float s, float b)
    {
        hue = h; sat = s; bri = b;
        triangleHue = -1.0f; // force the triangle image to refresh
        repaint();
    }

    juce::Colour getColour() const { return juce::Colour::fromHSV (hue, sat, bri, 1.0f); }

    void resized() override
    {
        ring = juce::Image();
        triangleHue = -1.0f;
    }

    void paint (juce::Graphics& g) override
    {
        if (ring.isNull()) renderRing();
        if (triangleHue != hue) renderTriangle();
        g.drawImageAt (ring, 0, 0);
        g.drawImageAt (tri, 0, 0);

        // markers
        const auto c = centre();
        const float a = hue * juce::MathConstants<float>::twoPi;
        const float rm = (outerR() + innerR()) * 0.5f;
        const juce::Point<float> hp (c.x + rm * std::cos (a), c.y - rm * std::sin (a));
        drawMarker (g, hp, juce::Colour::fromHSV (hue, 1.0f, 1.0f, 1.0f));
        drawMarker (g, svPoint(), getColour());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float d = e.position.getDistanceFrom (centre());
        draggingRing = d >= innerR() - 2.0f;
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto c = centre();
        if (draggingRing)
        {
            float a = std::atan2 (c.y - e.position.y, e.position.x - c.x);
            if (a < 0) a += juce::MathConstants<float>::twoPi;
            hue = a / juce::MathConstants<float>::twoPi;
        }
        else
            setFromTriangle (e.position);
        repaint();
        if (onChange) onChange();
    }

private:
    juce::Point<float> centre() const { return { getWidth() * 0.5f, getHeight() * 0.5f }; }
    float outerR() const { return juce::jmin (getWidth(), getHeight()) * 0.5f - 2.0f; }
    float innerR() const { return outerR() * 0.80f; }

    // Triangle corners: H = pure hue (right), W = white (top-left), K = black (bottom-left).
    void corners (juce::Point<float>& H, juce::Point<float>& W, juce::Point<float>& K) const
    {
        const auto c = centre();
        const float r = innerR() - 6.0f;
        H = { c.x + r, c.y };
        W = { c.x - r * 0.5f, c.y - r * 0.8660254f };
        K = { c.x - r * 0.5f, c.y + r * 0.8660254f };
    }

    // colour = a*hue + b*white + k*black  ->  B = a + b, S = a / (a + b)
    juce::Point<float> svPoint() const
    {
        juce::Point<float> H, W, K;
        corners (H, W, K);
        const float a = sat * bri, b = bri * (1.0f - sat), k = 1.0f - bri;
        return { a * H.x + b * W.x + k * K.x, a * H.y + b * W.y + k * K.y };
    }

    void setFromTriangle (juce::Point<float> p)
    {
        juce::Point<float> H, W, K;
        corners (H, W, K);
        // barycentric coordinates, clamped into the triangle
        const float det = (W.y - K.y) * (H.x - K.x) + (K.x - W.x) * (H.y - K.y);
        float a = ((W.y - K.y) * (p.x - K.x) + (K.x - W.x) * (p.y - K.y)) / det;
        float b = ((K.y - H.y) * (p.x - K.x) + (H.x - K.x) * (p.y - K.y)) / det;
        a = juce::jmax (0.0f, a);
        b = juce::jmax (0.0f, b);
        if (a + b > 1.0f) { const float s = a + b; a /= s; b /= s; }
        bri = juce::jlimit (0.0f, 1.0f, a + b);
        sat = bri > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, a / bri) : 0.0f;
    }

    void renderRing()
    {
        ring = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
        const auto c = centre();
        const float ro = outerR(), ri = innerR();
        for (int y = 0; y < ring.getHeight(); ++y)
            for (int x = 0; x < ring.getWidth(); ++x)
            {
                const float dx = x + 0.5f - c.x, dy = c.y - (y + 0.5f);
                const float d = std::sqrt (dx * dx + dy * dy);
                if (d < ri - 1.0f || d > ro + 1.0f) continue;
                float a = std::atan2 (dy, dx);
                if (a < 0) a += juce::MathConstants<float>::twoPi;
                const float alpha = juce::jlimit (0.0f, 1.0f, juce::jmin (d - (ri - 1.0f), (ro + 1.0f) - d));
                ring.setPixelAt (x, y, juce::Colour::fromHSV (a / juce::MathConstants<float>::twoPi, 1.0f, 1.0f, alpha));
            }
    }

    void renderTriangle()
    {
        triangleHue = hue;
        tri = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
        juce::Point<float> H, W, K;
        corners (H, W, K);
        const auto pure = juce::Colour::fromHSV (hue, 1.0f, 1.0f, 1.0f);
        const float det = (W.y - K.y) * (H.x - K.x) + (K.x - W.x) * (H.y - K.y);
        const int x0 = (int) std::floor (W.x), x1 = (int) std::ceil (H.x);
        const int y0 = (int) std::floor (W.y), y1 = (int) std::ceil (K.y);
        for (int y = juce::jmax (0, y0); y <= juce::jmin (tri.getHeight() - 1, y1); ++y)
            for (int x = juce::jmax (0, x0); x <= juce::jmin (tri.getWidth() - 1, x1); ++x)
            {
                const float px = x + 0.5f, py = y + 0.5f;
                const float a = ((W.y - K.y) * (px - K.x) + (K.x - W.x) * (py - K.y)) / det;
                const float b = ((K.y - H.y) * (px - K.x) + (H.x - K.x) * (py - K.y)) / det;
                const float k = 1.0f - a - b;
                if (a < -0.01f || b < -0.01f || k < -0.01f) continue;
                auto mix = [&] (float pc) { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt ((juce::jmax (0.0f, a) * pc + juce::jmax (0.0f, b)) * 255.0f)); };
                tri.setPixelAt (x, y, juce::Colour (mix (pure.getFloatRed()), mix (pure.getFloatGreen()), mix (pure.getFloatBlue())));
            }
    }

    static void drawMarker (juce::Graphics& g, juce::Point<float> p, juce::Colour fill)
    {
        g.setColour (fill);
        g.fillEllipse (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
        g.setColour (fill.getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white);
        g.drawEllipse (p.x - 7.0f, p.y - 7.0f, 14.0f, 14.0f, 2.0f);
    }

    juce::Image ring, tri;
    float triangleHue = -1.0f;
    bool draggingRing = false;
};

// Wheel + readout + palette swatches. Emits palette indices (= velocities).
class ColourPanel : public juce::Component
{
public:
    std::function<void (int)> onPick;          // apply index to the focused pad
    std::function<void (int)> onApplyAll;      // apply index to every selected pad
    juce::Colour text { 0xffd8dce2 }, dim { 0xff7d848f };

    ColourPanel()
    {
        wheel.onChange = [this] { picked = wheel.getColour(); setIndex (ac::nearestVelocity (kind, picked), true); };
        addAndMakeVisible (wheel);
        applyAll.onClick = [this] { if (onApplyAll) onApplyAll (index); };
        addAndMakeVisible (applyAll);
    }

    // Old Launchpads use a red/green velocity code instead of the 128-colour palette.
    void setPalette (ac::PaletteKind k)
    {
        if (k == kind) return;
        kind = k;
        resized();
        repaint();
    }

    // Show a pad's current velocity without applying anything.
    void showIndex (int idx)
    {
        if (idx < 1 || idx > 127 || ac::isOffVelocity (kind, idx)) return;
        setIndex (idx, false);
        picked = ac::velocityColour (kind, idx);
        float h, s, b;
        picked.getHSB (h, s, b);
        wheel.setHSB (h, s, b);
        repaint();
    }

    int getIndex() const { return index; }

    void resized() override
    {
        auto r = getLocalBounds();
        wheel.setBounds (r.removeFromLeft (juce::jmin (r.getHeight(), r.getWidth() - 250)).reduced (2));
        auto right = r.withTrimmedLeft (14);
        info = right.removeFromTop (112);
        right.removeFromTop (4);
        const int cols = ac::paletteColumns (kind);
        const int rowsN = ((int) ac::paletteEntries (kind).size() + cols - 1) / cols;
        const int sw = kind == ac::PaletteKind::RedGreen ? 26 : juce::jmin (15, right.getWidth() / cols);
        paletteArea = right.removeFromTop (sw * rowsN).withWidth (sw * cols);
        right.removeFromTop (8);
        applyAll.setBounds (right.removeFromTop (24).withWidth (juce::jmax (200, paletteArea.getWidth())));
    }

    void paint (juce::Graphics& g) override
    {
        // readout: picked colour -> nearest palette colour
        auto r = info;
        auto row = r.removeFromTop (40);
        auto sw1 = row.removeFromLeft (52).toFloat();
        g.setColour (picked);
        g.fillRoundedRectangle (sw1, 4.0f);
        g.setColour (dim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("nearest", row.removeFromLeft (56), juce::Justification::centred);
        auto sw2 = row.removeFromLeft (52).toFloat();
        g.setColour (ac::velocityColour (kind, index));
        g.fillRoundedRectangle (sw2, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawRoundedRectangle (sw2, 4.0f, 1.0f);

        float h, s, b;
        picked.getHSB (h, s, b);
        r.removeFromTop (4);
        g.setColour (text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (kind == ac::PaletteKind::RedGreen
                        ? "Red " + juce::String (index & 3) + "  Green " + juce::String ((index >> 4) & 3) + "  (velocity " + juce::String (index) + ")"
                        : "Palette #" + juce::String (index) + "  (velocity " + juce::String (index) + ")",
                    r.removeFromTop (20), juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("H " + juce::String (juce::roundToInt (h * 360.0f)) + "   S " + juce::String (juce::roundToInt (s * 100.0f))
                        + "%   B " + juce::String (juce::roundToInt (b * 100.0f)) + "%",
                    r.removeFromTop (18), juce::Justification::centredLeft);
        g.drawText ("Brush: click/drag pads to paint, same colour = erase", r.removeFromTop (18), juce::Justification::centredLeft);
        g.drawText ("Alt+click a pad = pick its colour", r.removeFromTop (16), juce::Justification::centredLeft);

        // palette swatches
        const auto& entries = ac::paletteEntries (kind);
        const int cols = ac::paletteColumns (kind);
        const int sw = paletteArea.getWidth() / cols;
        for (int i = 0; i < (int) entries.size(); ++i)
        {
            auto cell = juce::Rectangle<int> (paletteArea.getX() + (i % cols) * sw, paletteArea.getY() + (i / cols) * sw, sw, sw).reduced (1);
            g.setColour (ac::velocityColour (kind, entries[(size_t) i]));
            g.fillRect (cell);
            if (entries[(size_t) i] == index)
            {
                g.setColour (juce::Colours::white);
                g.drawRect (cell.expanded (1), 2);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { pickSwatch (e.getPosition()); }
    void mouseDrag (const juce::MouseEvent& e) override { pickSwatch (e.getPosition()); }

private:
    void pickSwatch (juce::Point<int> p)
    {
        if (! paletteArea.contains (p)) return;
        const auto& entries = ac::paletteEntries (kind);
        const int cols = ac::paletteColumns (kind);
        const int sw = paletteArea.getWidth() / cols;
        const int cell = ((p.y - paletteArea.getY()) / sw) * cols + (p.x - paletteArea.getX()) / sw;
        if (cell < 0 || cell >= (int) entries.size()) return;
        const int i = entries[(size_t) cell];
        if (ac::isOffVelocity (kind, i) || i == index) return; // "off" is not a colour
        picked = ac::velocityColour (kind, i);
        float h, s, b;
        picked.getHSB (h, s, b);
        wheel.setHSB (h, s, b);
        setIndex (i, true);
    }

    void setIndex (int i, bool apply)
    {
        const bool changed = i != index;
        index = i;
        repaint();
        if (apply && changed && enabled && onPick) onPick (index);
    }

    ColourWheel wheel;
    juce::TextButton applyAll { "Apply to all selected pads" };
    juce::Rectangle<int> info, paletteArea;
    juce::Colour picked { juce::Colours::red };
    int index = 5;
    bool enabled = false;
    ac::PaletteKind kind = ac::PaletteKind::Novation128;
};
