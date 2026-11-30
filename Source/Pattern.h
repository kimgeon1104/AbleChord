#pragma once
// Multi mode: a pattern of layers. Each layer has its own key map (velocity per note) and a row
// of blocks on a step timeline (1 step = the plugin's clock interval). While a pattern voice
// plays, every layer whose block covers the current step sounds its keys; a block's first step
// (re)triggers its notes. On the same pitch at the same time the higher layer wins.
//
//  Hold          : plays while a key is held, stops when released (poly input: one voice per key).
//  Trigger Mono  : a press (re)starts the single voice, which plays to the end even if released.
//  Trigger Poly  : every press starts its own voice; voices overlap (most recent wins ties).
//  Loop          : at the end, a voice whose key is still held starts over.
//
// Start sync (Settings::patSync, needs Tempo Sync with the transport playing; otherwise on press):
//  0 on press | 1 next grid step: the pattern waits for the next step boundary of Live's grid |
//  2 locked to the song: the pattern position follows the song position (pressing mid-bar enters
//    the pattern at that step), so every voice stays in phase with Live.
//
// The main trigger Mode applies on top (the play modes above are used with Mode = Hold):
//  Always               : one voice loops forever without input (Relative: shifted by the last input).
//  Release + Latch      : a press (re)starts the pattern; it keeps looping after release until the next press.
//  Fire on Release      : releasing all keys plays the pattern once.
//  Fire on Release+Latch: releasing starts it looping; the next press stops it.
//
// Animation layers (e.g. imported GIFs) have a full key->velocity frame per step instead of
// one key map + blocks; a note is (re)triggered when its velocity differs from the previous step.
#include "PulseEngine.h"
#include <map>
#include <memory>

namespace pt
{
constexpr int kMaxLayers = 16;
constexpr int kMaxSteps = 256;
constexpr int kMaxVoices = 16;

enum class PlayMode { Hold = 0, TriggerMono = 1, TriggerPoly = 2 };

struct Layer
{
    juce::String name;
    std::array<juce::uint8, 128> keyVel {};       // 0 = key not used
    std::array<juce::uint16, kMaxSteps> cells {}; // 0 = empty, else block id (a run of one id = one block)
    juce::uint16 nextId = 1;

    // Animation layer: one key->velocity frame per step (allocated only for these layers).
    bool anim = false;
    std::vector<std::array<juce::uint8, 128>> frames;
    void makeAnim()
    {
        anim = true;
        frames.assign ((size_t) kMaxSteps, std::array<juce::uint8, 128> {});
    }

    juce::uint16 newId()
    {
        if (nextId == 0) nextId = 1;
        return nextId++;
    }

    // [start, end] of the block covering `step`, or {-1, -1}.
    std::pair<int, int> blockAt (int step) const
    {
        if (step < 0 || step >= kMaxSteps || cells[(size_t) step] == 0) return { -1, -1 };
        const auto id = cells[(size_t) step];
        int a = step, b = step;
        while (a > 0 && cells[(size_t) a - 1] == id) --a;
        while (b < kMaxSteps - 1 && cells[(size_t) b + 1] == id) ++b;
        return { a, b };
    }

    void fill (int from, int to, juce::uint16 id)
    {
        if (from > to) std::swap (from, to);
        for (int i = juce::jmax (0, from); i <= juce::jmin (kMaxSteps - 1, to); ++i) cells[(size_t) i] = id;
    }

    void removeBlock (int step)
    {
        const auto [a, b] = blockAt (step);
        if (a >= 0) fill (a, b, 0);
    }

    bool operator== (const Layer& o) const
    {
        return name == o.name && keyVel == o.keyVel && cells == o.cells && anim == o.anim && frames == o.frames;
    }
};

struct Pattern
{
    int length = 16;
    PlayMode mode = PlayMode::Hold;
    bool loop = false;
    std::vector<Layer> layers; // [0] = top (highest priority)

    bool operator== (const Pattern& o) const
    {
        return length == o.length && mode == o.mode && loop == o.loop && layers == o.layers;
    }
    bool operator!= (const Pattern& o) const { return ! (*this == o); }

    std::unique_ptr<juce::XmlElement> toXml() const
    {
        auto e = std::make_unique<juce::XmlElement> ("Pattern");
        e->setAttribute ("length", length);
        e->setAttribute ("mode", (int) mode);
        e->setAttribute ("loop", loop);
        for (auto& l : layers)
        {
            auto* x = e->createNewChildElement ("Layer");
            x->setAttribute ("name", l.name);
            juce::StringArray keys, blocks;
            for (int n = 0; n < 128; ++n)
                if (l.keyVel[(size_t) n] > 0) keys.add (juce::String (n) + ":" + juce::String (l.keyVel[(size_t) n]));
            for (int s = 0; s < kMaxSteps;)
            {
                if (l.cells[(size_t) s] == 0) { ++s; continue; }
                const auto [a, b] = l.blockAt (s);
                blocks.add (juce::String (a) + ":" + juce::String (b - a + 1));
                s = b + 1;
            }
            x->setAttribute ("keys", keys.joinIntoString (","));
            x->setAttribute ("blocks", blocks.joinIntoString (","));
            if (l.anim)
            {
                juce::StringArray steps;
                for (int st = 0; st < (int) l.frames.size(); ++st)
                {
                    juce::StringArray pairs;
                    for (int n = 0; n < 128; ++n)
                        if (const int v = l.frames[(size_t) st][(size_t) n]; v > 0) pairs.add (juce::String (n) + "." + juce::String (v));
                    if (! pairs.isEmpty()) steps.add (juce::String (st) + ":" + pairs.joinIntoString (" "));
                }
                x->setAttribute ("anim", true);
                x->setAttribute ("frames", steps.joinIntoString (";"));
            }
        }
        return e;
    }

    void fromXml (const juce::XmlElement* e)
    {
        *this = {};
        if (e == nullptr) return;
        length = juce::jlimit (1, kMaxSteps, e->getIntAttribute ("length", 16));
        mode = (PlayMode) juce::jlimit (0, 2, e->getIntAttribute ("mode"));
        loop = e->getBoolAttribute ("loop");
        for (auto* x : e->getChildWithTagNameIterator ("Layer"))
        {
            if ((int) layers.size() >= kMaxLayers) break;
            Layer l;
            l.name = x->getStringAttribute ("name");
            for (auto& part : juce::StringArray::fromTokens (x->getStringAttribute ("keys"), ",", ""))
            {
                const int n = part.upToFirstOccurrenceOf (":", false, false).getIntValue();
                if (n >= 0 && n < 128)
                    l.keyVel[(size_t) n] = (juce::uint8) juce::jlimit (0, 127, part.fromFirstOccurrenceOf (":", false, false).getIntValue());
            }
            for (auto& part : juce::StringArray::fromTokens (x->getStringAttribute ("blocks"), ",", ""))
            {
                const int a = part.upToFirstOccurrenceOf (":", false, false).getIntValue();
                const int len = part.fromFirstOccurrenceOf (":", false, false).getIntValue();
                if (len > 0) l.fill (a, a + len - 1, l.newId());
            }
            if (x->getBoolAttribute ("anim"))
            {
                l.makeAnim();
                for (auto& st : juce::StringArray::fromTokens (x->getStringAttribute ("frames"), ";", ""))
                {
                    const int step = st.upToFirstOccurrenceOf (":", false, false).getIntValue();
                    if (step < 0 || step >= kMaxSteps) continue;
                    for (auto& pr : juce::StringArray::fromTokens (st.fromFirstOccurrenceOf (":", false, false), " ", ""))
                    {
                        const int n = pr.upToFirstOccurrenceOf (".", false, false).getIntValue();
                        const int v = pr.fromFirstOccurrenceOf (".", false, false).getIntValue();
                        if (n >= 0 && n < 128) l.frames[(size_t) step][(size_t) n] = (juce::uint8) juce::jlimit (0, 127, v);
                    }
                }
            }
            layers.push_back (l);
        }
    }

    // A one-layer pattern that plays the given keys for the whole length (= plain Hold behaviour).
    static Pattern fromKeys (const std::array<juce::uint8, 128>& keyVel)
    {
        Pattern p;
        Layer l;
        l.name = "Layer 1";
        l.keyVel = keyVel;
        l.fill (0, p.length - 1, l.newId());
        p.layers.push_back (l);
        return p;
    }
};

// --- range editing (message thread). Ranges are inclusive steps [a, b]. -------------------

inline void clearRange (Layer& l, int a, int b)
{
    if (a > b) std::swap (a, b);
    if (l.anim)
        for (int i = juce::jmax (0, a); i <= juce::jmin (kMaxSteps - 1, b); ++i) l.frames[(size_t) i].fill (0);
    else
        l.fill (a, b, 0);
}

// Blocks: one block over the range. Animation: hold the range's first frame.
inline void fillRange (Layer& l, int a, int b)
{
    if (a > b) std::swap (a, b);
    if (l.anim)
    {
        if (a < 0 || a >= kMaxSteps) return;
        const auto f = l.frames[(size_t) a];
        for (int i = a + 1; i <= juce::jmin (kMaxSteps - 1, b); ++i) l.frames[(size_t) i] = f;
    }
    else
        l.fill (a, b, l.newId());
}

// Insert n empty steps at `at`, pushing later steps right (steps pushed past the end are lost).
inline void insertSteps (Layer& l, int at, int n)
{
    at = juce::jlimit (0, kMaxSteps, at);
    n = juce::jlimit (0, kMaxSteps - at, n);
    for (int i = kMaxSteps - 1; i >= at + n; --i) l.cells[(size_t) i] = l.cells[(size_t) (i - n)];
    for (int i = at; i < at + n; ++i) l.cells[(size_t) i] = 0;
    if (l.anim)
    {
        for (int i = kMaxSteps - 1; i >= at + n; --i) l.frames[(size_t) i] = l.frames[(size_t) (i - n)];
        for (int i = at; i < at + n; ++i) l.frames[(size_t) i].fill (0);
    }
}

// Remove steps [a, b], pulling later steps left.
inline void deleteSteps (Layer& l, int a, int b)
{
    if (a > b) std::swap (a, b);
    a = juce::jlimit (0, kMaxSteps - 1, a);
    b = juce::jlimit (0, kMaxSteps - 1, b);
    const int n = b - a + 1;
    for (int i = a; i < kMaxSteps; ++i) l.cells[(size_t) i] = i + n < kMaxSteps ? l.cells[(size_t) (i + n)] : 0;
    if (l.anim)
        for (int i = a; i < kMaxSteps; ++i)
        {
            if (i + n < kMaxSteps) l.frames[(size_t) i] = l.frames[(size_t) (i + n)];
            else l.frames[(size_t) i].fill (0);
        }
}

// Copied steps of one or more layers; block ids are only meaningful within the clip.
struct ClipRow
{
    bool anim = false;
    std::vector<juce::uint16> cells;
    std::vector<std::array<juce::uint8, 128>> frames;
    int length() const { return anim ? (int) frames.size() : (int) cells.size(); }
};

struct Clip
{
    std::vector<ClipRow> rows; // one per copied layer
    int length() const { return rows.empty() ? 0 : rows[0].length(); }
};

inline std::vector<juce::uint16> copyCells (const Layer& l, int a, int b)
{
    if (a > b) std::swap (a, b);
    std::vector<juce::uint16> v;
    for (int i = juce::jmax (0, a); i <= juce::jmin (kMaxSteps - 1, b); ++i) v.push_back (l.cells[(size_t) i]);
    return v;
}

// Paste cells at `at`, overwriting; each pasted block gets a fresh id so it stays a separate block.
inline void pasteCells (Layer& l, int at, const std::vector<juce::uint16>& cells)
{
    std::map<juce::uint16, juce::uint16> remap;
    for (int i = 0; i < (int) cells.size(); ++i)
    {
        const int s = at + i;
        if (s < 0 || s >= kMaxSteps) continue;
        const auto src = cells[(size_t) i];
        if (src == 0) { l.cells[(size_t) s] = 0; continue; }
        auto it = remap.find (src);
        if (it == remap.end()) it = remap.emplace (src, l.newId()).first;
        l.cells[(size_t) s] = it->second;
    }
}

inline ClipRow copyRow (const Layer& l, int a, int b)
{
    if (a > b) std::swap (a, b);
    ClipRow r;
    r.anim = l.anim;
    if (l.anim)
        for (int i = juce::jmax (0, a); i <= juce::jmin (kMaxSteps - 1, b); ++i) r.frames.push_back (l.frames[(size_t) i]);
    else
        r.cells = copyCells (l, a, b);
    return r;
}

// Rows only paste into layers of the same kind (blocks / animation).
inline void pasteRow (Layer& l, int at, const ClipRow& r)
{
    if (r.anim != l.anim) return;
    if (! l.anim) { pasteCells (l, at, r.cells); return; }
    for (int i = 0; i < (int) r.frames.size(); ++i)
        if (at + i >= 0 && at + i < kMaxSteps) l.frames[(size_t) (at + i)] = r.frames[(size_t) i];
}

// Read-only form for the audio thread.
struct Compiled
{
    struct L
    {
        std::array<juce::uint8, 128> keys {}; // selected key numbers
        std::array<juce::uint8, 128> vels {};
        int numKeys = 0;
        std::array<juce::uint8, kMaxSteps> on {}, start {};
        bool anim = false;
        std::vector<juce::uint8> frames; // anim: length * 128 velocities
    };

    int length = 16;
    PlayMode mode = PlayMode::Hold;
    bool loop = false;
    int numLayers = 0;
    std::array<L, kMaxLayers> layers {};

    static std::shared_ptr<const Compiled> from (const Pattern& p)
    {
        auto c = std::make_shared<Compiled>();
        c->length = juce::jlimit (1, kMaxSteps, p.length);
        c->mode = p.mode;
        c->loop = p.loop;
        c->numLayers = juce::jmin (kMaxLayers, (int) p.layers.size());
        for (int i = 0; i < c->numLayers; ++i)
        {
            const auto& src = p.layers[(size_t) i];
            auto& dst = c->layers[(size_t) i];
            for (int n = 0; n < 128; ++n)
                if (src.keyVel[(size_t) n] > 0)
                {
                    dst.keys[(size_t) dst.numKeys] = (juce::uint8) n;
                    dst.vels[(size_t) dst.numKeys] = src.keyVel[(size_t) n];
                    ++dst.numKeys;
                }
            if (src.anim && (int) src.frames.size() >= c->length)
            {
                dst.anim = true;
                dst.frames.assign ((size_t) c->length * 128, 0);
                for (int s = 0; s < c->length; ++s)
                {
                    bool any = false;
                    for (int n = 0; n < 128; ++n)
                    {
                        const auto v = src.frames[(size_t) s][(size_t) n];
                        dst.frames[(size_t) (s * 128 + n)] = v;
                        any |= v > 0;
                    }
                    dst.on[(size_t) s] = any;
                }
                continue;
            }
            for (int s = 0; s < c->length; ++s)
            {
                const auto id = src.cells[(size_t) s];
                dst.on[(size_t) s] = id != 0;
                dst.start[(size_t) s] = id != 0 && (s == 0 || src.cells[(size_t) s - 1] != id);
            }
        }
        return c;
    }
};

// Audio-thread player. No allocation after prepare().
class PatternPlayer
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate > 0 ? sampleRate : 44100.0;
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v = {};
        heldCount = 0;
        heldNotes.fill (false);
        sounding.fill ({});
        order = 0;
    }

    // Note-offs for everything sounding, then stop all voices.
    void flushInto (mp::EventList& out, int pos)
    {
        for (int p = 0; p < 128; ++p)
            if (sounding[(size_t) p].ch > 0) out.addEvent (juce::MidiMessage::noteOff (sounding[(size_t) p].ch, p), pos);
        reset();
    }

    bool isRunning() const
    {
        for (auto& v : voices) if (v.active) return true;
        return false;
    }
    int lastInputNote() const { return lastNote; }

    // Step of the most recently started voice that is still playing, or -1.
    int currentStep() const
    {
        const Voice* best = nullptr;
        for (auto& v : voices)
            if (v.active && (best == nullptr || v.order > best->order)) best = &v;
        return best != nullptr ? best->step : -1;
    }

    void process (const juce::MidiBuffer& in, mp::EventList& out, int numSamples, const mp::Settings& s,
                  double stepSamples, const Compiled* c, const mp::HostTime& t = {})
    {
        stepLen = juce::jmax (1.0, stepSamples);
        curC = c;
        curSample = 0;
        patSync = s.patSync;
        shortTap = s.shortTap;
        gridOk = s.sync && t.playing && t.hasPpq;
        q = mp::divisionQuarters (s.division);
        blockPpq = t.ppq;
        ppqPerSample = t.bpm / 60.0 / juce::jmax (1.0, sr);
        sync (s, c);
        if (patSync == 2 && gridOk && c != nullptr) relock (c);
        auto it = in.cbegin();
        const auto end = in.cend();

        for (int i = 0; i < numSamples; ++i)
        {
            curSample = i;
            while (it != end && (*it).samplePosition <= i)
            {
                const auto msg = (*it).getMessage();
                if (s.thru) out.addEvent (msg, i);
                handleInput (msg, c);
                ++it;
            }
            advance (c);
            if (dirty) resolve (i, out, s, c);
            for (auto& v : voices) if (v.active) v.pos += 1.0;
        }
        for (; it != end; ++it)
        {
            const auto msg = (*it).getMessage();
            if (s.thru) out.addEvent (msg, numSamples - 1);
            handleInput (msg, c);
        }
        if (dirty) resolve (numSamples - 1, out, s, c);
        samplesSinceOn += numSamples;
    }

    // MidiBuffer convenience (tests).
    void process (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples, const mp::Settings& s,
                  double stepSamples, const Compiled* c, const mp::HostTime& t = {})
    {
        scratch.clear();
        process (in, scratch, numSamples, s, stepSamples, c, t);
        scratch.writeTo (out);
    }

    // Feed an input event without producing output yet (used to hand held keys over when
    // switching to Multi); the next process() call plays the result.
    void inject (const juce::MidiMessage& m, const mp::Settings& s, const Compiled* c)
    {
        curC = c;
        curSample = 0;
        sync (s, c);
        handleInput (m, c);
    }

private:
    // Apply the trigger settings (and keep an Always voice running).
    void sync (const mp::Settings& s, const Compiled* c)
    {
        polyInput = s.polyInput;
        if (s.mode != trig || s.fireOnRelease != fireOnRelease || s.latch != latch)
        {
            // trigger mode changed: drop voices that no longer belong (held keys restart on next press)
            trig = s.mode;
            fireOnRelease = s.fireOnRelease;
            latch = s.latch;
            stopAll();
            replayInput (c); // keys already down (or a tap just before) start the new rule at once
        }
        if (trig == mp::Mode::Always && c != nullptr && c->numLayers > 0)
        {
            bool any = false;
            for (auto& v : voices) any |= v.active;
            if (! any) { start (voices[0], lastNote, lastVel); voices[0].latched = true; }
        }
    }

    struct Voice
    {
        bool active = false, fresh = false, latched = false; // latched: keeps looping without a held key
        bool stopAfterFirst = false; // short tap: released before it sounded, stop after its first step
        double pos = 0.0;
        int step = -1, note = 60, vel = 100, trigNote = -1;
        juce::uint64 order = 0;
    };
    struct Sound { juce::uint8 ch = 0, vel = 0; };

    PlayMode mode (const Compiled* c) const { return c != nullptr ? c->mode : PlayMode::Hold; }

    Voice& freeSlot()
    {
        for (auto& v : voices) if (! v.active) return v;
        Voice* oldest = &voices[0]; // all busy: steal the oldest
        for (auto& v : voices) if (v.order < oldest->order) oldest = &v;
        return *oldest;
    }

    void start (Voice& v, int note, int vel)
    {
        v.active = true;
        v.fresh = true;
        v.pos = 0.0;
        v.step = 0;
        v.note = note;
        v.vel = vel;
        v.trigNote = note;
        v.order = ++order;
        v.latched = false;
        v.stopAfterFirst = false;
        dirty = true;

        if (! gridOk || patSync == 0 || curC == nullptr) return;
        const double songStep = (blockPpq + curSample * ppqPerSample) / q; // song position in steps
        if (patSync == 1)
        {
            const double frac = songStep - std::floor (songStep);
            if (frac > 1.0e-6 && frac < 1.0 - 1.0e-6)
            {
                v.pos = -(1.0 - frac) * stepLen; // wait for the next grid step
                v.step = -1;
                v.fresh = false;
            }
        }
        else // patSync == 2: enter the pattern where the song is
        {
            const double inPat = std::fmod (songStep, (double) curC->length);
            v.pos = inPat * stepLen;
            v.step = (int) std::floor (inPat + 1.0e-9);
        }
    }

    // Song lock: pull every voice back onto the song position (tempo changes, loops, jumps).
    void relock (const Compiled* c)
    {
        const double L = c->length * stepLen;
        const double expected = std::fmod (blockPpq / q, (double) c->length) * stepLen;
        for (auto& v : voices)
        {
            if (! v.active || v.pos < 0.0) continue;
            double d = expected - v.pos;
            if (d > L * 0.5) d -= L;
            if (d < -L * 0.5) d += L;
            if (std::abs (d) <= 1.0) continue;
            v.pos += d;
            if (v.pos < 0.0) v.pos += L;
        }
    }

    void stopAll()
    {
        for (auto& v : voices)
            if (v.active) { v.active = false; dirty = true; }
    }

    // Re-apply the held keys under the current rule; a tap that ended within 100 ms counts too.
    void replayInput (const Compiled* c)
    {
        if (c == nullptr || c->numLayers == 0) return;
        bool any = false;
        for (int n = 0; n < 128; ++n)
            if (heldNotes[(size_t) n])
            {
                any = true;
                handleInput (juce::MidiMessage::noteOn (1, n, (juce::uint8) juce::jmax (1, lastVel)), c);
            }
        if (! any && samplesSinceOn < sr * 0.1)
        {
            handleInput (juce::MidiMessage::noteOn (1, lastNote, (juce::uint8) juce::jmax (1, lastVel)), c);
            handleInput (juce::MidiMessage::noteOff (1, lastNote), c);
        }
    }

    bool releaseMode() const { return trig == mp::Mode::Release && (fireOnRelease || latch); }

    void handleInput (const juce::MidiMessage& m, const Compiled* c)
    {
        if (m.isNoteOn())
        {
            const int n = m.getNoteNumber();
            if (! heldNotes[(size_t) n]) { heldNotes[(size_t) n] = true; ++heldCount; }
            lastNote = n;
            lastVel = m.getVelocity();
            samplesSinceOn = 0.0;
            if (c == nullptr || c->numLayers == 0) return;

            if (trig == mp::Mode::Always) // keeps running; Relative follows the latest key
            {
                for (auto& v : voices) if (v.active) { v.note = n; v.vel = lastVel; dirty = true; }
                return;
            }
            if (releaseMode())
            {
                if (! fireOnRelease) { stopAll(); start (voices[0], n, lastVel); voices[0].latched = true; } // latch: restart
                else if (latch) stopAll(); // fire-on-release + latch: the next press stops the run
                return;                    // fire-on-release alone: nothing happens on press
            }

            switch (mode (c))
            {
                case PlayMode::Hold:
                {
                    if (polyInput) // every held key plays its own voice
                    {
                        bool has = false;
                        for (auto& v : voices) has |= v.active && v.trigNote == n;
                        if (! has) start (freeSlot(), n, lastVel);
                        break;
                    }
                    bool any = false;
                    for (auto& v : voices) any |= v.active;
                    if (! any) start (voices[0], n, lastVel);
                    else for (auto& v : voices) if (v.active) { v.note = n; v.vel = lastVel; dirty = true; } // follow the latest key
                    break;
                }
                case PlayMode::TriggerMono:
                    for (int k = 1; k < kMaxVoices; ++k) voices[(size_t) k].active = false;
                    start (voices[0], n, lastVel);
                    break;
                case PlayMode::TriggerPoly:
                    start (freeSlot(), n, lastVel);
                    break;
            }
        }
        else if (m.isNoteOff() || m.isAllNotesOff() || m.isAllSoundOff())
        {
            if (m.isNoteOff())
            {
                const int n = m.getNoteNumber();
                if (heldNotes[(size_t) n]) { heldNotes[(size_t) n] = false; --heldCount; }
            }
            else
            {
                heldNotes.fill (false);
                heldCount = 0;
            }
            if (trig == mp::Mode::Always) return;
            if (releaseMode())
            {
                if (fireOnRelease && heldCount == 0 && c != nullptr && c->numLayers > 0)
                {
                    stopAll();
                    start (voices[0], lastNote, lastVel);
                    voices[0].latched = latch; // without latch: a one-shot
                }
                return;
            }
            if (mode (c) == PlayMode::Hold)
                for (auto& v : voices)
                    if (v.active && (heldCount == 0 || (polyInput && ! heldNotes[(size_t) v.trigNote])))
                    {
                        if (shortTap && (v.step < 0 || v.fresh)) { v.stopAfterFirst = true; continue; } // let it sound once
                        v.active = false; // poly input: only the released key's voice stops
                        dirty = true;
                    }
        }
    }

    bool stillHeld (const Voice& v, const Compiled* c) const
    {
        if (v.latched) return true;
        const bool perKey = mode (c) == PlayMode::TriggerPoly || (mode (c) == PlayMode::Hold && polyInput);
        return perKey ? heldNotes[(size_t) v.trigNote] : heldCount > 0;
    }

    void advance (const Compiled* c)
    {
        if (c == nullptr) return;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const int step = (int) std::floor (v.pos / stepLen + 1.0e-6); // tolerate rounding at step edges
            if (step == v.step) continue;
            dirty = true;
            if (step >= c->length)
            {
                if ((c->loop || v.latched) && stillHeld (v, c)) // Always / latched runs always loop
                {
                    v.pos -= c->length * stepLen;
                    v.step = 0;
                    v.fresh = true;
                }
                else
                    v.active = false;
            }
            else if (v.stopAfterFirst && v.step >= 0)
                v.active = false; // short tap: one step played
            else
            {
                v.step = step;
                v.fresh = true;
            }
        }
    }

    // Work out what every pitch should sound like now and emit the difference.
    void resolve (int pos, mp::EventList& out, const mp::Settings& s, const Compiled* c)
    {
        dirty = false;
        std::array<int, 128> rank, vel;
        std::array<juce::uint64, 128> ord {};
        std::array<bool, 128> fresh {};
        rank.fill (-1);
        vel.fill (0);

        if (c != nullptr)
            for (auto& v : voices)
            {
                if (! v.active || v.step < 0 || v.step >= c->length) continue;
                const float scale = 1.0f - s.velWeight + s.velWeight * (v.vel / 127.0f);
                for (int li = 0; li < c->numLayers; ++li)
                {
                    const auto& L = c->layers[(size_t) li];
                    if (! L.on[(size_t) v.step]) continue;
                    const int r = c->numLayers - li; // top layer = highest rank
                    if (L.anim)
                    {
                        const auto* cur = L.frames.data() + v.step * 128;
                        const auto* prev = v.step > 0 ? cur - 128 : nullptr;
                        for (int key = 0; key < 128; ++key)
                        {
                            const int kv = cur[key];
                            if (kv == 0) continue;
                            const int note = s.pitchMode == mp::PitchMode::Relative ? v.note + (key - mp::kRootNote) : key;
                            if (note < 0 || note > 127) continue;
                            if (r > rank[(size_t) note] || (r == rank[(size_t) note] && v.order > ord[(size_t) note]))
                            {
                                rank[(size_t) note] = r;
                                ord[(size_t) note] = v.order;
                                vel[(size_t) note] = juce::jlimit (1, 127, (int) std::lround (kv * scale));
                                fresh[(size_t) note] = v.fresh && (prev == nullptr || prev[key] != kv);
                            }
                        }
                        continue;
                    }
                    const bool fr = v.fresh && L.start[(size_t) v.step];
                    for (int k = 0; k < L.numKeys; ++k)
                    {
                        const int key = L.keys[(size_t) k];
                        const int note = s.pitchMode == mp::PitchMode::Relative ? v.note + (key - mp::kRootNote) : key;
                        if (note < 0 || note > 127) continue;
                        if (r > rank[(size_t) note] || (r == rank[(size_t) note] && v.order > ord[(size_t) note]))
                        {
                            rank[(size_t) note] = r;
                            ord[(size_t) note] = v.order;
                            vel[(size_t) note] = juce::jlimit (1, 127, (int) std::lround (L.vels[(size_t) k] * scale));
                            fresh[(size_t) note] = fr;
                        }
                    }
                }
            }
        for (auto& v : voices) v.fresh = false;

        const auto ch = (juce::uint8) juce::jlimit (1, 16, s.channel);
        for (int p = 0; p < 128; ++p)
        {
            auto& snd = sounding[(size_t) p];
            if (rank[(size_t) p] < 0)
            {
                if (snd.ch > 0) out.addEvent (juce::MidiMessage::noteOff (snd.ch, p), pos);
                snd = {};
                continue;
            }
            const auto v = (juce::uint8) vel[(size_t) p];
            const bool same = snd.ch == ch && snd.vel == v;
            if (same && (! fresh[(size_t) p] || s.ledHold)) continue; // unchanged (LED hold skips retriggers)
            if (snd.ch > 0) out.addEvent (juce::MidiMessage::noteOff (snd.ch, p), pos);
            out.addEvent (juce::MidiMessage::noteOn (ch, p, v), pos);
            snd = { ch, v };
        }
    }

    double sr = 44100.0, stepLen = 1.0;
    std::array<Voice, kMaxVoices> voices {};
    std::array<bool, 128> heldNotes {};
    std::array<Sound, 128> sounding {};
    int heldCount = 0, lastNote = mp::kRootNote, lastVel = 100;
    juce::uint64 order = 0;
    bool dirty = false;
    bool polyInput = true;
    // start sync / short tap state for the current block
    const Compiled* curC = nullptr;
    int curSample = 0, patSync = 0;
    bool shortTap = false, gridOk = false;
    double q = 0.25, blockPpq = 0.0, ppqPerSample = 0.0;
    mp::EventList scratch { 4096 };
    mp::Mode trig = mp::Mode::Hold;
    double samplesSinceOn = 1e12;
    bool fireOnRelease = false, latch = true;
};
} // namespace pt
