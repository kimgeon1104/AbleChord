#pragma once
// Global "tracks": MIDI buses shared by every AbleChord instance in the host process.
//
//  - A plugin registered to track T (with a layer) publishes its generated notes to T.
//  - A plugin whose output is "Global, track T" outputs the merge of everything on T.
//  - Merging is per pitch: when several layers hold the same pitch at the same time the
//    highest layer wins (equal layers: the most recent note-on wins). Pitches that don't
//    overlap pass through untouched.
//  - Live may process plugins in any order and in parallel, so a consumer reads only what was
//    published in earlier audio callbacks ("rounds"): merged output is exactly one block late.
#include <juce_audio_basics/juce_audio_basics.h>
#include "EventList.h"
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <vector>

namespace ac
{
constexpr int kNumTracks = 128;
constexpr int kRecords = 32;     // per track ring of published blocks
constexpr int kMaxEvents = 256;  // per published block
constexpr int kMaxMembers = 64;  // plugins registered to one track
constexpr int kMaxLayer = 64;

struct BusEvent
{
    juce::uint16 pos = 0;
    juce::uint8 note = 0, vel = 0, ch = 1, on = 0;
};

struct Record
{
    juce::uint64 seq = 0, round = 0;
    int contributor = 0, layer = 0, count = 0;
    std::array<BusEvent, kMaxEvents> ev {};
};

struct Member { int id = 0, layer = 1; };

class TrackBus
{
public:
    juce::SpinLock lock;
    std::array<Record, kRecords> records {};
    juce::uint64 nextSeq = 1;
    std::array<Member, kMaxMembers> members {};
    int numMembers = 0;

    // Audio thread: append one block of note events from a contributor.
    void publish (juce::uint64 round, int id, int layer, const mp::EventList& ev)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        auto& r = records[(size_t) (nextSeq % kRecords)];
        r.seq = nextSeq++;
        r.round = round;
        r.contributor = id;
        r.layer = layer;
        r.count = 0;
        for (auto& e : ev.list())
        {
            if (! (e.isNoteOn() || e.isNoteOff()) || r.count >= kMaxEvents) continue;
            auto& x = r.ev[(size_t) r.count++];
            x.pos = (juce::uint16) juce::jlimit (0, 65535, e.pos);
            x.note = (juce::uint8) e.note();
            x.vel = (juce::uint8) (e.isNoteOn() ? e.velocity() : 0);
            x.ch = (juce::uint8) e.channel();
            x.on = e.isNoteOn() ? 1 : 0;
        }
    }

    void publish (juce::uint64 round, int id, int layer, const juce::MidiBuffer& midi)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        auto& r = records[(size_t) (nextSeq % kRecords)];
        r.seq = nextSeq++;
        r.round = round;
        r.contributor = id;
        r.layer = layer;
        r.count = 0;
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (! (msg.isNoteOn() || msg.isNoteOff()) || r.count >= kMaxEvents) continue;
            auto& e = r.ev[(size_t) r.count++];
            e.pos = (juce::uint16) juce::jlimit (0, 65535, m.samplePosition);
            e.note = (juce::uint8) msg.getNoteNumber();
            e.vel = (juce::uint8) (msg.isNoteOn() ? msg.getVelocity() : 0);
            e.ch = (juce::uint8) msg.getChannel();
            e.on = msg.isNoteOn() ? 1 : 0;
        }
    }

    void setMember (int id, int layer, bool present)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (int i = 0; i < numMembers; ++i)
            if (members[(size_t) i].id == id)
            {
                if (present) members[(size_t) i].layer = layer;
                else members[(size_t) i] = members[(size_t) --numMembers];
                return;
            }
        if (present && numMembers < kMaxMembers)
            members[(size_t) numMembers++] = { id, layer };
    }
};

// Process-wide registry. Function-local static: one per loaded plugin binary (= per host process).
class GlobalBus
{
public:
    static GlobalBus& get()
    {
        static GlobalBus bus;
        return bus;
    }

    TrackBus& track (int t) { return *tracks[(size_t) juce::jlimit (1, kNumTracks, t) - 1]; }
    int newId() { return ++lastId; }

    // One "round" = one host audio callback. Instances starting within half a block of the
    // round start share its number, whatever thread or order the host uses.
    juce::uint64 roundFor (double blockSeconds)
    {
        const auto now = juce::Time::getHighResolutionTicks();
        const auto half = (juce::int64) (juce::jmax (0.0005, blockSeconds * 0.5)
                                         * (double) juce::Time::getHighResolutionTicksPerSecond());
        const juce::SpinLock::ScopedLockType sl (roundLock);
        if (round == 0 || now - roundStart > half)
        {
            roundStart = now;
            ++round;
        }
        return round;
    }

    // --- names (message thread only)
    void setName (int id, const juce::String& name)
    {
        const juce::ScopedLock sl (nameLock);
        if (name.isEmpty()) names.erase (id);
        else names[id] = name;
    }
    juce::String nameOf (int id)
    {
        const juce::ScopedLock sl (nameLock);
        auto it = names.find (id);
        return it != names.end() ? it->second : "#" + juce::String (id);
    }

    // --- instances (message thread): lets one plugin's UI re-layer the others on a track
    void registerInstance (int id, std::function<void (int)> setLayer)
    {
        const juce::ScopedLock sl (nameLock);
        layerSetters[id] = std::move (setLayer);
    }
    void unregisterInstance (int id)
    {
        const juce::ScopedLock sl (nameLock);
        layerSetters.erase (id);
    }

    // Members of a track, highest layer first (ties: lower id first).
    std::vector<Member> membersOf (int t)
    {
        std::vector<Member> m;
        {
            auto& tb = track (t);
            const juce::SpinLock::ScopedLockType sl (tb.lock);
            m.assign (tb.members.begin(), tb.members.begin() + tb.numMembers);
        }
        std::sort (m.begin(), m.end(), [] (auto& a, auto& b) { return a.layer != b.layer ? a.layer > b.layer : a.id < b.id; });
        return m;
    }

    // Give the plugins of a track layers N..1 in the given order (first = top).
    void reorder (int t, const std::vector<int>& idsTopFirst)
    {
        const int n = (int) idsTopFirst.size();
        for (int i = 0; i < n; ++i)
        {
            const int id = idsTopFirst[(size_t) i];
            const int layer = juce::jlimit (1, kMaxLayer, n - i);
            track (t).setMember (id, layer, true); // show the new order right away
            std::function<void (int)> fn;
            {
                const juce::ScopedLock sl (nameLock);
                auto it = layerSetters.find (id);
                if (it != layerSetters.end()) fn = it->second;
            }
            if (fn) fn (layer); // the plugin's own Layer parameter (saved with its state)
        }
    }

    // Message thread: "name (L2), other (L1)" for a track, highest layer first.
    juce::String describe (int t)
    {
        std::vector<Member> m;
        {
            auto& tb = track (t);
            const juce::SpinLock::ScopedLockType sl (tb.lock);
            m.assign (tb.members.begin(), tb.members.begin() + tb.numMembers);
        }
        std::sort (m.begin(), m.end(), [] (auto& a, auto& b) { return a.layer > b.layer; });
        juce::StringArray parts;
        for (auto& x : m) parts.add (nameOf (x.id) + " (L" + juce::String (x.layer) + ")");
        return parts.isEmpty() ? juce::String ("no plugins registered") : parts.joinIntoString (", ");
    }

private:
    GlobalBus()
    {
        for (auto& t : tracks) t = std::make_unique<TrackBus>();
    }

    std::array<std::unique_ptr<TrackBus>, kNumTracks> tracks;
    std::atomic<int> lastId { 0 };
    juce::SpinLock roundLock;
    juce::int64 roundStart = 0;
    juce::uint64 round = 0;
    juce::CriticalSection nameLock;
    std::map<int, juce::String> names;
    std::map<int, std::function<void (int)>> layerSetters;
};

// Reads one track and merges it by layer. One per consuming plugin instance (audio thread).
class TrackConsumer
{
public:
    TrackConsumer()
    {
        for (auto& h : holders) h.reserve (kMaxMembers); // every member may hold every pitch
        scratch.reserve ((size_t) kRecords * kMaxEvents);
        touched.reserve (128);
        sounding.fill ({});
    }

    // Emit note-offs for everything currently sounding and forget all state.
    void flush (mp::EventList& out, int pos)
    {
        for (int p = 0; p < 128; ++p)
        {
            if (sounding[(size_t) p].ch > 0)
                out.addEvent (juce::MidiMessage::noteOff (sounding[(size_t) p].ch, p), pos);
            sounding[(size_t) p] = {};
            holders[(size_t) p].clear();
        }
        primed = false;
    }

    // Merge everything published to `tb` in rounds before `round` into `out`.
    void consume (TrackBus& tb, juce::uint64 round, int numSamples, mp::EventList& out)
    {
        scratch.clear();
        numMembers = 0;
        {
            const juce::SpinLock::ScopedLockType sl (tb.lock);
            for (int i = 0; i < tb.numMembers; ++i) members[(size_t) numMembers++] = tb.members[(size_t) i];

            if (! primed) { lastSeq = tb.nextSeq - 1; primed = true; } // skip history on (re)start
            juce::uint64 s = juce::jmax (lastSeq + 1, tb.nextSeq > (juce::uint64) kRecords ? tb.nextSeq - kRecords : (juce::uint64) 1);
            for (; s < tb.nextSeq; ++s)
            {
                const auto& r = tb.records[(size_t) (s % kRecords)];
                if (r.seq != s) continue;
                if (r.round >= round) break; // published this round: take it next block
                for (int i = 0; i < r.count && scratch.size() < scratch.capacity(); ++i)
                    scratch.push_back ({ r.ev[(size_t) i], r.contributor, r.layer, (int) scratch.size(), r.round });
                lastSeq = s;
            }
        }

        dropDeparted (out);

        // std::sort with an explicit tiebreak keeps publish order (std::stable_sort would allocate)
        // Older rounds first (a block that arrives late must not be interleaved with a newer one),
        // then by position, then in publish order.
        std::sort (scratch.begin(), scratch.end(), [] (auto& a, auto& b) {
            if (a.round != b.round) return a.round < b.round;
            return a.e.pos != b.e.pos ? a.e.pos < b.e.pos : a.order < b.order;
        });
        size_t i = 0;
        int lastOut = 0;
        while (i < scratch.size())
        {
            const int pos = scratch[i].e.pos;
            const auto rnd = scratch[i].round;
            touched.clear();
            for (; i < scratch.size() && scratch[i].e.pos == pos && scratch[i].round == rnd; ++i)
                apply (scratch[i]);
            // never go back in time: events of an older (late) block stay before newer ones
            const int at = juce::jmax (lastOut, juce::jlimit (0, numSamples - 1, pos));
            lastOut = at;
            for (int p : touched)
                resolve (p, at, out);
        }
    }

    // MidiBuffer convenience (tests).
    void consume (TrackBus& tb, juce::uint64 round, int numSamples, juce::MidiBuffer& out)
    {
        tmp.clear();
        consume (tb, round, numSamples, tmp);
        tmp.writeTo (out);
    }
    void flush (juce::MidiBuffer& out, int pos)
    {
        tmp.clear();
        flush (tmp, pos);
        tmp.writeTo (out);
    }

    // Test hooks
    int soundingVel (int pitch) const { return sounding[(size_t) pitch].ch > 0 ? sounding[(size_t) pitch].vel : 0; }

private:
    struct Item { BusEvent e; int id; int layer; int order; juce::uint64 round; };
    struct Holder { int id; int layer; juce::uint8 vel, ch; juce::uint64 order; bool fresh; };
    struct Sound { int id = 0; juce::uint8 vel = 0, ch = 0; };

    bool isMember (int id, int& layer) const
    {
        for (int i = 0; i < numMembers; ++i)
            if (members[(size_t) i].id == id) { layer = members[(size_t) i].layer; return true; }
        return false;
    }

    void apply (const Item& it)
    {
        int layer = it.layer;
        if (! isMember (it.id, layer)) return; // unregistered since publishing
        auto& hs = holders[it.e.note];
        for (size_t k = 0; k < hs.size(); ++k)
            if (hs[k].id == it.id) { hs.erase (hs.begin() + (long) k); break; }
        if (it.e.on && hs.size() < hs.capacity())
            hs.push_back ({ it.id, layer, it.e.vel, it.e.ch, ++order, true });
        touch (it.e.note);
    }

    void touch (int p)
    {
        if (std::find (touched.begin(), touched.end(), p) == touched.end()) touched.push_back (p);
    }

    // Decide what pitch p should sound like now, and emit the difference.
    void resolve (int p, int pos, mp::EventList& out)
    {
        auto& hs = holders[(size_t) p];
        const Holder* top = nullptr;
        for (auto& h : hs)
            if (top == nullptr || h.layer > top->layer || (h.layer == top->layer && h.order > top->order)) top = &h;

        auto& s = sounding[(size_t) p];
        if (top == nullptr)
        {
            if (s.ch > 0) out.addEvent (juce::MidiMessage::noteOff (s.ch, p), pos);
            s = {};
        }
        else if (top->fresh || s.ch == 0 || s.id != top->id || s.vel != top->vel || s.ch != top->ch)
        {
            if (s.ch > 0) out.addEvent (juce::MidiMessage::noteOff (s.ch, p), pos);
            out.addEvent (juce::MidiMessage::noteOn (top->ch, p, (juce::uint8) juce::jmax (1, (int) top->vel)), pos);
            s = { top->id, top->vel, top->ch };
        }
        for (auto& h : hs) h.fresh = false;
    }

    // Plugins that left the track (removed, re-routed) lose their held notes.
    void dropDeparted (mp::EventList& out)
    {
        for (int p = 0; p < 128; ++p)
        {
            auto& hs = holders[(size_t) p];
            bool changed = false;
            for (size_t k = 0; k < hs.size();)
            {
                int layer = 0;
                if (! isMember (hs[k].id, layer)) { hs.erase (hs.begin() + (long) k); changed = true; }
                else { hs[k].layer = layer; ++k; }
            }
            if (changed || (hs.empty() && sounding[(size_t) p].ch > 0)) resolve (p, 0, out);
        }
    }

    std::array<std::vector<Holder>, 128> holders;
    std::array<Sound, 128> sounding;
    std::array<Member, kMaxMembers> members {};
    int numMembers = 0;
    std::vector<Item> scratch;
    std::vector<int> touched;
    juce::uint64 lastSeq = 0, order = 0;
    mp::EventList tmp { 4096 };
    bool primed = false;
};
} // namespace ac
