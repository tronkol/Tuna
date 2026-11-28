#pragma once
// TUNA - pitch correction engine.
//   * YinDetector : YIN (cumulative mean normalised difference) computed through FFT cross-correlation,
//                   parabolic refinement -> sub-sample period, aperiodicity + RMS voicing.
//   * PitchLogic  : Auto-Tune style correction (scale / keyboard, retune speed, humanize, flex-tune,
//                   natural vibrato scaling, created vibrato, transpose, detune, MIDI target notes).
//   * VoiceEngine : pitch-synchronous OLA (TD-PSOLA) with fractional grain placement, cubic interpolation,
//                   window-sum normalisation (exact identity when no correction), grain resampling for
//                   formant control, stereo-coherent (one analysis, same grains on every channel).

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <cmath>
#include <atomic>
#include <memory>
#include <algorithm>

namespace tuna
{

//==============================================================================
struct Range { const char* name; double fmin, fmax; };
inline const std::array<Range, 5>& ranges()
{
    static const std::array<Range, 5> r {{ { "SOPRANO", 150.0, 1300.0 },
                                           { "ALTO / TENOR", 80.0, 900.0 },
                                           { "LOW MALE", 55.0, 520.0 },
                                           { "INSTRUMENT", 50.0, 2000.0 },
                                           { "BASS INST", 30.0, 420.0 } }};
    return r;
}

//==============================================================================
struct PitchEstimate { double period = 0.0; float aperiodicity = 1.0f; float rms = 0.0f; bool voiced = false; };

class YinDetector
{
public:
    void prepare (int maxLag)
    {
        const int maxSize = juce::nextPowerOfTwo (2 * (maxLag + 2));
        for (int o = 6; (1 << o) <= maxSize; ++o)
            ffts[(size_t) o] = std::make_unique<juce::dsp::FFT> (o);
        A.assign ((size_t) maxSize * 2, 0.0f);
        B.assign ((size_t) maxSize * 2, 0.0f);
        prefix.assign ((size_t) maxSize + 1, 0.0);
        d.assign ((size_t) maxLag + 4, 0.0);
        dn.assign ((size_t) maxLag + 4, 1.0);
    }

    // lag = largest period searched (samples), minLag = smallest
    void configure (int lag, int minLagIn)
    {
        N = lag;
        W = lag;
        minLag = std::max (2, minLagIn);
        size = juce::nextPowerOfTwo (W + N);
        order = 0;
        while ((1 << order) < size) ++order;
        fft = ffts[(size_t) order].get();
    }

    int frameLength() const { return W + N; }

    PitchEstimate analyse (const float* x, float thr, float voicedThr, float gate, double hint = 0.0)
    {
        PitchEstimate e;
        const int F = W + N;
        std::fill (A.begin(), A.begin() + size * 2, 0.0f);
        std::fill (B.begin(), B.begin() + size * 2, 0.0f);
        prefix[0] = 0.0;
        for (int i = 0; i < F; ++i)
        {
            B[(size_t) i] = x[i];
            prefix[(size_t) i + 1] = prefix[(size_t) i] + (double) x[i] * x[i];
        }
        for (int i = 0; i < W; ++i) A[(size_t) i] = x[i];

        const double E0 = prefix[(size_t) W];
        e.rms = (float) std::sqrt (E0 / W);
        if (E0 < 1.0e-12) return e;

        fft->performRealOnlyForwardTransform (A.data(), false);
        fft->performRealOnlyForwardTransform (B.data(), false);
        for (int k = 0; k < size; ++k)
        {
            const float ar = A[(size_t) 2 * k], ai = -A[(size_t) 2 * k + 1]; // conj(A)
            const float br = B[(size_t) 2 * k], bi =  B[(size_t) 2 * k + 1];
            B[(size_t) 2 * k]     = ar * br - ai * bi;
            B[(size_t) 2 * k + 1] = ar * bi + ai * br;
        }
        fft->performRealOnlyInverseTransform (B.data()); // B[tau] = sum_j a_j b_{j+tau}

        d[0] = 0.0; dn[0] = 1.0;
        double run = 0.0;
        for (int tau = 1; tau < N; ++tau)
        {
            const double Et = prefix[(size_t) (tau + W)] - prefix[(size_t) tau];
            const double v = std::max (0.0, E0 + Et - 2.0 * (double) B[(size_t) tau]);
            d[(size_t) tau] = v;
            run += v;
            dn[(size_t) tau] = run > 0.0 ? v * tau / run : 1.0;
        }

        int best = -1;
        for (int tau = minLag; tau < N - 1; ++tau)
        {
            if (dn[(size_t) tau] < thr)
            {
                while (tau + 1 < N - 1 && dn[(size_t) tau + 1] < dn[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            double m = 1.0e9;
            for (int tau = minLag; tau < N - 1; ++tau)
                if (dn[(size_t) tau] < m) { m = dn[(size_t) tau]; best = tau; }
        }
        if (best < 1) return e;

        // harmonic-error guard: a much deeper dip at an integer multiple means we locked on a harmonic
        for (int mult = 4; mult >= 2; --mult)
        {
            const int c0 = best * mult;
            if (c0 + 2 >= N) continue;
            int bm = c0;
            for (int t = std::max (minLag, c0 - mult - 2); t <= std::min (N - 2, c0 + mult + 2); ++t)
                if (dn[(size_t) t] < dn[(size_t) bm]) bm = t;
            if (dn[(size_t) best] > 0.05 && dn[(size_t) bm] < 0.4 * dn[(size_t) best] && dn[(size_t) bm] < thr)
            {
                best = bm;
                break;
            }
        }

        // continuity: if the previous period still gives a comparable dip, stay on it (kills octave flips)
        if (hint > minLag && hint < N - 2)
        {
            const int lo = std::max (minLag, (int) (hint * 0.93)), hi = std::min (N - 2, (int) (hint * 1.07) + 1);
            int bh = lo;
            for (int t = lo; t <= hi; ++t) if (dn[(size_t) t] < dn[(size_t) bh]) bh = t;
            const double r = (double) bh / (double) best;
            if ((r > 1.6 || r < 0.62) && dn[(size_t) bh] < dn[(size_t) best] * 1.5 + 0.02 && dn[(size_t) bh] < thr * 1.5
                && bh > lo && bh < hi)
                best = bh;
        }

        double period = best;
        {
            const double a = dn[(size_t) best - 1], b = dn[(size_t) best], c = dn[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            if (std::abs (den) > 1.0e-12) period += juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den);
        }
        e.period = period;
        e.aperiodicity = (float) dn[(size_t) best];
        e.voiced = e.aperiodicity < voicedThr && e.rms > gate;
        return e;
    }

private:
    int N = 0, W = 0, minLag = 2, size = 0, order = 0;
    std::array<std::unique_ptr<juce::dsp::FFT>, 20> ffts;
    juce::dsp::FFT* fft = nullptr;
    std::vector<float> A, B;
    std::vector<double> prefix, d, dn;
};

//==============================================================================
struct Controls
{
    float retuneMs = 20.0f, humanize = 0.0f, flex = 0.0f, natVib = 0.0f, amount = 1.0f;
    float formantSt = 0.0f, transpose = 0.0f, detuneCents = 0.0f, tracking = 50.0f;
    bool preserve = true;
    int vibShape = 0;
    float vibRate = 5.5f, vibDepth = 0.0f, vibDelayMs = 250.0f, vibOnsetMs = 200.0f, vibVar = 10.0f;
    std::array<int, 12> noteState {}; // 0 = on, 1 = removed, 2 = bypass
    bool midiOn = false;
    uint16_t midiMask = 0;
};

struct LogicOut
{
    float inMidi = -1.0f, outMidi = -1.0f, target = -1.0f, ratio = 1.0f;
    bool voiced = false, bypassed = false;
};

class PitchLogic
{
public:
    void reset()
    {
        wasVoiced = false; center = 0.0f; offset = 0.0f; target = kNone; hold = 0.0;
        vibPhase = 0.0; rateJit = depthJit = 1.0f;
    }

    static float sstep (float a, float b, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - a) / std::max (1.0e-6f, b - a));
        return t * t * (3.0f - 2.0f * t);
    }

    LogicOut step (double dt, double f0, bool voiced, const Controls& c)
    {
        LogicOut o;
        if (! voiced || f0 <= 0.0)
        {
            wasVoiced = false;
            offset *= (float) std::exp (-dt / 0.06);
            return o;
        }

        const double ref = 440.0 * std::pow (2.0, c.detuneCents / 1200.0);
        const float n = (float) (69.0 + 12.0 * std::log2 (f0 / ref));

        if (! wasVoiced) { center = n; fast = n; hold = 0.0; target = kNone; vibPhase = 0.0; }

        // slow centre (vibrato split) and a lightly smoothed pitch for the note decision
        const float aC = 1.0f - (float) std::exp (-dt * juce::MathConstants<double>::twoPi * 3.0);
        const float aF = 1.0f - (float) std::exp (-dt * juce::MathConstants<double>::twoPi * 14.0);
        if (std::abs (n - center) > 0.8f) center = n; else center += (n - center) * aC;
        fast += (n - fast) * aF;
        const float vib0 = n - center;
        const float nIn = n + (c.natVib / 100.0f) * vib0;

        auto state = [&c] (int pc) -> int
        {
            if (c.midiOn && c.midiMask != 0) return ((c.midiMask >> pc) & 1) ? 0 : 1;
            return c.noteState[(size_t) pc];
        };
        auto pcOf = [] (int k) { return ((k % 12) + 12) % 12; };

        int best = kNone; float bestD = 1.0e9f;
        const int base = (int) std::floor (fast + 0.5f);
        for (int k = base - 12; k <= base + 12; ++k)
        {
            if (state (pcOf (k)) == 1) continue;
            const float dd = std::abs (fast - (float) k);
            if (dd < bestD) { bestD = dd; best = k; }
        }

        if (best != kNone)
        {
            if (target != kNone && best != target && state (pcOf (target)) != 1
                && std::abs (fast - (float) target) < bestD + 0.2f)
                best = target;
            if (best != target) { target = best; hold = 0.0; }
        }
        else target = kNone;

        hold += dt;
        const bool byp = target != kNone && state (pcOf (target)) == 2;

        float desired = 0.0f;
        if (target != kNone && ! byp)
        {
            float w = 1.0f;
            if (c.flex > 0.0f)
            {
                const float win = 0.06f + (1.0f - c.flex / 100.0f) * 1.0f;
                w = 1.0f - sstep (0.45f * win, win, std::abs (center - (float) target));
            }
            desired = ((float) target - nIn) * w * c.amount;
        }

        const float humanMs = c.humanize / 100.0f * 260.0f * sstep (0.10f, 0.50f, (float) hold);
        const float tau = c.retuneMs + humanMs;
        const float a = tau < 0.05f ? 1.0f : 1.0f - (float) std::exp (-dt * 1000.0 / tau);
        offset += (desired - offset) * a;

        float vib = 0.0f;
        if (c.vibDepth > 0.0f)
        {
            const float env = juce::jlimit (0.0f, 1.0f, ((float) hold * 1000.0f - c.vibDelayMs) / std::max (1.0f, c.vibOnsetMs));
            vibPhase += dt * c.vibRate * rateJit;
            if (vibPhase >= 1.0)
            {
                vibPhase -= std::floor (vibPhase);
                const float v = c.vibVar / 100.0f;
                rateJit  = 1.0f + v * 0.25f * (rnd() * 2.0f - 1.0f);
                depthJit = 1.0f + v * 0.45f * (rnd() * 2.0f - 1.0f);
            }
            const double p = vibPhase;
            float s = 0.0f;
            switch (c.vibShape)
            {
                case 0:  s = (float) std::sin (juce::MathConstants<double>::twoPi * p); break;
                case 1:  s = (float) (p < 0.25 ? 4.0 * p : p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); break;
                case 2:  s = (float) (2.0 * p - 1.0); break;
                default: s = p < 0.5 ? 1.0f : -1.0f; break;
            }
            vib = c.vibDepth * depthJit / 100.0f * s * env;
        }

        const float out = nIn + offset + vib + c.transpose;
        o.voiced = true;
        o.inMidi = n;
        o.outMidi = out;
        o.target = target == kNone ? -1.0f : (float) target + c.transpose;
        o.bypassed = byp;
        o.ratio = juce::jlimit (0.25f, 4.0f, std::pow (2.0f, (out - n) / 12.0f));
        wasVoiced = true;
        return o;
    }

private:
    static constexpr int kNone = -1000;
    float rnd() { rng = rng * 1664525u + 1013904223u; return (float) (rng >> 8) / 16777216.0f; }
    bool wasVoiced = false;
    float center = 0.0f, fast = 0.0f, offset = 0.0f;
    int target = kNone;
    double hold = 0.0, vibPhase = 0.0;
    float rateJit = 1.0f, depthJit = 1.0f;
    uint32_t rng = 0x2545F491u;
};

//==============================================================================
struct PitchPoint { int64_t time; float in, out, target; uint8_t voiced, bypassed; };

struct DisplaySink
{
    static constexpr int kSize = 16384;
    juce::AbstractFifo fifo { kSize };
    std::vector<PitchPoint> buf = std::vector<PitchPoint> ((size_t) kSize);
    void push (const PitchPoint& p)
    {
        auto w = fifo.write (1);
        if (w.blockSize1 > 0) buf[(size_t) w.startIndex1] = p;
    }
};

//==============================================================================
class Biquad
{
public:
    void setLowpass (double sr, double f, double q = 0.7071)  { design (sr, f, q, true); }
    void setHighpass (double sr, double f, double q = 0.7071) { design (sr, f, q, false); }
    void reset() { z1 = z2 = 0.0; }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
private:
    void design (double sr, double f, double q, bool lp)
    {
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (5.0, sr * 0.45, f) / sr;
        const double cs = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        if (lp) { b0 = (1.0 - cs) * 0.5 / a0; b1 = (1.0 - cs) / a0; b2 = b0; }
        else    { b0 = (1.0 + cs) * 0.5 / a0; b1 = -(1.0 + cs) / a0; b2 = b0; }
        a1 = -2.0 * cs / a0; a2 = (1.0 - al) / a0;
    }
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
};

//==============================================================================
class VoiceEngine
{
public:
    static constexpr int kMaxCh = 2;

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        hop = std::max (16, (int) std::lround (sr / 750.0));
        const int pmaxWorst = (int) std::ceil (sr / 30.0) + 2;
        yin.prepare (pmaxWorst + 2);
        const int need = 6 * pmaxWorst + 2 * pmaxWorst + 4 * maxBlock + 8192;
        R = juce::nextPowerOfTwo (need * 2);
        mask = R - 1;
        for (int ch = 0; ch < kMaxCh; ++ch)
        {
            inR[(size_t) ch].assign ((size_t) R, 0.0f);
            acc[(size_t) ch].assign ((size_t) R, 0.0f);
        }
        ws.assign ((size_t) R, 0.0f);
        detR.assign ((size_t) R, 0.0f);
        frame.assign ((size_t) 2 * (pmaxWorst + 4), 0.0f);
        marks.assign ((size_t) kMarks, Mark{});
        track.assign ((size_t) kTrack, TrackPt{});
        configure (rangeIdx, lowLatency);
    }

    // No allocation: safe on the audio thread.
    void configure (int range, bool low)
    {
        rangeIdx = juce::jlimit (0, (int) ranges().size() - 1, range);
        lowLatency = low;
        pu = std::max (16.0, sr * (low ? 0.0015 : 0.005));
        const auto& rg = ranges()[(size_t) rangeIdx];
        pmax = (int) std::ceil (sr / rg.fmin) + 1;
        const int minLag = (int) std::floor (sr / rg.fmax);
        yin.configure (pmax + 1, minLag);
        F = yin.frameLength();
        L = low ? hop : 4 * pmax + hop;
        const double cut = std::min (rg.fmax * 1.6, 2600.0);
        lp.setLowpass (sr, cut, 0.54);
        lp2.setLowpass (sr, cut, 1.31);
        hp.setHighpass (sr, rg.fmin * 0.55);
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < kMaxCh; ++ch)
        {
            std::fill (inR[(size_t) ch].begin(), inR[(size_t) ch].end(), 0.0f);
            std::fill (acc[(size_t) ch].begin(), acc[(size_t) ch].end(), 0.0f);
        }
        std::fill (ws.begin(), ws.end(), 0.0f);
        std::fill (detR.begin(), detR.end(), 0.0f);
        lp.reset(); lp2.reset(); hp.reset();
        now = 0; hopEnd = 0; outDone = -1;
        markCount = 0; trackCount = 0;
        marks[0] = Mark { 0, (float) pu, false, 1.0f, 1.0f };
        markCount = 1;
        synthNext = 0.0; D = 0.0; cValid = false;
        raw[0] = raw[1] = raw[2] = 0.0; rawV[0] = rawV[1] = rawV[2] = false;
        rmsPeak = 0.0; vState = false; onCount = 0;
        logic.reset();
        effDelay.store ((float) L);
    }

    int latency() const { return L; }
    float effectiveDelaySamples() const { return effDelay.load(); }
    LogicOut lastOut() const { return last; }

    void process (float* const* ch, int numCh, int n, const Controls& c, DisplaySink* sink)
    {
        numCh = std::min (numCh, kMaxCh);
        ctl = &c;
        sinkPtr = sink;
        const float invCh = 1.0f / (float) std::max (1, numCh);

        // 1. input + detection signal
        for (int i = 0; i < n; ++i)
        {
            const int64_t t = now + i;
            float mono = 0.0f;
            for (int k = 0; k < numCh; ++k) { inR[(size_t) k][(size_t) (t & mask)] = ch[k][i]; mono += ch[k][i]; }
            if (numCh == 1) inR[1][(size_t) (t & mask)] = ch[0][i];
            detR[(size_t) (t & mask)] = hp.process (lp2.process (lp.process (mono * invCh)));
        }
        now += n;

        // 2. pitch track
        thr = 0.06f + 0.30f * c.tracking / 100.0f;
        while (hopEnd + hop <= now)
        {
            hopEnd += hop;
            if (hopEnd < F) continue;
            const int64_t start = hopEnd - F;
            for (int i = 0; i < F; ++i) frame[(size_t) i] = detR[(size_t) ((start + i) & mask)];
            const double hint = rawV[2] ? raw[2] : 0.0;
            const auto e = yin.analyse (frame.data(), thr, std::min (0.75f, thr * 1.9f + 0.05f), 0.0012f, hint);
            pushTrack ((double) hopEnd - 0.5 * F, e);
        }

        // 3. pitch marks + control
        placeMarks();

        // 4. synthesis
        synthesize();

        // 5. output
        for (int i = 0; i < n; ++i)
        {
            const int64_t t = now - n + i - L;
            for (int k = 0; k < numCh; ++k)
            {
                float y = 0.0f;
                if (t >= 0)
                {
                    const size_t idx = (size_t) (t & mask);
                    const float w = ws[idx];
                    if (w > 1.0e-6f) y = acc[(size_t) k][idx] / std::max (w, 0.25f);
                }
                ch[k][i] = y;
            }
            if (t >= 0)
            {
                const size_t idx = (size_t) (t & mask);
                acc[0][idx] = acc[1][idx] = 0.0f;
                ws[idx] = 0.0f;
                outDone = t;
            }
        }
        effDelay.store ((float) (L + D));
    }

private:
    struct Mark { int64_t t = 0; float P = 0; bool voiced = false; float ratio = 1.0f, fmt = 1.0f; };
    struct TrackPt { double center = 0; double period = 0; bool voiced = false; };
    static constexpr int kMarks = 8192, kTrack = 4096;

    Mark& markAt (int64_t i) { return marks[(size_t) (i % kMarks)]; }
    const Mark& markAt (int64_t i) const { return marks[(size_t) (i % kMarks)]; }

    void pushTrack (double center, PitchEstimate e)
    {
        // voicing with hysteresis + level gate relative to the recent loudness (noise tails, breaths, bleed)
        rmsPeak = std::max ((double) e.rms, rmsPeak * std::exp (-(double) hop / (sr * 1.5)));
        const float vThr = std::min (0.6f, thr * 1.6f + 0.05f);
        const bool cand = e.period > 1.0 && e.rms > 0.0012f && e.rms > rmsPeak * 0.02;
        if (vState) vState = cand && e.aperiodicity < vThr;
        else
        {
            onCount = (cand && e.aperiodicity < vThr * 0.7f) ? onCount + 1 : 0;
            vState = onCount >= 2;
        }
        e.voiced = vState;
        raw[0] = raw[1]; raw[1] = raw[2]; raw[2] = e.period;
        rawV[0] = rawV[1]; rawV[1] = rawV[2]; rawV[2] = e.voiced;
        double p = e.period;
        if (rawV[0] && rawV[1] && rawV[2])
        {
            double a = raw[0], b = raw[1], cc = raw[2];
            p = std::max (std::min (a, b), std::min (std::max (a, b), cc)); // median of 3
        }
        TrackPt tp { center, p, e.voiced };
        track[(size_t) (trackCount % kTrack)] = tp;
        ++trackCount;
    }

    // pitch at time t; false = not known yet (lookahead mode waits for it)
    bool lookup (double t, TrackPt& out) const
    {
        if (trackCount == 0) return false;
        const TrackPt& latest = track[(size_t) ((trackCount - 1) % kTrack)];
        if (latest.center < t)
        {
            if (! lowLatency) return false;
            out = latest;
            return true;
        }
        int64_t i = trackCount - 1;
        const int64_t lo = std::max<int64_t> (0, trackCount - kTrack + 1);
        while (i > lo && track[(size_t) ((i - 1) % kTrack)].center >= t) --i;
        const TrackPt& b = track[(size_t) (i % kTrack)];
        if (i == lo) { out = b; return true; }
        const TrackPt& a = track[(size_t) ((i - 1) % kTrack)];
        const double f = juce::jlimit (0.0, 1.0, (t - a.center) / std::max (1.0e-9, b.center - a.center));
        out.center = t;
        out.voiced = f < 0.5 ? a.voiced : b.voiced;
        if (a.voiced && b.voiced) out.period = a.period + (b.period - a.period) * f;
        else out.period = out.voiced ? (f < 0.5 ? a.period : b.period) : 0.0;
        return true;
    }

    float det (int64_t t) const { return detR[(size_t) (t & mask)]; }

    void placeMarks()
    {
        const Controls& c = *ctl;
        for (int guard = 0; guard < 4096; ++guard)
        {
            const Mark& prev = markAt (markCount - 1);
            const double guessP = prev.voiced ? prev.P : pu;
            TrackPt tp;
            if (! lookup ((double) prev.t + guessP, tp)) break;

            Mark m;
            if (tp.voiced && tp.period > 1.5)
            {
                const double P = tp.period;
                const double cand = (double) prev.t + P;
                int64_t lo = (int64_t) std::floor (cand - 0.25 * P);
                int64_t hi = (int64_t) std::ceil (cand + 0.25 * P);
                lo = std::max (lo, prev.t + (int64_t) std::ceil (0.55 * P));
                const int half = std::max (2, (int) (0.5 * P));
                if (hi + half + 1 > now) break;

                int64_t bestT = (int64_t) std::lround (cand);
                if (prev.voiced)
                {
                    // waveform-similarity alignment with the previous period (consistent pitch-synchronous marks)
                    const int st = std::max (1, (int) (P / 160.0));
                    double bestS = -1.0e30;
                    auto score = [&] (int64_t t0, int stride)
                    {
                        double s = 0.0, e1 = 1.0e-12, e2 = 1.0e-12;
                        for (int j = -half; j <= half; j += stride)
                        {
                            const double a = det (prev.t + j), b = det (t0 + j);
                            s += a * b; e1 += a * a; e2 += b * b;
                        }
                        return s / std::sqrt (e1 * e2);
                    };
                    for (int64_t t0 = lo; t0 <= hi; t0 += st)
                    {
                        const double s = score (t0, st);
                        if (s > bestS) { bestS = s; bestT = t0; }
                    }
                    if (st > 1)
                    {
                        const int64_t c0 = bestT;
                        for (int64_t t0 = std::max (lo, c0 - st); t0 <= std::min (hi, c0 + st); ++t0)
                        {
                            const double s = score (t0, 1);
                            if (s > bestS) { bestS = s; bestT = t0; }
                        }
                    }
                }
                else
                {
                    float bv = -1.0e30f;
                    for (int64_t t0 = lo; t0 <= hi; ++t0)
                        if (det (t0) > bv) { bv = det (t0); bestT = t0; }
                }
                m.t = bestT; m.P = (float) P; m.voiced = true;
            }
            else
            {
                const int64_t t = prev.t + (int64_t) std::lround (pu);
                if (t + (int64_t) pu + 2 > now) break;
                m.t = t; m.P = (float) pu; m.voiced = false;
            }

            const double dt = (double) (m.t - prev.t) / sr;
            const LogicOut o = logic.step (dt, m.voiced ? sr / m.P : 0.0, m.voiced, c);
            m.ratio = m.voiced ? o.ratio : 1.0f;
            const float fk = std::pow (2.0f, c.formantSt / 12.0f);
            m.fmt = juce::jlimit (0.25f, 4.0f, c.preserve ? fk : fk * m.ratio);
            markAt (markCount) = m;
            ++markCount;
            last = o;
            if (sinkPtr != nullptr)
                sinkPtr->push ({ m.t, o.inMidi, o.outMidi, o.target, (uint8_t) (o.voiced ? 1 : 0), (uint8_t) (o.bypassed ? 1 : 0) });
        }
    }

    static float cubic (const std::vector<float>& r, int64_t mask, double pos)
    {
        const int64_t i = (int64_t) std::floor (pos);
        const float f = (float) (pos - (double) i);
        const float y0 = r[(size_t) ((i - 1) & mask)], y1 = r[(size_t) (i & mask)];
        const float y2 = r[(size_t) ((i + 1) & mask)], y3 = r[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    // half-width of a grain in the source: at least one period, at least the distance to the neighbouring marks
    double sourceHalf (int64_t k) const
    {
        const Mark& m = markAt (k);
        double h = m.P;
        if (k > 0 && k > markCount - kMarks + 1) h = std::max (h, (double) (m.t - markAt (k - 1).t));
        if (k + 1 < markCount) h = std::max (h, (double) (markAt (k + 1).t - m.t));
        else h = std::max (h, (m.voiced ? 1.25 : 1.0) * m.P + 1.0);   // next mark not placed yet: cover its widest position
        double bound = m.P;
        if (k > 0 && k > markCount - kMarks + 1) bound = std::max (bound, (double) markAt (k - 1).P);
        if (k + 1 < markCount) bound = std::max (bound, (double) markAt (k + 1).P);
        return std::min (h, 1.5 * bound);
    }

    void synthesize()
    {
        const int64_t Tend = now - 1 - L;
        const int64_t oldest = std::max<int64_t> (0, markCount - kMarks + 2);
        for (int guard = 0; guard < 8192; ++guard)
        {
            if (! cValid || cK < oldest)
            {
                // newest mark whose full grain is in the input buffer
                int64_t avail = markCount - 1;
                while (avail >= oldest)
                {
                    const Mark& m = markAt (avail);
                    if ((double) m.t + sourceHalf (avail) + 3.0 <= (double) now) break;
                    --avail;
                }
                if (avail < oldest)
                {
                    if (synthNext - pu > (double) Tend) break;
                    synthNext += pu;
                    continue;
                }

                // nearest available mark to the source position
                const double src = synthNext - D;
                int64_t k = avail;
                while (k - 1 >= oldest && std::abs ((double) markAt (k - 1).t - src) <= std::abs ((double) markAt (k).t - src)) --k;

                const Mark& m = markAt (k);
                cK = k;
                cHs = sourceHalf (k);
                cHo = cHs / m.fmt;
                cValid = true;

                // adaptive source delay (only ever > 0 when the reported latency is shorter than one grain)
                const double Dreq = std::ceil (cHo + cHs + 0.5 * m.P + 4.0 - (double) L);   // integer: no fractional re-sampling at ratio 1
                if (Dreq > D) D = Dreq;
                else if (! m.voiced && Dreq < D - 8.0) D = Dreq;
                D = std::max (0.0, D);
            }

            // the grain for synthNext is chosen once; it is written as soon as its left edge is due
            if (synthNext - cHo > (double) Tend) break;
            cValid = false;
            const int64_t k = cK;
            const Mark& m = markAt (k);
            const double f = m.fmt, ho = cHo;

            const int64_t t0 = std::max ((int64_t) std::ceil (synthNext - ho), outDone + 1);
            const int64_t t1 = (int64_t) std::floor (synthNext + ho);
            const double invH = juce::MathConstants<double>::pi / ho;
            for (int64_t t = t0; t <= t1; ++t)
            {
                const double u = (double) t - synthNext;
                const float w = (float) (0.5 + 0.5 * std::cos (u * invH));
                const double sp = (double) m.t + f * u;
                const size_t idx = (size_t) (t & mask);
                acc[0][idx] += w * cubic (inR[0], mask, sp);
                acc[1][idx] += w * cubic (inR[1], mask, sp);
                ws[idx] += w;
            }

            const double spacing = (k + 1 < markCount) ? (double) (markAt (k + 1).t - m.t) : (double) m.P;
            if (! m.voiced && m.ratio == 1.0f)
            {
                // re-align on noise / silence (exact identity resumes), never opening a hole in the grain train
                const double want = (double) m.t + spacing + D;
                synthNext = std::round (juce::jlimit (synthNext + 0.6 * spacing, synthNext + 1.25 * spacing, want));
            }
            else
                synthNext += spacing / m.ratio;
        }
    }

    double sr = 48000.0, pu = 240.0;
    int hop = 64, pmax = 600, F = 1200, L = 2500, R = 0;
    int64_t mask = 0;
    int rangeIdx = 1;
    bool lowLatency = false;

    YinDetector yin;
    PitchLogic logic;
    Biquad lp, lp2, hp;
    std::array<std::vector<float>, kMaxCh> inR, acc;
    std::vector<float> ws, detR, frame;
    std::vector<Mark> marks;
    std::vector<TrackPt> track;
    int64_t markCount = 0, trackCount = 0;
    int64_t now = 0, hopEnd = 0, outDone = -1;
    double synthNext = 0.0, D = 0.0;
    bool cValid = false;
    int64_t cK = 0;
    double cHs = 0.0, cHo = 0.0;
    double raw[3] {};
    bool rawV[3] {};
    float thr = 0.2f;
    double rmsPeak = 0.0;
    bool vState = false;
    int onCount = 0;
    const Controls* ctl = nullptr;
    DisplaySink* sinkPtr = nullptr;
    LogicOut last;
public:
    bool dbg = false;
private:
    std::atomic<float> effDelay { 0.0f };
};

} // namespace tuna
