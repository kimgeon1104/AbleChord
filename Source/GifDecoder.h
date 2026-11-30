#pragma once
// Minimal animated GIF decoder (GIF87a/89a): all frames composited onto the logical screen,
// with transparency, local/global colour tables, interlacing and disposal methods 0-3.
// JUCE's own GIF loader only reads the first frame, hence this.
#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace gif
{
struct Frame
{
    juce::Image image;  // ARGB, logical screen size, fully composited
    int delayMs = 100;
};

class Decoder
{
public:
    // Returns the frames, or an empty vector if the data isn't a readable GIF.
    static std::vector<Frame> decode (const void* data, size_t size, int maxFrames = 512)
    {
        Decoder d (static_cast<const juce::uint8*> (data), size);
        return d.run (maxFrames);
    }

private:
    Decoder (const juce::uint8* d, size_t n) : p (d), end (d + n) {}

    std::vector<Frame> run (int maxFrames)
    {
        std::vector<Frame> frames;
        if (end - p < 13 || std::memcmp (p, "GIF", 3) != 0) return frames;
        p += 6;
        width = u16();
        height = u16();
        const int flags = u8();
        bgIndex = u8();
        u8(); // aspect
        if (width <= 0 || height <= 0 || width > 4096 || height > 4096) return frames;
        if (flags & 0x80) globalPalette = readPalette (2 << (flags & 7));

        canvas.assign ((size_t) (width * height), 0); // ARGB, 0 = transparent
        int transparent = -1, disposal = 0, delayCs = 10;

        while (p < end && (int) frames.size() < maxFrames)
        {
            const int block = u8();
            if (block == 0x3B) break;                // trailer
            if (block == 0x21)                       // extension
            {
                const int label = u8();
                if (label == 0xF9 && p < end)        // graphic control
                {
                    const int len = u8();
                    const juce::uint8* start = p;
                    if (len >= 4)
                    {
                        const int f = u8();
                        disposal = (f >> 2) & 7;
                        delayCs = u16();
                        const int ti = u8();
                        transparent = (f & 1) ? ti : -1;
                    }
                    p = start + len;
                }
                skipSubBlocks();
                continue;
            }
            if (block != 0x2C) break;                // unknown block: stop

            const int fx = u16(), fy = u16(), fw = u16(), fh = u16();
            const int fflags = u8();
            std::vector<juce::uint32> local;
            if (fflags & 0x80) local = readPalette (2 << (fflags & 7));
            const auto& pal = local.empty() ? globalPalette : local;
            const bool interlaced = (fflags & 0x40) != 0;
            const int minCode = u8();

            std::vector<juce::uint8> pixels;
            if (! lzw (minCode, fw * fh, pixels)) break;

            const std::vector<juce::uint32> before = disposal == 3 ? canvas : std::vector<juce::uint32>();
            for (int i = 0; i < fw * fh && i < (int) pixels.size(); ++i)
            {
                const int idx = pixels[(size_t) i];
                if (idx == transparent || idx >= (int) pal.size()) continue;
                const int row = interlaced ? deinterlace (i / fw, fh) : i / fw;
                const int x = fx + i % fw, y = fy + row;
                if (x < width && y < height) canvas[(size_t) (y * width + x)] = pal[(size_t) idx];
            }

            Frame fr;
            fr.image = juce::Image (juce::Image::ARGB, width, height, true);
            {
                juce::Image::BitmapData bd (fr.image, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x)
                        bd.setPixelColour (x, y, juce::Colour (canvas[(size_t) (y * width + x)]));
            }
            fr.delayMs = delayCs > 1 ? delayCs * 10 : 100; // browsers treat 0-1 as 100 ms
            frames.push_back (fr);

            if (disposal == 2) // restore to background (transparent)
                for (int y = fy; y < juce::jmin (height, fy + fh); ++y)
                    for (int x = fx; x < juce::jmin (width, fx + fw); ++x) canvas[(size_t) (y * width + x)] = 0;
            else if (disposal == 3)
                canvas = before;
            transparent = -1; disposal = 0; delayCs = 10;
        }
        return frames;
    }

    static int deinterlace (int i, int h)
    {
        const int passes[4][2] = { { 0, 8 }, { 4, 8 }, { 2, 4 }, { 1, 2 } };
        for (auto& ps : passes)
        {
            const int n = (h - ps[0] + ps[1] - 1) / ps[1];
            if (i < n) return ps[0] + i * ps[1];
            i -= n;
        }
        return 0;
    }

    int u8() { return p < end ? *p++ : 0; }
    int u16() { const int a = u8(); return a | (u8() << 8); }

    std::vector<juce::uint32> readPalette (int n)
    {
        std::vector<juce::uint32> pal;
        for (int i = 0; i < n; ++i)
        {
            const int r = u8(), g = u8(), b = u8();
            pal.push_back (0xff000000u | ((juce::uint32) r << 16) | ((juce::uint32) g << 8) | (juce::uint32) b);
        }
        return pal;
    }

    void skipSubBlocks()
    {
        while (p < end)
        {
            const int n = u8();
            if (n == 0) break;
            p += juce::jmin ((ptrdiff_t) n, end - p);
        }
    }

    // LZW decode of the image's sub-blocks into colour indices.
    bool lzw (int minCode, int count, std::vector<juce::uint8>& out)
    {
        if (minCode < 2 || minCode > 8) return false;
        std::vector<juce::uint8> bytes;
        while (p < end)
        {
            const int n = u8();
            if (n == 0) break;
            for (int i = 0; i < n && p < end; ++i) bytes.push_back (*p++);
        }

        const int clear = 1 << minCode, eoi = clear + 1;
        std::vector<int> prefix (4096, -1);
        std::vector<juce::uint8> suffix (4096), stack;
        stack.reserve (4096);
        for (int i = 0; i < clear; ++i) suffix[(size_t) i] = (juce::uint8) i;

        int codeSize = minCode + 1, next = eoi + 1, prev = -1;
        juce::uint8 first = 0;
        size_t bitPos = 0;
        out.reserve ((size_t) count);

        while ((int) out.size() < count)
        {
            if ((bitPos + (size_t) codeSize) > bytes.size() * 8) break;
            int code = 0;
            for (int b = 0; b < codeSize; ++b, ++bitPos)
                code |= ((bytes[bitPos >> 3] >> (bitPos & 7)) & 1) << b;

            if (code == clear) { codeSize = minCode + 1; next = eoi + 1; prev = -1; continue; }
            if (code == eoi) break;

            int c = code;
            stack.clear();
            if (prev >= 0 && code >= next) { stack.push_back (first); c = prev; } // KwKwK case
            else if (code >= next) return false;
            while (c >= clear && c < 4096 && stack.size() < 4096)
            {
                stack.push_back (suffix[(size_t) c]);
                c = prefix[(size_t) c];
            }
            if (c < 0 || c >= clear) return false;
            stack.push_back ((juce::uint8) c);
            first = (juce::uint8) c;
            for (auto it = stack.rbegin(); it != stack.rend() && (int) out.size() < count; ++it) out.push_back (*it);

            if (prev >= 0 && next < 4096)
            {
                prefix[(size_t) next] = prev;
                suffix[(size_t) next] = first;
                ++next;
                if (next == (1 << codeSize) && codeSize < 12) ++codeSize;
            }
            prev = code;
        }
        while ((int) out.size() < count) out.push_back (0);
        return true;
    }

    const juce::uint8* p;
    const juce::uint8* end;
    int width = 0, height = 0, bgIndex = 0;
    std::vector<juce::uint32> globalPalette;
    std::vector<juce::uint32> canvas;
};
} // namespace gif
