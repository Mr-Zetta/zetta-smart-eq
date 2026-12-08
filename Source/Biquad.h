#pragma once
#include <cmath>
#include <complex>
#include <algorithm>

namespace zetta
{
// RBJ "Audio EQ Cookbook" biquad. Used for audio processing AND for drawing /
// fitting, so what you see is exactly what you hear.
struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static constexpr double pi = 3.14159265358979323846;

    static double safeFreq (double fs, double f) { return std::clamp (f, 10.0, fs * 0.49); }

    static BiquadCoeffs peak (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * pi * safeFreq (fs, f) / fs;
        const double alpha = std::sin (w0) / (2.0 * std::max (q, 0.05));
        const double c = std::cos (w0);
        const double a0 = 1.0 + alpha / A;
        BiquadCoeffs r;
        r.b0 = (1.0 + alpha * A) / a0;
        r.b1 = (-2.0 * c) / a0;
        r.b2 = (1.0 - alpha * A) / a0;
        r.a1 = (-2.0 * c) / a0;
        r.a2 = (1.0 - alpha / A) / a0;
        return r;
    }

    static BiquadCoeffs highPass (double fs, double f, double q = 0.7071)
    {
        const double w0 = 2.0 * pi * safeFreq (fs, f) / fs;
        const double alpha = std::sin (w0) / (2.0 * q);
        const double c = std::cos (w0);
        const double a0 = 1.0 + alpha;
        BiquadCoeffs r;
        r.b0 = ((1.0 + c) * 0.5) / a0;
        r.b1 = (-(1.0 + c)) / a0;
        r.b2 = ((1.0 + c) * 0.5) / a0;
        r.a1 = (-2.0 * c) / a0;
        r.a2 = (1.0 - alpha) / a0;
        return r;
    }

    static BiquadCoeffs lowPass (double fs, double f, double q = 0.7071)
    {
        const double w0 = 2.0 * pi * safeFreq (fs, f) / fs;
        const double alpha = std::sin (w0) / (2.0 * q);
        const double c = std::cos (w0);
        const double a0 = 1.0 + alpha;
        BiquadCoeffs r;
        r.b0 = ((1.0 - c) * 0.5) / a0;
        r.b1 = (1.0 - c) / a0;
        r.b2 = ((1.0 - c) * 0.5) / a0;
        r.a1 = (-2.0 * c) / a0;
        r.a2 = (1.0 - alpha) / a0;
        return r;
    }

    double magnitudeDb (double f, double fs) const
    {
        const double w = 2.0 * pi * f / fs;
        const std::complex<double> z1 = std::polar (1.0, -w);
        const std::complex<double> z2 = z1 * z1;
        const auto num = b0 + b1 * z1 + b2 * z2;
        const auto den = 1.0 + a1 * z1 + a2 * z2;
        return 20.0 * std::log10 (std::max (std::abs (num / den), 1.0e-9));
    }
};

struct Biquad
{
    BiquadCoeffs c;
    double z1 = 0, z2 = 0;

    inline float process (float xIn) noexcept
    {
        const double x = xIn;
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return (float) y;
    }

    void reset() noexcept { z1 = z2 = 0; }
};
} // namespace zetta
