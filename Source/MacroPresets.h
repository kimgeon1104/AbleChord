#pragma once
// Macro presets: each combination of the 4 macro values (0..127 each) can hold a full set of
// local settings (mode, clock, keys, ...). When the macros land on a stored combination the
// audio thread uses that preset immediately; the message thread mirrors it into the controls.
#include "PulseEngine.h"
#include <atomic>
#include <map>
#include <memory>

namespace ac
{
inline juce::uint32 macroKey (int m1, int m2, int m3, int m4)
{
    auto c = [] (int v) { return (juce::uint32) juce::jlimit (0, 127, v); };
    return (c (m1) << 21) | (c (m2) << 14) | (c (m3) << 7) | c (m4);
}

inline juce::String macroKeyText (juce::uint32 k)
{
    return juce::String ((k >> 21) & 127) + "/" + juce::String ((k >> 14) & 127) + "/" + juce::String ((k >> 7) & 127)
           + "/" + juce::String (k & 127);
}

class MacroPresets
{
public:
    ~MacroPresets() = default;

    // --- message thread
    void set (juce::uint32 key, const mp::Settings& s) { store[key] = s; publish(); }
    void remove (juce::uint32 key) { store.erase (key); publish(); }
    void clear() { store.clear(); publish(); }
    const mp::Settings* get (juce::uint32 key) const
    {
        auto it = store.find (key);
        return it != store.end() ? &it->second : nullptr;
    }
    const std::map<juce::uint32, mp::Settings>& all() const { return store; }

    // --- audio thread (lock-free)
    const mp::Settings* lookup (juce::uint32 key) const
    {
        const auto* t = live.load (std::memory_order_acquire);
        if (t == nullptr) return nullptr;
        auto it = std::lower_bound (t->begin(), t->end(), key, [] (auto& e, juce::uint32 k) { return e.first < k; });
        return (it != t->end() && it->first == key) ? &it->second : nullptr;
    }

    // --- serialisation
    std::unique_ptr<juce::XmlElement> toXml() const
    {
        auto root = std::make_unique<juce::XmlElement> ("Presets");
        for (auto& [k, s] : store)
        {
            auto* e = root->createNewChildElement ("P");
            e->setAttribute ("key", (int) k);
            e->setAttribute ("mode", (int) s.mode);
            e->setAttribute ("fireOnRelease", s.fireOnRelease);
            e->setAttribute ("latch", s.latch);
            e->setAttribute ("pitchMode", (int) s.pitchMode);
            e->setAttribute ("velWeight", s.velWeight);
            e->setAttribute ("sync", s.sync);
            e->setAttribute ("division", s.division);
            e->setAttribute ("rateHz", s.rateHz);
            e->setAttribute ("gate", s.gate);
            e->setAttribute ("channel", s.channel);
            e->setAttribute ("thru", s.thru);
            e->setAttribute ("retrigger", s.retrigger);
            e->setAttribute ("runStopped", s.runWhenStopped);
            e->setAttribute ("ledHold", s.ledHold);
            juce::StringArray keys;
            for (int n = 0; n < mp::kNumKeys; ++n)
                if (s.keyVel[(size_t) n] > 0) keys.add (juce::String (n) + ":" + juce::String (s.keyVel[(size_t) n]));
            e->setAttribute ("keys", keys.joinIntoString (","));
        }
        return root;
    }

    void fromXml (const juce::XmlElement* root)
    {
        store.clear();
        if (root != nullptr)
            for (auto* e : root->getChildWithTagNameIterator ("P"))
            {
                mp::Settings s;
                s.mode = (mp::Mode) e->getIntAttribute ("mode");
                s.fireOnRelease = e->getBoolAttribute ("fireOnRelease");
                s.latch = e->getBoolAttribute ("latch", true);
                s.pitchMode = (mp::PitchMode) e->getIntAttribute ("pitchMode");
                s.velWeight = (float) e->getDoubleAttribute ("velWeight");
                s.sync = e->getBoolAttribute ("sync", true);
                s.division = e->getIntAttribute ("division", 10);
                s.rateHz = e->getDoubleAttribute ("rateHz", 8.0);
                s.gate = (float) e->getDoubleAttribute ("gate", 0.5);
                s.channel = e->getIntAttribute ("channel", 1);
                s.thru = e->getBoolAttribute ("thru");
                s.retrigger = e->getBoolAttribute ("retrigger", true);
                s.runWhenStopped = e->getBoolAttribute ("runStopped", true);
                s.ledHold = e->getBoolAttribute ("ledHold", false);
                for (auto& part : juce::StringArray::fromTokens (e->getStringAttribute ("keys"), ",", ""))
                {
                    const int n = part.upToFirstOccurrenceOf (":", false, false).getIntValue();
                    if (n >= 0 && n < mp::kNumKeys)
                        s.keyVel[(size_t) n] = (juce::uint8) juce::jlimit (0, 127, part.fromFirstOccurrenceOf (":", false, false).getIntValue());
                }
                store[(juce::uint32) e->getIntAttribute ("key")] = s;
            }
        publish();
    }

private:
    using Table = std::vector<std::pair<juce::uint32, mp::Settings>>;

    // Swap in a new immutable table. The audio thread holds a table pointer for at most one
    // block, and publishes come from a ~15 Hz timer, so keeping the last 16 tables alive
    // (about a second) is enough to never free one that is still being read.
    void publish()
    {
        auto t = std::make_unique<Table> (store.begin(), store.end());
        live.store (t.get(), std::memory_order_release);
        retired.push_back (std::move (t));
        if (retired.size() > 16) retired.erase (retired.begin());
    }

    std::map<juce::uint32, mp::Settings> store;
    std::atomic<const Table*> live { nullptr };
    std::vector<std::unique_ptr<Table>> retired;
};
} // namespace ac
