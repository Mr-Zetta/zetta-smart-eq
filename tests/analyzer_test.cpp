// Offline test: feed synthetic spectra into the analyzer and print the EQ it designs.
#include "SmartAnalyzer.h"
#include <cmath>
#include <cstdio>

using namespace zetta;

static std::vector<double> makeSpectrum (const Profile& p, double sr, int N,
                                         float bumpHz, float bumpDb, float bumpOct)
{
    std::vector<double> pw ((size_t) N / 2 + 1);
    for (size_t b = 1; b < pw.size(); ++b)
    {
        const float f = (float) (b * sr / N);
        float db = targetDbAt (p, f) - 20.0f;
        const float d = std::log2 (f / bumpHz) / bumpOct;
        db += bumpDb * std::exp (-d * d);
        pw[b] = std::pow (10.0, db / 10.0);
    }
    pw[0] = pw[1];
    return pw;
}

int main()
{
    const double sr = 48000; const int N = 8192;
    struct Case { int profile; float hz, db, oct; };
    const auto& P = getProfiles();
    auto find = [&] (const char* n) { for (size_t i = 0; i < P.size(); ++i) if (P[i].name == n) return (int) i; return 0; };

    Case cases[] = {
        { find ("Kick"), 350, +8, 0.5f },        // boxy kick -> expect cut ~350 Hz
        { find ("Lead Vocal Low"), 3000, -6, 0.7f }, // dull vocal -> expect boost ~3 kHz (capped)
        { find ("Lead Vocal Low"), 7000, +9, 0.3f }, // sibilant vocal -> expect cut ~7 kHz
        { find ("Synth Pad"), 250, +7, 1.0f },         // muddy pad -> wide cut ~250 Hz
        { find ("Universal"), 1000, 0, 1.0f },     // perfect -> expect nothing
    };

    for (auto& c : cases)
    {
        auto spec = makeSpectrum (P[(size_t) c.profile], sr, N, c.hz, c.db, c.oct);
        auto grid = powerSpectrumToGridDb (spec, sr, N);
        auto r = fitEq (P[(size_t) c.profile], grid, sr, 8.0f);
        std::printf ("=== %s, injected %+.0f dB @ %.0f Hz ===\n%s\n\n",
                     P[(size_t) c.profile].name.c_str(), c.db, c.hz, r.explanation.c_str());
    }
    return 0;
}
