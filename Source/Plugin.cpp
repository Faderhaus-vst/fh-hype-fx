#include "HypeProcessor.h"
#include "HypeEditor.h"

using namespace juce;

namespace
{
    constexpr double ringSeconds = 40.0;
    constexpr double maxClipSeconds = 32.0;

    float dbToGain (float db) { return Decibels::decibelsToGain (db, -150.0f); }
}

const StringArray& HypeProcessor::pageKeys()
{
    static const StringArray keys { "page.riser", "page.stutter", "page.tape", "page.reverse", "page.throw", "page.glitch", "page.impact" };
    return keys;
}

HypeProcessor::HypeProcessor() : pb::Processor (createLayout())
{
    startTimerHz (30);
}

HypeProcessor::~HypeProcessor()
{
    stopTimer();
}

pb::Layout HypeProcessor::createLayout()
{
    using namespace hype;
    pb::Layout l;

    // Allgemein
    l.add (pb::choiceParam ("page", "param.page", pageKeys(), 0));
    l.add (pb::choiceParam ("capBars", "param.capBars", captureChoices(), 1));
    l.add (pb::boolParam ("loop", "param.loop", true));
    l.add (pb::dbParam ("preview", "param.preview", -24.0f, 6.0f, 0.0f));

    // Riser
    l.add (pb::choiceParam ("rsLen", "param.rsLen", lengthChoices(), 2));
    l.add (pb::msParam ("rsGrab", "param.rsGrab", 50.0f, 2000.0f, 400.0f));
    l.add (pb::floatParam ("rsPre", "param.rsPre", 0.0f, 500.0f, 0.0f, "ms", 0.0f, 0));
    l.add (pb::percentParam ("rsSize", "param.rsSize", 0.8f));
    l.add (pb::hzParam ("rsTone", "param.rsTone", 1000.0f, 20000.0f, 12000.0f));
    l.add (pb::percentParam ("rsSweep", "param.rsSweep", 0.6f));
    l.add (pb::floatParam ("rsPitch", "param.rsPitch", 0.0f, 12.0f, 0.0f, "st", 0.0f, 1));
    l.add (pb::percentParam ("rsTrem", "param.rsTrem", 0.0f));
    l.add (pb::choiceParam ("rsTremRate", "param.rsTremRate", rateChoices(), 3));
    l.add (pb::floatParam ("rsLevel", "param.rsLevel", -24.0f, 6.0f, 0.0f, "dB", 0.0f, 1));
    l.add (pb::boolParam ("rsPhrase", "param.rsPhrase", true));
    l.add (pb::boolParam ("rsFx", "param.rsFx", true));
    l.add (pb::percentParam ("rsWiden", "param.rsWiden", 0.6f));
    l.add (pb::choiceParam ("rsGap", "param.rsGap", { "choice.off", "1/16", "1/8", "1/4" }, 1));
    l.add (pb::percentParam ("rsPump", "param.rsPump", 0.0f));

    // Stutter
    l.add (pb::choiceParam ("stRate", "param.stRate", rateChoices(), 3));
    l.add (pb::floatParam ("stRepeats", "param.stRepeats", 1.0f, 16.0f, 4.0f, {}, 0.0f, 0));
    l.add (pb::floatParam ("stRamp", "param.stRamp", -100.0f, 100.0f, 0.0f, "%", 0.0f, 0));
    l.add (pb::floatParam ("stPitch", "param.stPitch", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1));
    l.add (pb::floatParam ("stFade", "param.stFade", 1.0f, 50.0f, 5.0f, "ms", 0.0f, 0));
    l.add (pb::percentParam ("stGate", "param.stGate", 0.85f));
    l.add (pb::floatParam ("stGain", "param.stGain", -24.0f, 6.0f, 0.0f, "dB", 0.0f, 1));
    l.add (pb::percentParam ("stDry", "param.stDry", 0.0f));
    l.add (pb::choiceParam ("stMode", "param.stMode", { "choice.stMode.replace", "choice.stMode.insert" }, 0));
    l.add (pb::boolParam ("stFx", "param.stFx", true));
    l.add (pb::choiceParam ("stPan", "param.stPan", { "choice.off", "choice.pan.pingpong", "choice.pan.random" }, 1));
    l.add (pb::percentParam ("stPanW", "param.stPanW", 0.4f));
    l.add (pb::choiceParam ("stFilt", "param.stFilt", { "choice.off", "choice.filt.lp", "choice.filt.hp" }, 1));
    l.add (pb::hzParam ("stFiltEnd", "param.stFiltEnd", 200.0f, 20000.0f, 1500.0f));
    l.add (pb::percentParam ("stRes", "param.stRes", 0.25f));
    l.add (pb::boolParam ("stMono", "param.stMono", false));

    // Tape
    l.add (pb::choiceParam ("tpMode", "param.tpMode", { "choice.tpMode.stop", "choice.tpMode.start", "choice.tpMode.both" }, 0));
    l.add (pb::choiceParam ("tpLen", "param.tpLen", tapeLengthChoices(), 2));
    l.add (pb::percentParam ("tpCurve", "param.tpCurve", 0.5f));
    l.add (pb::percentParam ("tpDarken", "param.tpDarken", 0.5f));
    l.add (pb::percentParam ("tpCrunch", "param.tpCrunch", 0.2f));
    l.add (pb::boolParam ("tpFx", "param.tpFx", true));
    l.add (pb::percentParam ("tpWobble", "param.tpWobble", 0.3f));
    l.add (pb::percentParam ("tpNarrow", "param.tpNarrow", 0.6f));

    // Reverse
    l.add (pb::choiceParam ("rvMode", "param.rvMode", { "choice.rvMode.whole", "choice.rvMode.selection", "choice.rvMode.beats" }, 0));
    l.add (pb::percentParam ("rvVerb", "param.rvVerb", 0.3f));
    l.add (pb::percentParam ("rvSize", "param.rvSize", 0.7f));
    l.add (pb::floatParam ("rvFade", "param.rvFade", 1.0f, 50.0f, 8.0f, "ms", 0.0f, 0));
    l.add (pb::percentParam ("rvMix", "param.rvMix", 1.0f));
    l.add (pb::boolParam ("rvFx", "param.rvFx", true));
    l.add (pb::percentParam ("rvRise", "param.rvRise", 0.4f));
    l.add (pb::floatParam ("rvWidth", "param.rvWidth", 0.0f, 200.0f, 130.0f, "%", 100.0f, 0));

    // Throw
    l.add (pb::choiceParam ("thType", "param.thType", { "choice.thType.echo", "choice.thType.verb", "choice.thType.both" }, 2));
    l.add (pb::choiceParam ("thTarget", "param.thTarget", { "choice.thTarget.lastWord", "choice.thTarget.selection" }, 0));
    l.add (pb::choiceParam ("thTime", "param.thTime", throwTimeChoices(), 3));
    l.add (pb::choiceParam ("thTail", "param.thTail", tailChoices(), 1));
    l.add (pb::percentParam ("thFeedback", "param.thFeedback", 0.55f));
    l.add (pb::percentParam ("thSize", "param.thSize", 0.75f));
    l.add (pb::hzParam ("thLowCut", "param.thLowCut", 20.0f, 2000.0f, 300.0f));
    l.add (pb::hzParam ("thHighCut", "param.thHighCut", 1000.0f, 20000.0f, 9000.0f));
    l.add (pb::percentParam ("thAmount", "param.thAmount", 0.8f));
    l.add (pb::boolParam ("thFx", "param.thFx", true));
    l.add (pb::boolParam ("thPing", "param.thPing", true));
    l.add (pb::floatParam ("thWidth", "param.thWidth", 0.0f, 200.0f, 130.0f, "%", 100.0f, 0));
    l.add (pb::percentParam ("thDirt", "param.thDirt", 0.2f));

    // Glitch
    l.add (pb::choiceParam ("glGrid", "param.glGrid", glitchGridChoices(), 1));
    l.add (pb::percentParam ("glChaos", "param.glChaos", 0.5f));
    l.add (pb::percentParam ("glReverse", "param.glReverse", 0.25f));
    l.add (pb::percentParam ("glRepeat", "param.glRepeat", 0.35f));
    l.add (pb::percentParam ("glPitch", "param.glPitch", 0.15f));
    l.add (pb::floatParam ("glSeed", "param.glSeed", 1.0f, 999.0f, 1.0f, {}, 0.0f, 0));
    l.add (pb::boolParam ("glFx", "param.glFx", true));
    l.add (pb::percentParam ("glCrush", "param.glCrush", 0.25f));
    l.add (pb::percentParam ("glFilter", "param.glFilter", 0.3f));
    l.add (pb::percentParam ("glPan", "param.glPan", 0.3f));

    // Impact
    l.add (pb::choiceParam ("imType", "param.imType", { "choice.imType.boom", "choice.imType.uplifter", "choice.imType.downlifter",
                                                        "choice.imType.swell", "choice.imType.hit" }, 0));
    l.add (pb::choiceParam ("imLen", "param.imLen", lengthChoices(), 2));
    l.add (pb::floatParam ("imTune", "param.imTune", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1));
    l.add (pb::percentParam ("imChar", "param.imChar", 0.4f));
    l.add (pb::percentParam ("imTone", "param.imTone", 0.5f));
    l.add (pb::percentParam ("imSpace", "param.imSpace", 0.4f));
    l.add (pb::floatParam ("imSeed", "param.imSeed", 1.0f, 999.0f, 1.0f, {}, 0.0f, 0));
    l.add (pb::boolParam ("imFx", "param.imFx", true));
    l.add (pb::percentParam ("imDecay", "param.imDecay", 0.6f));
    l.add (pb::percentParam ("imSub", "param.imSub", 0.3f));
    l.add (pb::floatParam ("imWidth", "param.imWidth", 0.0f, 200.0f, 120.0f, "%", 100.0f, 0));
    return l;
}

AudioProcessorEditor* HypeProcessor::createEditor() { return new HypeEditor (*this); }

//==============================================================================
// Audio-Thread

void HypeProcessor::prepareDsp (double newSampleRate, int, int)
{
    sr = newSampleRate;
    ringLen = jmax (1, (int) (ringSeconds * sr));
    ring.setSize (2, ringLen);
    ring.clear();
    overviewLen = jmax (1, ringLen / overviewHop);
    overview.assign ((size_t) overviewLen, 0.0f);
    overviewWritten.store (0);
    overviewPeak = 0.0f;
    overviewCount = 0;
    written.store (0);
    armState.store (0);
    previewGain.reset (sr, 0.03);
    previewPos = -1;
    previewDelay = 0;
}

void HypeProcessor::processDsp (AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    const int chans = buffer.getNumChannels();
    if (n == 0 || chans == 0 || ring.getNumSamples() < ringLen)
        return;

    double bpm = 120.0, ppq = 0.0, barPpq = 0.0;
    int num = 4, den = 4;
    bool playing = false;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = jlimit (30.0, 300.0, *b);
            if (auto ts = pos->getTimeSignature()) { num = jmax (1, ts->numerator); den = jmax (1, ts->denominator); }
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) ppq = *q;
            const double barLen = num * 4.0 / den;
            if (auto lb = pos->getPpqPositionOfLastBarStart()) barPpq = *lb;
            else barPpq = std::floor (ppq / barLen) * barLen;
        }
    const double barLenPpq = num * 4.0 / den;
    const double ppqPerSample = bpm / 60.0 / sr;

    // Samples bis zum nächsten Taktstrich ab Probe i (0, wenn genau auf dem Strich)
    auto samplesToBar = [&] (int i) -> int64
    {
        const double at = ppq + i * ppqPerSample;
        double inBar = std::fmod (at - barPpq, barLenPpq);
        if (inBar < 0.0) inBar += barLenPpq;
        if (inBar < 0.005)
            return 0;
        return (int64) std::ceil ((barLenPpq - inBar) / ppqPerSample);
    };

    const int64 w0 = written.load();
    blockStart.store (w0);
    blockPpq.store (ppq);
    blockBarPpq.store (barPpq);
    hostBpm.store (bpm);
    hostBeatsPerBar.store (jmax (1, (int) std::lround (barLenPpq)));
    hostPlaying.store (playing);

    // Ringpuffer + Übersicht
    {
        const auto* inL = buffer.getReadPointer (0);
        const auto* inR = buffer.getReadPointer (jmin (1, chans - 1));
        auto* rL = ring.getWritePointer (0);
        auto* rR = ring.getWritePointer (1);
        int64 ov = overviewWritten.load();
        for (int i = 0; i < n; ++i)
        {
            const int idx = (int) ((w0 + i) % ringLen);
            rL[idx] = inL[i];
            rR[idx] = inR[i];
            overviewPeak = jmax (overviewPeak, std::abs (inL[i]), std::abs (inR[i]));
            if (++overviewCount >= overviewHop)
            {
                overview[(size_t) (ov % overviewLen)] = overviewPeak;
                ++ov;
                overviewPeak = 0.0f;
                overviewCount = 0;
            }
        }
        overviewWritten.store (ov);
    }

    // Arm-Aufnahme: wartet auf Ton (Record on Play). Der Clip wird später aus dem Ringpuffer gelesen,
    // darum kann er auch vor dem ersten Ton beginnen (Taktstrich davor bzw. kurzer Vorlauf).
    if (armState.load() == 1)
    {
        const float thr = Decibels::decibelsToGain (recThresholdDb);
        const auto* inL = buffer.getReadPointer (0);
        const auto* inR = buffer.getReadPointer (jmin (1, chans - 1));
        for (int i = 0; i < n; ++i)
            if (std::abs (inL[i]) > thr || std::abs (inR[i]) > thr)
            {
                int64 start = w0 + i - (int64) (0.03 * sr);   // 30 ms Vorlauf: der Anschlag bleibt ganz
                if (playing)
                {
                    // am Taktstrich vor dem Ton beginnen: der Clip liegt dann im Raster
                    const double at = ppq + i * ppqPerSample;
                    double inBar = std::fmod (at - barPpq, barLenPpq);
                    if (inBar < 0.0) inBar += barLenPpq;
                    start = w0 + i - (int64) std::lround (inBar / ppqPerSample);
                }
                start = jmax (start, w0 + n - (int64) ringLen + 16384);
                recStart.store (start);
                armState.store (2);
                break;
            }
    }

    written.store (w0 + n);

    // Vorhören
    if (previewRequest.exchange (false))
        previewStartRequested = true;

    {
        const SpinLock::ScopedTryLockType lock (playLock);
        if (lock.isLocked() && playAudio != playShared)
            playAudio = playShared;
    }

    if (! previewOn.load() || playAudio == nullptr || playAudio->audio.getNumSamples() == 0)
    {
        previewPos = -1;
        previewDelay = 0;
        previewWait.store (0);
        previewPosUi.store (-1);
        return;
    }

    const auto& a = playAudio->audio;
    const int ach = a.getNumChannels();
    // Vorhör-Bereich (vom Message-Thread gewählt, hier auf das aktuelle Ergebnis begrenzt)
    const int fullLen = a.getNumSamples();
    const int from = jlimit (0, fullLen - 1, playFrom.load());
    const int toReq = playTo.load();
    const int len = toReq < 0 ? fullLen : jlimit (from + 1, fullLen, toReq);

    if (previewStartRequested)
    {
        previewStartRequested = false;
        previewPos = from;
        previewDelay = playing ? samplesToBar (0) : 0;
    }
    if (previewPos < 0 || previewPos < from)
    {
        previewPos = from;
        previewDelay = 0;
    }

    previewGain.setTargetValue (dbToGain (param ("preview")));
    const bool loop = param ("loop") > 0.5f;

    for (int i = 0; i < n; ++i)
    {
        if (previewDelay > 0)
        {
            --previewDelay;
            continue;
        }
        if (previewPos >= len)
        {
            if (! loop)
            {
                previewOn.store (false);
                previewPos = -1;
                break;
            }
            previewPos = from;
            previewDelay = playing ? samplesToBar (i) : 0;
            if (previewDelay > 0)
            {
                --previewDelay;
                continue;
            }
        }
        const float g = previewGain.getNextValue();
        for (int c = 0; c < chans; ++c)
            buffer.addSample (c, i, a.getSample (jmin (c, ach - 1), (int) previewPos) * g);
        ++previewPos;
    }

    previewWait.store (previewDelay > 0 ? 1 : 0);
    previewPosUi.store (previewPos < 0 ? -1 : (previewDelay > 0 ? from : (int) previewPos));
}

//==============================================================================
// Message-Thread

int HypeProcessor::getPage() const { return jlimit (0, numPages - 1, (int) param ("page")); }

void HypeProcessor::setPage (int p)
{
    if (p != getPage())
        setPlayRange (0, -1);   // anderes Ergebnis: wieder alles vorhören
    if (auto* rp = params.getParameter ("page"))
        rp->setValueNotifyingHost (rp->convertTo0to1 ((float) jlimit (0, numPages - 1, p)));
}

void HypeProcessor::setPlayRange (int from, int to)
{
    from = jmax (0, from);
    if (to >= 0)
        to = jmax (from + 1, to);
    if (from == playFrom.load() && to == playTo.load())
        return;
    playFrom.store (from);
    playTo.store (to);
    if (previewOn.load())
        previewRequest.store (true);   // gleich am neuen Anfang weiterspielen
}

void HypeProcessor::moveGlitch (int fromSlice, int toSlice)
{
    if (fromSlice == toSlice || fromSlice < 0 || toSlice < 0)
        return;
    glitchMoves.push_back ({ fromSlice, toSlice });
    renderNow();
}

void HypeProcessor::resetGlitchMoves()
{
    if (glitchMoves.empty())
        return;
    glitchMoves.clear();
    renderNow();
}

hype::Timing HypeProcessor::currentTiming() const
{
    hype::Timing t;
    t.sampleRate = sr;
    t.bpm = hostBpm.load();
    t.beatsPerBar = hostBeatsPerBar.load();
    return t;
}

bool HypeProcessor::captureLast()
{
    if (ring.getNumSamples() < ringLen)
        return false;
    const auto t = currentTiming();
    int len = (int) std::lround (hype::captureBars ((int) param ("capBars")) * t.bar());
    len = jmin (len, (int) (maxClipSeconds * sr), ringLen - 8192);

    int64 end = written.load();
    if (hostPlaying.load())
    {
        // am letzten Taktstrich enden: Clip liegt dann genau im Raster
        const double inBar = blockPpq.load() - blockBarPpq.load();
        const int64 back = (int64) std::lround (jmax (0.0, inBar) * 60.0 / t.bpm * sr);
        end = jmax ((int64) 0, blockStart.load() - back);
    }
    len = (int) jmin ((int64) len, end);
    if (len <= 0)
        return false;

    hype::Buffer b (2, len);
    for (int c = 0; c < 2; ++c)
    {
        const auto* r = ring.getReadPointer (c);
        auto* d = b.getWritePointer (c);
        const int64 start = end - len;
        for (int i = 0; i < len; ++i)
            d[i] = r[(start + i) % ringLen];
    }
    setClip (std::move (b), t);
    return true;
}

void HypeProcessor::toggleArm()
{
    if (armState.load() != 0)
    {
        armState.store (0);
        return;
    }
    if (ring.getNumSamples() < ringLen)
        return;
    recTiming = currentTiming();
    const int len = (int) std::lround (hype::captureBars ((int) param ("capBars")) * recTiming.bar());
    // Platz im Ringpuffer für den Clip und bis zu einen Takt Vorlauf
    recLen.store (jlimit (1, jmin ((int) (maxClipSeconds * sr), ringLen - 16384 - (int) recTiming.bar()), len));
    armState.store (1);
}

float HypeProcessor::getArmProgress() const noexcept
{
    const int len = recLen.load();
    if (armState.load() != 2 || len <= 0)
        return 0.0f;
    return jlimit (0.0f, 1.0f, (float) (written.load() - recStart.load()) / (float) len);
}

bool HypeProcessor::loadFile (const File& file)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    const double fileSr = reader->sampleRate > 0 ? reader->sampleRate : sr;
    const int len = (int) jmin (reader->lengthInSamples, (int64) (maxClipSeconds * fileSr));
    AudioBuffer<float> in ((int) jlimit (1u, 2u, reader->numChannels), len);
    reader->read (&in, 0, len, 0, true, true);
    auto stereo = hype::toStereo (in);

    if (std::abs (fileSr - sr) > 1.0)
    {
        const double ratio = fileSr / sr;
        const int outLen = (int) std::floor (len / ratio);
        hype::Buffer res (2, jmax (1, outLen));
        for (int c = 0; c < 2; ++c)
        {
            LagrangeInterpolator interp;
            interp.process (ratio, stereo.getReadPointer (c), res.getWritePointer (c), outLen);
        }
        stereo = std::move (res);
    }
    setClip (std::move (stereo), currentTiming());
    return true;
}

void HypeProcessor::loadDemoClip()
{
    auto t = currentTiming();
    setClip (hype::makeDemoClip (t, 2.0), t);
}

void HypeProcessor::setClip (hype::Buffer b, hype::Timing t)
{
    clip = std::move (b);
    clipTiming = t;
    ++clipVersion;
    words = hype::findWords (clip, t.sampleRate);
    glitchMoves.clear();
    setPlayRange (0, -1);

    // Auswahl: erstes Wort, einen Schlag lang
    const int start = words.empty() ? 0 : words.front().start;
    selection = { start, jmin (clip.getNumSamples(), start + t.samples (1.0)) };
    renderNow();
}

void HypeProcessor::setSelection (hype::Segment s)
{
    const int n = clip.getNumSamples();
    s.start = jlimit (0, jmax (0, n - 1), s.start);
    s.end = jlimit (s.start + 1, jmax (s.start + 1, n), s.end);
    if (s.start == selection.start && s.end == selection.end)
        return;
    selection = s;
    lastChangeMs = 0.0;   // gleich neu rechnen
    renderPending = true;
}

uint64 HypeProcessor::paramSignature() const
{
    uint64 h = 1469598103934665603ull;
    auto mix = [&h] (uint64 v) { h ^= v; h *= 1099511628211ull; };
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<const RangedAudioParameter*> (p))
        {
            const auto& id = rp->getParameterID();
            if (id == "preview" || id == "loop" || id == "bypass" || id == "capBars")
                continue;
            uint32 bits;
            const float v = rp->getValue();
            std::memcpy (&bits, &v, 4);
            mix (bits);
        }
    mix ((uint64) clipVersion);
    mix ((uint64) (uint32) selection.start);
    mix ((uint64) (uint32) selection.end);
    mix ((uint64) (hostBpm.load() * 100.0));
    for (const auto& m : glitchMoves)
        mix (((uint64) (uint32) m.first << 32) | (uint32) m.second);
    return h;
}

void HypeProcessor::timerCallback()
{
    if (armState.load() == 2)
    {
        const int len = recLen.load();
        const int64 start = recStart.load();
        const int64 now = written.load();
        if (now - start > (int64) ringLen - 8192)
            armState.store (0);   // zu lange gewartet (Host angehalten?): verworfen
        else if (now >= start + len)
        {
            hype::Buffer b (2, len);
            for (int c = 0; c < 2; ++c)
            {
                const auto* r = ring.getReadPointer (c);
                auto* d = b.getWritePointer (c);
                for (int i = 0; i < len; ++i)
                    d[i] = r[(size_t) ((start + i) % ringLen)];
            }
            armState.store (0);
            setClip (std::move (b), recTiming);
        }
    }

    const double now = Time::getMillisecondCounterHiRes();
    const auto sig = paramSignature();
    if (sig != lastSignature)
    {
        lastSignature = sig;
        lastChangeMs = now;
        renderPending = sig != renderedSignature;
    }
    if (renderPending && now - lastChangeMs > 120.0)
        renderNow();

    // freigegebene Ergebnisse, die der Audio-Thread nicht mehr hält
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [] (const auto& r) { return r == nullptr || r.use_count() == 1; }),
                     graveyard.end());
}

void HypeProcessor::publish (std::shared_ptr<Result> r)
{
    {
        const SpinLock::ScopedLockType lock (playLock);
        if (playShared != nullptr)
            graveyard.push_back (playShared);
        playShared = r;
    }
    result = std::move (r);
}

void HypeProcessor::renderNow()
{
    using namespace hype;
    auto r = std::make_shared<Result>();
    const int page = getPage();
    r->page = page;
    const auto timing = (page != impact && hasClip()) ? clipTiming : currentTiming();
    r->sampleRate = timing.sampleRate;
    r->bpm = timing.bpm;
    const int n = clip.getNumSamples();

    // Schlag-Raster des Clips (der Clip beginnt auf dem Raster)
    auto beatFloor = [&] (int s)
    {
        const double beat = timing.beat();
        return beat > 1.0 ? jmax (0, (int) (std::floor (s / beat + 1.0e-6) * beat)) : jmax (0, s);
    };
    // Export-Ausschnitt aus dem Ergebnis: [from, to), vor soundFrom still
    auto setExport = [&] (int from, int soundFrom, int to)
    {
        r->exportFrom = jmax (0, from);
        r->exportAudio = exportSlice (r->audio, from, soundFrom, to, timing.sampleRate);
    };

    switch (page)
    {
        case riser:
        {
            if (! hasClip()) break;
            RiserSettings s;
            s.bars = lengthBars ((int) param ("rsLen"));
            s.grabMs = param ("rsGrab");
            s.preDelayMs = param ("rsPre");
            s.size = param ("rsSize");
            s.toneHz = param ("rsTone");
            s.sweep = param ("rsSweep");
            s.pitchSemis = param ("rsPitch");
            s.tremDepth = param ("rsTrem");
            s.tremBeats = rateBeats ((int) param ("rsTremRate"));
            s.levelDb = param ("rsLevel");
            s.withPhrase = param ("rsPhrase") > 0.5f;
            s.extras = param ("rsFx") > 0.5f;
            s.widen = param ("rsWiden");
            s.gapBeats = std::array<double, 4> { 0.0, 0.25, 0.5, 1.0 }[(size_t) jlimit (0, 3, (int) param ("rsGap"))];
            s.pump = param ("rsPump");
            auto rr = renderRiser (clip, timing, s);
            r->audio = std::move (rr.audio);
            r->inOffset = rr.clipStart;
            r->markA = rr.swellStart;
            r->markB = rr.phraseStart;
            // Export: nur der Swell, ab dem Taktstrich bars Takte vor dem Clip (ohne Phrase)
            setExport (0, 0, rr.phraseStart);
            break;
        }
        case stutter:
        {
            if (! hasClip()) break;
            StutterSettings s;
            s.sliceStart = selection.start;
            s.rateBeats = rateBeats ((int) param ("stRate"));
            s.repeats = (int) std::lround (param ("stRepeats"));
            s.ramp = param ("stRamp") / 100.0f;
            s.pitchStep = param ("stPitch");
            s.fadeMs = param ("stFade");
            s.gate = param ("stGate");
            s.gainDb = param ("stGain");
            s.dry = param ("stDry");
            s.insert = (int) param ("stMode") == 1;
            s.extras = param ("stFx") > 0.5f;
            s.panMode = (int) param ("stPan");
            s.panWidth = param ("stPanW");
            s.filterMode = (int) param ("stFilt");
            s.filterEndHz = param ("stFiltEnd");
            s.resonance = param ("stRes");
            s.monoAlternate = param ("stMono") > 0.5f;
            auto st = renderStutter (clip, timing, s);
            r->audio = std::move (st.audio);
            r->markers = std::move (st.hits);
            r->markA = selection.start;
            // Export: nur die Wiederholungen (ab dem Schlag davor, damit es einrastet)
            {
                const int s0 = jlimit (0, jmax (0, n - 1), selection.start);
                const int end = r->markers.empty() ? s0 : r->markers.back() + timing.samples (s.rateBeats) + timing.samples (0.25);
                setExport (beatFloor (s0), s0, end);
            }
            break;
        }
        case tape:
        {
            if (! hasClip()) break;
            TapeSettings s;
            s.mode = (int) param ("tpMode");
            s.beats = tapeLengthBeats ((int) param ("tpLen"));
            s.curve = param ("tpCurve");
            s.darken = param ("tpDarken");
            s.crunch = param ("tpCrunch");
            s.extras = param ("tpFx") > 0.5f;
            s.wobble = param ("tpWobble");
            s.narrow = param ("tpNarrow");
            r->audio = renderTape (clip, timing, s);
            const int L = jlimit (1, jmax (1, n), timing.samples (s.beats));
            if (s.mode != 1) { r->markA = n - L; r->markB = n; }
            if (s.mode != 0) r->markers = { 0, s.mode == 2 ? jmin (L, n / 2) : L };
            // Export: nur der Stopp bzw. Anlauf (beides: ganzer Clip)
            if (s.mode == 0)      setExport (beatFloor (n - L), n - L, n);
            else if (s.mode == 1) setExport (0, 0, L);
            else                  setExport (0, 0, n);
            break;
        }
        case reverse:
        {
            if (! hasClip()) break;
            ReverseSettings s;
            s.mode = (int) param ("rvMode");
            s.selection = selection;
            s.verb = param ("rvVerb");
            s.size = param ("rvSize");
            s.fadeMs = param ("rvFade");
            s.mix = param ("rvMix");
            s.extras = param ("rvFx") > 0.5f;
            s.rise = param ("rvRise");
            s.width = param ("rvWidth") / 100.0f;
            r->audio = renderReverse (clip, timing, s);
            if (s.mode == 1) { r->markA = selection.start; r->markB = selection.end; }
            // Export: bei Auswahl nur das umgedrehte Stück, sonst der ganze Clip
            if (s.mode == 1) setExport (beatFloor (selection.start), selection.start, selection.end);
            else             setExport (0, 0, n);
            if (s.mode == 2)
                for (double a = 0.0; a < n; a += timing.beat())
                    r->markers.push_back ((int) std::lround (a));
            break;
        }
        case throwFx:
        {
            if (! hasClip()) break;
            ThrowSettings s;
            s.type = (int) param ("thType");
            s.lastWord = (int) param ("thTarget") == 0;
            s.selection = selection;
            s.timeBeats = throwTimeBeats ((int) param ("thTime"));
            s.tailBars = tailBars ((int) param ("thTail"));
            s.feedback = param ("thFeedback");
            s.size = param ("thSize");
            s.lowCutHz = param ("thLowCut");
            s.highCutHz = param ("thHighCut");
            s.amount = param ("thAmount");
            s.extras = param ("thFx") > 0.5f;
            s.pingPong = param ("thPing") > 0.5f;
            s.width = param ("thWidth") / 100.0f;
            s.dirt = param ("thDirt");
            auto th = renderThrow (clip, timing, s);
            r->audio = std::move (th.audio);
            r->markA = th.target.start;
            r->markB = th.target.end;
            // Export: nur der Wurf (Echo/Hall ohne das trockene Signal), ab dem Schlag des Ziels
            r->exportFrom = beatFloor (th.target.start);
            r->exportAudio = exportSlice (th.wet, r->exportFrom, r->exportFrom, th.wet.getNumSamples(), timing.sampleRate);
            break;
        }
        case glitch:
        {
            if (! hasClip()) break;
            GlitchSettings s;
            s.gridBeats = glitchGridBeats ((int) param ("glGrid"));
            s.chaos = param ("glChaos");
            s.reverse = param ("glReverse");
            s.repeat = param ("glRepeat");
            s.pitch = param ("glPitch");
            s.seed = (int) std::lround (param ("glSeed"));
            s.extras = param ("glFx") > 0.5f;
            s.crush = param ("glCrush");
            s.filter = param ("glFilter");
            s.pan = param ("glPan");
            // verschobene Glitches gelten nur für den Wurf (Seed) und das Raster, bei denen sie gesetzt wurden
            const int grid = (int) param ("glGrid");
            if (s.seed != glitchMovesSeed || grid != glitchMovesGrid)
            {
                glitchMoves.clear();
                glitchMovesSeed = s.seed;
                glitchMovesGrid = grid;
            }
            s.moves = glitchMoves;
            auto g = renderGlitch (clip, timing, s);
            r->audio = std::move (g.audio);
            r->markers = std::move (g.changed);
            r->markB = g.grid;
            r->slices = g.slices;
            setExport (0, 0, r->audio.getNumSamples());
            break;
        }
        default:
        {
            ImpactSettings s;
            s.type = (int) param ("imType");
            s.bars = lengthBars ((int) param ("imLen"));
            s.tune = param ("imTune");
            s.character = param ("imChar");
            s.tone = param ("imTone");
            s.space = param ("imSpace");
            s.seed = (int) std::lround (param ("imSeed"));
            s.extras = param ("imFx") > 0.5f;
            s.decay = param ("imDecay");
            s.sub = param ("imSub");
            s.width = param ("imWidth") / 100.0f;
            r->audio = renderImpact (timing, s);
            setExport (0, 0, r->audio.getNumSamples());
            break;
        }
    }

    r->version = ++resultVersion;
    publish (std::move (r));
    renderedSignature = lastSignature = paramSignature();
    renderPending = false;
}

File HypeProcessor::exportResult()
{
    if (result == nullptr || result->exportAudio.getNumSamples() < 2)
        return {};
    const auto dir = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Faderhaus").getChildFile ("Hype FX");
    dir.createDirectory();
    const auto name = pb::tr (pageKeys()[result->page]) + " " + String (roundToInt (result->bpm)) + " BPM "
                    + Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    auto file = dir.getChildFile (File::createLegalFileName (name) + ".wav").getNonexistentSibling (false);
    if (! hype::writeWav (file, result->exportAudio, result->sampleRate))
        return {};
    return file;
}

void HypeProcessor::setPreviewPlaying (bool on)
{
    if (on)
    {
        previewRequest.store (true);
        previewOn.store (true);
    }
    else
    {
        previewOn.store (false);
    }
}

void HypeProcessor::getInputOverview (std::vector<float>& out, int maxCount) const
{
    out.clear();
    const int64 w = overviewWritten.load();
    const int count = (int) jmin ((int64) maxCount, w, (int64) overviewLen);
    out.reserve ((size_t) count);
    for (int64 i = w - count; i < w; ++i)
        out.push_back (overview[(size_t) (i % overviewLen)]);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HypeProcessor(); }
