#pragma once
// Layer stack for one global track, drawn like an image editor's layer panel:
// one card per registered plugin, top card = highest layer.
// Press and hold a card (~0.25 s) until it lifts, then drag it to a new position.
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

class LayerList : public juce::Component, private juce::Timer
{
public:
    struct Entry
    {
        int id = 0;
        juce::String name;
        int layer = 0;
        bool self = false;
        bool operator== (const Entry& o) const { return id == o.id && name == o.name && layer == o.layer && self == o.self; }
    };

    std::function<void (const std::vector<int>&)> onReorder; // ids, top first
    juce::String emptyText { "No plugins on this track" };
    juce::Colour accent { 0xffffa53d }, card { 0xff353a43 }, text { 0xffd8dce2 }, dim { 0xff7d848f };

    static constexpr int kCardH = 46, kGap = 6;

    void setEntries (std::vector<Entry> e)
    {
        if (pressIndex >= 0 || e == entries) return; // never reshuffle under the user's finger
        entries = std::move (e);
        repaint();
    }
    const std::vector<Entry>& getEntries() const { return entries; }

    void paint (juce::Graphics& g) override
    {
        if (entries.empty())
        {
            g.setColour (dim);
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText (emptyText, getLocalBounds().reduced (6), juce::Justification::centredTop, 4);
            return;
        }

        const int slot = targetSlot();
        int row = 0;
        for (int i = 0; i < (int) entries.size(); ++i)
        {
            if (lifted && i == pressIndex) continue;
            if (lifted && row == slot) ++row; // gap where the dragged card will land
            drawCard (g, entries[(size_t) i], cardRect (row).toFloat(), false);
            ++row;
        }
        if (lifted)
        {
            auto r = cardRect (0).toFloat().withY ((float) juce::jlimit (0, juce::jmax (0, getHeight() - kCardH), dragY - grabOffset));
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (r.translated (0.0f, 4.0f), 6.0f);
            drawCard (g, entries[(size_t) pressIndex], r, true);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        pressIndex = indexAt (e.y);
        if (pressIndex < 0) return;
        grabOffset = e.y - cardRect (pressIndex).getY();
        dragY = e.y;
        startTimer (250); // hold to lift
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (pressIndex < 0) return;
        dragY = e.y;
        if (lifted) repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        stopTimer();
        if (lifted)
        {
            std::vector<int> ids;
            for (int i = 0; i < (int) entries.size(); ++i)
                if (i != pressIndex) ids.push_back (entries[(size_t) i].id);
            const int slot = targetSlot();
            ids.insert (ids.begin() + juce::jlimit (0, (int) ids.size(), slot), entries[(size_t) pressIndex].id);

            // reorder locally so the list doesn't jump back before the plugins report in
            std::vector<Entry> reordered;
            for (int id : ids)
                for (auto& en : entries)
                    if (en.id == id) reordered.push_back (en);
            for (int i = 0; i < (int) reordered.size(); ++i) reordered[(size_t) i].layer = (int) reordered.size() - i;
            entries = reordered;

            if (onReorder) onReorder (ids);
        }
        lifted = false;
        pressIndex = -1;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }

    // Test hook: where a lifted card would land for a given mouse y.
    int slotForY (int y) const
    {
        const int centre = y - grabOffset + kCardH / 2;
        return juce::jlimit (0, juce::jmax (0, (int) entries.size() - 1), centre / (kCardH + kGap));
    }

private:
    void timerCallback() override
    {
        stopTimer();
        if (pressIndex < 0) return;
        lifted = true;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        repaint();
    }

    juce::Rectangle<int> cardRect (int row) const { return { 0, row * (kCardH + kGap), getWidth(), kCardH }; }

    int indexAt (int y) const
    {
        for (int i = 0; i < (int) entries.size(); ++i)
            if (cardRect (i).contains (cardRect (i).getX() + 1, y)) return i;
        return -1;
    }

    int targetSlot() const { return lifted ? slotForY (dragY) : -1; }

    void drawCard (juce::Graphics& g, const Entry& e, juce::Rectangle<float> r, bool floating)
    {
        g.setColour (floating ? card.brighter (0.15f) : card);
        g.fillRoundedRectangle (r, 6.0f);
        if (e.self || floating)
        {
            g.setColour (floating ? juce::Colours::white : accent);
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, floating ? 1.5f : 1.2f);
        }

        // grip
        g.setColour (dim);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse (r.getX() + 9.0f + col * 5.0f, r.getCentreY() - 7.0f + row * 6.0f, 2.5f, 2.5f);

        auto body = r.withTrimmedLeft (26.0f).withTrimmedRight (8.0f);
        g.setColour (text);
        g.setFont (juce::FontOptions (13.0f, e.self ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (e.name, body.removeFromTop (r.getHeight() * 0.55f).toNearestInt(), juce::Justification::bottomLeft, 1);
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("Layer " + juce::String (e.layer) + (e.self ? "   (this plugin)" : ""), body, juce::Justification::topLeft);
    }

    std::vector<Entry> entries;
    int pressIndex = -1, grabOffset = 0, dragY = 0;
    bool lifted = false;
};
