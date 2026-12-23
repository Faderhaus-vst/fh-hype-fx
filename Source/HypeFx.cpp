#include "HypeFx.h"

using namespace juce;

namespace hype
{
namespace
{
    constexpr float twoPi = MathConstants<float>::twoPi;

    float dbToGain (float db) { return Decibels::decibelsToGain (db, -150.0f); }

    /** Linear interpolierter Lesezugriff, außerhalb 0. */
    float readAt (const float* x, int n, double pos)
    {
        if (pos < 0.0 || pos > (double) (n - 1))
            return 0.0f;
        const int i = (int) pos;
        const float f = (float) (pos - (double) i);
        const float a = x[i];
        const float b = i + 1 < n ? x[i + 1] : 0.0f;
        return a + f * (b - a);
    }

    /** Einpoliger Tiefpass. */
    struct OnePole
    {
        float z = 0.0f;
        float process (float x, float coeff) noexcept { z += coeff * (x - z); return z; }
        static float coeffFor (float hz, double sr) { return 1.0f - std::exp (-twoPi * jlimit (5.0f, (float) (sr * 0.49), hz) / (float) sr); }
    };

    float peakOf (const Buffer& b, int start = 0, int len = -1)
    {
        if (len < 0) len = b.getNumSamples() - start;
        float p = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
            if (len > 0) p = jmax (p, b.getMagnitude (c, start, len));
        return p;
    }

    /** Kurze Blenden an den Rändern eines Abschnitts (in place). */
    void edgeFades (Buffer& b, int start, int len, int fadeIn, int fadeOut)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            auto* d = b.getWritePointer (c);
            for (int i = 0; i < jmin (fadeIn, len); ++i)
                d[start + i] *= (float) (i + 1) / (float) (fadeIn + 1);
            for (int i = 0; i < jmin (fadeOut, len); ++i)
                d[start + len - 1 - i] *= (float) i / (float) fadeOut;
        }
    }

    int clampLen (double samples) { return jmax (1, (int) std::lround (samples)); }
}

//==============================================================================
const StringArray& rateChoices()      { static const StringArray a { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }; return a; }
double rateBeats (int i)              { static const double v[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 }; return v[jlimit (0, 5, i)]; }

const StringArray& lengthChoices()    { static const StringArray a { "choice.len.beat", "choice.len.halfBar", "choice.len.bar1", "choice.len.bar2", "choice.len.bar4" }; return a; }
double lengthBars (int i)             { static const double v[] { 0.25, 0.5, 1.0, 2.0, 4.0 }; return v[jlimit (0, 4, i)]; }

const StringArray& captureChoices()   { static const StringArray a { "choice.len.bar1", "choice.len.bar2", "choice.len.bar4", "choice.len.bar8" }; return a; }
double captureBars (int i)            { static const double v[] { 1.0, 2.0, 4.0, 8.0 }; return v[jlimit (0, 3, i)]; }

const StringArray& tapeLengthChoices(){ static const StringArray a { "1/8", "1/4", "1/2", "choice.len.bar1", "choice.len.bar2" }; return a; }
double tapeLengthBeats (int i)        { static const double v[] { 0.5, 1.0, 2.0, 4.0, 8.0 }; return v[jlimit (0, 4, i)]; }

const StringArray& throwTimeChoices() { static const StringArray a { "1/4", "1/4D", "1/8", "1/8D", "1/8T", "1/16" }; return a; }
double throwTimeBeats (int i)         { static const double v[] { 1.0, 1.5, 0.5, 0.75, 1.0 / 3.0, 0.25 }; return v[jlimit (0, 5, i)]; }

const StringArray& glitchGridChoices(){ static const StringArray a { "1/8", "1/16", "1/32" }; return a; }
double glitchGridBeats (int i)        { static const double v[] { 0.5, 0.25, 0.125 }; return v[jlimit (0, 2, i)]; }

const StringArray& tailChoices()      { static const StringArray a { "choice.len.bar1", "choice.len.bar2", "choice.len.bar4" }; return a; }
double tailBars (int i)               { static const double v[] { 1.0, 2.0, 4.0 }; return v[jlimit (0, 2, i)]; }

//==============================================================================
Buffer toStereo (const Buffer& in)
{
    Buffer out (2, jmax (0, in.getNumSamples()));
    if (in.getNumSamples() == 0 || in.getNumChannels() == 0)
    {
        out.clear();
        return out;
    }
    out.copyFrom (0, 0, in, 0, 0, in.getNumSamples());
    out.copyFrom (1, 0, in, jmin (1, in.getNumChannels() - 1), 0, in.getNumSamples());
    return out;
}

void applyReverb (Buffer& b, double sr, float size, float damping)
{
    if (b.getNumSamples() == 0)
        return;
    Reverb r;
    Reverb::Parameters p;
    p.roomSize = jlimit (0.0f, 1.0f, size);
    p.damping = jlimit (0.0f, 1.0f, damping);
    p.wetLevel = 1.0f;
    p.dryLevel = 0.0f;
    p.width = 1.0f;
    r.setSampleRate (sr);
    r.setParameters (p);
    r.reset();
    if (b.getNumChannels() >= 2)
        r.processStereo (b.getWritePointer (0), b.getWritePointer (1), b.getNumSamples());
    else
        r.processMono (b.getWritePointer (0), b.getNumSamples());
}

void applyWidth (Buffer& b, int start, int len, float width)
{
    if (b.getNumChannels() < 2 || std::abs (width - 1.0f) < 1.0e-4f)
        return;
    start = jlimit (0, b.getNumSamples(), start);
    len = jlimit (0, b.getNumSamples() - start, len);
    auto* l = b.getWritePointer (0, start);
    auto* r = b.getWritePointer (1, start);
    for (int i = 0; i < len; ++i)
    {
        const float m = 0.5f * (l[i] + r[i]), sd = 0.5f * (l[i] - r[i]) * width;
        l[i] = m + sd;
        r[i] = m - sd;
    }
}

void sanitise (Buffer& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        auto* d = b.getWritePointer (c);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float x = d[i];
            if (! std::isfinite (x)) x = 0.0f;
            if (std::abs (x) > 1.0f)   // weich über 1, hart bei 4
                x = std::copysign (jmin (4.0f, 1.0f + std::tanh (std::abs (x) - 1.0f) * 3.0f), x);
            d[i] = x;
        }
    }
}

void normalise (Buffer& b, float targetDb)
{
    const float p = peakOf (b);
    if (p > 1.0e-6f)
        b.applyGain (dbToGain (targetDb) / p);
}

Buffer exportSlice (const Buffer& in, int from, int soundFrom, int to, double sr)
{
    const int n = in.getNumSamples();
    from = jlimit (0, n, from);
    to = jlimit (from, n, to);
    soundFrom = jlimit (from, to, soundFrom);

    // leisen Nachlauf abschneiden (20 ms Rest, dann ausblenden)
    const float floor = dbToGain (-70.0f);
    int last = to;
    while (last > soundFrom)
    {
        bool loud = false;
        for (int c = 0; c < in.getNumChannels() && ! loud; ++c)
            loud = std::abs (in.getSample (c, last - 1)) > floor;
        if (loud) break;
        --last;
    }
    to = jmin (to, last + (int) (0.02 * sr));

    const int len = jmax (1, to - from);
    Buffer out (2, len);
    out.clear();
    for (int c = 0; c < 2; ++c)
        if (to > soundFrom)
            out.copyFrom (c, soundFrom - from, in, jmin (c, in.getNumChannels() - 1), soundFrom, to - soundFrom);
    const int body = to - soundFrom;
    if (body > 4)
        edgeFades (out, soundFrom - from, body, jmin (body / 4, (int) (0.002 * sr)), jmin (body / 4, (int) (0.01 * sr)));
    return out;
}

bool writeWav (const File& file, const Buffer& b, double sr)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    auto fos = std::make_unique<FileOutputStream> (file);
    if (! fos->openedOk())
        return false;
    std::unique_ptr<OutputStream> os (fos.release());
    WavAudioFormat wav;
    auto writer = wav.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (sr)
                                                                     .withNumChannels (b.getNumChannels())
                                                                     .withBitsPerSample (24));
    if (writer == nullptr)
        return false;
    return writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

//==============================================================================
// Analyse

std::vector<Segment> findWords (const Buffer& b, double sr)
{
    std::vector<Segment> out;
    const int n = b.getNumSamples();
    if (n == 0 || b.getNumChannels() == 0)
        return out;

    const int hop = jmax (1, (int) (sr * 0.005));
    const int frames = (n + hop - 1) / hop;
    std::vector<float> env ((size_t) frames, 0.0f);
    float peak = 0.0f;
    for (int f = 0; f < frames; ++f)
    {
        const int s = f * hop, len = jmin (hop, n - s);
        float e = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
            e = jmax (e, b.getRMSLevel (c, s, len));
        env[(size_t) f] = e;
        peak = jmax (peak, e);
    }
    if (peak < 1.0e-5f)
        return out;

    const float on = peak * dbToGain (-30.0f), off = peak * dbToGain (-42.0f), rise = peak * dbToGain (-18.0f);
    const int minGap = jmax (1, (int) (0.06 * sr / hop));
    bool inWord = false;
    int start = 0, quiet = 0;

    for (int f = 0; f < frames; ++f)
    {
        const float e = env[(size_t) f];
        if (! inWord)
        {
            if (e > on) { inWord = true; start = f; quiet = 0; }
        }
        else if (e < off)
        {
            if (++quiet >= minGap)
            {
                out.push_back ({ start * hop, (f - quiet + 1) * hop });
                inWord = false;
            }
        }
        else
        {
            quiet = 0;
            // deutlicher Anstieg aus einer Senke = neues Wort (gebundene Silben)
            if (f - start > 16 && f >= 6 && e > 3.0f * env[(size_t) (f - 6)] && env[(size_t) (f - 6)] < rise)
            {
                out.push_back ({ start * hop, (f - 4) * hop });
                start = f - 4;
            }
        }
    }
    if (inWord)
        out.push_back ({ start * hop, n });

    // Einsatz auf die Probe genau: erste Probe über einer Amplitudenschwelle ab einem Frame vorher
    float samplePeak = peakOf (b);
    const float thr = jmax (samplePeak * dbToGain (-30.0f), 1.0e-5f);
    for (auto& seg : out)
    {
        seg.end = jlimit (0, n, seg.end);
        const int from = jmax (0, seg.start - hop);
        for (int i = from; i < jmin (n, seg.start + 2 * hop); ++i)
        {
            float x = 0.0f;
            for (int c = 0; c < b.getNumChannels(); ++c)
                x = jmax (x, std::abs (b.getSample (c, i)));
            if (x >= thr) { seg.start = i; break; }
        }
        seg.end = jmax (seg.end, seg.start + 1);
    }
    return out;
}

int findOnset (const Buffer& b, double sr)
{
    const auto words = findWords (b, sr);
    return words.empty() ? 0 : words.front().start;
}

int snapToOnset (const Buffer& b, double sr, int position, double searchMs)
{
    const int range = (int) (searchMs * 0.001 * sr);
    int best = position, bestDist = range + 1;
    for (const auto& w : findWords (b, sr))
    {
        const int d = std::abs (w.start - position);
        if (d < bestDist) { best = w.start; bestDist = d; }
    }
    return jlimit (0, jmax (0, b.getNumSamples() - 1), best);
}

//==============================================================================
// Riser

RiserResult renderRiser (const Buffer& clipIn, const Timing& t, const RiserSettings& s)
{
    const auto clip = toStereo (clipIn);
    const int n = clip.getNumSamples();
    const double sr = t.sampleRate;

    RiserResult r;
    const int T = clampLen (s.bars * t.bar());
    const int onset = n > 0 ? findOnset (clip, sr) : 0;
    r.clipStart = T;
    r.swellStart = onset;
    r.phraseStart = T + onset;
    r.audio.setSize (2, jmax (1, s.withPhrase ? T + n : T + onset));
    r.audio.clear();
    if (n == 0)
        return r;

    const int grab = jlimit (1, jmax (1, n - onset), (int) (s.grabMs * 0.001f * sr));
    const int gap = s.extras ? (int) std::lround (jmax (0.0, s.gapBeats) * t.beat()) : 0;
    const int pre = jlimit (0, T - 1, (int) (s.preDelayMs * 0.001f * sr) + gap);
    const float phrasePeak = jmax (1.0e-4f, peakOf (clip, onset, n - onset));

    // 1. Phrasenanfang umdrehen, 2. Hall (nur nass), 3. Nachhall umdrehen -> Swell, der in die Phrase läuft
    Buffer work (2, grab + T);
    work.clear();
    const int fade = jmax (1, (int) (0.01 * sr));
    for (int c = 0; c < 2; ++c)
    {
        auto* w = work.getWritePointer (c);
        const auto* x = clip.getReadPointer (c);
        for (int i = 0; i < grab; ++i)
        {
            const int k = grab - 1 - i;   // Position in der Phrase
            const float g = jmin (1.0f, (float) (grab - k) / (float) fade);
            w[i] = x[onset + k] * g;
        }
    }
    applyReverb (work, sr, 0.55f + 0.45f * jlimit (0.0f, 1.0f, s.size), 0.3f);

    const int E = T - pre;   // Swell-Ende relativ zum Swell-Anfang
    Buffer swell (2, T);
    swell.clear();
    for (int c = 0; c < 2; ++c)
    {
        const auto* w = work.getReadPointer (c);
        auto* d = swell.getWritePointer (c);
        for (int j = 0; j < E; ++j)
            d[j] = w[grab + (E - 1 - j)];
    }

    // Tonhöhe steigt auf die Originalhöhe (am Ende Rate 1)
    if (s.pitchSemis > 0.01f && E > 1)
    {
        Buffer shifted (2, T);
        shifted.clear();
        for (int c = 0; c < 2; ++c)
        {
            const auto* x = swell.getReadPointer (c);
            auto* d = shifted.getWritePointer (c);
            double p = E - 1;
            for (int j = E - 1; j >= 0; --j)
            {
                d[j] = readAt (x, E, p);
                const double u = (double) j / (double) (E - 1);
                p -= std::pow (2.0, -s.pitchSemis * (1.0 - u) / 12.0);
            }
        }
        swell = std::move (shifted);
    }

    // Filterfahrt (Tiefpass öffnet bis Tone), Tremolo im Raster ab Phrasenbeginn, Einblenden
    {
        dsp::StateVariableTPTFilter<float> lp;
        lp.prepare ({ sr, 64, 2 });
        lp.setType (dsp::StateVariableTPTFilterType::lowpass);
        lp.setResonance (0.9f);
        const double tremLen = jmax (16.0, s.tremBeats * t.beat());
        const int fadeIn = jmax (1, (int) (0.15 * E));
        for (int j = 0; j < E; ++j)
        {
            if ((j & 31) == 0)
            {
                const float u = (float) j / (float) jmax (1, E - 1);
                const float hz = s.toneHz * std::pow (2.0f, -jlimit (0.0f, 1.0f, s.sweep) * 6.0f * (1.0f - u));
                lp.setCutoffFrequency (jlimit (40.0f, (float) (sr * 0.45), hz));
            }
            const double ph = std::fmod ((double) (E - j) / tremLen, 1.0);
            const float trem = 1.0f - s.tremDepth * (0.5f - 0.5f * std::cos (twoPi * (float) ph));
            const float in = j < fadeIn ? std::pow ((float) j / (float) fadeIn, 2.0f) : 1.0f;
            for (int c = 0; c < 2; ++c)
            {
                auto* d = swell.getWritePointer (c);
                d[j] = lp.processSample (c, d[j]) * trem * in;
            }
        }
        // letzte 2 ms vor dem Ende sanft schließen (kein Knack an der Phrase)
        edgeFades (swell, 0, E, 0, jmax (1, (int) ((gap > 0 ? 0.012 : 0.002) * sr)));
    }

    // Extras: Pumpen auf jedem Schlag (Raster ab Phrasenbeginn = T), Breite wächst von mono
    if (s.extras)
    {
        const double beatS = t.beat();
        const float pump = jlimit (0.0f, 1.0f, s.pump), widen = jlimit (0.0f, 1.0f, s.widen);
        auto* l = swell.getWritePointer (0);
        auto* rr = swell.getWritePointer (1);
        for (int j = 0; j < E; ++j)
        {
            float g = 1.0f;
            if (pump > 0.0f)
            {
                const double back = std::fmod ((double) (T - j), beatS);
                const double since = back < 1.0 ? 0.0 : beatS - back;
                g = 1.0f - pump * 0.85f * (float) std::exp (-since / (0.2 * beatS));
            }
            float side = 1.0f;
            if (widen > 0.0f)
            {
                const float u = (float) j / (float) jmax (1, E - 1);
                side = std::pow (u, 1.5f) * (1.0f + widen);
            }
            const float m = 0.5f * (l[j] + rr[j]), sd = 0.5f * (l[j] - rr[j]) * side;
            l[j] = (m + sd) * g;
            rr[j] = (m - sd) * g;
        }
    }

    const float p = peakOf (swell);
    if (p > 1.0e-7f)
        swell.applyGain (jmin (0.98f, phrasePeak * dbToGain (s.levelDb)) / p);

    for (int c = 0; c < 2; ++c)
        r.audio.copyFrom (c, onset, swell, c, 0, T);

    if (s.withPhrase)
        for (int c = 0; c < 2; ++c)
            r.audio.addFrom (c, T, clip, c, 0, n);

    sanitise (r.audio);
    return r;
}

//==============================================================================
// Stutter

StutterResult renderStutter (const Buffer& clipIn, const Timing& t, const StutterSettings& s)
{
    const auto clip = toStereo (clipIn);
    const int n = clip.getNumSamples();
    const double sr = t.sampleRate;
    StutterResult r;
    if (n == 0)
    {
        r.audio.setSize (2, 1);
        r.audio.clear();
        return r;
    }

    const int repeats = jlimit (1, 64, s.repeats);
    const double base = jmax (16.0, s.rateBeats * t.beat());
    const double f = repeats > 1 ? std::pow (2.0, -(double) jlimit (-1.0f, 1.0f, s.ramp) / (repeats - 1)) : 1.0;

    std::vector<int> pos ((size_t) repeats + 1, 0);
    std::vector<double> interval ((size_t) repeats);
    double acc = 0.0;
    for (int k = 0; k < repeats; ++k)
    {
        pos[(size_t) k] = (int) std::lround (acc);
        interval[(size_t) k] = base * std::pow (f, k);
        acc += interval[(size_t) k];
    }
    const int total = (int) std::lround (acc);
    const int s0 = jlimit (0, n - 1, s.sliceStart);

    const int outLen = s.insert ? n + total : jmax (n, s0 + total);
    r.audio.setSize (2, outLen);
    r.audio.clear();

    const float dry = jlimit (0.0f, 1.0f, s.dry);
    const int edge = jmax (1, (int) (0.003 * sr));
    for (int c = 0; c < 2; ++c)
    {
        const auto* x = clip.getReadPointer (c);
        auto* d = r.audio.getWritePointer (c);
        if (s.insert)
        {
            for (int i = 0; i < s0; ++i) d[i] = x[i];
            for (int i = s0; i < n; ++i) d[i + total] = x[i];
            for (int i = 0; i < total && s0 + i < n; ++i) d[s0 + i] += dry * x[s0 + i];
            // Naht beim Weiterlaufen weich
            for (int i = 0; i < edge && s0 + total + i < outLen; ++i) d[s0 + total + i] *= (float) i / (float) edge;
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                float g = 1.0f;
                if (i >= s0 && i < s0 + total)
                {
                    const int a = i - s0, b = s0 + total - 1 - i;
                    const float ramp = jmin (1.0f, (float) jmin (a, b) / (float) edge);
                    g = 1.0f + (dry - 1.0f) * ramp;
                }
                d[i] = x[i] * g;
            }
        }
    }

    Buffer rep (2, outLen);
    rep.clear();
    Random panRng (9973);
    const int fadeIn = jmax (1, (int) (0.0015 * sr));
    for (int k = 0; k < repeats; ++k)
    {
        // Extras: Pan je Wiederholung (Ping-Pong beginnt links), gerade Wiederholungen mono
        const float randomPan = panRng.nextFloat() * 2.0f - 1.0f;
        float gl = 1.0f, gr = 1.0f;
        bool mono = false;
        if (s.extras)
        {
            float pan = 0.0f;
            if (s.panMode == 1)      pan = (k % 2 == 0 ? -1.0f : 1.0f) * jlimit (0.0f, 1.0f, s.panWidth);
            else if (s.panMode == 2) pan = randomPan * jlimit (0.0f, 1.0f, s.panWidth);
            if (s.monoAlternate && k % 2 == 0) { mono = true; pan = 0.0f; }
            gl = jmin (1.0f, 1.0f - pan);
            gr = jmin (1.0f, 1.0f + pan);
        }
        const int start = s0 + pos[(size_t) k];
        const int len = jmax (8, (int) std::lround (interval[(size_t) k] * jlimit (0.05f, 1.0f, s.gate)));
        const double rate = std::pow (2.0, s.pitchStep * k / 12.0);
        const float gain = dbToGain (repeats > 1 ? s.gainDb * (float) k / (float) (repeats - 1) : 0.0f);
        const int fo = jlimit (1, jmax (1, len / 2), (int) (s.fadeMs * 0.001f * sr));
        const int fi = jmin (fadeIn, len / 4 + 1);
        r.hits.push_back (start);

        const auto* xl = clip.getReadPointer (0);
        const auto* xr = clip.getReadPointer (1);
        auto* dl = rep.getWritePointer (0);
        auto* dr = rep.getWritePointer (1);
        for (int i = 0; i < len && start + i < outLen; ++i)
        {
            const double sp = s0 + i * rate;
            if (sp > n - 1)
                break;
            float g = gain;
            if (i < fi) g *= (float) (i + 1) / (float) (fi + 1);
            if (i >= len - fo) g *= (float) (len - i) / (float) fo;
            float vl = readAt (xl, n, sp), vr = readAt (xr, n, sp);
            if (mono) vl = vr = 0.5f * (vl + vr);
            dl[start + i] += vl * g * gl;
            dr[start + i] += vr * g * gr;
        }
    }

    // Extras: Filterfahrt über die Wiederholungen (erreicht das Ende bei der letzten)
    if (s.extras && s.filterMode != 0)
    {
        dsp::StateVariableTPTFilter<float> sweep;
        sweep.prepare ({ sr, 64, 2 });
        sweep.setType (s.filterMode == 1 ? dsp::StateVariableTPTFilterType::lowpass : dsp::StateVariableTPTFilterType::highpass);
        sweep.setResonance (0.7071f + jlimit (0.0f, 1.0f, s.resonance) * 3.0f);
        const float from = s.filterMode == 1 ? 20000.0f : 20.0f;
        const float to = jlimit (20.0f, 20000.0f, s.filterEndHz);
        const int lastHit = pos[(size_t) (repeats - 1)];
        for (int i = s0; i < outLen; ++i)
        {
            if (((i - s0) & 31) == 0)
            {
                const float u = lastHit > 0 ? jlimit (0.0f, 1.0f, (float) (i - s0) / (float) lastHit) : 1.0f;
                sweep.setCutoffFrequency (jlimit (20.0f, (float) (sr * 0.45), from * std::pow (to / from, u)));
            }
            for (int c = 0; c < 2; ++c)
                rep.setSample (c, i, sweep.processSample (c, rep.getSample (c, i)));
        }
    }

    for (int c = 0; c < 2; ++c)
        r.audio.addFrom (c, 0, rep, c, 0, outLen);

    sanitise (r.audio);
    return r;
}

//==============================================================================
// Tape

Buffer renderTape (const Buffer& clipIn, const Timing& t, const TapeSettings& s)
{
    auto clip = toStereo (clipIn);
    const int n = clip.getNumSamples();
    if (n == 0)
        return clip;
    const double sr = t.sampleRate;
    const int L = jlimit (1, n, (int) std::lround (s.beats * t.beat()));
    const double expo = 1.0 + 3.0 * jlimit (0.0f, 1.0f, s.curve);
    Buffer out (clip);

    // Extras: Leiern (Tonhöhe schwankt beim Abbremsen), mono werden mit der Geschwindigkeit
    auto stopRate = [&] (int i, float u)
    {
        float rate = (float) std::pow (1.0 - u, expo);
        if (s.extras && s.wobble > 0.0f)
            rate *= 1.0f + jlimit (0.0f, 1.0f, s.wobble) * 0.12f * std::sin (twoPi * 4.5f * (float) (i / sr)) * (1.0f - rate);
        return jmax (0.0f, rate);
    };
    auto narrowAt = [&] (int idx, float rate)
    {
        const float w = 1.0f - jlimit (0.0f, 1.0f, s.narrow) * (1.0f - rate);
        const float l = out.getSample (0, idx), r = out.getSample (1, idx);
        const float m = 0.5f * (l + r), sd = 0.5f * (l - r) * w;
        out.setSample (0, idx, m + sd);
        out.setSample (1, idx, m - sd);
    };

    auto shape = [&] (int c, int i, float x, float rate, OnePole& lpState)
    {
        juce::ignoreUnused (c, i);
        const float hz = 20000.0f * std::pow (jmax (0.001f, rate), 1.0f + 3.0f * s.darken) + 120.0f;
        float y = lpState.process (x, OnePole::coeffFor (hz, sr));
        const float k = jlimit (0.0f, 1.0f, s.crunch) * (1.0f - rate);
        if (k > 0.0f)
            y = (1.0f - k) * y + k * std::tanh (3.0f * y) / std::tanh (3.0f);
        return y * jmin (1.0f, rate * 8.0f);
    };

    if (s.mode == 0 || s.mode == 2)   // Stop am Ende
    {
        const int start = n - L;
        for (int c = 0; c < 2; ++c)
        {
            const auto* x = clip.getReadPointer (c);
            auto* d = out.getWritePointer (c);
            OnePole lpState;
            double p = start;
            for (int i = 0; i < L; ++i)
            {
                const float u = (float) i / (float) L;
                const float rate = stopRate (i, u);
                d[start + i] = shape (c, i, readAt (x, n, p), rate, lpState);
                p += rate;
            }
        }
        if (s.extras && s.narrow > 0.0f)
            for (int i = 0; i < L; ++i)
                narrowAt (start + i, stopRate (i, (float) i / (float) L));
    }

    if (s.mode == 1 || s.mode == 2)   // Start am Anfang: läuft an und ist bei L wieder synchron
    {
        const int len = s.mode == 2 ? jmin (L, n / 2) : L;
        for (int c = 0; c < 2; ++c)
        {
            const auto* x = clip.getReadPointer (c);
            auto* d = out.getWritePointer (c);
            std::vector<float> tmp ((size_t) len);
            std::vector<float> rates ((size_t) len);
            double p = len;
            for (int i = len - 1; i >= 0; --i)
            {
                const float u = (float) i / (float) len;
                const float rate = (float) std::pow (u, expo);
                p -= rate;
                tmp[(size_t) i] = readAt (x, n, jmax (0.0, p));
                rates[(size_t) i] = rate;
            }
            OnePole lpState;
            for (int i = 0; i < len; ++i)
                d[i] = shape (c, i, tmp[(size_t) i], rates[(size_t) i], lpState);
        }
        if (s.extras && s.narrow > 0.0f)
            for (int i = 0; i < len; ++i)
                narrowAt (i, (float) std::pow ((float) i / (float) len, expo));
    }

    sanitise (out);
    return out;
}

//==============================================================================
// Reverse

Buffer renderReverse (const Buffer& clipIn, const Timing& t, const ReverseSettings& s)
{
    const auto clip = toStereo (clipIn);
    const int n = clip.getNumSamples();
    if (n == 0)
        return clip;
    const double sr = t.sampleRate;

    Buffer src (clip);
    if (s.verb > 0.001f)
    {
        Buffer wet (clip);
        applyReverb (wet, sr, 0.6f + 0.4f * s.size, 0.35f);
        const float pc = peakOf (clip), pw = peakOf (wet);
        if (pw > 1.0e-6f)
            wet.applyGain (pc / pw);
        for (int c = 0; c < 2; ++c)
            src.addFrom (c, 0, wet, c, 0, n, s.verb);
    }

    Buffer proc (src);
    const int fade = jmax (1, (int) (s.fadeMs * 0.001f * sr));

    auto reverseRange = [&] (int a, int b)
    {
        a = jlimit (0, n, a);
        b = jlimit (a, n, b);
        if (b - a < 2)
            return;
        for (int c = 0; c < 2; ++c)
        {
            const auto* x = src.getReadPointer (c);
            auto* d = proc.getWritePointer (c);
            for (int i = a; i < b; ++i)
                d[i] = x[b - 1 - (i - a)];
        }
        if (s.extras && s.rise > 0.0f)   // Tiefpass öffnet über dem Stück: rückwärts klingt es wie ein Anschwellen
            for (int c = 0; c < 2; ++c)
            {
                auto* d = proc.getWritePointer (c);
                OnePole lp;
                for (int i = a; i < b; ++i)
                {
                    const float u = (float) (i - a) / (float) (b - a);
                    const float hz = 20000.0f * std::pow (300.0f / 20000.0f, jlimit (0.0f, 1.0f, s.rise) * (1.0f - u));
                    d[i] = lp.process (d[i], OnePole::coeffFor (hz, sr));
                }
            }
        const int f = jmin (fade, (b - a) / 2);
        edgeFades (proc, a, b - a, f, f);
    };

    if (s.mode == 0)
        reverseRange (0, n);
    else if (s.mode == 1)
        reverseRange (s.selection.start, s.selection.end);
    else
    {
        const double beat = t.beat();
        for (double a = 0.0; a < n; a += beat)
            reverseRange ((int) std::lround (a), (int) std::lround (a + beat));
    }

    if (s.extras)
        applyWidth (proc, 0, n, jlimit (0.0f, 2.0f, s.width));

    Buffer out (clip);
    const float mix = jlimit (0.0f, 1.0f, s.mix);
    out.applyGain (1.0f - mix);
    for (int c = 0; c < 2; ++c)
        out.addFrom (c, 0, proc, c, 0, n, mix);
    sanitise (out);
    return out;
}

//==============================================================================
// Throw

ThrowResult renderThrow (const Buffer& clipIn, const Timing& t, const ThrowSettings& s)
{
    const auto clip = toStereo (clipIn);
    const int n = clip.getNumSamples();
    const double sr = t.sampleRate;
    ThrowResult r;
    if (n == 0)
    {
        r.audio.setSize (2, 1);
        r.audio.clear();
        return r;
    }

    Segment target { 0, n };
    if (s.lastWord)
    {
        const auto words = findWords (clip, sr);
        if (! words.empty())
            target = words.back();
    }
    else if (s.selection.end > s.selection.start)
        target = { jlimit (0, n - 1, s.selection.start), jlimit (1, n, s.selection.end) };
    target.end = jmax (target.end, target.start + 1);
    r.target = target;

    const int tail = clampLen (s.tailBars * t.bar());
    const int N = n + tail;
    r.audio.setSize (2, N);
    r.audio.clear();
    for (int c = 0; c < 2; ++c)
        r.audio.copyFrom (c, 0, clip, c, 0, n);

    // Sendung: nur der Zielabschnitt, weich ausgeschnitten
    Buffer send (2, N);
    send.clear();
    const int len = target.end - target.start;
    for (int c = 0; c < 2; ++c)
        send.copyFrom (c, target.start, clip, c, target.start, len);
    const int ef = jmin (len / 2, (int) (0.005 * sr));
    edgeFades (send, target.start, len, ef, ef);

    Buffer fx (2, N);
    fx.clear();
    const float lc = OnePole::coeffFor (s.lowCutHz, sr), hc = OnePole::coeffFor (s.highCutHz, sr);

    if (s.type == 0 || s.type == 2)   // Ping-Pong-Echo, Filter in der Schleife
    {
        const int D = jmax (1, (int) std::lround (s.timeBeats * t.beat()));
        const float fb = jlimit (0.0f, 0.95f, s.feedback);
        auto* eL = fx.getWritePointer (0);
        auto* eR = fx.getWritePointer (1);
        const auto* sL = send.getReadPointer (0);
        const auto* sR = send.getReadPointer (1);
        OnePole hpL, hpR, lpL, lpR;
        const bool straight = s.extras && ! s.pingPong;
        const float dirt = s.extras ? jlimit (0.0f, 1.0f, s.dirt) : 0.0f;
        for (int i = D; i < N; ++i)
        {
            float inL, inR;
            if (straight)
            {
                inL = sL[i - D] + fb * eL[i - D];
                inR = sR[i - D] + fb * eR[i - D];
            }
            else
            {
                inL = 0.5f * (sL[i - D] + sR[i - D]) + fb * eR[i - D];
                inR = fb * eL[i - D];
            }
            if (dirt > 0.0f)
            {
                inL = (1.0f - dirt) * inL + dirt * std::tanh (2.5f * inL) * 0.6f;
                inR = (1.0f - dirt) * inR + dirt * std::tanh (2.5f * inR) * 0.6f;
            }
            inL = lpL.process (inL - hpL.process (inL, lc), hc);
            inR = lpR.process (inR - hpR.process (inR, lc), hc);
            eL[i] = inL;
            eR[i] = inR;
        }
    }

    if (s.type == 1 || s.type == 2)
    {
        Buffer verb (send);
        applyReverb (verb, sr, 0.6f + 0.4f * s.size, 0.4f);
        for (int c = 0; c < 2; ++c)
        {
            auto* v = verb.getWritePointer (c);
            OnePole hp, lp;
            for (int i = 0; i < N; ++i)
                v[i] = lp.process (v[i] - hp.process (v[i], lc), hc);
        }
        const float pv = peakOf (verb), pe = peakOf (fx);
        const float scale = pv > 1.0e-6f ? (pe > 1.0e-6f ? pe / pv : 1.0f) : 0.0f;
        for (int c = 0; c < 2; ++c)
            fx.addFrom (c, 0, verb, c, 0, N, s.type == 2 ? scale * 0.8f : 1.0f);
    }

    if (s.extras)
        applyWidth (fx, 0, N, jlimit (0.0f, 2.0f, s.width));

    const float pt = peakOf (clip, target.start, len), pf = peakOf (fx);
    if (pf > 1.0e-6f)
        fx.applyGain (jlimit (0.0f, 1.5f, s.amount) * pt / pf);
    for (int c = 0; c < 2; ++c)
        r.audio.addFrom (c, 0, fx, c, 0, N);

    edgeFades (r.audio, 0, N, 0, jmin (N, (int) (0.05 * sr)));
    sanitise (r.audio);
    edgeFades (fx, 0, N, 0, jmin (N, (int) (0.05 * sr)));
    sanitise (fx);
    r.wet = std::move (fx);
    return r;
}

//==============================================================================
// Glitch

GlitchResult renderGlitch (const Buffer& clipIn, const Timing& t, const GlitchSettings& s)
{
    const auto clip = toStereo (clipIn);
    const int n = clip.getNumSamples();
    const double sr = t.sampleRate;
    GlitchResult r;
    r.audio = clip;
    if (n == 0)
        return r;

    const int g = jmax (64, (int) std::lround (s.gridBeats * t.beat()));
    r.grid = g;
    const int slices = (n + g - 1) / g;
    r.slices = slices;
    Random rng ((int64) s.seed * 7919 + 17);
    const int fade = jmax (1, (int) (0.002 * sr));
    Random fxRng ((int64) s.seed * 31 + 5);

    // 1. Entscheidungen je Slice nach Seed (pro Slice immer gleich viele Zufallszahlen: andere Regler
    //    verschieben die Folge nicht)
    struct Pick { int action = 0; int swapSource = 0; float rc = 1.0f, rf = 1.0f, rp = 1.0f, pf = 0.0f, pp = 0.0f; };
    std::vector<Pick> picks ((size_t) slices);
    for (int i = 0; i < slices; ++i)
    {
        const float roll = rng.nextFloat();
        const float pick = rng.nextFloat();
        const int other = rng.nextInt (slices);
        auto& p = picks[(size_t) i];
        if (roll < s.chaos)
        {
            const float wSwap = 0.45f, total = wSwap + s.repeat + s.reverse + s.pitch;
            float q = pick * total;
            if ((q -= wSwap) < 0.0f)          { p.action = 1; p.swapSource = other; }   // 1 tauschen
            else if ((q -= s.repeat) < 0.0f)  { p.action = 2; }                         // 2 wiederholen
            else if ((q -= s.reverse) < 0.0f) { p.action = 3; }                         // 3 umdrehen
            else                              { p.action = 4; }                         // 4 Oktave hoch
        }
        p.rc = fxRng.nextFloat(); p.rf = fxRng.nextFloat(); p.rp = fxRng.nextFloat();
        p.pf = fxRng.nextFloat(); p.pp = fxRng.nextFloat();
    }

    // 2. Von Hand verschobene Glitches: Slices tauschen ihre Entscheidung (der Effekt zieht mit um)
    for (const auto& m : s.moves)
        if (m.first >= 0 && m.first < slices && m.second >= 0 && m.second < slices && m.first != m.second)
            std::swap (picks[(size_t) m.first], picks[(size_t) m.second]);

    // 3. Anwenden. Wiederholen nimmt die Quelle des vorigen Slices, Umdrehen/Oktave den eigenen.
    int prevSource = 0;
    for (int i = 0; i < slices; ++i)
    {
        const auto& p = picks[(size_t) i];
        const int start = i * g, len = jmin (g, n - start);
        const int action = p.action;
        int source = i;
        if (action == 1) source = p.swapSource;
        if (action == 2) source = prevSource;
        if (action == 0)
        {
            prevSource = source;
            continue;
        }

        r.changed.push_back (start);
        const int srcStart = source * g;
        const int srcLen = jmin (g, n - srcStart);
        for (int c = 0; c < 2; ++c)
        {
            const auto* x = clip.getReadPointer (c);
            auto* d = r.audio.getWritePointer (c);
            for (int k = 0; k < len; ++k)
            {
                float v = 0.0f;
                if (action == 3)
                    v = k < srcLen ? x[srcStart + srcLen - 1 - k] : 0.0f;
                else if (action == 4)
                    v = x[srcStart + (2 * k) % jmax (1, srcLen)];
                else
                    v = k < srcLen ? x[srcStart + k] : 0.0f;
                d[start + k] = v;
            }
        }
        // Extras: Bitcrush, Zufallsfilter, Zufalls-Pan (Zufallszahlen gehören zur Entscheidung)
        const float rc = p.rc, rf = p.rf, rp = p.rp, pf = p.pf, pp = p.pp;
        if (s.extras)
        {
            if (rc < s.crush)
                for (int c = 0; c < 2; ++c)
                {
                    auto* d = r.audio.getWritePointer (c, start);
                    float held = 0.0f;
                    for (int k = 0; k < len; ++k)
                    {
                        if (k % 4 == 0) held = std::round (d[k] * 16.0f) / 16.0f;
                        d[k] = held;
                    }
                }
            if (rf < s.filter)
            {
                const bool high = pf > 0.5f;
                const float hz = high ? 900.0f + pf * 3000.0f : 400.0f + pf * 2400.0f;
                for (int c = 0; c < 2; ++c)
                {
                    auto* d = r.audio.getWritePointer (c, start);
                    OnePole lp;
                    for (int k = 0; k < len; ++k)
                    {
                        const float low = lp.process (d[k], OnePole::coeffFor (hz, sr));
                        d[k] = high ? d[k] - low : low;
                    }
                }
            }
            if (rp < s.pan)
            {
                const float pan = (pp * 2.0f - 1.0f) * 0.8f;
                r.audio.applyGain (0, start, len, jmin (1.0f, 1.0f - pan));
                r.audio.applyGain (1, start, len, jmin (1.0f, 1.0f + pan));
            }
        }
        edgeFades (r.audio, start, len, fade, fade);
        prevSource = source;
    }

    sanitise (r.audio);
    return r;
}

//==============================================================================
// Impacts

Buffer renderImpact (const Timing& t, const ImpactSettings& s)
{
    const double sr = t.sampleRate;
    const int L = clampLen (s.bars * t.bar());
    Buffer out (2, L);
    out.clear();
    Random rng ((int64) s.seed * 104729 + s.type * 31 + 3);
    const float tuneRatio = std::pow (2.0f, s.tune / 12.0f);
    const float character = jlimit (0.0f, 1.0f, s.character);
    const float tone = jlimit (0.0f, 1.0f, s.tone);
    const float secs = (float) (L / sr);

    auto noise = [] (Random& r) { return r.nextFloat() * 2.0f - 1.0f; };
    auto drive = [character] (float x) { const float k = 1.0f + character * 7.0f; return std::tanh (x * k) / std::tanh (k); };

    auto* l = out.getWritePointer (0);
    auto* rr = out.getWritePointer (1);

    switch (s.type)
    {
        case 0:   // Boom: Sub mit Tonhöhen-Sturz, Klick, Drive
        {
            const float f0 = 44.0f * tuneRatio * (1.0f + (rng.nextFloat() - 0.5f) * 0.08f);
            const float drop = 0.04f + rng.nextFloat() * 0.05f;
            const float decay = jmax (0.25f, secs * (0.35f + rng.nextFloat() * 0.15f));
            const float clickLp = OnePole::coeffFor (1500.0f + tone * 9000.0f, sr);
            OnePole clickL, clickR;
            Random nr (rng.nextInt());
            float phase = 0.0f;
            for (int i = 0; i < L; ++i)
            {
                const float tt = (float) (i / sr);
                const float f = f0 * (1.0f + 3.5f * std::exp (-tt / drop));
                phase += twoPi * f / (float) sr;
                if (phase > twoPi) phase -= twoPi;
                const float env = std::exp (-tt / decay);
                const float body = std::sin (phase) + 0.25f * character * std::sin (2.0f * phase);
                const float clickEnv = std::exp (-tt / 0.004f);
                const float cl = clickL.process (noise (nr), clickLp) * clickEnv * 1.5f;
                const float cr = clickR.process (noise (nr), clickLp) * clickEnv * 1.5f;
                l[i] = drive (body * env * 0.9f) + cl;
                rr[i] = drive (body * env * 0.9f) + cr;
            }
            break;
        }

        case 1:   // Uplifter: Rauschen mit steigendem Bandpass + steigender Ton
        case 2:   // Downlifter: dasselbe rückwärts in der Zeit
        {
            const bool up = s.type == 1;
            dsp::StateVariableTPTFilter<float> bp;
            bp.prepare ({ sr, 64, 2 });
            bp.setType (dsp::StateVariableTPTFilterType::bandpass);
            bp.setResonance (0.8f + character * 3.0f);
            const float lo = 150.0f * tuneRatio, hi = (2500.0f + tone * 12000.0f) * tuneRatio;
            const float curve = 1.5f + rng.nextFloat() * 1.5f;
            Random nl (rng.nextInt()), nrn (rng.nextInt());
            float phase = 0.0f;
            const float toneLevel = 0.15f + 0.35f * character;
            for (int i = 0; i < L; ++i)
            {
                float u = (float) i / (float) L;
                if (! up) u = 1.0f - u;
                if ((i & 31) == 0)
                    bp.setCutoffFrequency (jlimit (40.0f, (float) (sr * 0.45), lo * std::pow (hi / lo, std::pow (u, curve * 0.6f))));
                const float env = std::pow (u, curve);
                const float f = (180.0f + 1400.0f * u * u) * tuneRatio;
                phase += twoPi * f / (float) sr;
                if (phase > twoPi) phase -= twoPi;
                const float saw = (phase / MathConstants<float>::pi) - 1.0f;
                l[i] = (bp.processSample (0, noise (nl)) * 2.5f + saw * toneLevel * u) * env;
                rr[i] = (bp.processSample (1, noise (nrn)) * 2.5f + saw * toneLevel * u) * env;
            }
            if (! up)   // Downlifter: dazu ein Sub-Sturz am Anfang
            {
                float sp = 0.0f;
                for (int i = 0; i < L; ++i)
                {
                    const float tt = (float) (i / sr);
                    sp += twoPi * (40.0f + 90.0f * std::exp (-tt / 0.25f)) * tuneRatio / (float) sr;
                    const float sub = std::sin (sp) * std::exp (-tt / jmax (0.2f, secs * 0.3f)) * 0.8f * character;
                    l[i] += sub;
                    rr[i] += sub;
                }
            }
            break;
        }

        case 3:   // Swell: becken-artiger Rückwärts-Schwall (metallische Teiltöne + Rauschen)
        {
            constexpr int partials = 10;
            float freq[partials], ph[partials], amp[partials];
            for (int k = 0; k < partials; ++k)
            {
                freq[k] = (320.0f + rng.nextFloat() * 1400.0f) * tuneRatio;
                ph[k] = rng.nextFloat() * twoPi;
                amp[k] = 0.4f + rng.nextFloat() * 0.6f;
            }
            const float hpCoeff = OnePole::coeffFor (2500.0f + tone * 5000.0f, sr);
            OnePole hl, hr;
            Random nl (rng.nextInt()), nrn (rng.nextInt());
            const float tau = jmax (0.05f, secs * (0.22f + 0.1f * rng.nextFloat()));
            for (int i = 0; i < L; ++i)
            {
                float metal = 0.0f;
                for (int k = 0; k < partials; ++k)
                {
                    ph[k] += twoPi * freq[k] / (float) sr;
                    if (ph[k] > twoPi) ph[k] -= twoPi;
                    metal += amp[k] * (std::sin (ph[k]) > 0.0f ? 1.0f : -1.0f);   // Rechteck = viele Obertöne
                }
                metal *= 0.12f;
                const float env = std::exp (-(float) (L - 1 - i) / (float) sr / tau);
                const float xl = metal * (0.4f + character * 0.6f) + noise (nl) * 0.6f;
                const float xr = metal * (0.4f + character * 0.6f) + noise (nrn) * 0.6f;
                l[i] = (xl - hl.process (xl, hpCoeff)) * env;
                rr[i] = (xr - hr.process (xr, hpCoeff)) * env;
            }
            break;
        }

        default:  // Hit: Schlag mit Körper und langer Fahne
        {
            const float f0 = 70.0f * tuneRatio * (1.0f + (rng.nextFloat() - 0.5f) * 0.1f);
            const float lp = OnePole::coeffFor (800.0f + tone * 10000.0f, sr);
            OnePole nlp, nrp;
            Random nl (rng.nextInt()), nrn (rng.nextInt());
            float phase = 0.0f;
            for (int i = 0; i < L; ++i)
            {
                const float tt = (float) (i / sr);
                phase += twoPi * f0 * (1.0f + 1.5f * std::exp (-tt / 0.03f)) / (float) sr;
                if (phase > twoPi) phase -= twoPi;
                const float body = std::sin (phase) * std::exp (-tt / 0.35f);
                const float crack = std::exp (-tt / (0.03f + 0.05f * character));
                l[i] = drive (body + nlp.process (noise (nl), lp) * crack * 1.8f);
                rr[i] = drive (body + nrp.process (noise (nrn), lp) * crack * 1.8f);
            }
            break;
        }
    }

    // Raum
    if (s.space > 0.001f)
    {
        Buffer wet (out);
        applyReverb (wet, sr, s.extras ? 0.6f + 0.4f * jlimit (0.0f, 1.0f, s.decay) : 0.75f + 0.25f * s.space, 0.45f - 0.3f * tone);
        // Hall ohne Sub (sonst matscht der Boom): Hochpass 250 Hz auf dem nassen Signal
        const float hp = OnePole::coeffFor (250.0f, sr);
        for (int c = 0; c < 2; ++c)
        {
            auto* w = wet.getWritePointer (c);
            OnePole low;
            for (int i = 0; i < L; ++i)
                w[i] -= low.process (w[i], hp);
        }
        const float po = peakOf (out), pw = peakOf (wet);
        if (pw > 1.0e-6f)
            for (int c = 0; c < 2; ++c)
                out.addFrom (c, 0, wet, c, 0, L, s.space * 0.8f * po / pw);
    }

    // Extras: Sub-Schicht (fallend bei Boom/Hit/Downlifter, steigend bei Uplifter/Swell), Stereobreite
    if (s.extras && s.sub > 0.0f)
    {
        const bool rising = s.type == 1 || s.type == 3;
        const float peakNow = jmax (1.0e-4f, peakOf (out));
        float ph = 0.0f;
        for (int i = 0; i < L; ++i)
        {
            const float tt = (float) (i / sr), u = (float) i / (float) L;
            const float f = 45.0f * tuneRatio * (rising ? 1.0f + 0.3f * u : 1.0f + 1.5f * std::exp (-tt / 0.05f));
            ph += twoPi * f / (float) sr;
            if (ph > twoPi) ph -= twoPi;
            const float env = rising ? u * u * u : std::exp (-tt / jmax (0.15f, secs * 0.35f));
            const float v = std::sin (ph) * env * jlimit (0.0f, 1.0f, s.sub) * peakNow;
            l[i] += v;
            rr[i] += v;
        }
    }
    if (s.extras)
        applyWidth (out, 0, L, jlimit (0.0f, 2.0f, s.width));

    // Enden: Riser-artige enden hart auf der Eins, Rest blendet aus
    const bool endsOnOne = s.type == 1 || s.type == 3;
    edgeFades (out, 0, L, jmax (1, (int) (0.0005 * sr)), (int) ((endsOnOne ? 0.002 : 0.05) * sr));
    sanitise (out);
    normalise (out, -1.0f);
    return out;
}

//==============================================================================
Buffer makeDemoClip (const Timing& t, double bars)
{
    const double sr = t.sampleRate;
    const int n = clampLen (bars * t.bar());
    Buffer b (2, n);
    b.clear();

    // Silben: Beginn (Viertel), Länge (Viertel), Halbton über A3, Vokal
    struct Syl { double at, len; int semi; int vowel; };
    const Syl syl[] { { 0.5, 0.45, 3, 0 }, { 1.0, 0.4, 5, 1 }, { 1.5, 0.9, 7, 2 }, { 3.0, 0.35, 5, 0 },
                      { 3.5, 0.35, 3, 1 }, { 4.5, 0.4, 0, 2 }, { 5.0, 1.2, 2, 0 }, { 6.75, 0.8, 3, 1 } };
    const float formants[3][2] { { 730.0f, 1090.0f }, { 530.0f, 1840.0f }, { 300.0f, 870.0f } };

    for (const auto& s : syl)
    {
        const int start = t.samples (s.at), len = t.samples (s.len);
        if (start >= n)
            continue;
        const float f0 = 220.0f * std::pow (2.0f, (float) s.semi / 12.0f);
        dsp::StateVariableTPTFilter<float> f1, f2;
        f1.prepare ({ sr, 64, 1 }); f2.prepare ({ sr, 64, 1 });
        f1.setType (dsp::StateVariableTPTFilterType::bandpass); f2.setType (dsp::StateVariableTPTFilterType::bandpass);
        f1.setCutoffFrequency (formants[s.vowel][0]); f2.setCutoffFrequency (formants[s.vowel][1]);
        f1.setResonance (4.0f); f2.setResonance (5.0f);
        float phase = 0.0f;
        for (int i = 0; i < len && start + i < n; ++i)
        {
            const float tt = (float) (i / sr);
            const float vib = 1.0f + 0.012f * std::sin (twoPi * 5.5f * tt) * jmin (1.0f, tt * 3.0f);
            phase += f0 * vib / (float) sr;
            phase -= std::floor (phase);
            const float saw = 2.0f * phase - 1.0f;
            const float env = jmin (1.0f, tt / 0.015f) * jmin (1.0f, (float) (len - i) / (float) (0.06 * sr));
            const float v = (f1.processSample (0, saw) * 0.9f + f2.processSample (0, saw) * 0.6f) * env;
            b.addSample (0, start + i, v);
            b.addSample (1, start + i, v * 0.96f);
        }
    }
    normalise (b, -3.0f);
    return b;
}
}
