#pragma once

// Eigene Oberfläche von FH Hype FX (Grundgröße 1000 × 760, frei skalierbar mit festem Seitenverhältnis).
// Kopf mit Reitern, Quellleiste (Live-Eingang, Einfangen), große Anzeige In/Out, Regler des Reiters,
// Transport (Play, Loop, Ziehen in die DAW). Jeder Reiter hat eine eigene Akzentfarbe; hell und dunkel.

#include "HypeProcessor.h"
#include "PbI18n.h"
#include "DesignSystem.h"

namespace sui
{
    /** Farben eines Reiters im aktuellen Theme. */
    struct Pal
    {
        bool dark = true;
        juce::Colour bg, header, panel, panelHi, line, text, sub, screen, screenLine, accent, onAccent, inWave;
    };
    Pal palette (int page);
    juce::Colour accentFor (int page);

    class Root;
}

class HypeEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    private juce::Timer,
                    private juce::ChangeListener,
                    private pb::i18n::Listener
{
public:
    explicit HypeEditor (HypeProcessor&);
    ~HypeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    static constexpr int baseW = 1000, baseH = 760;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void languageChanged() override;

    HypeProcessor& processor;
    ds::LookAndFeel lookAndFeel;   // Source Sans 3 auch für Tooltips und Menüs (sonst Systemschrift)
    std::unique_ptr<sui::Root> root;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HypeEditor)
};
