// Messprogramm für FH Hype FX - läuft im Release-CI, Release nur wenn alles grün ist.
#include "HypeFx.h"
#include "PbTest.h"

using namespace pbtest;
using hype::Buffer;

namespace
{
    constexpr double sr = 48000.0;

    hype::Timing timing (double bpm = 120.0)
    {
        hype::Timing t;
        t.sampleRate = sr;
        t.bpm = bpm;
        t.beatsPerBar = 4;
        return t;
    }

    /** Stille, dann ein Ton ab 'at' Sekunden für 'len' Sekunden. */
    Buffer phrase (double at, double len, double total, float amp = 0.5f)
    {
        auto b = silence (total, sr);
        const int a = (int) (at * sr), n = (int) (len * sr);
        for (int i = 0; i < n && a + i < b.getNumSamples(); ++i)
        {
            const float v = amp * std::sin (juce::MathConstants<float>::twoPi * 330.0f * (float) i / (float) sr)
                          * std::sin (juce::MathConstants<float>::twoPi * 3.0f * (float) i / (float) sr * 0.5f + 1.2f);
            b.setSample (0, a + i, v);
            b.setSample (1, a + i, v);
        }
        return b;
    }

    float rmsAt (const Buffer& b, int start, int len)
    {
        start = juce::jlimit (0, b.getNumSamples() - 1, start);
        len = juce::jmin (len, b.getNumSamples() - start);
        return len > 0 ? rms (b, start, len) : 0.0f;
    }

    bool identical (const Buffer& a, const Buffer& b)
    {
        if (a.getNumSamples() != b.getNumSamples() || a.getNumChannels() != b.getNumChannels())
            return false;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
                if (a.getSample (c, i) != b.getSample (c, i))
                    return false;
        return true;
    }

    float maxDiff (const Buffer& a, int aStart, const Buffer& b, int bStart, int len)
    {
        float d = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < len; ++i)
                d = juce::jmax (d, std::abs (a.getSample (c, aStart + i) - b.getSample (c, bStart + i)));
        return d;
    }
}

int main()
{
    Report r ("FH Hype FX");
    const auto t = timing();
    const int bar = (int) t.bar();   // 96000 bei 120 BPM

    //--- Wortsuche ----------------------------------------------------------------------
    {
        const auto clip = phrase (0.25, 1.0, 2.0);
        const int onset = hype::findOnset (clip, sr);
        r.check (std::abs (onset - 12000) <= 96, "Einsatz gefunden: " + juce::String (onset) + " (erwartet 12000 ±2 ms)");
    }

    //--- Riser --------------------------------------------------------------------------
    {
        const auto clip = phrase (0.25, 1.0, 2.0);
        const int n = clip.getNumSamples();
        const int onset = hype::findOnset (clip, sr);

        for (double bars : { 0.5, 1.0, 2.0 })
        {
            hype::RiserSettings s;
            s.bars = bars;
            s.withPhrase = false;
            const auto res = hype::renderRiser (clip, t, s);
            const int T = (int) std::lround (bars * bar);
            r.check (res.audio.getNumSamples() == T + onset,
                     "Riser " + juce::String (bars) + " Takte ohne Phrase: Länge " + juce::String (res.audio.getNumSamples())
                         + " = Takte + Einsatz (" + juce::String (T + onset) + ")");
            r.check (res.phraseStart == T + onset && res.clipStart == T, "Riser endet am Phrasenbeginn (Index " + juce::String (res.phraseStart) + ")");
            const float late = rmsAt (res.audio, res.phraseStart - 2400, 2400);    // letzte 50 ms
            const float early = rmsAt (res.audio, res.swellStart, 4800);           // erste 100 ms
            r.check (toDb (late) > -40.0f, "Riser hat Pegel kurz vor der Phrase (" + fmt (toDb (late), 1) + " dB)");
            r.check (late > early * 2.0f, "Riser schwillt an (Ende " + fmt (toDb (late), 1) + " dB, Anfang " + fmt (toDb (early), 1) + " dB)");
            r.check (allFinite (res.audio), "Riser: keine ungültigen Werte");
        }

        hype::RiserSettings s;
        s.withPhrase = true;
        s.pitchSemis = 7.0f;
        s.tremDepth = 0.7f;
        const auto res = hype::renderRiser (clip, t, s);
        r.check (res.audio.getNumSamples() == bar + n, "Riser mit Phrase: Länge = 1 Takt + Clip");
        r.check (maxDiff (res.audio, res.phraseStart, clip, onset, n - onset) < 1.0e-6f, "Riser mit Phrase: Phrase unverändert ab Phrasenbeginn");

        hype::RiserSettings pre;
        pre.preDelayMs = 100.0f;
        pre.withPhrase = false;
        const auto rp = hype::renderRiser (clip, t, pre);
        r.check (peak (rp.audio, rp.phraseStart - 4700, 4700) < 1.0e-6f, "Riser Pre-Delay 100 ms: Lücke vor der Phrase still");

        const auto silent = hype::renderRiser (silence (1.0, sr), t, hype::RiserSettings{});
        r.check (peak (silent.audio) < 1.0e-6f, "Riser aus Stille bleibt still");
    }

    //--- Stutter ------------------------------------------------------------------------
    {
        const auto clip = sine (1000.0, 2.0, sr, 0.5f);
        const int s0 = 24000;

        struct Case { int rateIndex; int expected; const char* name; };
        for (const Case c : { Case { 3, 6000, "1/16" }, Case { 4, 4000, "1/16T" }, Case { 1, 12000, "1/8" } })
        {
            hype::StutterSettings s;
            s.sliceStart = s0;
            s.rateBeats = hype::rateBeats (c.rateIndex);
            s.repeats = 4;
            s.gate = 0.5f;
            s.fadeMs = 2.0f;
            const auto res = hype::renderStutter (clip, t, s);
            bool timing = res.hits.size() == 4;
            for (int k = 0; k < 4 && timing; ++k)
                timing = res.hits[(size_t) k] == s0 + k * c.expected;
            r.check (timing, juce::String ("Stutter ") + c.name + " bei 120 BPM: Wiederholungen alle " + juce::String (c.expected) + " Samples");

            bool gated = true;
            for (int k = 0; k < 4; ++k)
            {
                const int at = s0 + k * c.expected;
                const float on = rmsAt (res.audio, at + 200, c.expected / 2 - 400);
                const float off = rmsAt (res.audio, at + c.expected / 2 + 100, c.expected / 2 - 400);
                gated = gated && on > 0.2f && off < 1.0e-4f;
            }
            r.check (gated, juce::String ("Stutter ") + c.name + ": klingt im Gate, still dazwischen");
            r.check (res.audio.getNumSamples() == clip.getNumSamples(), juce::String ("Stutter ") + c.name + " (Ersetzen): Länge unverändert");
            r.check (maxDiff (res.audio, s0 + 4 * c.expected + 400, clip, s0 + 4 * c.expected + 400, 4000) < 1.0e-6f,
                     juce::String ("Stutter ") + c.name + ": danach läuft das Original weiter");
        }

        // Insert verschiebt den Rest um die Wiederholungen
        hype::StutterSettings ins;
        ins.sliceStart = s0;
        ins.repeats = 4;
        ins.insert = true;
        const auto ri = hype::renderStutter (clip, t, ins);
        r.check (ri.audio.getNumSamples() == clip.getNumSamples() + 24000, "Stutter Einfügen: Clip wird um 4 × 1/16 länger");

        // Beschleunigen: letzter Abstand halb so lang
        hype::StutterSettings acc;
        acc.sliceStart = s0;
        acc.repeats = 5;
        acc.ramp = 1.0f;
        const auto ra = hype::renderStutter (clip, t, acc);
        const int last = ra.hits[4] - ra.hits[3];
        r.check (std::abs (last - 6000 * std::pow (0.5, 0.75)) < 3.0 && ra.hits[1] - ra.hits[0] == 6000,
                 "Stutter Rampe +100 %: Abstände werden kürzer (" + juce::String (ra.hits[1] - ra.hits[0]) + " -> " + juce::String (last) + ")");
    }

    //--- Stutter-Extras: Auto-Pan und Filterfahrt -------------------------------------
    {
        // Rauschen, links und rechts gleich (Balance 0 dB im Original)
        auto clip = noise (2.0, sr, 0.5f);
        clip.copyFrom (1, 0, clip, 0, 0, clip.getNumSamples());
        const int s0 = 12000, step = 6000;

        hype::StutterSettings s;
        s.sliceStart = s0;
        s.repeats = 8;
        s.gate = 0.8f;
        s.extras = true;
        s.panMode = 1;
        s.panWidth = 0.4f;
        const auto res = hype::renderStutter (clip, t, s);
        bool alternates = true;
        juce::String bal;
        for (int k = 0; k < 8; ++k)
        {
            const int a = s0 + k * step + 300, len = 3600;
            const float db = toDb (rms (res.audio, a, len, 0)) - toDb (rms (res.audio, a, len, 1));
            bal << fmt (db, 1) << " ";
            alternates = alternates && (k % 2 == 0 ? db > 2.0f : db < -2.0f);
        }
        r.check (alternates, "Stutter Auto-Pan: Balance springt je Wiederholung (dB L-R: " + bal.trim() + ")");

        s.panMode = 0;
        s.filterMode = 1;
        s.filterEndHz = 1500.0f;
        const auto lp = hype::renderStutter (clip, t, s).audio;
        auto band = [] (const Buffer& b, int a, int len, bool high)
        {
            // einfacher Bandteiler: einpoliger Tiefpass bei 4 kHz (Höhen = Rest) bzw. 300 Hz (Bässe)
            const float hz = high ? 4000.0f : 300.0f;
            const float k = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hz / (float) sr);
            float z = 0.0f, e = 0.0f;
            for (int i = a - 2000; i < a + len; ++i)
            {
                const float x = b.getSample (0, i);
                z += k * (x - z);
                const float y = high ? x - z : z;
                if (i >= a) e += y * y;
            }
            return std::sqrt (e / (float) len);
        };
        const int first = s0 + 300, last = s0 + 7 * step + 300, len = 3600;
        const float hiDrop = toDb (band (lp, first, len, true)) - toDb (band (lp, last, len, true));
        const float loDrop = toDb (band (lp, first, len, false)) - toDb (band (lp, last, len, false));
        r.check (hiDrop > 10.0f, "Stutter Tiefpass-Sweep: Höhen > 4 kHz am Ende " + fmt (hiDrop, 1) + " dB leiser (> 10 dB)");
        r.check (loDrop < 4.0f, "Stutter Tiefpass-Sweep: Bässe < 300 Hz bleiben (" + fmt (loDrop, 1) + " dB)");
    }

    //--- Riser-Extras: Gap vor dem Drop ------------------------------------------------
    {
        hype::RiserSettings s;
        s.withPhrase = false;
        s.extras = true;
        s.gapBeats = 0.25;   // 1/16
        const auto res = hype::renderRiser (phrase (0.25, 1.0, 2.0), t, s);
        r.check (peak (res.audio, res.phraseStart - 5900, 5900) < 1.0e-6f && rmsAt (res.audio, res.phraseStart - 9000, 2400) > 1.0e-3f,
                 "Riser Gap 1/16: Stille direkt vor der Phrase, davor Swell");
        r.check (res.phraseStart == res.clipStart + hype::findOnset (phrase (0.25, 1.0, 2.0), sr), "Riser Gap: Phrase bleibt an ihrer Stelle");
    }

    //--- Impacts ------------------------------------------------------------------------
    {
        bool deterministic = true, differs = true, finite = true, level = true, length = true;
        for (int type = 0; type < 5; ++type)
        {
            hype::ImpactSettings s;
            s.type = type;
            s.seed = 7;
            const auto a = hype::renderImpact (t, s);
            const auto b = hype::renderImpact (t, s);
            s.seed = 8;
            const auto c = hype::renderImpact (t, s);
            s.seed = 7; s.extras = true; s.sub = 1.0f; s.decay = 1.0f; s.width = 2.0f;
            finite = finite && allFinite (hype::renderImpact (t, s));
            s.extras = false;
            deterministic = deterministic && identical (a, b);
            differs = differs && ! identical (a, c);
            finite = finite && allFinite (a) && allFinite (c);
            level = level && near (peakDb (a), -1.0f, 0.05f);
            length = length && a.getNumSamples() == bar;
        }
        r.check (deterministic, "Impacts: gleicher Seed = gleiches Ergebnis (alle 5 Arten)");
        r.check (differs, "Impacts: anderer Seed = anderes Ergebnis");
        r.check (finite, "Impacts: keine ungültigen Werte");
        r.check (level, "Impacts: Spitze -1 dBFS");
        r.check (length, "Impacts: Länge 1 Takt bei 120 BPM");

        hype::ImpactSettings up;
        up.type = 1;
        const auto u = hype::renderImpact (t, up);
        r.check (rmsAt (u, bar - 4800, 4000) > 4.0f * rmsAt (u, 0, 4800), "Uplifter steigt bis zur Eins");
    }

    //--- Tape, Reverse, Throw, Glitch -------------------------------------------------------
    {
        const auto clip = phrase (0.1, 1.7, 2.0);
        const int n = clip.getNumSamples();

        hype::TapeSettings tp;
        tp.beats = 2.0;
        const auto stop = hype::renderTape (clip, t, tp);
        r.check (stop.getNumSamples() == n && allFinite (stop), "Tape Stop: Länge gleich, keine ungültigen Werte");
        r.check (rmsAt (stop, n - 1200, 1200) < 0.01f * rmsAt (clip, n - 48000 - 4800, 4800), "Tape Stop: am Ende fast still (unter -40 dB)");
        r.check (maxDiff (stop, 0, clip, 0, n - 48000 - 10) < 1.0e-6f, "Tape Stop: vor dem Stopp unverändert");
        tp.mode = 1;
        const auto start = hype::renderTape (clip, t, tp);
        r.check (maxDiff (start, 48000 + 10, clip, 48000 + 10, n - 48010) < 1.0e-6f, "Tape Start: nach dem Anlauf wieder synchron");

        hype::ReverseSettings rv;
        rv.verb = 0.0f;
        rv.fadeMs = 1.0f;
        const auto rev = hype::renderReverse (clip, t, rv);
        r.check (std::abs (rev.getSample (0, n / 2) - clip.getSample (0, n - 1 - n / 2)) < 1.0e-6f, "Reverse: Clip umgedreht");
        rv.verb = 0.6f;
        rv.mode = 2;
        r.check (allFinite (hype::renderReverse (clip, t, rv)), "Reverse je Schlag mit Hall: keine ungültigen Werte");

        hype::ThrowSettings th;
        const auto tr = hype::renderThrow (clip, t, th);
        r.check (tr.audio.getNumSamples() == n + 2 * bar, "Throw: Nachlauf 2 Takte");
        r.check (rmsAt (tr.audio, n + 4800, 48000) > 1.0e-3f, "Throw: Echo/Hall klingt nach dem Clip weiter");
        r.check (allFinite (tr.audio), "Throw: keine ungültigen Werte");

        hype::GlitchSettings gl;
        gl.seed = 3;
        const auto g1 = hype::renderGlitch (clip, t, gl);
        const auto g2 = hype::renderGlitch (clip, t, gl);
        gl.seed = 4;
        const auto g3 = hype::renderGlitch (clip, t, gl);
        r.check (identical (g1.audio, g2.audio) && ! identical (g1.audio, g3.audio), "Glitch: gleicher Seed = gleich, anderer Seed = anders");
        r.check (g1.audio.getNumSamples() == n && ! g1.changed.empty(), "Glitch: Länge gleich, Slices verändert");

        // Glitch verschieben: ein veränderter Slice wandert auf einen unveränderten
        {
            gl.seed = 3;
            int from = -1, to = -1;
            for (int i = 0; i < g1.slices; ++i)
            {
                const bool changed = std::find (g1.changed.begin(), g1.changed.end(), i * g1.grid) != g1.changed.end();
                if (changed && from < 0) from = i;
                if (! changed && to < 0 && i > 0) to = i;
            }
            bool moved = false;
            if (from >= 0 && to >= 0)
            {
                gl.moves = { { from, to } };
                const auto gm = hype::renderGlitch (clip, t, gl);
                const bool hasTo = std::find (gm.changed.begin(), gm.changed.end(), to * gm.grid) != gm.changed.end();
                const bool hasFrom = std::find (gm.changed.begin(), gm.changed.end(), from * gm.grid) != gm.changed.end();
                moved = hasTo && ! hasFrom && gm.changed.size() == g1.changed.size()
                     && maxDiff (gm.audio, from * gm.grid, clip, from * gm.grid, gm.grid) < 1.0e-6f;
                gl.moves.clear();
            }
            r.check (moved, "Glitch verschoben: Slice " + juce::String (from) + " -> " + juce::String (to) + ", alter Platz wieder original");
        }

        // Throw: nur der Wurf ist im wet-Puffer (vor dem Ziel still, Summe = trocken + nass)
        r.check (tr.wet.getNumSamples() == tr.audio.getNumSamples() && peak (tr.wet, 0, tr.target.start) < 1.0e-6f
                     && rmsAt (tr.wet, n + 4800, 48000) > 1.0e-3f,
                 "Throw: Wurf getrennt (vor dem Ziel still, Nachlauf klingt)");
    }

    //--- Export-Ausschnitt ----------------------------------------------------------------
    {
        const auto clip = phrase (0.25, 1.0, 2.0);
        const auto ex = hype::exportSlice (clip, 24000, 30000, 60000, sr);
        r.check (peak (ex, 0, 6000) < 1.0e-6f && rmsAt (ex, 8000, 4000) > 1.0e-3f && ex.getNumSamples() <= 36000,
                 "Export-Ausschnitt: vor dem Klang still, danach Klang, Länge begrenzt");
        hype::Buffer tail (2, 96000);
        tail.clear();
        for (int i = 0; i < 4800; ++i) tail.setSample (0, i, 0.5f), tail.setSample (1, i, 0.5f);
        const auto trimmed = hype::exportSlice (tail, 0, 0, 96000, sr);
        r.check (trimmed.getNumSamples() < 4800 + 2000, "Export: stiller Nachlauf abgeschnitten (" + juce::String (trimmed.getNumSamples()) + " Samples)");
    }

    //--- Keine NaN bei lautem Rauschen, Stille bleibt still -----------------------------
    {
        const auto loud = noise (2.0, sr, 1.0f);
        const auto quiet = silence (2.0, sr);
        bool finite = true, silent = true;
        for (const auto* in : { &loud, &quiet })
        {
            hype::RiserSettings rs; rs.pitchSemis = 12.0f; rs.tremDepth = 1.0f; rs.levelDb = 6.0f;
            rs.extras = true; rs.widen = 1.0f; rs.pump = 1.0f; rs.gapBeats = 1.0;
            hype::StutterSettings st; st.repeats = 16; st.pitchStep = 12.0f; st.ramp = -1.0f; st.gainDb = 6.0f;
            st.extras = true; st.panMode = 2; st.panWidth = 1.0f; st.filterMode = 2; st.filterEndHz = 8000.0f; st.resonance = 1.0f; st.monoAlternate = true;
            hype::TapeSettings tp; tp.mode = 2; tp.crunch = 1.0f; tp.extras = true; tp.wobble = 1.0f; tp.narrow = 1.0f;
            hype::ReverseSettings rv; rv.verb = 1.0f; rv.extras = true; rv.rise = 1.0f; rv.width = 2.0f;
            hype::ThrowSettings th; th.feedback = 0.95f; th.amount = 1.5f; th.extras = true; th.pingPong = false; th.dirt = 1.0f; th.width = 2.0f;
            hype::GlitchSettings gl; gl.chaos = 1.0f; gl.extras = true; gl.crush = 1.0f; gl.filter = 1.0f; gl.pan = 1.0f;
            const Buffer outs[] { hype::renderRiser (*in, t, rs).audio, hype::renderStutter (*in, t, st).audio, hype::renderTape (*in, t, tp),
                                  hype::renderReverse (*in, t, rv), hype::renderThrow (*in, t, th).audio, hype::renderGlitch (*in, t, gl).audio };
            for (const auto& o : outs)
            {
                finite = finite && allFinite (o);
                if (in == &quiet)
                    silent = silent && peak (o) < 1.0e-6f;
            }
        }
        r.check (finite, "Lautes Rauschen, Extremwerte: keine ungültigen Werte in allen Effekten");
        r.check (silent, "Stille bleibt in allen Effekten still");
    }

    //--- WAV-Export ---------------------------------------------------------------------
    {
        hype::RiserSettings s;
        const auto res = hype::renderRiser (phrase (0.25, 1.0, 2.0), t, s);
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fh-hype-fx-test.wav");
        const bool written = hype::writeWav (file, res.audio, sr);
        r.check (written && file.getSize() > 44, "WAV geschrieben (" + juce::String (file.getSize()) + " Bytes)");

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));
        const bool header = reader != nullptr && reader->numChannels == 2 && reader->sampleRate == sr && reader->bitsPerSample == 24
                            && reader->lengthInSamples == res.audio.getNumSamples();
        r.check (header, "WAV gültig: 2 Kanäle, 48 kHz, 24 Bit, richtige Länge");
        if (reader != nullptr)
        {
            Buffer back (2, (int) reader->lengthInSamples);
            reader->read (&back, 0, back.getNumSamples(), 0, true, true);
            r.check (maxDiff (back, 0, res.audio, 0, back.getNumSamples()) < 1.0e-4f, "WAV: Inhalt gleich dem Ergebnis (24 Bit genau)");
        }
        reader = nullptr;
        file.deleteFile();
    }

    return r.finish();
}
