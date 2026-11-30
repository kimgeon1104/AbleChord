#pragma once
// Macro presets: each combination of the 4 macro values (0..127 each) can hold a full set of
// local settings (mode, clock, keys, Multi pattern ...). When the macros land on a stored
// combination the audio thread uses that preset immediately; the message thread mirrors it
// into the controls.
#include "PulseEngine.h"
#include "Pattern.h"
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
    struct Entry
    {
        mp::Settings settings;
        pt::Pattern pattern;
        std::shared_ptr<const pt::Compiled> compiled;
    };

    // What the audio thread sees.
    struct Live
    {
        mp::Settings settings;
        std::shared_ptr<const pt::Compiled> pattern;
    };

    // --- message thread
    void set (juce::uint32 key, const mp::Settings& s, const pt::Pattern& p)
    {
        store[key] = { s, p, pt::Compiled::from (p) };
        publish();
    }
    void remove (juce::uint32 key) { store.erase (key); publish(); }
    void clear() { store.clear(); publish(); }
    const Entry* get (juce::uint32 key) const
    {
        auto it = store.find (key);
        return it != store.end() ? &it->second : nullptr;
    }
    const std::map<juce::uint32, Entry>& all() const { return store; }

    // --- audio thread (lock-free)
    const Live* lookup (juce::uint32 key) const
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
        for (auto& [k, en] : store)
        {
            const auto& s = en.settings;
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
            e->setAttribute ("multi", s.multi);
            e->setAttribute ("polyInput", s.polyInput);
            e->setAttribute ("patSync", s.patSync);
            e->setAttribute ("shortTap", s.shortTap);
            juce::StringArray keys;
            for (int n = 0; n < mp::kNumKeys; ++n)
                if (s.keyVel[(size_t) n] > 0) keys.add (juce::String (n) + ":" + juce::String (s.keyVel[(size_t) n]));
            e->setAttribute ("keys", keys.joinIntoString (","));
            e->addChildElement (en.pattern.toXml().release());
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
                s.multi = e->getBoolAttribute ("multi", false);
                s.polyInput = e->getBoolAttribute ("polyInput", true);
                s.patSync = juce::jlimit (0, 2, e->getIntAttribute ("patSync", 0));
                s.shortTap = e->getBoolAttribute ("shortTap", false);
                for (auto& part : juce::StringArray::fromTokens (e->getStringAttribute ("keys"), ",", ""))
                {
                    const int n = part.upToFirstOccurrenceOf (":", false, false).getIntValue();
                    if (n >= 0 && n < mp::kNumKeys)
                        s.keyVel[(size_t) n] = (juce::uint8) juce::jlimit (0, 127, part.fromFirstOccurrenceOf (":", false, false).getIntValue());
                }
                pt::Pattern pat;
                pat.fromXml (e->getChildByName ("Pattern"));
                store[(juce::uint32) e->getIntAttribute ("key")] = { s, pat, pt::Compiled::from (pat) };
            }
        publish();
    }

private:
    using Table = std::vector<std::pair<juce::uint32, Live>>;

    // Swap in a new immutable table. The audio thread holds a table pointer for at most one
    // block; old tables (and the compiled patterns they share) stay alive for the last 64
    // publishes, far longer than any block.
    void publish()
    {
        auto t = std::make_unique<Table>();
        for (auto& [k, en] : store) t->push_back ({ k, Live { en.settings, en.compiled } });
        live.store (t.get(), std::memory_order_release);
        retired.push_back (std::move (t));
        if (retired.size() > 64) retired.erase (retired.begin());
    }

    std::map<juce::uint32, Entry> store;
    std::atomic<const Table*> live { nullptr };
    std::vector<std::unique_ptr<Table>> retired;
};
} // namespace ac
