#pragma once
// Launchpad 128-colour palette: note-on velocity N lights a pad with colour N (0 = off).
// RGB values from QLC+'s "Akai-APCMini-mk2.qxi" (Michael Mertens, Apache-2.0), via the
// nightfall-lightdesk project's rgb-128 table, which notes the Launchpad MK2 uses the same palette.
// They approximate what the LEDs show; check a few colours on the hardware.
#include <juce_graphics/juce_graphics.h>
#include <array>
#include <cmath>

namespace ac
{
inline const std::array<juce::uint32, 128>& launchpadPalette()
{
    static const std::array<juce::uint32, 128> p {
    0xff000000, 0xff1e1e1e, 0xff7f7f7f, 0xffffffff, 0xffff4c4c, 0xffff0000, 0xff590000, 0xff190000,
    0xffffbd6c, 0xffff5400, 0xff591d00, 0xff271b00, 0xffffff4c, 0xffffff00, 0xff595900, 0xff191900,
    0xff88ff4c, 0xff54ff00, 0xff1d5900, 0xff142b00, 0xff4cff4c, 0xff00ff00, 0xff005900, 0xff001900,
    0xff4cff5e, 0xff00ff19, 0xff00590d, 0xff001902, 0xff4cff88, 0xff00ff55, 0xff00591d, 0xff001f12,
    0xff4cffb7, 0xff00ff99, 0xff005935, 0xff001912, 0xff4cc3ff, 0xff00a9ff, 0xff004152, 0xff001019,
    0xff4c88ff, 0xff0055ff, 0xff001d59, 0xff000819, 0xff4c4cff, 0xff0000ff, 0xff000059, 0xff000019,
    0xff874cff, 0xff5400ff, 0xff190064, 0xff0f0030, 0xffff4cff, 0xffff00ff, 0xff590059, 0xff190019,
    0xffff4c87, 0xffff0054, 0xff59001d, 0xff220013, 0xffff1500, 0xff993500, 0xff795100, 0xff436400,
    0xff033900, 0xff005735, 0xff00547f, 0xff0000ff, 0xff00454f, 0xff2500cc, 0xff7f7f7f, 0xff202020,
    0xffff0000, 0xffbdff2d, 0xffafed06, 0xff64ff09, 0xff108b00, 0xff00ff87, 0xff00a9ff, 0xff002aff,
    0xff3f00ff, 0xff7a00ff, 0xffb21a7d, 0xff402100, 0xffff4a00, 0xff88e106, 0xff72ff15, 0xff00ff00,
    0xff3bff26, 0xff59ff71, 0xff38ffcc, 0xff5b8aff, 0xff3151c6, 0xff877fe9, 0xffd31dff, 0xffff005d,
    0xffff7f00, 0xffb9b000, 0xff90ff00, 0xff835d07, 0xff392b00, 0xff144c10, 0xff0d5038, 0xff15152a,
    0xff16205a, 0xff693c1c, 0xffa8000a, 0xffde513d, 0xffd86a1c, 0xffffe126, 0xff9ee12f, 0xff67b50f,
    0xff1e1e30, 0xffdcff6b, 0xff80ffbd, 0xff9a99ff, 0xff8e66ff, 0xff404040, 0xff757575, 0xffe0ffff,
    0xffa00000, 0xff350000, 0xff1ad000, 0xff074200, 0xffb9b000, 0xff3f3100, 0xffb35f00, 0xff4b1502,
    };
    return p;
}

inline juce::Colour paletteColour (int index) { return juce::Colour (launchpadPalette()[(size_t) juce::jlimit (0, 127, index)]); }

// Closest palette entry to a colour (index 1..127: 0 would turn the pad off).
// Distance is measured in a perceptually weighted RGB space ("redmean").
inline int nearestPaletteIndex (juce::Colour c)
{
    int best = 1;
    double bestD = 1e18;
    for (int i = 1; i < 128; ++i)
    {
        const auto p = paletteColour (i);
        const double rm = (c.getRed() + p.getRed()) * 0.5;
        const double dr = c.getRed() - p.getRed(), dg = c.getGreen() - p.getGreen(), db = c.getBlue() - p.getBlue();
        const double d = (2.0 + rm / 256.0) * dr * dr + 4.0 * dg * dg + (2.0 + (255.0 - rm) / 256.0) * db * db;
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}
} // namespace ac
