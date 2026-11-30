#pragma once
// GIF -> Launchpad animation: every frame is scaled onto the layout's button grid (area average
// per button), each colour is mapped to the nearest colour the device can show, and the frames
// become an animation layer whose steps follow the GIF's frame delays at the current step length.
#include "GifDecoder.h"
#include "LaunchpadLayouts.h"
#include "Pattern.h"

namespace gifimport
{
struct Options
{
    double stepMs = 125.0;       // length of one pattern step
    float blackLevel = 0.08f;    // darker than this (or mostly transparent) = pad off
};

struct Result
{
    pt::Layer layer;
    int length = 0;              // steps used
    int framesUsed = 0, framesTotal = 0;
    juce::String error;
};

// Average colour of the image area that maps to one layout cell.
inline juce::Colour cellColour (const juce::Image& img, int col, int row, int cols, int rows)
{
    const int x0 = col * img.getWidth() / cols, x1 = juce::jmax (x0 + 1, (col + 1) * img.getWidth() / cols);
    const int y0 = row * img.getHeight() / rows, y1 = juce::jmax (y0 + 1, (row + 1) * img.getHeight() / rows);
    double r = 0, g = 0, b = 0, a = 0;
    int n = 0;
    const juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            const auto c = bd.getPixelColour (x, y);
            const double al = c.getFloatAlpha();
            r += c.getFloatRed() * al; g += c.getFloatGreen() * al; b += c.getFloatBlue() * al; a += al;
            ++n;
        }
    if (n == 0 || a / n < 0.5) return juce::Colours::transparentBlack;
    return juce::Colour::fromFloatRGBA ((float) (r / a), (float) (g / a), (float) (b / a), 1.0f);
}

inline Result convert (const std::vector<gif::Frame>& frames, const ac::LpLayout& layout, const Options& opt, const juce::String& name)
{
    Result res;
    res.framesTotal = (int) frames.size();
    if (frames.empty()) { res.error = "No frames could be read from the GIF."; return res; }
    if (layout.numCols() == 0 || layout.numRows() == 0) { res.error = "The current layout has no buttons."; return res; }

    // Steps per frame from the GIF timing; squeeze into the pattern if it is too long.
    std::vector<int> steps;
    int total = 0;
    for (auto& f : frames)
    {
        steps.push_back (juce::jmax (1, (int) std::lround (f.delayMs / juce::jmax (1.0, opt.stepMs))));
        total += steps.back();
    }
    if (total > pt::kMaxSteps)
    {
        const double k = (double) pt::kMaxSteps / total;
        total = 0;
        for (auto& s : steps) { s = juce::jmax (1, (int) std::floor (s * k)); total += s; }
    }
    // Still too long (more frames than steps): keep evenly spaced frames.
    std::vector<int> pick;
    if (total > pt::kMaxSteps)
    {
        for (int i = 0; i < pt::kMaxSteps; ++i) pick.push_back (i * (int) frames.size() / pt::kMaxSteps);
        steps.assign ((size_t) pt::kMaxSteps, 1);
        total = pt::kMaxSteps;
    }
    else
        for (int i = 0; i < (int) frames.size(); ++i) pick.push_back (i);

    res.layer.name = name;
    res.layer.makeAnim();
    int step = 0;
    for (size_t fi = 0; fi < pick.size(); ++fi)
    {
        const auto& img = frames[(size_t) pick[fi]].image;
        std::array<juce::uint8, 128> frame {};
        for (int rt = 0; rt < layout.numRows(); ++rt)
            for (int c = 0; c < layout.numCols(); ++c)
            {
                const auto cell = layout.at (c, rt);
                if (cell.note < 0) continue;
                const auto col = cellColour (img, c, rt, layout.numCols(), layout.numRows());
                if (col.getAlpha() == 0 || col.getBrightness() < opt.blackLevel) continue;
                frame[(size_t) cell.note] = (juce::uint8) ac::nearestVelocity (layout.palette, col);
            }
        for (int k = 0; k < steps[fi] && step < pt::kMaxSteps; ++k) res.layer.frames[(size_t) step++] = frame;
    }
    res.length = step;
    res.framesUsed = (int) pick.size();
    return res;
}
} // namespace gifimport
