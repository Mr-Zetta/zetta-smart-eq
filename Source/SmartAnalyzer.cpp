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

float smartBandFreq (int k) { return (float) (20.0 * std::pow (2.0, k / 3.0)); }

// Solve (A^T A + lambda I) x = A^T b for the smart-bank gains (small dense system, Gaussian elimination).
static std::vector<double> solveRidge (const std::vector<std::vector<double>>& A, const std::vector<double>& b,
                                       const std::vector<bool>& rowOk, int nb, double lambda)
{
    std::vector<std::vector<double>> M ((size_t) nb, std::vector<double> ((size_t) nb + 1, 0.0));
    for (size_t r = 0; r < A.size(); ++r)
    {
        if (! rowOk[r]) continue;
        for (int i = 0; i < nb; ++i)
        {
            M[(size_t) i][(size_t) nb] += A[r][(size_t) i] * b[r];
            for (int j = 0; j < nb; ++j) M[(size_t) i][(size_t) j] += A[r][(size_t) i] * A[r][(size_t) j];
        }
    }
    for (int i = 0; i < nb; ++i) M[(size_t) i][(size_t) i] += lambda;
    for (int c = 0; c < nb; ++c)
    {
        int piv = c;
        for (int r = c + 1; r < nb; ++r) if (std::abs (M[(size_t) r][(size_t) c]) > std::abs (M[(size_t) piv][(size_t) c])) piv = r;
        std::swap (M[(size_t) c], M[(size_t) piv]);
        const double d = M[(size_t) c][(size_t) c];
        if (std::abs (d) < 1e-12) continue;
        for (int r = 0; r < nb; ++r)
        {
            if (r == c) continue;
            const double f = M[(size_t) r][(size_t) c] / d;
            for (int k = c; k <= nb; ++k) M[(size_t) r][(size_t) k] -= f * M[(size_t) c][(size_t) k];
        }
    }
    std::vector<double> x ((size_t) nb, 0.0);
    for (int i = 0; i < nb; ++i)
        if (std::abs (M[(size_t) i][(size_t) i]) > 1e-12) x[(size_t) i] = M[(size_t) i][(size_t) nb] / M[(size_t) i][(size_t) i];
    return x;
}

// Fit the smart bank so that its summed response follows "desired" (dB on the analysis grid).
static std::array<float, kSmartBands> fitSmartBank (const std::vector<float>& desired, double sr, float limitDb)
{
    const auto& g = gridFreqs();
    const int n = (int) g.size();
    std::vector<bool> rowOk ((size_t) n);
    for (int i = 0; i < n; ++i) rowOk[(size_t) i] = g[(size_t) i] >= 22.0f && g[(size_t) i] < 0.45 * sr;

    // unit shapes (response of a +1 dB bell)
    std::vector<std::vector<double>> A ((size_t) n, std::vector<double> (kSmartBands, 0.0));
    for (int k = 0; k < kSmartBands; ++k)
    {
        const auto c = BiquadCoeffs::peak (sr, smartBandFreq (k), kSmartQ, 1.0);
        for (int i = 0; i < n; ++i) A[(size_t) i][(size_t) k] = c.magnitudeDb (g[(size_t) i], sr);
    }

    std::array<float, kSmartBands> gains {};
    std::vector<double> target (desired.begin(), desired.end());
    for (int iter = 0; iter < 3; ++iter)
    {
        std::vector<double> resid ((size_t) n, 0.0);
        for (int i = 0; i < n; ++i)
        {
            double r = target[(size_t) i];
            for (int k = 0; k < kSmartBands; ++k)
                if (gains[(size_t) k] != 0.0f)
                    r -= BiquadCoeffs::peak (sr, smartBandFreq (k), kSmartQ, gains[(size_t) k]).magnitudeDb (g[(size_t) i], sr);
            resid[(size_t) i] = r;
        }
        const auto dg = solveRidge (A, resid, rowOk, kSmartBands, 0.3);
        for (int k = 0; k < kSmartBands; ++k)
        {
            const bool usable = smartBandFreq (k) < 0.45 * sr;
            gains[(size_t) k] = usable ? std::clamp (gains[(size_t) k] + (float) dg[(size_t) k], -limitDb - 3.0f, limitDb + 3.0f) : 0.0f;
        }
    }
    return gains;
}

EqResult fitEq (const Profile& prof, const std::vector<float>& measuredRaw, double sr, float learnedSeconds)
{
    EqResult res;
    const auto& g = gridFreqs();
    const int n = (int) g.size();
    if ((int) measuredRaw.size() != n) return res;

    const auto m = smooth (measuredRaw, 2);   // ~1/3 octave
    const auto m6 = smooth (measuredRaw, 1);
    const auto mOct = smooth (measuredRaw, 6);

    const float lo = prof.dataDriven ? 25.0f : prof.fitLoHz;
    const float hi = prof.dataDriven ? 18000.0f : prof.fitHiHz;
    std::vector<bool> inRange ((size_t) n);
    float peakM = -200.0f;
    for (int i = 0; i < n; ++i)
    {
        inRange[(size_t) i] = g[(size_t) i] >= lo && g[(size_t) i] <= hi && g[(size_t) i] < 0.45 * sr;
        if (inRange[(size_t) i]) peakM = std::max (peakM, m[(size_t) i]);
    }
    if (peakM < -100.0f)
    {
        res.explanation = "No usable signal was detected. Press LEARN, then play the part in Cubase.";
        return res;
    }

    // Where does the source actually have energy? Only there does the target mean anything.
    std::vector<bool> strong ((size_t) n);
    int nStrong = 0;
    for (int i = 0; i < n; ++i)
    {
        strong[(size_t) i] = inRange[(size_t) i] && m[(size_t) i] > peakM - 45.0f;
        nStrong += strong[(size_t) i] ? 1 : 0;
    }

    const auto smoothedBal = smooth (measuredRaw, 6);
    // Correction = target - measured, zero-mean over the source's range (only the SHAPE is changed, not the level).
    std::vector<float> t ((size_t) n);
    double sumD = 0;
    for (int i = 0; i < n; ++i)
    {
        t[(size_t) i] = targetDbAt (prof, g[(size_t) i]);
        if (strong[(size_t) i]) sumD += t[(size_t) i] - smoothedBal[(size_t) i];
    }
    const float offset = (float) (sumD / std::max (1, nStrong));
    for (auto& v : t) v -= offset;

    const bool isMix = prof.section == "MIXES" || prof.name == "Universal";
    const float limit = isMix ? 2.0f : (prof.isGroup ? 3.0f : 4.0f); // soft limit (tanh): big deviations are corrected gently

    // Compare the target with the ~1-octave smoothed spectrum: the correction follows the tonal
    // balance, not individual notes/harmonics (this is what makes the curve smooth and musical).
    const auto mBal = smooth (measuredRaw, 6);
    std::vector<float> desired ((size_t) n, 0.0f);
    int firstStrong = -1, lastStrong = -1;
    double sumDes = 0;
    for (int i = 0; i < n; ++i)
    {
        if (! strong[(size_t) i]) continue;
        desired[(size_t) i] = t[(size_t) i] - mBal[(size_t) i];
        sumDes += desired[(size_t) i];
        if (firstStrong < 0) firstStrong = i;
        lastStrong = i;
    }
    const float meanDes = (float) (sumDes / std::max (1, nStrong));
    // zero-mean (shape only); gaps inside the range are interpolated, values outside are held
    std::vector<float> filled ((size_t) n, 0.0f);
    int prevS = -1;
    for (int i = 0; i < n; ++i)
    {
        if (strong[(size_t) i]) { filled[(size_t) i] = desired[(size_t) i] - meanDes; prevS = i; continue; }
        int nextS = i + 1;
        while (nextS < n && ! strong[(size_t) nextS]) ++nextS;
        if (prevS < 0 && nextS >= n) continue;
        if (prevS < 0)       filled[(size_t) i] = desired[(size_t) nextS] - meanDes;
        else if (nextS >= n) filled[(size_t) i] = desired[(size_t) prevS] - meanDes;
        else
        {
            const float a = (float) (i - prevS) / (float) (nextS - prevS);
            filled[(size_t) i] = (1.0f - a) * (desired[(size_t) prevS] - meanDes) + a * (desired[(size_t) nextS] - meanDes);
        }
    }
    for (int i = 0; i < n; ++i) desired[(size_t) i] = limit * std::tanh (filled[(size_t) i] / limit);
    desired = smooth (desired, 1);

    res.smartGainsDb = fitSmartBank (desired, sr, limit * 2.0f);

    // Resonances: narrow ringing peaks that a smooth curve can't catch -> up to 2 narrow cuts.
    std::vector<EqBand> resBands;
    if (prof.fixResonances)
    {
        std::vector<float> want ((size_t) n, 0.0f);
        std::vector<bool> resValid ((size_t) n, false);
        for (int i = 0; i < n; ++i)
        {
            const float f = g[(size_t) i];
            resValid[(size_t) i] = strong[(size_t) i] && f >= prof.resLoHz && f <= prof.resHiHz;
            const float excess = m6[(size_t) i] - mOct[(size_t) i];
            if (resValid[(size_t) i] && excess > 4.0f)
                want[(size_t) i] = -std::min ((excess - 3.0f) * 0.8f, 6.0f);
        }
        resBands = fitBands (want, resValid, sr, 2, 3.0, 8.0, 1.5f, 6.0f, 0.0f, 0.5f);
    }
    std::sort (resBands.begin(), resBands.end(), [] (const EqBand& a, const EqBand& b) { return a.freq < b.freq; });
    for (size_t i = 0; i < resBands.size(); ++i) res.bands[i] = resBands[i];
    for (size_t i = resBands.size(); i < (size_t) kNumBands; ++i)
    {
        res.bands[i].on = false;
        res.bands[i].freq = 100.0f * std::pow (2.0f, (float) i * 1.4f);
        res.bands[i].gainDb = 0.0f;
        res.bands[i].q = 1.0f;
    }

    // High-pass is only suggested (smart:EQ doesn't add one either) - the H point is ready to switch on.
    res.hpfOn = false;
    res.hpfHz = prof.hpfHz > 20.0f ? prof.hpfHz : 30.0f;
    res.lpfOn = false;
    res.lpfHz = 20000.0f;

    // Explanation: the main moves of the smart curve.
    std::vector<float> curve ((size_t) n, 0.0f);
    for (int k = 0; k < kSmartBands; ++k)
    {
        if (res.smartGainsDb[(size_t) k] == 0.0f) continue;
        const auto c = BiquadCoeffs::peak (sr, smartBandFreq (k), kSmartQ, res.smartGainsDb[(size_t) k]);
        for (int i = 0; i < n; ++i) curve[(size_t) i] += (float) c.magnitudeDb (g[(size_t) i], sr);
    }
    std::vector<std::pair<float, int>> extrema;
    for (int i = 1; i < n - 1; ++i)
    {
        const float v = curve[(size_t) i];
        if (! strong[(size_t) i] || std::abs (v) < 1.5f) continue;
        if ((v > 0 && v >= curve[(size_t) i - 1] && v >= curve[(size_t) i + 1]) ||
            (v < 0 && v <= curve[(size_t) i - 1] && v <= curve[(size_t) i + 1]))
            extrema.emplace_back (std::abs (v), i);
    }
    std::sort (extrema.rbegin(), extrema.rend());
    {   // keep the biggest move per region (no "+3.9 @ 40 Hz" and "+3.9 @ 50 Hz" twins)
        std::vector<std::pair<float, int>> kept;
        for (auto& ex : extrema)
        {
            bool near = false;
            for (auto& k : kept)
                if (std::abs (k.second - ex.second) < 8 && curve[(size_t) k.second] * curve[(size_t) ex.second] > 0) near = true;
            if (! near) kept.push_back (ex);
        }
        extrema = kept;
    }
    if (extrema.size() > 4) extrema.resize (4);
    std::sort (extrema.begin(), extrema.end(), [] (auto& a, auto& b) { return a.second < b.second; });

    char head[200];
    std::snprintf (head, sizeof head, "Learned %.1f s as \"%s\"%s.\n", learnedSeconds, prof.name.c_str(),
                   prof.dataDriven ? " (curve measured from real material)" : "");
    std::string e = head;
    if (extrema.empty()) e += "SMART  Tone is already close to the target - only tiny changes.\n";
    for (auto& [mag, i] : extrema)
    {
        char line[220];
        const float v = curve[(size_t) i];
        std::snprintf (line, sizeof line, "SMART  %+.1f dB around %s - %s\n", v, fmtHz (g[(size_t) i]).c_str(),
                       describeMove (g[(size_t) i], v).c_str());
        e += line;
    }
    for (auto& b : resBands)
    {
        char line[220];
        std::snprintf (line, sizeof line, "RESONANCE %+.1f dB @ %s (narrow, Q %.1f) - tames a ringing peak\n",
                       b.gainDb, fmtHz (b.freq).c_str(), b.q);
        e += line;
    }
    if (prof.hpfHz > 20.0f)
        e += "Tip: switch on the H point for a high-pass around " + fmtHz (prof.hpfHz) + " if the low end is not needed.\n";
    e += "Use AMOUNT to blend. Drag points to add your own moves.";

    res.explanation = e;
    res.targetGridDb = t;
    for (int i = 0; i < n; ++i)
        if (! strong[(size_t) i]) res.targetGridDb[(size_t) i] = -999.0f;
    res.measuredGridDb = m;
    res.ok = true;
    return res;
}

} // namespace zetta
