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

const std::vector<float>& displayFreqs()
{
    static const std::vector<float> f = []
    {
        std::vector<float> v;
        const int n = (int) std::floor (48.0 * std::log2 (20000.0 / 20.0)) + 1;
        for (int i = 0; i < n; ++i) v.push_back ((float) (20.0 * std::pow (2.0, i / 48.0)));
        return v;
    }();
    return f;
}

void powerToDisplayDb (const std::vector<double>& p, double sr, int N, std::vector<float>& out)
{
    const auto& g = displayFreqs();
    out.resize (g.size());
    const int nb = (int) p.size();
    static thread_local std::vector<double> prefix;
    prefix.resize ((size_t) nb + 1);
    prefix[0] = 0;
    for (int b = 0; b < nb; ++b) prefix[(size_t) b + 1] = prefix[(size_t) b] + p[(size_t) b];

    const double binHz = sr / N;
    const double half = std::pow (2.0, 1.0 / 12.0); // +-1/12 octave = 1/6 octave window
    for (size_t i = 0; i < g.size(); ++i)
    {
        const double lo = g[i] / half / binHz, hi = g[i] * half / binHz;
        const int b0 = std::max (1, (int) std::ceil (lo)), b1 = std::min (nb - 1, (int) std::floor (hi));
        double v;
        if (b1 >= b0) v = (prefix[(size_t) b1 + 1] - prefix[(size_t) b0]) / (b1 - b0 + 1);
        else
        {
            const double pos = g[i] / binHz;
            const int a = std::clamp ((int) std::floor (pos), 0, nb - 1), b = std::min (a + 1, nb - 1);
            const double t = pos - a;
            v = p[(size_t) a] * (1.0 - t) + p[(size_t) b] * t;
        }
        out[i] = (float) (10.0 * std::log10 (v + 1.0e-20));
    }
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

// Greedy bell fitting of a desired correction curve ("want", dB on the grid).
// Puts a bell on the biggest remaining deviation, never twins or fights bands,
// then re-fits all gains by least squares.
static std::vector<EqBand> fitBands (const std::vector<float>& want, const std::vector<bool>& valid,
                                     double sr, int maxBands, double qMin, double qMax,
                                     float threshold, float maxCut, float maxBoost, float minOppositeOct)
{
    const auto& g = gridFreqs();
    const int n = (int) g.size();
    std::vector<EqBand> placed;
    std::vector<bool> blocked ((size_t) n, false);

    auto residual = [&]
    {
        std::vector<float> r = want;
        for (auto& b : placed)
        {
            const auto c = BiquadCoeffs::peak (sr, b.freq, b.q, b.gainDb);
            for (int i = 0; i < n; ++i) r[(size_t) i] -= (float) c.magnitudeDb (g[(size_t) i], sr);
        }
        for (int i = 0; i < n; ++i) if (! valid[(size_t) i]) r[(size_t) i] = 0;
        return r;
    };

    for (int iter = 0; iter < maxBands * 4 && maxBands > 0; ++iter)
    {
        const auto r = residual();
        int best = -1; float bestAbs = 0;
        for (int i = 0; i < n; ++i)
            if (valid[(size_t) i] && ! blocked[(size_t) i] && std::abs (r[(size_t) i]) > bestAbs)
            { bestAbs = std::abs (r[(size_t) i]); best = i; }
        if (best < 0 || bestAbs < threshold) break;
        const float peak = r[(size_t) best];

        bool fights = false; EqBand* same = nullptr;
        for (auto& b : placed)
        {
            const float d = std::abs (std::log2 (b.freq / g[(size_t) best]));
            if (d < minOppositeOct && b.gainDb * peak < 0) fights = true;
            if (d < 0.35f && b.gainDb * peak > 0) same = &b;
        }
        if (fights)
        {
            for (int k = std::max (0, best - 3); k <= std::min (n - 1, best + 3); ++k) blocked[(size_t) k] = true;
            continue;
        }
        if (same != nullptr)
        {
            const float before = same->gainDb;
            same->gainDb = std::clamp (same->gainDb + peak * 0.7f, -maxCut, maxBoost);
            if (std::abs (same->gainDb - before) < 0.2f)
                for (int k = std::max (0, best - 2); k <= std::min (n - 1, best + 2); ++k) blocked[(size_t) k] = true;
            continue;
        }
        if ((int) placed.size() >= maxBands) break;

        const float half = std::abs (peak) * 0.5f;
        int L = best, R = best;
        while (L > 0 && r[(size_t) (L - 1)] * peak > 0 && std::abs (r[(size_t) (L - 1)]) > half) --L;
        while (R < n - 1 && r[(size_t) (R + 1)] * peak > 0 && std::abs (r[(size_t) (R + 1)]) > half) ++R;

        const double bwOct = std::clamp ((double) (R - L + 1) / kPointsPerOctave, 0.15, 3.0);
        const double p2 = std::pow (2.0, bwOct);
        EqBand b;
        b.on = true;
        b.freq = std::sqrt (g[(size_t) L] * g[(size_t) R]);
        b.q = (float) std::clamp (std::sqrt (p2) / (p2 - 1.0), qMin, qMax);
        b.gainDb = std::clamp (peak, -maxCut, maxBoost);
        placed.push_back (b);
    }

    for (int pass = 0; pass < 4; ++pass)
        for (auto& b : placed)
        {
            const float keep = b.gainDb;
            b.gainDb = 0.0f;
            const auto r = residual();
            const auto unit = BiquadCoeffs::peak (sr, b.freq, b.q, 6.0);
            double num = 0, den = 0;
            for (int i = 0; i < n; ++i)
            {
                if (! valid[(size_t) i]) continue;
                const double s = unit.magnitudeDb (g[(size_t) i], sr) / 6.0;
                num += s * r[(size_t) i]; den += s * s;
            }
            double gNew = den > 1e-6 ? num / den : keep;
            if (gNew * keep < 0) gNew = 0;
            b.gainDb = (float) std::clamp (gNew, (double) -maxCut, (double) maxBoost);
        }

    placed.erase (std::remove_if (placed.begin(), placed.end(),
                                  [] (const EqBand& b) { return std::abs (b.gainDb) < 0.7f; }), placed.end());
    return placed;
}

EqResult fitEq (const Profile& prof, const std::vector<float>& measuredRaw, double sr, float learnedSeconds)
{
    EqResult res;
    const auto& g = gridFreqs();
    const int n = (int) g.size();
    if ((int) measuredRaw.size() != n) return res;

    const auto m6 = smooth (measuredRaw, 1);   // ~1/6 octave: shows resonances
    const auto mOct = smooth (measuredRaw, 6); // ~1 octave: overall tonal balance

    std::vector<bool> valid ((size_t) n, false);
    float peakM = -200.0f;
    for (int i = 0; i < n; ++i)
    {
        const float f = g[(size_t) i];
        bool ok = f >= prof.fitLoHz && f <= prof.fitHiHz && f < 0.45 * sr;
        if (prof.hpfHz > 0) ok = ok && f > prof.hpfHz * 1.3f;
        valid[(size_t) i] = ok;
        if (ok) peakM = std::max (peakM, mOct[(size_t) i]);
    }
    if (peakM < -100.0f)
    {
        res.explanation = "No usable signal was detected. Press LEARN, then play the part in Cubase.";
        return res;
    }

    std::vector<bool> strong ((size_t) n);
    for (int i = 0; i < n; ++i) strong[(size_t) i] = valid[(size_t) i] && mOct[(size_t) i] > peakM - 30.0f;

    // Align the target where the source has its ENERGY (a kick is matched on its low end, hats on their top).
    std::vector<float> t ((size_t) n);
    std::vector<std::pair<float, double>> dw; // (difference, weight) -> weighted median, robust to one big bump
    for (int i = 0; i < n; ++i)
    {
        t[(size_t) i] = targetDbAt (prof, g[(size_t) i]);
        if (strong[(size_t) i])
            dw.emplace_back (mOct[(size_t) i] - t[(size_t) i], std::pow (10.0, (mOct[(size_t) i] - peakM) / 20.0));
    }
    std::sort (dw.begin(), dw.end());
    double total = 0; for (auto& p : dw) total += p.second;
    double acc = 0; float offset = dw.empty() ? 0.0f : dw.back().first;
    for (auto& p : dw) { acc += p.second; if (acc >= total * 0.5) { offset = p.first; break; } }
    for (auto& v : t) v += offset;

    // 1) Tone: broad, gentle moves toward the target (70 % of the difference).
    std::vector<float> tone ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i) tone[(size_t) i] = t[(size_t) i] - mOct[(size_t) i];
    tone = smooth (tone, 8); // ~1.5 octave: tone moves must be broad and musical
    for (int i = 0; i < n; ++i)
    {
        auto& v = tone[(size_t) i];
        if (! valid[(size_t) i]) { v = 0; continue; }
        v = std::clamp (v * 0.7f, -prof.maxCutDb, prof.maxBoostDb);
        if (! strong[(size_t) i]) v = std::min (v, 0.0f); // never boost where the source has (almost) nothing
        const float f = g[(size_t) i];
        if (f >= prof.noBoostLoHz && f <= prof.noBoostHiHz) v = std::min (v, 0.0f); // never add mud
    }
    const auto toneBands = fitBands (tone, valid, sr, 3, 0.5, 1.0, 1.5f, prof.maxCutDb, prof.maxBoostDb, 1.3f);

    // 2) Resonances: narrow peaks sticking out of the source's own smoothed spectrum.
    std::vector<EqBand> resBands;
    if (prof.fixResonances)
    {
        std::vector<float> want ((size_t) n, 0.0f);
        std::vector<bool> resValid ((size_t) n, false);
        for (int i = 0; i < n; ++i)
        {
            const float f = g[(size_t) i];
            resValid[(size_t) i] = valid[(size_t) i] && strong[(size_t) i] && f >= prof.resLoHz && f <= prof.resHiHz;
            const float excess = m6[(size_t) i] - mOct[(size_t) i];
            if (resValid[(size_t) i] && excess > 3.0f)
                want[(size_t) i] = -std::min ((excess - 2.0f) * 0.8f, 6.0f);
        }
        const int room = kNumBands - (int) toneBands.size();
        resBands = fitBands (want, resValid, sr, std::min (3, room), 2.0, 8.0, 1.0f, 6.0f, 0.0f, 0.5f);
    }

    std::vector<EqBand> placed = toneBands;
    placed.insert (placed.end(), resBands.begin(), resBands.end());
    std::sort (placed.begin(), placed.end(), [] (const EqBand& a, const EqBand& b) { return a.freq < b.freq; });
    if (placed.size() > (size_t) kNumBands) placed.resize ((size_t) kNumBands);

    for (size_t i = 0; i < placed.size(); ++i) res.bands[i] = placed[i];
    for (size_t i = placed.size(); i < (size_t) kNumBands; ++i)
    {
        res.bands[i].on = false;
        res.bands[i].freq = 100.0f * std::pow (2.0f, (float) i * 1.4f);
        res.bands[i].gainDb = 0.0f;
        res.bands[i].q = 1.0f;
    }

    res.hpfOn = prof.hpfHz > 0;
    res.hpfHz = prof.hpfHz > 0 ? prof.hpfHz : 30.0f;
    res.lpfOn = false;
    res.lpfHz = 20000.0f;

    char head[160];
    std::snprintf (head, sizeof head, "Learned %.1f s as \"%s\".\n", learnedSeconds, prof.name.c_str());
    std::string e = head;
    if (res.hpfOn) e += "HPF " + fmtHz (res.hpfHz) + " - removes useless energy below the source.\n";
    if (placed.empty()) e += "Tone is already close to the target - no bells needed.\n";
    auto isRes = [&] (const EqBand& b)
    { for (auto& r : resBands) if (std::abs (r.freq - b.freq) < 0.01f && std::abs (r.gainDb - b.gainDb) < 0.01f) return true; return false; };
    for (auto& b : placed)
    {
        char line[220];
        if (isRes (b))
            std::snprintf (line, sizeof line, "RESONANCE %+.1f dB @ %s (narrow, Q %.1f) - tames a ringing peak\n",
                           b.gainDb, fmtHz (b.freq).c_str(), b.q);
        else
            std::snprintf (line, sizeof line, "TONE      %+.1f dB @ %s (wide, Q %.1f) - %s\n",
                           b.gainDb, fmtHz (b.freq).c_str(), b.q, describeMove (b.freq, b.gainDb).c_str());
        e += line;
    }
    e += "Use AMOUNT to blend. Drag any point to adjust by ear.";

    res.explanation = e;
    res.targetGridDb = t;
    for (int i = 0; i < n; ++i)
        if (! strong[(size_t) i]) res.targetGridDb[(size_t) i] = -999.0f; // not drawn: the source has no energy there
    res.measuredGridDb = mOct;
    res.ok = true;
    return res;
}
} // namespace zetta
