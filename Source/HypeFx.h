#pragma once

// FH Hype FX: Offline-Effekte für eingefangene Clips (ohne JUCE-Processor, damit der Test sie direkt prüft).
//
// Jeder Reiter macht aus dem eingefangenen Clip (oder aus nichts: Impacts) einen Ergebnis-Clip. Alle Längen
// hängen am Host-Tempo (Timing). Ergebnis-Clips beginnen am selben Taktraster wie der eingefangene Clip,
// damit man sie in der DAW an die gleiche Stelle (bzw. beim Riser n Takte davor) legen kann.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace hype
{
    using Buffer = juce::AudioBuffer<float>;

    /** Tempo und Takt des Hosts. */
    struct Timing
    {
        double sampleRate = 48000.0;
        double bpm = 120.0;
        int beatsPerBar = 4;   // Viertel pro Takt

        double beat() const noexcept               { return sampleRate * 60.0 / bpm; }
        double bar() const noexcept                { return beat() * beatsPerBar; }
        int samples (double beats) const noexcept  { return (int) std::lround (beats * beat()); }
    };

    //==============================================================================
    // Auswahlfelder: Einträge (Wörterbuch-Schlüssel oder wörtliche Notenwerte) und ihr Wert in Vierteln

    /** Wiederhol-Raster (Stutter, Riser-Tremolo): 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 */
    const juce::StringArray& rateChoices();
    double rateBeats (int index);

    /** Längen in Takten (Riser, Impacts): 1 Schlag, 1/2 Takt, 1, 2, 4 Takte */
    const juce::StringArray& lengthChoices();
    double lengthBars (int index);

    /** Einfang-Länge: 1, 2, 4, 8 Takte */
    const juce::StringArray& captureChoices();
    double captureBars (int index);

    /** Tape-Länge: 1/8, 1/4, 1/2, 1 Takt, 2 Takte (in Vierteln) */
    const juce::StringArray& tapeLengthChoices();
    double tapeLengthBeats (int index);

    /** Throw-Delayzeit: 1/4, 1/4D, 1/8, 1/8D, 1/8T, 1/16 */
    const juce::StringArray& throwTimeChoices();
    double throwTimeBeats (int index);

    /** Glitch-Raster: 1/8, 1/16, 1/32 */
    const juce::StringArray& glitchGridChoices();
    double glitchGridBeats (int index);

    /** Throw-Nachlauf: 1, 2, 4 Takte */
    const juce::StringArray& tailChoices();
    double tailBars (int index);

    //==============================================================================
    // Analyse

    struct Segment { int start = 0, end = 0; };

    /** Wörter/Phrasen im Clip: Abschnitte über der Schwelle, getrennt durch Pausen oder deutliche Anstiege. */
    std::vector<Segment> findWords (const Buffer&, double sampleRate);

    /** Erster Einsatz im Clip (Sample), 0 wenn nichts gefunden. */
    int findOnset (const Buffer&, double sampleRate);

    /** Einsatz in der Nähe eines Klicks (±searchMs), sonst der Klick selbst. */
    int snapToOnset (const Buffer&, double sampleRate, int position, double searchMs = 120.0);

    //==============================================================================
    // Riser: Reverse-Reverb-Swell, der genau am Phrasenbeginn endet

    struct RiserSettings
    {
        double bars = 1.0;          // Länge des Swells
        float grabMs = 400.0f;      // so viel vom Phrasenanfang speist den Hall
        float preDelayMs = 0.0f;    // Lücke zwischen Swell-Ende und Phrase
        float size = 0.8f;          // 0..1 Hallgröße
        float toneHz = 12000.0f;    // Tiefpass am Ende
        float sweep = 0.5f;         // 0..1: wie weit der Filter am Anfang zu ist (bis 6 Oktaven)
        float pitchSemis = 0.0f;    // Tonhöhe steigt von -n Halbtönen auf 0
        float tremDepth = 0.0f;     // 0..1
        double tremBeats = 0.25;    // Tremolo-Raster in Vierteln
        float levelDb = 0.0f;       // Swell-Pegel relativ zur Phrasenspitze
        bool withPhrase = true;     // Phrase hinter dem Swell mit ausgeben
        // Extras
        bool extras = false;
        float widen = 0.0f;         // 0..1: Swell startet mono und wird breiter
        double gapBeats = 0.0;      // Stille vor der Phrase (Drop-Pause), in Vierteln
        float pump = 0.0f;          // 0..1: Sidechain-Pumpen auf jedem Schlag
    };

    struct RiserResult
    {
        Buffer audio;
        int swellStart = 0;     // Beginn des Swells im Ergebnis
        int phraseStart = 0;    // Index, an dem die Phrase beginnt (= Swell-Ende)
        int clipStart = 0;      // Index, an dem der eingefangene Clip beginnt (bars * Takt)
    };

    /** Ergebnis: [bars Takte vor dem Clip-Anfang] + Clip. Der Swell endet am Einsatz der Phrase
        (clipStart + Einsatz); ohne Phrase endet das Ergebnis dort. */
    RiserResult renderRiser (const Buffer& clip, const Timing&, const RiserSettings&);

    //==============================================================================
    // Stutter: Slice ab einem Wort wiederholen

    struct StutterSettings
    {
        int sliceStart = 0;         // Sample im Clip
        double rateBeats = 0.25;    // Abstand der Wiederholungen (Viertel)
        int repeats = 4;
        float ramp = 0.0f;          // -1..1: >0 schneller werdend, <0 langsamer (letzter Abstand × 2^-ramp)
        float pitchStep = 0.0f;     // Halbtöne je Wiederholung
        float fadeMs = 5.0f;        // Ausblenden am Ende jedes Stücks
        float gate = 0.9f;          // Anteil des Abstands, der klingt
        float gainDb = 0.0f;        // Pegeländerung von der ersten bis zur letzten Wiederholung
        float dry = 0.0f;           // Original unter den Wiederholungen
        bool insert = false;        // false: ersetzt (Raster bleibt), true: fügt ein (Rest wird verschoben)
        // Extras
        bool extras = false;
        int panMode = 0;            // 0 aus, 1 Ping-Pong, 2 Zufall
        float panWidth = 0.4f;      // 0..1
        int filterMode = 0;         // 0 aus, 1 Tiefpass schließt, 2 Hochpass öffnet
        float filterEndHz = 1500.0f;// Grenzfrequenz bei der letzten Wiederholung
        float resonance = 0.25f;    // 0..1
        bool monoAlternate = false; // gerade Wiederholungen mono und mittig
    };

    struct StutterResult
    {
        Buffer audio;
        std::vector<int> hits;      // Beginn jeder Wiederholung im Ergebnis
    };

    StutterResult renderStutter (const Buffer& clip, const Timing&, const StutterSettings&);

    //==============================================================================
    // Tape Stop / Start

    struct TapeSettings
    {
        int mode = 0;               // 0 Stop (Ende), 1 Start (Anfang), 2 beides
        double beats = 2.0;
        float curve = 0.5f;         // 0 linear .. 1 stark gebogen
        float darken = 0.5f;        // Tiefpass folgt der Geschwindigkeit
        float crunch = 0.0f;        // Sättigung beim Abbremsen
        // Extras
        bool extras = false;
        float wobble = 0.0f;        // Leiern beim Abbremsen
        float narrow = 0.0f;        // wird beim Abbremsen mono
    };

    Buffer renderTape (const Buffer& clip, const Timing&, const TapeSettings&);

    //==============================================================================
    // Reverse

    struct ReverseSettings
    {
        int mode = 0;               // 0 ganzer Clip, 1 Auswahl, 2 jeder Schlag
        Segment selection;
        float verb = 0.0f;          // Hall vor dem Umdrehen (Geister-Effekt)
        float size = 0.7f;
        float fadeMs = 8.0f;
        float mix = 1.0f;
        // Extras
        bool extras = false;
        float rise = 0.0f;          // Tiefpass öffnet über jedem umgedrehten Stück
        float width = 1.0f;         // Stereobreite des Ergebnisses (1 = unverändert)
    };

    Buffer renderReverse (const Buffer& clip, const Timing&, const ReverseSettings&);

    //==============================================================================
    // Throw: Echo-/Hall-Wurf auf das letzte Wort (oder die Auswahl)

    struct ThrowSettings
    {
        int type = 2;               // 0 Echo, 1 Hall, 2 beides
        bool lastWord = true;       // false: Auswahl
        Segment selection;
        double timeBeats = 0.75;
        float feedback = 0.55f;
        float size = 0.75f;
        float lowCutHz = 300.0f;
        float highCutHz = 9000.0f;
        float amount = 0.8f;
        double tailBars = 2.0;
        // Extras
        bool extras = false;
        bool pingPong = true;
        float width = 1.0f;         // Stereobreite des Wurfs
        float dirt = 0.0f;          // Sättigung in der Echo-Schleife
    };

    struct ThrowResult
    {
        Buffer audio;
        Buffer wet;                 // nur der Wurf (Echo/Hall), gleiche Länge wie audio
        Segment target;             // geworfener Abschnitt
    };

    ThrowResult renderThrow (const Buffer& clip, const Timing&, const ThrowSettings&);

    //==============================================================================
    // Glitch: Slices nach Seed vertauschen, wiederholen, umdrehen, hochpitchen

    struct GlitchSettings
    {
        double gridBeats = 0.25;
        float chaos = 0.5f;
        float reverse = 0.25f;
        float repeat = 0.35f;
        float pitch = 0.15f;
        int seed = 1;
        // Extras (je veränderter Slice, nach Seed)
        bool extras = false;
        float crush = 0.0f;         // Wahrscheinlichkeit Bitcrush
        float filter = 0.0f;        // Wahrscheinlichkeit Zufallsfilter
        float pan = 0.0f;           // Wahrscheinlichkeit Zufalls-Pan
        /** Von Hand verschoben: Slice a und b tauschen ihre Glitch-Entscheidung (der Reihe nach). */
        std::vector<std::pair<int, int>> moves;
    };

    struct GlitchResult
    {
        Buffer audio;
        std::vector<int> changed;   // Beginn der veränderten Slices
        int grid = 1;
        int slices = 0;
    };

    GlitchResult renderGlitch (const Buffer& clip, const Timing&, const GlitchSettings&);

    //==============================================================================
    // Impacts aus dem Nichts

    struct ImpactSettings
    {
        int type = 0;               // 0 Boom, 1 Uplifter, 2 Downlifter, 3 Swell, 4 Hit
        double bars = 1.0;
        float tune = 0.0f;          // Halbtöne
        float character = 0.4f;     // Drive/Grit
        float tone = 0.5f;          // dunkel .. hell
        float space = 0.4f;         // Hall
        int seed = 1;
        // Extras
        bool extras = false;
        float decay = 0.6f;         // Hall-Länge
        float sub = 0.0f;           // zusätzliche Sub-Schicht
        float width = 1.0f;         // Stereobreite
    };

    /** Stereo, Spitze -1 dBFS. Gleicher Seed = gleiches Ergebnis. */
    Buffer renderImpact (const Timing&, const ImpactSettings&);

    //==============================================================================
    // Werkzeuge

    /** Stereo-Kopie (Mono wird verdoppelt). */
    Buffer toStereo (const Buffer&);

    /** Hall (Freeverb) nur nass auf den Puffer anwenden. */
    void applyReverb (Buffer&, double sampleRate, float size, float damping);

    /** Stereobreite per Mitte/Seite (side × width) im Bereich. */
    void applyWidth (Buffer&, int start, int len, float width);

    /** Ersetzt NaN/Inf durch 0 und begrenzt weich auf ±4. */
    void sanitise (Buffer&);

    /** Spitze auf targetDb normalisieren (stille Puffer bleiben still). */
    void normalise (Buffer&, float targetDb);

    /** Ausschnitt [from, to) für den Export; vor soundFrom still (hält das Raster), kurze Blende an soundFrom,
        leiser Nachlauf am Ende (unter -70 dBFS) wird abgeschnitten. */
    Buffer exportSlice (const Buffer&, int from, int soundFrom, int to, double sampleRate);

    /** WAV schreiben (24 Bit PCM). */
    bool writeWav (const juce::File&, const Buffer&, double sampleRate);

    /** Demo-Clip (gesungene Silben im Tempo) für Vorschaubilder. */
    Buffer makeDemoClip (const Timing&, double bars);
}
