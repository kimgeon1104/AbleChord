#pragma once
// Selection model shared by the keyboard and Launchpad views: which notes are on, their
// velocities, and the "focused" note that keyboard input edits.
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

struct KeyModel
{
    static constexpr int kKeys = 128;

    std::function<int (int)> getVel;          // note -> velocity (0 = off)
    std::function<void (int, int)> setVel;    // note, velocity
    std::function<int()> getDefaultVel;
    std::function<void()> onChange;           // selection, velocity or focus changed
    std::function<void (juce::juce_wchar)> onDigit; // a digit was typed: editor opens the velocity field

    int focused = -1;

    bool isOn (int n) const { return n >= 0 && n < kKeys && getVel (n) > 0; }

    void focus (int n)
    {
        focused = n;
        changed();
    }

    void select (int n)
    {
        if (n < 0 || n >= kKeys) return;
        if (! isOn (n)) setVel (n, getDefaultVel ? getDefaultVel() : 100);
        focused = n;
        changed();
    }

    // Select (or recolour) a key with an explicit velocity and focus it.
    void paint (int n, int vel)
    {
        if (n < 0 || n >= kKeys) return;
        setVel (n, juce::jlimit (1, 127, vel));
        focused = n;
        changed();
    }

    void deselect (int n)
    {
        if (! isOn (n)) return;
        setVel (n, 0);
        if (focused == n) focused = neighbour (n, +1) >= 0 ? neighbour (n, +1) : neighbour (n, -1);
        changed();
    }

    void setFocusedVel (int v)
    {
        if (! isOn (focused)) return;
        setVel (focused, juce::jlimit (1, 127, v));
        changed();
    }

    // Next/previous selected note from n (by pitch); -1 if none.
    int neighbour (int n, int dir) const
    {
        for (int k = n + dir; k >= 0 && k < kKeys; k += dir)
            if (isOn (k)) return k;
        return -1;
    }

    // Shared keyboard handling for both views.
    //  Up/Down: velocity +-1 (Shift +-10) | Left/Right, Tab: previous/next selected key
    //  Delete/Backspace: deselect | 0-9: type a velocity
    bool handleKey (const juce::KeyPress& k)
    {
        const int code = k.getKeyCode();
        const int step = k.getModifiers().isShiftDown() ? 10 : 1;

        if (! isOn (focused))
        {
            const int first = neighbour (-1, +1);
            if (first < 0) return false;
            focus (first);
            if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey || code == juce::KeyPress::tabKey)
                return true;
        }

        if (code == juce::KeyPress::upKey)   { setFocusedVel (getVel (focused) + step); return true; }
        if (code == juce::KeyPress::downKey) { setFocusedVel (getVel (focused) - step); return true; }
        if (code == juce::KeyPress::pageUpKey)   { setFocusedVel (getVel (focused) + 10); return true; }
        if (code == juce::KeyPress::pageDownKey) { setFocusedVel (getVel (focused) - 10); return true; }

        const bool back = code == juce::KeyPress::leftKey
                          || (code == juce::KeyPress::tabKey && k.getModifiers().isShiftDown());
        if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey || code == juce::KeyPress::tabKey)
        {
            int n = neighbour (focused, back ? -1 : +1);
            if (n < 0) n = neighbour (back ? kKeys : -1, back ? -1 : +1); // wrap
            if (n >= 0) focus (n);
            return true;
        }

        if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
        {
            deselect (focused);
            return true;
        }

        const auto ch = k.getTextCharacter();
        if (ch >= '0' && ch <= '9' && onDigit)
        {
            onDigit (ch);
            return true;
        }
        return false;
    }

    void changed() { if (onChange) onChange(); }
};
