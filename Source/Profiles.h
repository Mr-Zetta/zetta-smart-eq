#pragma once
#include <string>
#include <vector>
#include <utility>

namespace zetta
{
// A "profile" describes what a well-balanced source of this type looks like:
// a relative target spectrum (dB at frequency anchor points, log-interpolated),
// where the EQ is allowed to work, and how hard it may push.
struct Profile
{
    std::string name;
    bool isGroup = false;
    std::vector<std::pair<float, float>> target; // {Hz, relative dB}
    float hpfHz = 0.0f;        // 0 = no high-pass suggested
    float lpfHz = 0.0f;        // 0 = no low-pass suggested
    float fitLoHz = 20.0f;     // EQ only acts inside this range
    float fitHiHz = 20000.0f;
    float maxBoostDb = 4.0f;
    float maxCutDb = 8.0f;
    int maxBands = 6;
};

const std::vector<Profile>& getProfiles();
int getNumInstrumentProfiles(); // profiles [0, n) are instruments, the rest are groups

float targetDbAt (const Profile& p, float hz);
} // namespace zetta
