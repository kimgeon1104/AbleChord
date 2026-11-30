#pragma once
// Time-ordered MIDI event list with preallocated storage.
//
// juce::MidiBuffer::addEvent scans the buffer from the start on every insert, so building a block
// with N events costs O(N^2). Engines write here instead (O(1) appends, events stay sorted by
// sample position, equal positions keep their insertion order), and the processor copies the
// result into the host's MidiBuffer once at the end of the block in linear time.
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <vector>

namespace mp
{
class EventList
{
public:
    struct Ev
    {
        int pos = 0;
        juce::uint8 size = 0;
        juce::uint8 b[3] {};
        juce::MidiMessage message() const { return juce::MidiMessage (b, size, 0.0); }
        bool isNoteOn() const { return size == 3 && (b[0] & 0xf0) == 0x90 && b[2] > 0; }
        bool isNoteOff() const { return size == 3 && ((b[0] & 0xf0) == 0x80 || ((b[0] & 0xf0) == 0x90 && b[2] == 0)); }
        int note() const { return b[1]; }
        int velocity() const { return b[2]; }
        int channel() const { return (b[0] & 0x0f) + 1; }
    };

    explicit EventList (int capacity = 8192) { events.reserve ((size_t) capacity); extra.ensureSize (1024); }

    void clear() { events.clear(); extra.clear(); }
    bool isEmpty() const { return events.empty() && extra.isEmpty(); }
    int size() const { return (int) events.size() + extra.getNumEvents(); }
    const std::vector<Ev>& list() const { return events; }
    int droppedEvents() const { return dropped; }

    void addEvent (const juce::MidiMessage& m, int pos) { add (m.getRawData(), m.getRawDataSize(), pos); }

    void add (const juce::uint8* data, int n, int pos)
    {
        if (n <= 0) return;
        if (n > 3) { extra.addEvent (data, n, pos); return; } // SysEx etc. (only via MIDI Thru): rare, slow path is fine
        if (events.size() >= events.capacity()) { ++dropped; return; } // never grow on the audio thread
        Ev e;
        e.pos = pos;
        e.size = (juce::uint8) n;
        std::memcpy (e.b, data, (size_t) n);
        if (events.empty() || events.back().pos <= pos)
            events.push_back (e);
        else // out-of-order append (rare): insert after every event at the same or an earlier time
            events.insert (std::upper_bound (events.begin(), events.end(), pos, [] (int p, const Ev& x) { return p < x.pos; }), e);
    }

    void addEvents (const EventList& o)
    {
        for (auto& e : o.events) add (e.b, e.size, e.pos);
        for (const auto m : o.extra) extra.addEvent (m.data, m.numBytes, m.samplePosition);
    }

    // Copy into a MidiBuffer. An empty destination is filled by appending raw records (linear);
    // otherwise, or if the raw format check fails, it falls back to MidiBuffer::addEvent.
    void writeTo (juce::MidiBuffer& dst) const
    {
        if (dst.isEmpty() && rawFormatOk())
        {
            auto& d = dst.data;
            d.ensureStorageAllocated (d.size() + (int) events.size() * (int) (sizeof (juce::int32) + sizeof (juce::uint16) + 3));
            for (auto& e : events)
            {
                juce::uint8 rec[sizeof (juce::int32) + sizeof (juce::uint16) + 3];
                juce::writeUnaligned<juce::int32> (rec, e.pos);
                juce::writeUnaligned<juce::uint16> (rec + sizeof (juce::int32), (juce::uint16) e.size);
                std::memcpy (rec + sizeof (juce::int32) + sizeof (juce::uint16), e.b, e.size);
                d.addArray (rec, (int) (sizeof (juce::int32) + sizeof (juce::uint16)) + e.size);
            }
        }
        else
            for (auto& e : events) dst.addEvent (e.b, e.size, e.pos);
        for (const auto m : extra) dst.addEvent (m.data, m.numBytes, m.samplePosition);
    }

    // Checks once that MidiBuffer still stores events as [int32 time][uint16 size][bytes].
    static bool rawFormatOk()
    {
        static const bool ok = [] {
            juce::MidiBuffer probe;
            const juce::uint8 msg[3] { 0x92, 61, 77 };
            juce::uint8 rec[sizeof (juce::int32) + sizeof (juce::uint16) + 3];
            juce::writeUnaligned<juce::int32> (rec, 123);
            juce::writeUnaligned<juce::uint16> (rec + sizeof (juce::int32), (juce::uint16) 3);
            std::memcpy (rec + sizeof (juce::int32) + sizeof (juce::uint16), msg, 3);
            probe.data.addArray (rec, (int) sizeof (rec));
            probe.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 10), 500); // must land after it
            int n = 0;
            bool good = true;
            for (const auto m : probe)
            {
                if (n == 0) good = good && m.samplePosition == 123 && m.numBytes == 3 && m.data[0] == 0x92 && m.data[1] == 61 && m.data[2] == 77;
                if (n == 1) good = good && m.samplePosition == 500;
                ++n;
            }
            return good && n == 2;
        }();
        return ok;
    }

private:
    std::vector<Ev> events;
    juce::MidiBuffer extra;
    int dropped = 0;
};
} // namespace mp
