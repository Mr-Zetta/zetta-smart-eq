#include "SmartAnalyzer.h"
#include "Biquad.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace zetta
{
static constexpr int kPointsPerOctave = 12;

const std::vector<float>& gridFreqs()
{
    static const std::vector<float> f = []
    {
        std::vector<float> v;
        const int n = (int) std::floor (kPointsPerOctave * std::log2 (20000.0 / 20.0)) + 1;
        for (int i = 0; i < n; ++i)
            v.push_back ((float) (20.0 * std::pow (2.0, (double) i / kPointsPerOctave)));
        return v;
    }();
    return f;
}

std::vector<float> powerSpectrumToGridDb (const std::vector<double>& p, double sr, int N)
{
    const auto& g = gridFreqs();
    std::vector<float> out (g.size(), -150.0f);
    const int numBins = (int) p.size();
    const double binHz = sr / N;
    const double halfStep = std::pow (2.0, 0.5 / kPointsPerOctave);

    for (size_t i = 0; i < g.size(); ++i)
    {
        const double lo = g[i] / halfStep, hi = g[i] * halfStep;
        const int b0 = (int) std::ceil (lo / binHz), b1 = (int) std::floor (hi / binHz);
        double sum = 0; int count = 0;
        for (int b = std::max (1, b0); b <= std::min (b1, numBins - 1); ++b) { sum += p[(size_t) b]; ++count; }

        double v;
        if (count > 0) v = sum / count;
        else
        {   // band narrower than one FFT bin: interpolate between neighbours
            const double pos = g[i] / binHz;
            const int a = std::clamp ((int) std::floor (pos), 0, numBins - 1);
            const int b = std::min (a + 1, numBins - 1);
            const double t = pos - a;
            v = p[(size_t) a] * (1.0 - t) + p[(size_t) b] * t;
        }
        out[i] = (float) (10.0 * std::log10 (v + 1.0e-20));
    }
    return out;
}

static std::vector<float> smooth (const std::vector<float>& x, int radius)
{
    std::vector<float> y (x.size());
    for (int i = 0; i < (int) x.size(); ++i)
    {
        double s = 0; int n = 0;
        for (int k = i - radius; k <= i + radius; ++k)
            if (k >= 0 && k < (int) x.size()) { s += x[(size_t) k]; ++n; }
        y[(size_t) i] = (float) (s / n);
    }
    return y;
}

std::string describeMove (float f, float g)
{
    const bool cut = g < 0;
    if (f < 40)    return cut ? "removes excess sub rumble"         : "adds deep sub weight";
    if (f < 100)   return cut ? "tightens a boomy low end"          : "adds low-end punch and body";
    if (f < 250)   return cut ? "reduces boom and muddy warmth"     : "adds warmth and body";
    if (f < 500)   return cut ? "cleans up mud and boxiness"        : "adds fullness";
    if (f < 1000)  return cut ? "reduces honky / nasal tone"        : "adds midrange presence";
    if (f < 2500)  return cut ? "reduces hardness and harshness"    : "adds bite and presence";
    if (f < 5000)  return cut ? "softens a harsh attack"            : "adds attack and clarity";
    if (f < 9000)  return cut ? "tames sizzle / sibilance"          : "adds crispness";
    return               cut ? "reduces a brittle top end"         : "adds air and sparkle";
}

static std::string fmtHz (float f)
{
    char b[32];
    if (f >= 1000) std::snprintf (b, sizeof b, "%.1f kHz", f / 1000.0f);
    else           std::snprintf (b, sizeof b, "%.0f Hz", f);
    return b;
}

EqResult fitEq (const Profile& prof, const std::vector<float>& measuredRaw, double sr, float learnedSeconds)
{
    EqResult res;
    const auto& g = gridFreqs();
    const int n = (int) g.size();
    if ((int) measuredRaw.size() != n) return res;

    const auto m = smooth (measuredRaw, 2); // ~1/3 octave

    // Where may the EQ act?
    std::vector<bool> valid ((size_t) n, false);
    float peakM = -200.0f;
    for (int i = 0; i < n; ++i)
    {
        const float f = g[(size_t) i];
        bool ok = f >= prof.fitLoHz && f <= prof.fitHiHz && f < 0.45 * sr;
        if (prof.hpfHz > 0) ok = ok && f > prof.hpfHz * 1.3f;
        if (prof.lpfHz > 0) ok = ok && f < prof.lpfHz * 0.8f;
        valid[(size_t) i] = ok;
        if (ok) peakM = std::max (peakM, m[(size_t) i]);
    }

    if (peakM < -100.0f)
    {
        res.explanation = "No usable signal was detected. Press Learn, then play the part in Cubase.";
        return res;
    }

    // Align the target to the measured level (median of the difference).
    std::vector<float> t ((size_t) n), diffs;
    for (int i = 0; i < n; ++i)
    {
        t[(size_t) i] = targetDbAt (prof, g[(size_t) i]);
        if (valid[(size_t) i]) diffs.push_back (m[(size_t) i] - t[(size_t) i]);
    }
    std::nth_element (diffs.begin(), diffs.begin() + (long) diffs.size() / 2, diffs.end());
    const float offset = diffs[diffs.size() / 2];
    for (auto& v : t) v += offset;

    // Desired correction ("want"), smoothed to ~1/2 octave so we fix tonal balance, not noise.
    std::vector<float> want ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i)
        want[(size_t) i] = t[(size_t) i] - m[(size_t) i];
    want = smooth (want, 3);
    for (int i = 0; i < n; ++i)
    {
        auto& v = want[(size_t) i];
        if (! valid[(size_t) i]) { v = 0; continue; }
        v = std::clamp (v, -prof.maxCutDb, prof.maxBoostDb);
        if (m[(size_t) i] < peakM - 45.0f) v = std::min (v, 0.0f); // never boost "nothing" (only noise there)
    }

    // The suggested high-pass is part of the result, so the bells must account for it.
    std::vector<float> hpfResp ((size_t) n, 0.0f);
    if (prof.hpfHz > 0)
    {
        const auto hc = BiquadCoeffs::highPass (sr, prof.hpfHz);
        for (int i = 0; i < n; ++i) hpfResp[(size_t) i] = (float) hc.magnitudeDb (g[(size_t) i], sr);
    }

    std::vector<EqBand> placed;
    std::vector<bool> blocked ((size_t) n, false);
    auto bandResp = [&] (const EqBand& b, int i)
    { return (float) BiquadCoeffs::peak (sr, b.freq, b.q, b.gainDb).magnitudeDb (g[(size_t) i], sr); };
    auto residual = [&]
    {
        std::vector<float> r = want;
        for (int i = 0; i < n; ++i) r[(size_t) i] -= hpfResp[(size_t) i];
        for (auto& b : placed)
            for (int i = 0; i < n; ++i) r[(size_t) i] -= bandResp (b, i);
        for (int i = 0; i < n; ++i) if (! valid[(size_t) i]) r[(size_t) i] = 0;
        return r;
    };

    // Greedy placement: bell on the biggest remaining problem, repeat.
    const int maxBands = std::min (prof.maxBands, kNumBands);
    for (int iter = 0; iter < maxBands * 4 && (int) placed.size() <= maxBands; ++iter)
    {
        const auto r = residual();
        int best = -1; float bestAbs = 0;
        for (int i = 0; i < n; ++i)
            if (valid[(size_t) i] && ! blocked[(size_t) i] && std::abs (r[(size_t) i]) > bestAbs) { bestAbs = std::abs (r[(size_t) i]); best = i; }
        if (best < 0 || bestAbs < 1.0f) break;

        const float peak = r[(size_t) best];

        // Opposite-direction twin of an existing band (e.g. +2 dB right next to -6 dB)? Skip that spot.
        bool fights = false;
        for (auto& b : placed)
            if (std::abs (std::log2 (b.freq / g[(size_t) best])) < 0.4f && b.gainDb * peak < 0) fights = true;
        if (fights)
        {
            for (int k = std::max (0, best - 3); k <= std::min (n - 1, best + 3); ++k) blocked[(size_t) k] = true;
            continue;
        }

        // Same region as an existing band with the same direction? Deepen that band instead of adding a twin.
        EqBand* near = nullptr;
        for (auto& b : placed)
            if (std::abs (std::log2 (b.freq / g[(size_t) best])) < 0.5f && b.gainDb * peak > 0) near = &b;
        if (near != nullptr)
        {
            const float before = near->gainDb;
            near->gainDb = std::clamp (near->gainDb + peak * 0.7f, -prof.maxCutDb, prof.maxBoostDb);
            if (std::abs (near->gainDb - before) < 0.2f) break; // capped: nothing more to gain
            continue;
        }
        if ((int) placed.size() == maxBands) break;

        const float half = std::abs (peak) * 0.5f;
        int L = best, R = best;
        while (L > 0 && r[(size_t) (L - 1)] * peak > 0 && std::abs (r[(size_t) (L - 1)]) > half) --L;
        while (R < n - 1 && r[(size_t) (R + 1)] * peak > 0 && std::abs (r[(size_t) (R + 1)]) > half) ++R;

        const double bwOct = std::clamp ((double) (R - L + 1) / kPointsPerOctave, 0.25, 3.0);
        const double p2 = std::pow (2.0, bwOct);
        const double qMax = peak > 0 ? 2.0 : 5.0; // narrow boosts sound bad; cuts may be surgical
        EqBand b;
        b.on = true;
        b.freq = std::sqrt (g[(size_t) L] * g[(size_t) R]);
        b.q = (float) std::clamp (std::sqrt (p2) / (p2 - 1.0), 0.4, qMax);
        b.gainDb = peak;
        placed.push_back (b);
    }

    // Refinement: re-fit every gain so overlapping bands don't overshoot.
    for (int pass = 0; pass < 4; ++pass)
    {
        for (auto& b : placed)
        {
            const float keep = b.gainDb;
            b.gainDb = 0.0f;
            const auto r = residual(); // what's left for this band to do
            const auto unit = BiquadCoeffs::peak (sr, b.freq, b.q, 6.0);
            double num = 0, den = 0;
            for (int i = 0; i < n; ++i)
            {
                if (! valid[(size_t) i]) continue;
                const double s = unit.magnitudeDb (g[(size_t) i], sr) / 6.0;
                num += s * r[(size_t) i]; den += s * s;
            }
            double gNew = den > 1e-6 ? num / den : keep;
            if (gNew * keep < 0) gNew = 0; // never flip a band's direction
            b.gainDb = (float) std::clamp (gNew, (double) -prof.maxCutDb, (double) prof.maxBoostDb);
        }
    }

    placed.erase (std::remove_if (placed.begin(), placed.end(), [] (const EqBand& b) { return std::abs (b.gainDb) < 1.0f; }), placed.end());
    std::sort (placed.begin(), placed.end(), [] (const EqBand& a, const EqBand& b) { return a.freq < b.freq; });

    for (size_t i = 0; i < placed.size() && i < (size_t) kNumBands; ++i)
        res.bands[i] = placed[i];
    for (size_t i = placed.size(); i < (size_t) kNumBands; ++i)
    {   // spread unused bands so they are easy to grab in the UI
        res.bands[i].on = false;
        res.bands[i].freq = 100.0f * std::pow (2.0f, (float) i * 1.4f);
        res.bands[i].gainDb = 0.0f;
        res.bands[i].q = 1.0f;
    }

    res.hpfOn = prof.hpfHz > 0;
    res.hpfHz = prof.hpfHz > 0 ? prof.hpfHz : 30.0f;
    res.lpfOn = prof.lpfHz > 0;
    res.lpfHz = prof.lpfHz > 0 ? prof.lpfHz : 20000.0f;

    // Explanation
    char head[160];
    std::snprintf (head, sizeof head, "Learned %.1f s as \"%s\". ", learnedSeconds, prof.name.c_str());
    std::string e = head;
    if (placed.empty()) e += "Already well balanced - no bell bands needed.\n";
    else
    {
        const auto worst = *std::max_element (placed.begin(), placed.end(),
                                              [] (const EqBand& a, const EqBand& b) { return std::abs (a.gainDb) < std::abs (b.gainDb); });
        e += "Biggest issue: " + fmtHz (worst.freq) + " (" + describeMove (worst.freq, worst.gainDb) + ").\n";
    }
    if (res.hpfOn)
        e += "HPF " + fmtHz (res.hpfHz) + " - removes useless low energy below the source.\n";
    for (auto& b : placed)
    {
        char line[200];
        std::snprintf (line, sizeof line, "%+.1f dB @ %s (Q %.1f) - %s\n",
                       b.gainDb, fmtHz (b.freq).c_str(), b.q, describeMove (b.freq, b.gainDb).c_str());
        e += line;
    }
    e += "Tip: use Amount to blend. Drag any point to adjust by ear.";

    res.explanation = e;
    res.targetGridDb = t;
    res.measuredGridDb = m;
    res.ok = true;
    return res;
}
} // namespace zetta
