// Headless test bench + screenshot tool: runs the real processor/editor on a synthetic singer.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>

namespace
{
struct Formant { double f, bw; };

// harmonic glottal source through a cascade of formant resonators (vowel /a/ by default)
std::vector<float> voice (double sr, const std::vector<double>& f0, std::vector<Formant> fm = { { 730, 80 }, { 1090, 90 }, { 2440, 120 }, { 3400, 150 } },
                          float noise = 0.003f)
{
    const size_t n = f0.size();
    std::vector<float> y (n, 0.0f);
    double ph = 0.0;
    uint32_t rng = 12345;
    for (size_t i = 0; i < n; ++i)
    {
        if (f0[i] <= 0.0) { ph = 0.0; rng = rng * 1664525u + 1013904223u; y[i] = noise * 4.0f * ((float) (rng >> 8) / 16777216.0f - 0.5f); continue; }
        ph += juce::MathConstants<double>::twoPi * f0[i] / sr;
        if (ph > 1.0e6) ph = std::fmod (ph, juce::MathConstants<double>::twoPi);
        double s = 0.0;
        const int K = (int) (sr * 0.45 / f0[i]);
        for (int k = 1; k <= K; ++k) s += std::sin (k * ph) / std::pow ((double) k, 1.0);
        rng = rng * 1664525u + 1013904223u;
        y[i] = (float) (s * 0.05) + noise * ((float) (rng >> 8) / 16777216.0f - 0.5f);
    }
    for (auto& f : fm)
    {
        const double r = std::exp (-juce::MathConstants<double>::pi * f.bw / sr), th = juce::MathConstants<double>::twoPi * f.f / sr;
        const double a1 = -2.0 * r * std::cos (th), a2 = r * r, g = (1.0 + a1 + a2);
        double z1 = 0, z2 = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const double v = g * y[i] - a1 * z1 - a2 * z2;
            z2 = z1; z1 = v; y[i] = (float) v;
        }
    }
    float pk = 0.0f;
    for (auto v : y) pk = std::max (pk, std::abs (v));
    for (auto& v : y) v *= 0.5f / std::max (1.0e-9f, pk);
    return y;
}

double midiHz (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

// independent pitch meter: McLeod NSDF, direct time domain
double measure (const std::vector<float>& x, int64_t c, double sr, double fmin = 70, double fmax = 900)
{
    const int W = (int) (sr * 0.04);
    const int64_t s0 = c - W / 2;
    if (s0 < 0 || s0 + 2 * W >= (int64_t) x.size()) return 0;
    const int tmin = (int) (sr / fmax), tmax = std::min (W - 2, (int) (sr / fmin));
    std::vector<double> nsdf ((size_t) tmax + 2, 0.0);
    for (int t = 0; t <= tmax + 1; ++t)
    {
        double ac = 0, m = 0;
        for (int j = 0; j < W; ++j) { const double a = x[(size_t) (s0 + j)], b = x[(size_t) (s0 + j + t)]; ac += a * b; m += a * a + b * b; }
        nsdf[(size_t) t] = m > 0 ? 2 * ac / m : 0;
    }
    double best = -1; int bt = -1;
    for (int t = std::max (tmin, 1); t <= tmax; ++t) best = std::max (best, nsdf[(size_t) t]);
    for (int t = std::max (tmin, 1); t <= tmax; ++t)
        if (nsdf[(size_t) t] >= 0.93 * best && nsdf[(size_t) t] >= nsdf[(size_t) t - 1] && nsdf[(size_t) t] >= nsdf[(size_t) t + 1]) { bt = t; break; }
    if (bt < 1) return 0;
    const double a = nsdf[(size_t) bt - 1], b = nsdf[(size_t) bt], cc = nsdf[(size_t) bt + 1];
    const double den = a - 2 * b + cc;
    const double p = bt + (std::abs (den) > 1e-12 ? 0.5 * (a - cc) / den : 0.0);
    return sr / p;
}

void setP (TunaProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

std::vector<float> run (TunaProcessor& p, const std::vector<float>& in, double sr, int bs = 256, bool stereo = false)
{
    p.setPlayConfigDetails (2, 2, sr, bs);
    p.prepareToPlay (sr, bs);
    const int n = (int) in.size();
    juce::AudioBuffer<float> buf (2, n);
    for (int i = 0; i < n; ++i) { buf.setSample (0, i, in[(size_t) i]); buf.setSample (1, i, stereo ? -in[(size_t) i] : in[(size_t) i]); }
    juce::MidiBuffer m;
    for (int s = 0; s < n; s += bs)
    {
        juce::AudioBuffer<float> sub (buf.getArrayOfWritePointers(), 2, s, juce::jmin (bs, n - s));
        p.processBlock (sub, m);
    }
    return std::vector<float> (buf.getReadPointer (0), buf.getReadPointer (0) + n);
}

void resetParams (TunaProcessor& p)
{
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm)) r->setValueNotifyingHost (r->getDefaultValue());
}

void drain (TunaProcessor& p, std::vector<tuna::PitchPoint>& out)
{
    auto& s = p.sink;
    const int r = s.fifo.getNumReady();
    auto h = s.fifo.read (r);
    for (int i = 0; i < h.blockSize1; ++i) out.push_back (s.buf[(size_t) (h.startIndex1 + i)]);
    for (int i = 0; i < h.blockSize2; ++i) out.push_back (s.buf[(size_t) (h.startIndex2 + i)]);
}

// ----------------------------------------------------------------------------
void testDetection()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const int n = (int) (sr * 3.0);
        std::vector<double> f0 ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const double m = t < 1.0 ? 57.0 + 0.37 : t < 2.0 ? 57.37 + (t - 1.0) * 7.0 : 64.37 + 0.3 * std::sin (juce::MathConstants<double>::twoPi * 5.5 * t);
            f0[(size_t) i] = midiHz (m);
        }
        auto x = voice (sr, f0);
        TunaProcessor p;
        resetParams (p);
        setP (p, ID::amount, 0.0f);
        std::vector<tuna::PitchPoint> pts;
        p.setPlayConfigDetails (2, 2, sr, 256);
        p.prepareToPlay (sr, 256);
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer mb;
        for (int s = 0; s + 256 <= n; s += 256)
        {
            for (int i = 0; i < 256; ++i) { buf.setSample (0, i, x[(size_t) (s + i)]); buf.setSample (1, i, x[(size_t) (s + i)]); }
            p.processBlock (buf, mb);
            drain (p, pts);
        }
        double sum = 0, mx = 0; int cnt = 0, unv = 0;
        for (auto& q : pts)
        {
            if (q.time < (int64_t) (sr * 0.1)) continue;
            if (! q.voiced) { ++unv; continue; }
            const double truth = 69.0 + 12.0 * std::log2 (f0[(size_t) std::min<int64_t> (q.time, n - 1)] / 440.0);
            const double e = std::abs (q.in - truth) * 100.0;
            sum += e; mx = std::max (mx, e); ++cnt;
            if (e > 20.0 && sr == 48000.0 && getenv ("VDBG")) std::printf ("  t %.3f in %.2f truth %.2f\n", q.time / sr, q.in, truth);
        }
        std::printf ("detect  sr %6.0f: %d marks, mean err %.2f c, max %.2f c, unvoiced marks %d\n", sr, cnt, sum / std::max (1, cnt), mx, unv);
    }
}

void testCorrection (bool low, int range, double baseShift, const char* label, float retune = 0.0f)
{
    const double sr = 48000.0;
    const int n = (int) (sr * 4.0);
    std::vector<double> f0 ((size_t) n);
    const double notes[] = { 57.35, 60.0 - 0.32, 64.22, 62.0 + 0.3, 59.0 - 0.27, 57.0 + 0.33, 55.0 - 0.31, 57.0 + 0.1 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const int k = std::min (7, (int) (t / 0.5));
        double m = notes[k] + baseShift;
        if (std::fmod (t, 0.5) < 0.03 && k > 0) { const double a = std::fmod (t, 0.5) / 0.03; m = notes[k - 1] + baseShift + (notes[k] - notes[k - 1]) * a; }
        m += 0.12 * std::sin (juce::MathConstants<double>::twoPi * 5.2 * t) * std::min (1.0, std::fmod (t, 0.5) / 0.2);
        f0[(size_t) i] = midiHz (m);
    }
    auto x = voice (sr, f0);
    TunaProcessor p;
    resetParams (p);
    setP (p, ID::retune, retune);
    setP (p, ID::latency, low ? 1.0f : 0.0f);
    setP (p, ID::range, (float) range);
    auto y = run (p, x, sr);
    const int L = p.getLatencySamples();
    const double D = p.effDelayMs.load() * sr / 1000.0;
    const int64_t shift = (int64_t) std::lround (D);
    juce::ignoreUnused (L);
    double sum = 0, mx = 0; int cnt = 0;
    for (int k = 1; k < 8; ++k)
        for (double t = k * 0.5 + 0.12; t < k * 0.5 + 0.46; t += 0.01)
        {
            const int64_t c = (int64_t) (t * sr);
            const double fo = measure (y, c + shift, sr);
            if (fo <= 0) continue;
            const double m = 69.0 + 12.0 * std::log2 (fo / 440.0);
            const double e = std::abs (m - std::round (m)) * 100.0;
            sum += e; mx = std::max (mx, e); ++cnt;
            if (e > 10 && getenv ("VDBG2")) std::printf ("   win t %.2f  out %.2f\n", t, m);
        }
    std::printf ("correct %-28s latency %5.1f ms, effective delay %5.1f ms: mean %.2f c, max %.2f c (%d windows)\n",
                 label, p.getLatencySamples() * 1000.0 / sr, D * 1000.0 / sr, sum / std::max (1, cnt), mx, cnt);
}

void testIdentity (bool low)
{
    const double sr = 48000.0;
    const int n = (int) (sr * 3.0);
    std::vector<double> f0 ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        f0[(size_t) i] = (t > 1.3 && t < 1.45) ? 0.0 : midiHz (55.0 + 9.0 * t / 3.0 + 0.3 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * t));
    }
    auto x = voice (sr, f0);
    TunaProcessor p;
    resetParams (p);
    setP (p, ID::amount, 0.0f);
    setP (p, ID::latency, low ? 1.0f : 0.0f);
    p.engine.dbg = low && getenv ("VDBG4");
    auto y = run (p, x, sr);
    const int L = p.getLatencySamples();
    // best alignment (LOW mode: reported latency + adaptive source delay)
    int bestLag = L; double bestE = 1e30;
    for (int lag = L; lag < L + (int) (sr * 0.03); ++lag)
    {
        double e = 0;
        for (int i = (int) (sr * 1.6); i < (int) (sr * 2.6); i += 3) { const double d = y[(size_t) i] - x[(size_t) (i - lag)]; e += d * d; }
        if (e < bestE) { bestE = e; bestLag = lag; }
    }
    double es = 0, ee = 0;
    for (int i = (int) (sr * 0.5); i < n - 10; ++i)
    {
        const double d = y[(size_t) i] - x[(size_t) (i - bestLag)];
        es += (double) x[(size_t) (i - bestLag)] * x[(size_t) (i - bestLag)]; ee += d * d;
    }
    if (low)
    {
        // variable source delay: check each 80 ms block against its own best lag
        double tot = 0; int cnt = 0, lmin = 1 << 30, lmax = 0;
        for (int b0 = (int) (sr * 0.5); b0 + (int) (sr * 0.1) < n; b0 += (int) (sr * 0.08))
        {
            int bl = L; double be = 1e30, bs = 0;
            for (int lag = L; lag < L + (int) (sr * 0.03); ++lag)
            {
                double e = 0, s2 = 0;
                for (int i = b0; i < b0 + (int) (sr * 0.08); ++i) { const double d = y[(size_t) i] - x[(size_t) (i - lag)]; e += d * d; s2 += (double) x[(size_t) (i - lag)] * x[(size_t) (i - lag)]; }
                if (e < be) { be = e; bl = lag; bs = s2; }
            }
            if (getenv ("VDBG3")) std::printf ("  blk %.2f lag %d res %.1f\n", b0 / sr, bl, 10.0 * std::log10 (be / std::max (1e-30, bs)));
            if (bs > 1e-6) { tot += 10.0 * std::log10 (be / bs); ++cnt; lmin = std::min (lmin, bl); lmax = std::max (lmax, bl); }
        }
        std::printf ("null    LOW  reported %d smp, local delay %d..%d smp: mean block residual %.1f dB\n", L, lmin, lmax, tot / std::max (1, cnt));
        return;
    }
    std::printf ("null    %-4s reported %d smp, aligned at %d smp: residual %.1f dB\n", low ? "LOW" : "HQ", L, bestLag,
                 10.0 * std::log10 (ee / std::max (1e-30, es)));
}

// long-term spectrum peak picking for F1/F2
std::pair<double, double> formants (const std::vector<float>& x, double sr, int64_t a, int64_t b)
{
    const int order = 13, N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<double> acc ((size_t) N / 2, 0.0);
    std::vector<float> buf ((size_t) N * 2);
    int frames = 0;
    for (int64_t s = a; s + N < b; s += N / 2, ++frames)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = x[(size_t) (s + i)] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / N));
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int i = 0; i < N / 2; ++i) acc[(size_t) i] += buf[(size_t) i] * buf[(size_t) i];
    }
    // smooth heavily in frequency (envelope), +-150 Hz
    const int hw = (int) (150.0 / (sr / N));
    std::vector<double> env ((size_t) N / 2, 0.0);
    for (int i = 0; i < N / 2; ++i)
    {
        double s = 0; int c = 0;
        for (int j = std::max (0, i - hw); j < std::min (N / 2, i + hw); ++j) { s += acc[(size_t) j]; ++c; }
        env[(size_t) i] = s / c;
    }
    auto peak = [&] (double lo, double hi)
    {
        int bi = (int) (lo / (sr / N)); double bv = -1;
        for (int i = (int) (lo / (sr / N)); i < (int) (hi / (sr / N)); ++i) if (env[(size_t) i] > bv) { bv = env[(size_t) i]; bi = i; }
        return bi * sr / N;
    };
    return { peak (400, 1000), peak (1000, 1700) };
}

void testFormants()
{
    const double sr = 48000.0;
    const int n = (int) (sr * 3.0);
    std::vector<double> f0 ((size_t) n);
    for (int i = 0; i < n; ++i) f0[(size_t) i] = midiHz (50.0 + 0.2 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * i / sr) + 3.0 * i / n);
    auto x = voice (sr, f0, { { 620, 80 }, { 1200, 90 }, { 2500, 120 }, { 3400, 150 } });
    auto fi = formants (x, sr, (int64_t) (sr * 0.5), n - 1);
    std::printf ("formant input                      F1 %4.0f  F2 %4.0f\n", fi.first, fi.second);
    for (int mode = 0; mode < 4; ++mode)
    {
        TunaProcessor p;
        resetParams (p);
        setP (p, ID::amount, 0.0f);
        setP (p, ID::range, 2.0f);
        float tr = 0, fm = 0; bool pres = true;
        if (mode == 0) { tr = 5; }
        if (mode == 1) { tr = 5; pres = false; }
        if (mode == 2) { tr = -7; }
        if (mode == 3) { fm = 3; }
        setP (p, ID::transpose, tr); setP (p, ID::formant, fm); setP (p, ID::preserve, pres ? 1.0f : 0.0f);
        auto y = run (p, x, sr);
        const int L = p.getLatencySamples();
        auto fo = formants (y, sr, (int64_t) (sr * 0.5) + L, n - 1);
        const double fout = measure (y, (int64_t) (sr * 1.5) + L, sr, 50, 900), fin = measure (x, (int64_t) (sr * 1.5), sr, 50, 900);
        std::printf ("formant transpose %+3.0f fmt %+2.0f %-8s F1 %4.0f  F2 %4.0f   pitch %+6.1f st\n", tr, fm, pres ? "preserve" : "follow",
                     fo.first, fo.second, 12.0 * std::log2 (fout / fin));
    }
}

void sweep()
{
    int bad = 0; float worst = -200.0f;
    std::vector<double> f0 ((size_t) 48000 * 2);
    for (size_t i = 0; i < f0.size(); ++i) f0[i] = (i / 6000) % 3 == 2 ? 0.0 : midiHz (45.0 + 30.0 * (double) i / f0.size());
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int range = 0; range < 5; ++range)
            for (int low = 0; low < 2; ++low)
            {
                std::vector<double> ff (f0.size() * (size_t) (sr / 48000.0) / 2);
                for (size_t i = 0; i < ff.size(); ++i) ff[i] = f0[std::min (f0.size() - 1, (size_t) (i * 48000.0 / sr))];
                auto x = voice (sr, ff);
                TunaProcessor p;
                resetParams (p);
                setP (p, ID::range, (float) range); setP (p, ID::latency, (float) low);
                setP (p, ID::retune, (float) (range * 37 % 120)); setP (p, ID::humanize, 60.0f); setP (p, ID::flex, low ? 40.0f : 0.0f);
                setP (p, ID::natvib, -60.0f); setP (p, ID::formant, range % 2 ? -12.0f : 12.0f); setP (p, ID::transpose, low ? -24.0f : 24.0f);
                setP (p, ID::vibDepth, 60.0f); setP (p, ID::vibShape, (float) (range % 4)); setP (p, ID::preserve, (float) (range % 2));
                auto y = run (p, x, sr, range == 3 ? 37 : 512, true);
                for (auto v : y)
                {
                    if (! std::isfinite (v)) { ++bad; break; }
                    worst = std::max (worst, juce::Decibels::gainToDecibels (std::abs (v)));
                }
            }
    std::printf ("sweep   40 configs: %d non-finite, worst peak %.2f dBFS (input peak -6)\n", bad, worst);
}

void cpu()
{
    const double sr = 48000.0;
    const int n = (int) (sr * 10.0);
    std::vector<double> f0 ((size_t) n);
    for (int i = 0; i < n; ++i) f0[(size_t) i] = midiHz (52.0 + 0.3 * std::sin (i / sr * 30.0) + 12.0 * i / n);
    auto x = voice (sr, f0);
    for (int range : { 1, 4 })
    {
        TunaProcessor p;
        resetParams (p);
        setP (p, ID::range, (float) range);
        setP (p, ID::transpose, 3.0f);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        run (p, x, sr, 128, true);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("cpu     %-12s stereo 48k: %.2f%% of one core (this machine)\n", tuna::ranges()[(size_t) range].name, ms / 100.0);
    }
}

void shots (const juce::File& dir)
{
    dir.createDirectory();
    const double sr = 48000.0;
    const int n = (int) (sr * 4.2);
    std::vector<double> f0 ((size_t) n);
    const double notes[] = { 57.3, 60.4, 64.2, 62.35, 60.2, 59.6, 57.4, 0.0, 64.3 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const int k = std::min (8, (int) (t / 0.45));
        double m = notes[k];
        if (m <= 0.0) { f0[(size_t) i] = 0.0; continue; }
        const double tt = std::fmod (t, 0.45);
        if (tt < 0.05 && k > 0 && notes[k - 1] > 0) m = notes[k - 1] + (notes[k] - notes[k - 1]) * (tt / 0.05);
        m += 0.25 * std::sin (juce::MathConstants<double>::twoPi * 5.4 * t) * std::min (1.0, tt / 0.25);
        f0[(size_t) i] = midiHz (m);
    }
    auto x = voice (sr, f0);

    for (int skinI = 0; skinI < ui::numSkins(); ++skinI)
    {
        TunaProcessor p;
        resetParams (p);
        p.applyScale (9, 2); // A minor
        p.setNoteState (6, 2);  // F# bypass, to show it
        setP (p, ID::retune, 35.0f); setP (p, ID::humanize, 40.0f); setP (p, ID::flex, 15.0f);
        setP (p, ID::natvib, -20.0f); setP (p, ID::formant, 0.0f); setP (p, ID::vibDepth, 18.0f);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* e = dynamic_cast<TunaEditor*> (ed.get());
        e->setSkin (skinI);
        p.setPlayConfigDetails (2, 2, sr, 256);
        p.prepareToPlay (sr, 256);
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer mb;
        for (int s = 0; s + 256 <= n; s += 256)
        {
            for (int i = 0; i < 256; ++i) { buf.setSample (0, i, x[(size_t) (s + i)]); buf.setSample (1, i, x[(size_t) (s + i)]); }
            p.processBlock (buf, mb);
            if (getenv ("VDUMP")) { std::vector<tuna::PitchPoint> d; drain (p, d); for (auto& q : d) if (q.time > sr * 3.1) std::printf ("%.4f v%d in %.2f out %.2f tg %.1f\n", q.time / sr, q.voiced, q.in, q.out, q.target); }
            else if ((s / 256) % 8 == 0) e->tickForRender();
        }
        e->tickForRender();
        ed->setSize (TunaContent::W * 2, TunaContent::H * 2);
        juce::PNGImageFormat png;
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (dir.getChildFile ("main_" + juce::String (ui::skin (skinI).name) + ".png"));
            os.setPosition (0); os.truncate();
            png.writeImageToStream (img, os);
        }
        e->getContent().showAdvanced (true);
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (dir.getChildFile ("advanced_" + juce::String (ui::skin (skinI).name) + ".png"));
            os.setPosition (0); os.truncate();
            png.writeImageToStream (img, os);
        }
        std::printf ("shot skin %d ok\n", skinI);
    }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String mode = argc > 1 ? argv[1] : "test";
    if (mode == "yin")
    {
        const double sr = 48000;
        tuna::YinDetector y; y.prepare (2000); y.configure ((int) std::ceil (sr / 80.0) + 2, (int) (sr / 900.0));
        std::vector<double> f0 ((size_t) sr, midiHz (57.37));
        auto x = voice (sr, f0);
        for (int off = 4000; off < 40000; off += 3331)
        {
            auto e = y.analyse (x.data() + off, 0.21f, 0.45f, 0.001f);
            std::printf ("yin period %.3f -> %.2f midi (truth 57.37) aper %.4f v %d\n", e.period, 69 + 12 * std::log2 (sr / e.period / 440.0), e.aperiodicity, (int) e.voiced);
        }
        return 0;
    }
    if (mode == "test")
    {
        testDetection();
        testCorrection (false, 1, 0.0, "HQ  alto/tenor retune 0");
        testCorrection (true, 1, 0.0, "LOW alto/tenor retune 0");
        testCorrection (true, 0, 12.0, "LOW soprano retune 0");
        testCorrection (false, 2, -7.0, "HQ  low male retune 0");
        testCorrection (false, 1, 0.0, "HQ  alto/tenor retune 25", 25.0f);
        testIdentity (false);
        testIdentity (true);
        testFormants();
        sweep();
        cpu();
    }
    else if (mode == "shots")
        shots (juce::File (argc > 2 ? argv[2] : "shots").getFullPathName().isEmpty() ? juce::File::getCurrentWorkingDirectory()
                                                                                       : juce::File::getCurrentWorkingDirectory().getChildFile (argc > 2 ? argv[2] : "shots"));
    return 0;
}
