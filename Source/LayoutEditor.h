#pragma once
// Editor panel for custom Launchpad layouts (shown in place of the colour picker while the
// grid is in edit mode). Click a cell in the grid, then set its note / round flag; or number the
// whole grid at once; or start from a built-in layout.
#include "LaunchpadLayouts.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

class LayoutEditorPanel : public juce::Component
{
public:
    std::function<ac::LpLayout*()> getLayout; // the custom layout being edited
    std::function<void()> onChanged;          // after every edit (save + redraw)
    std::function<void()> onDone;
    std::function<void()> onDelete;

    LayoutEditorPanel()
    {
        auto label = [this] (juce::Label& l, const juce::String& t) {
            l.setText (t, juce::dontSendNotification);
            l.setColour (juce::Label::textColourId, dim);
            l.setFont (juce::FontOptions (12.0f));
            addAndMakeVisible (l);
        };
        label (nameLbl, "Name");
        label (sizeLbl, "Columns / rows");
        label (paletteLbl, "Colours");
        label (numLbl, "Number all: start / +col / +row");
        label (copyLbl, "Start from");
        cellLbl.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        cellLbl.setColour (juce::Label::textColourId, juce::Colour (0xff3da5ff));
        addAndMakeVisible (cellLbl);
        hint.setFont (juce::FontOptions (11.0f));
        hint.setColour (juce::Label::textColourId, dim);
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setText ("Click a cell to edit it; mouse wheel changes its note. Empty note = no button.", juce::dontSendNotification);
        addAndMakeVisible (hint);

        for (auto* t : { &nameEd, &noteEd, &startEd, &dxEd, &dyEd })
        {
            t->setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff353a43));
            t->setColour (juce::TextEditor::textColourId, juce::Colour (0xffd8dce2));
            t->setColour (juce::TextEditor::outlineColourId, dim);
            addAndMakeVisible (*t);
        }
        for (auto* t : { &noteEd, &startEd, &dxEd, &dyEd }) t->setInputRestrictions (4, "-0123456789");
        startEd.setText ("11"); dxEd.setText ("1"); dyEd.setText ("10");
        nameEd.onReturnKey = nameEd.onFocusLost = [this] {
            if (auto* l = layout(); l != nullptr && nameEd.getText().trim().isNotEmpty() && l->name != nameEd.getText().trim())
            {
                l->name = nameEd.getText().trim();
                changed();
            }
        };
        noteEd.onReturnKey = noteEd.onFocusLost = [this] { setCellNote (noteEd.getText().trim()); };

        for (auto* sl : { &colsSl, &rowsSl })
        {
            sl->setSliderStyle (juce::Slider::IncDecButtons);
            sl->setTextBoxStyle (juce::Slider::TextBoxLeft, false, 30, 22);
            sl->setRange (1, ac::kMaxLayoutSize, 1);
            sl->onValueChange = [this] {
                if (auto* l = layout(); l != nullptr && ((int) colsSl.getValue() != l->numCols() || (int) rowsSl.getValue() != l->numRows()))
                {
                    ac::resizeLayout (*l, (int) colsSl.getValue(), (int) rowsSl.getValue());
                    changed();
                }
            };
            addAndMakeVisible (*sl);
        }
        paletteBox.addItemList ({ "128-colour palette", "Red / green (old models)" }, 1);
        paletteBox.onChange = [this] {
            if (auto* l = layout(); l != nullptr && (int) l->palette != paletteBox.getSelectedItemIndex())
            {
                l->palette = (ac::PaletteKind) paletteBox.getSelectedItemIndex();
                changed();
            }
        };
        addAndMakeVisible (paletteBox);

        roundTgl.setButtonText ("Round button");
        roundTgl.onClick = [this] {
            if (auto* c = cell()) { c->round = roundTgl.getToggleState(); changed(); }
        };
        addAndMakeVisible (roundTgl);
        clearCellBtn.onClick = [this] { if (auto* c = cell()) { c->note = -1; c->round = false; changed(); } };
        addAndMakeVisible (clearCellBtn);

        numberBtn.onClick = [this] {
            if (auto* l = layout())
            {
                ac::autoNumber (*l, startEd.getText().getIntValue(), dxEd.getText().getIntValue(), dyEd.getText().getIntValue());
                changed();
            }
        };
        addAndMakeVisible (numberBtn);

        const auto& built = ac::launchpadLayouts();
        for (int i = 0; i < (int) built.size(); ++i)
            copyBox.addItem (built[(size_t) i].model.replace ("Launchpad ", "") + " - " + built[(size_t) i].name, i + 1);
        copyBox.setSelectedItemIndex (0, juce::dontSendNotification);
        copyBtn.onClick = [this] {
            if (auto* l = layout())
            {
                const auto& b = ac::launchpadLayout (copyBox.getSelectedItemIndex());
                l->rows = b.rows;
                l->palette = b.palette;
                changed();
            }
        };
        for (auto* c : std::initializer_list<juce::Component*> { &copyBox, &copyBtn, &doneBtn, &deleteBtn })
            addAndMakeVisible (*c);
        doneBtn.onClick = [this] { if (onDone) onDone(); };
        deleteBtn.onClick = [this] { if (onDelete) onDelete(); };
    }

    void selectCell (int c, int r)
    {
        col = c; row = r;
        refresh();
        noteEd.grabKeyboardFocus();
        noteEd.selectAll();
    }

    void wheel (int d)
    {
        if (auto* c = cell())
        {
            c->note = juce::jlimit (-1, 127, c->note + d);
            changed();
        }
    }

    void refresh()
    {
        auto* l = layout();
        if (l == nullptr) return;
        if (! nameEd.hasKeyboardFocus (false)) nameEd.setText (l->name, false);
        colsSl.setValue (l->numCols(), juce::dontSendNotification);
        rowsSl.setValue (l->numRows(), juce::dontSendNotification);
        paletteBox.setSelectedItemIndex ((int) l->palette, juce::dontSendNotification);
        if (col >= l->numCols() || row >= l->numRows()) col = row = -1;
        auto* c = cell();
        cellLbl.setText (c != nullptr ? "Cell: column " + juce::String (col + 1) + ", row " + juce::String (row + 1) + " (from top)"
                                      : juce::String ("No cell selected"),
                         juce::dontSendNotification);
        if (! noteEd.hasKeyboardFocus (false)) noteEd.setText (c != nullptr && c->note >= 0 ? juce::String (c->note) : juce::String(), false);
        noteEd.setEnabled (c != nullptr);
        roundTgl.setEnabled (c != nullptr);
        clearCellBtn.setEnabled (c != nullptr);
        roundTgl.setToggleState (c != nullptr && c->round, juce::dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto row1 = r.removeFromTop (24);
        nameLbl.setBounds (row1.removeFromLeft (44));
        doneBtn.setBounds (row1.removeFromRight (60));
        row1.removeFromRight (6);
        nameEd.setBounds (row1);
        r.removeFromTop (6);
        auto row2 = r.removeFromTop (24);
        sizeLbl.setBounds (row2.removeFromLeft (104));
        colsSl.setBounds (row2.removeFromLeft (90));
        row2.removeFromLeft (6);
        rowsSl.setBounds (row2.removeFromLeft (90));
        r.removeFromTop (6);
        auto row3 = r.removeFromTop (24);
        paletteLbl.setBounds (row3.removeFromLeft (56));
        paletteBox.setBounds (row3);
        r.removeFromTop (10);
        cellLbl.setBounds (r.removeFromTop (20));
        auto row4 = r.removeFromTop (24);
        noteEd.setBounds (row4.removeFromLeft (60));
        row4.removeFromLeft (8);
        roundTgl.setBounds (row4.removeFromLeft (120));
        clearCellBtn.setBounds (row4.removeFromLeft (100));
        r.removeFromTop (10);
        numLbl.setBounds (r.removeFromTop (18));
        auto row5 = r.removeFromTop (24);
        for (auto* t : { &startEd, &dxEd, &dyEd })
        {
            t->setBounds (row5.removeFromLeft (46));
            row5.removeFromLeft (4);
        }
        numberBtn.setBounds (row5.removeFromLeft (90));
        r.removeFromTop (8);
        auto row6 = r.removeFromTop (24);
        copyLbl.setBounds (row6.removeFromLeft (70));
        copyBtn.setBounds (row6.removeFromRight (56));
        row6.removeFromRight (4);
        copyBox.setBounds (row6);
        r.removeFromTop (6);
        auto row7 = r.removeFromTop (24);
        deleteBtn.setBounds (row7.removeFromLeft (130));
        hint.setBounds (r.withTrimmedTop (4));
    }

private:
    ac::LpLayout* layout() const { return getLayout ? getLayout() : nullptr; }
    ac::LpCell* cell() const
    {
        auto* l = layout();
        if (l == nullptr || col < 0 || row < 0 || col >= l->numCols() || row >= l->numRows()) return nullptr;
        return &l->rows[(size_t) row][(size_t) col];
    }

    void setCellNote (const juce::String& t)
    {
        auto* c = cell();
        if (c == nullptr) return;
        const int n = t.isEmpty() ? -1 : juce::jlimit (-1, 127, t.getIntValue());
        if (n != c->note) { c->note = n; changed(); }
    }

    void changed()
    {
        if (onChanged) onChanged();
        refresh();
    }

    const juce::Colour dim { 0xff7d848f };
    int col = -1, row = -1;
    juce::Label nameLbl, sizeLbl, paletteLbl, cellLbl, numLbl, copyLbl, hint;
    juce::TextEditor nameEd, noteEd, startEd, dxEd, dyEd;
    juce::Slider colsSl, rowsSl;
    juce::ComboBox paletteBox, copyBox;
    juce::ToggleButton roundTgl;
    juce::TextButton clearCellBtn { "No button" }, numberBtn { "Number" }, copyBtn { "Copy" }, doneBtn { "Done" },
        deleteBtn { "Delete this layout" };
};
