#pragma once
#include "Profiles.h"
#include <array>
#include <string>
#include <vector>

namespace zetta
{
constexpr int kNumBands = 6;

// "Smart filter": a bank of fixed 1/3-octave bells whose gains are fitted so their sum
// draws a smooth, detailed correction curve (like a high-resolution graphic EQ).
constexpr int kSmartBands = 31;
constexpr double kSmartQ = 2.9;
float smartBandFreq (int k); // 20 Hz * 2^(k/3)

struct EqBand
{
    bool on = false;
    float freq = 1000.0f;
    float gainDb = 0.0f;
    float q = 1.0f;
};

struct EqResult
{
    bool ok = false;
    std::array<EqBand, kNumBands> bands {};
    bool hpfOn = false;
    float hpfHz = 30.0f;
    bool lpfOn = false;
    float lpfHz = 20000.0f;
    std::string explanation;
    std::vector<float> targetGridDb;   // target aligned to the measured level (for drawing)
    std::vector<float> measuredGridDb; // smoothed measured spectrum (for drawing)
    std::array<float, kSmartBands> smartGainsDb {}; // smart filter bank gains
};

// Analysis grid: 1/12 octave from 20 Hz to 20 kHz.
const std::vector<float>& gridFreqs();

// Display grid: 1/48 octave, 20 Hz - 20 kHz (smooth curves on screen).
const std::vector<float>& displayFreqs();

// Power per FFT bin -> 1/6-octave smoothed dB on the display grid (fast, prefix sums).
void powerToDisplayDb (const std::vector<double>& binPower, double sampleRate, int fftSize, std::vector<float>& out);

// Averaged power per FFT bin (size fftSize/2+1) -> dB on the analysis grid.
std::vector<float> powerSpectrumToGridDb (const std::vector<double>& binPower, double sampleRate, int fftSize);

// The "brain": compares the measured spectrum to the profile and designs the EQ.
EqResult fitEq (const Profile& profile, const std::vector<float>& measuredGridDb,
                double sampleRate, float learnedSeconds);

std::string describeMove (float freq, float gainDb);
} // namespace zetta
