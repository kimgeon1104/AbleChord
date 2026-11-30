#pragma once
// Pad layouts for Novation Launchpad models, as note numbers per button.
// Sources: Novation programmer's reference manuals (Launchpad, Launchpad S, MK2 v1.03,
// Pro 2015 v1.01, Pro MK3, Launchpad X, Mini MK3) and FMMT666/launchpad.py.
// Rows are listed top to bottom; -1 = no button (or one that only takes CC/SysEx).
#include "LaunchpadPalette.h"
#include <vector>

namespace ac
{
enum class PaletteKind { Novation128, RedGreen };

struct LpCell { int note = -1; bool round = false; };

struct LpLayout
{
    juce::String model, name, hint;
    PaletteKind palette = PaletteKind::Novation128;
    std::vector<std::vector<LpCell>> rows; // top to bottom

    int numRows() const { return (int) rows.size(); }
    int numCols() const { return rows.empty() ? 0 : (int) rows[0].size(); }
    LpCell at (int col, int rowFromTop) const
    {
        if (rowFromTop < 0 || rowFromTop >= numRows() || col < 0 || col >= numCols()) return {};
        return rows[(size_t) rowFromTop][(size_t) col];
    }
};

// --- colours by palette -----------------------------------------------------------------

// Old Launchpads (original, S, Mini MK1/MK2): velocity = 16*green + red + 12, green/red 0..3.
inline juce::Colour redGreenColour (int vel)
{
    const int r = vel & 3, gr = (vel >> 4) & 3;
    if (r == 0 && gr == 0) return juce::Colour (0xff2a2a2a);
    return juce::Colour ((juce::uint8) (r * 85), (juce::uint8) (gr * 85), (juce::uint8) 0);
}

inline juce::Colour velocityColour (PaletteKind k, int vel)
{
    return k == PaletteKind::RedGreen ? redGreenColour (vel) : paletteColour (vel);
}

// Velocities that are colours (not "off") for a palette, in display order.
inline const std::vector<int>& paletteEntries (PaletteKind k)
{
    static const std::vector<int> novation = [] { std::vector<int> v; for (int i = 0; i < 128; ++i) v.push_back (i); return v; }();
    static const std::vector<int> rg = [] {
        std::vector<int> v;
        for (int gr = 3; gr >= 0; --gr)       // rows: green high -> low
            for (int r = 0; r < 4; ++r)       // cols: red low -> high
                v.push_back (16 * gr + r + 12);
        return v;
    }();
    return k == PaletteKind::RedGreen ? rg : novation;
}
inline int paletteColumns (PaletteKind k) { return k == PaletteKind::RedGreen ? 4 : 16; }
inline bool isOffVelocity (PaletteKind k, int vel) { return k == PaletteKind::RedGreen ? (vel & 0x33) == 0 : vel == 0; }

inline int nearestVelocity (PaletteKind k, juce::Colour c)
{
    if (k == PaletteKind::Novation128) return nearestPaletteIndex (c);
    int best = 15;
    double bestD = 1e18;
    for (int v : paletteEntries (k))
    {
        if (isOffVelocity (k, v)) continue;
        const auto p = redGreenColour (v);
        const double dr = c.getRed() - p.getRed(), dg = c.getGreen() - p.getGreen(), db = c.getBlue() - p.getBlue();
        const double d = dr * dr + dg * dg + 0.3 * db * db;
        if (d < bestD) { bestD = d; best = v; }
    }
    return best;
}

// --- layouts ----------------------------------------------------------------------------

inline const std::vector<LpLayout>& launchpadLayouts()
{
    static const std::vector<LpLayout> all = [] {
        std::vector<LpLayout> v;
        auto grid = [] (int cols, int rows) { return std::vector<std::vector<LpCell>> ((size_t) rows, std::vector<LpCell> ((size_t) cols)); };
        auto drum = [] (int c, int rowB) { return c < 4 ? 36 + 4 * rowB + c : 68 + 4 * rowB + (c - 4); };

        // 0: MK2 Session (also the base for User 2)
        {
            LpLayout l { "Launchpad MK2", "Session / Programmer (11-89)",
                         "MK2 Session: ch1 static, ch2 flash, ch3 pulse. Top row is CC 104-111 (not shown)." };
            l.rows = grid (9, 8);
            for (int rt = 0; rt < 8; ++rt)
            {
                const int rb = 7 - rt;
                for (int c = 0; c < 8; ++c) l.rows[rt][c] = { 10 * (rb + 1) + c + 1, false };
                l.rows[rt][8] = { 10 * (rb + 1) + 9, true };
            }
            v.push_back (l);
        }
        // 1: MK2 User 1 (drum)
        {
            LpLayout l { "Launchpad MK2", "User 1 drum (36-107)",
                         "MK2 User 1: channel 6/7/8 (set in bootloader). Side buttons 100 (top) - 107 (bottom)." };
            l.rows = grid (9, 8);
            for (int rt = 0; rt < 8; ++rt)
            {
                for (int c = 0; c < 8; ++c) l.rows[rt][c] = { drum (c, 7 - rt), false };
                l.rows[rt][8] = { 100 + rt, true };
            }
            v.push_back (l);
        }
        // 2: MK2 User 2 = Session numbering
        {
            LpLayout l = v[0];
            l.name = "User 2 (11-89)";
            l.hint = "MK2 User 2: same numbers as Session, channel 14/15/16 (set in bootloader).";
            v.push_back (l);
        }
        // 3: Launchpad X / Mini MK3 Programmer
        {
            LpLayout l { "Launchpad X / Mini MK3", "Programmer mode (11-99)",
                         "X / Mini MK3 Programmer: ch1 static, ch2 flash, ch3 pulse. Every LED takes notes; 99 = logo." };
            l.rows = grid (9, 9);
            for (int c = 0; c < 8; ++c) l.rows[0][c] = { 91 + c, true };
            l.rows[0][8] = { 99, true };
            for (int rt = 1; rt <= 8; ++rt)
            {
                const int rb = 8 - rt;
                for (int c = 0; c < 8; ++c) l.rows[rt][c] = { 10 * (rb + 1) + c + 1, false };
                l.rows[rt][8] = { 10 * (rb + 1) + 9, true };
            }
            v.push_back (l);
        }
        // 4: Launchpad X / Mini MK3 Custom Mode 3 (drum numbering)
        {
            LpLayout l { "Launchpad X / Mini MK3", "Custom Mode 3 drum (36-99)",
                         "X / Mini MK3 factory Custom Mode 3: drum numbering, left 36-67, right 68-99." };
            l.rows = grid (8, 8);
            for (int rt = 0; rt < 8; ++rt)
                for (int c = 0; c < 8; ++c) l.rows[rt][c] = { drum (c, 7 - rt), false };
            v.push_back (l);
        }
        // 5: Launchpad Pro MK3 Programmer
        {
            LpLayout l { "Launchpad Pro MK3", "Programmer mode (1-108)",
                         "Pro MK3 Programmer: ch1 static, ch2 flash, ch3 pulse. All buttons take notes; 99 = logo." };
            l.rows = grid (10, 11);
            l.rows[0][0] = { 90, true };
            for (int c = 1; c <= 8; ++c) l.rows[0][c] = { 90 + c, true };
            l.rows[0][9] = { 99, true };
            for (int rt = 1; rt <= 8; ++rt)
            {
                const int rb = 8 - rt;
                l.rows[rt][0] = { 10 * (rb + 1), true };
                for (int c = 1; c <= 8; ++c) l.rows[rt][c] = { 10 * (rb + 1) + c, false };
                l.rows[rt][9] = { 10 * (rb + 1) + 9, true };
            }
            for (int c = 1; c <= 8; ++c)
            {
                l.rows[9][c] = { 100 + c, true };
                l.rows[10][c] = { c, true };
            }
            v.push_back (l);
        }
        // 6: Launchpad Pro (2015) Programmer
        {
            LpLayout l { "Launchpad Pro (2015)", "Programmer layout (1-98)",
                         "Pro (2015) Programmer: round buttons are CC on this model and may not light from notes. Flash/pulse need SysEx." };
            l.rows = grid (10, 10);
            for (int c = 1; c <= 8; ++c)
            {
                l.rows[0][c] = { 90 + c, true };
                l.rows[9][c] = { c, true };
            }
            for (int rt = 1; rt <= 8; ++rt)
            {
                const int rb = 8 - rt;
                l.rows[rt][0] = { 10 * (rb + 1), true };
                for (int c = 1; c <= 8; ++c) l.rows[rt][c] = { 10 * (rb + 1) + c, false };
                l.rows[rt][9] = { 10 * (rb + 1) + 9, true };
            }
            v.push_back (l);
        }
        // 7: original / S / Mini MK1-MK2: X-Y layout
        {
            LpLayout l { "Launchpad S / Mini MK1-2 / original", "X-Y layout (0-120)",
                         "X-Y layout, ch1: velocity = 16 x green + red + 12 (red/green 0-3). Top row is CC 104-111 (not shown)." };
            l.palette = PaletteKind::RedGreen;
            l.rows = grid (9, 8);
            for (int rt = 0; rt < 8; ++rt)
            {
                for (int c = 0; c < 8; ++c) l.rows[rt][c] = { 16 * rt + c, false };
                l.rows[rt][8] = { 16 * rt + 8, true };
            }
            v.push_back (l);
        }
        // 8: original / S / Mini MK1-MK2: drum rack layout
        {
            LpLayout l { "Launchpad S / Mini MK1-2 / original", "Drum rack layout (36-107)",
                         "Drum rack layout (CC 0 = 2), ch1: velocity = 16 x green + red + 12. Side buttons 100 (top) - 107." };
            l.palette = PaletteKind::RedGreen;
            l.rows = grid (9, 8);
            for (int rt = 0; rt < 8; ++rt)
            {
                for (int c = 0; c < 8; ++c) l.rows[rt][c] = { drum (c, 7 - rt), false };
                l.rows[rt][8] = { 100 + rt, true };
            }
            v.push_back (l);
        }
        return v;
    }();
    return all;
}

// --- custom layouts ------------------------------------------------------------------------

constexpr int kCustomBase = 1000; // layout ids >= this are custom (index = id - kCustomBase)
constexpr int kMaxCustom = 16;
constexpr int kMaxLayoutSize = 12;

// Change the grid size, keeping cells anchored at the top-left.
inline void resizeLayout (LpLayout& l, int cols, int rows)
{
    cols = juce::jlimit (1, kMaxLayoutSize, cols);
    rows = juce::jlimit (1, kMaxLayoutSize, rows);
    std::vector<std::vector<LpCell>> r ((size_t) rows, std::vector<LpCell> ((size_t) cols));
    for (int rt = 0; rt < rows; ++rt)
        for (int c = 0; c < cols; ++c) r[(size_t) rt][(size_t) c] = l.at (c, rt);
    l.rows = std::move (r);
}

// Number every cell: note = start + col * dx + rowFromBottom * dy (out-of-range notes become empty).
inline void autoNumber (LpLayout& l, int start, int dx, int dy)
{
    const int rows = l.numRows();
    for (int rt = 0; rt < rows; ++rt)
        for (int c = 0; c < l.numCols(); ++c)
        {
            const int n = start + c * dx + (rows - 1 - rt) * dy;
            auto& cell = l.rows[(size_t) rt][(size_t) c];
            cell.note = (n >= 0 && n <= 127) ? n : -1;
        }
}

inline std::unique_ptr<juce::XmlElement> layoutToXml (const LpLayout& l)
{
    auto e = std::make_unique<juce::XmlElement> ("Layout");
    e->setAttribute ("name", l.name);
    e->setAttribute ("cols", l.numCols());
    e->setAttribute ("rows", l.numRows());
    e->setAttribute ("palette", (int) l.palette);
    juce::StringArray cells;
    for (int rt = 0; rt < l.numRows(); ++rt)
        for (int c = 0; c < l.numCols(); ++c)
        {
            const auto cell = l.at (c, rt);
            cells.add (juce::String (cell.note) + (cell.round ? "r" : ""));
        }
    e->setAttribute ("cells", cells.joinIntoString (","));
    return e;
}

inline LpLayout layoutFromXml (const juce::XmlElement& e)
{
    LpLayout l { "Custom", e.getStringAttribute ("name", "Custom"),
                 "Custom layout: edit it with Edit layout." };
    l.palette = (PaletteKind) juce::jlimit (0, 1, e.getIntAttribute ("palette"));
    const int cols = juce::jlimit (1, kMaxLayoutSize, e.getIntAttribute ("cols", 8));
    const int rows = juce::jlimit (1, kMaxLayoutSize, e.getIntAttribute ("rows", 8));
    l.rows.assign ((size_t) rows, std::vector<LpCell> ((size_t) cols));
    const auto cells = juce::StringArray::fromTokens (e.getStringAttribute ("cells"), ",", "");
    for (int i = 0; i < cells.size() && i < rows * cols; ++i)
    {
        auto& cell = l.rows[(size_t) (i / cols)][(size_t) (i % cols)];
        cell.round = cells[i].endsWithChar ('r');
        const int n = cells[i].trimCharactersAtEnd ("r").getIntValue();
        cell.note = (cells[i].isNotEmpty() && n >= -1 && n <= 127) ? n : -1;
    }
    return l;
}

inline const LpLayout& launchpadLayout (int id)
{
    const auto& all = launchpadLayouts();
    return all[(size_t) juce::jlimit (0, (int) all.size() - 1, id)];
}
} // namespace ac
