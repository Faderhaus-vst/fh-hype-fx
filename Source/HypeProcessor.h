#pragma once

#include "PbPlugin.h"
#include "HypeFx.h"

/** FH Hype FX: Effekt-Werkzeugkasten für Vocals und Instrumentals.
    Der Audio-Thread reicht den Eingang unverändert durch (keine Latenz), schreibt ihn in einen Ringpuffer
    und mischt beim Vorhören den Ergebnis-Clip dazu. Einfangen, Rendern und Export laufen im Message-Thread. */
class HypeProcessor : public pb::Processor,
                       private juce::Timer
{
public:
    enum Page { riser, stutter, tape, reverse, throwFx, glitch, impact, numPages };

    HypeProcessor();
    ~HypeProcessor() override;

    static pb::Layout createLayout();
    static const juce::StringArray& pageKeys();

    juce::StringArray getEditorParameters() const override { return { "preview" }; }
    juce::AudioProcessorEditor* createEditor() override;
    bool showsLatency() const override { return false; }

    void prepareDsp (double sampleRate, int maxBlockSize, int numChannels) override;
    void processDsp (juce::AudioBuffer<float>&) override;

    //--- Ergebnis eines Reiters --------------------------------------------------------------
    struct Result
    {
        hype::Buffer audio;
        double sampleRate = 48000.0, bpm = 120.0;
        int page = 0;
        int inOffset = 0;               // wo der eingefangene Clip in der Zeitachse des Ergebnisses liegt
        int markA = -1, markB = -1;     // Riser: Swell-Anfang/Phrase; Throw: Ziel; Stutter: Slice
        std::vector<int> markers;       // Wiederholungen / geänderte Slices
        int slices = 0;                 // Glitch: Anzahl Slices (Breite = markB)
        // Export: nur der Effekt des Reiters. Liegt ab exportFrom in der Zeitachse des Ergebnisses
        // (exportFrom liegt auf dem Raster, davor nichts), damit er in der DAW einrastet.
        hype::Buffer exportAudio;
        int exportFrom = 0;
        int version = 0;
    };

    //--- Message-Thread ----------------------------------------------------------------------
    int getPage() const;
    void setPage (int);

    /** Letzte N Takte aus dem Ringpuffer (am letzten Taktstrich, wenn der Host läuft). */
    bool captureLast();
    /** Aufnahme von N Takten, sobald Ton ankommt (Record on Play). Läuft der Host, beginnt der Clip am
        Taktstrich vor dem ersten Ton, sonst kurz vor dem Ton. Nochmal = abbrechen. */
    void toggleArm();
    /** 0 aus, 1 wartet auf Ton, 2 nimmt auf */
    int getArmState() const noexcept { return armState.load(); }
    float getArmProgress() const noexcept;
    static constexpr float recThresholdDb = -42.0f;

    bool loadFile (const juce::File&);
    void loadDemoClip();

    const hype::Buffer& getClip() const noexcept   { return clip; }
    bool hasClip() const noexcept                   { return clip.getNumSamples() > 0; }
    int getClipVersion() const noexcept             { return clipVersion; }
    const hype::Timing& getClipTiming() const noexcept { return clipTiming; }
    const std::vector<hype::Segment>& getWords() const noexcept { return words; }

    hype::Segment getSelection() const noexcept    { return selection; }
    void setSelection (hype::Segment);

    std::shared_ptr<const Result> getResult() const { return result; }

    /** Sofort neu rechnen (sonst 150 ms nach der letzten Änderung). */
    void renderNow();

    /** Ergebnis als WAV in Dokumente\Faderhaus\Hype FX schreiben (eindeutiger Name). */
    juce::File exportResult();

    /** Glitch von Slice a nach Slice b verschieben (tauscht mit dem, was dort liegt). */
    void moveGlitch (int fromSlice, int toSlice);
    bool hasGlitchMoves() const noexcept         { return ! glitchMoves.empty(); }
    void resetGlitchMoves();

    /** Was beim Vorhören läuft: [from, to) im Ergebnis, to < 0 = bis zum Ende. Läuft es gerade, springt es dorthin. */
    void setPlayRange (int from, int to);
    int getPlayFrom() const noexcept             { return playFrom.load(); }
    int getPlayTo() const noexcept               { return playTo.load(); }
    bool hasPlayRange() const noexcept           { return playFrom.load() > 0 || playTo.load() >= 0; }

    void setPreviewPlaying (bool);
    bool isPreviewPlaying() const noexcept       { return previewOn.load(); }
    bool isPreviewWaiting() const noexcept       { return previewWait.load() > 0; }
    /** Abspielposition im Ergebnis (Samples), -1 wenn still. */
    int getPreviewPosition() const noexcept      { return previewPosUi.load(); }

    double getHostBpm() const noexcept           { return hostBpm.load(); }
    int getHostBeatsPerBar() const noexcept      { return hostBeatsPerBar.load(); }
    bool isHostPlaying() const noexcept          { return hostPlaying.load(); }

    /** Pegel-Übersicht des Eingangs (letzte maxCount Blöcke à overviewHop Samples, neuester am Ende). */
    void getInputOverview (std::vector<float>& out, int maxCount) const;
    static constexpr int overviewHop = 256;

private:
    void timerCallback() override;
    void setClip (hype::Buffer, hype::Timing);
    hype::Timing currentTiming() const;
    void publish (std::shared_ptr<Result>);
    juce::uint64 paramSignature() const;

    // Ringpuffer (Audio-Thread schreibt)
    juce::AudioBuffer<float> ring;
    int ringLen = 1;
    std::atomic<juce::int64> written { 0 };
    std::vector<float> overview;
    int overviewLen = 1;
    std::atomic<juce::int64> overviewWritten { 0 };
    float overviewPeak = 0.0f;
    int overviewCount = 0;

    // Host-Position am Blockanfang
    std::atomic<juce::int64> blockStart { 0 };
    std::atomic<double> blockPpq { 0.0 }, blockBarPpq { 0.0 };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<int> hostBeatsPerBar { 4 };
    std::atomic<bool> hostPlaying { false };

    // Arm-Aufnahme (liest beim Fertigwerden aus dem Ringpuffer)
    std::atomic<int> armState { 0 };     // 0 aus, 1 wartet auf Ton, 2 nimmt auf
    std::atomic<juce::int64> recStart { 0 };
    std::atomic<int> recLen { 0 };
    hype::Timing recTiming;

    // Von Hand verschobene Glitches (gelten für Seed und Raster, bei denen sie gesetzt wurden)
    std::vector<std::pair<int, int>> glitchMoves;
    int glitchMovesSeed = -1, glitchMovesGrid = -1;

    // Vorhör-Bereich
    std::atomic<int> playFrom { 0 }, playTo { -1 };

    // Clip und Ergebnis (Message-Thread)
    hype::Buffer clip;
    hype::Timing clipTiming;
    int clipVersion = 0;
    std::vector<hype::Segment> words;
    hype::Segment selection;
    std::shared_ptr<Result> result;
    int resultVersion = 0;
    juce::uint64 lastSignature = 0, renderedSignature = 1;
    double lastChangeMs = 0.0;
    bool renderPending = true;

    // Vorhören (Audio-Thread liest playClip)
    juce::SpinLock playLock;
    std::shared_ptr<const Result> playShared;    // vom Message-Thread gesetzt
    std::shared_ptr<const Result> playAudio;     // Kopie des Audio-Threads
    std::vector<std::shared_ptr<const Result>> graveyard;   // wird im Message-Thread freigegeben
    std::atomic<bool> previewOn { false };
    std::atomic<int> previewWait { 0 };
    std::atomic<int> previewPosUi { -1 };
    juce::int64 previewPos = -1, previewDelay = 0;
    bool previewStartRequested = false;
    std::atomic<bool> previewRequest { false };
    juce::SmoothedValue<float> previewGain { 1.0f };
    double sr = 48000.0;
};
