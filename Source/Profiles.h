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
    std::string name;      // unique, shown in automation / host
    std::string section;   // "", "INSTRUMENTS", "GROUPS / BUSES", "MIXES", "REFERENCE"
    std::string submenu;   // e.g. "Drums" (empty = directly in the section)
    std::string label;     // text inside the submenu
    bool isGroup = false;
    bool isReference = false;
    bool dataDriven = false; // target measured from real material (see DataCurves.h)
    std::vector<std::pair<float, float>> target; // {Hz, relative dB}
    float hpfHz = 0.0f;
    float lpfHz = 0.0f;
    float fitLoHz = 20.0f;
    float fitHiHz = 20000.0f;
    float maxBoostDb = 4.0f;
    float maxCutDb = 8.0f;
    int maxBands = 6;
    bool fixResonances = false; // narrow cuts on ringing peaks (drums, vocals) - off for tonal synths/bass
    float resLoHz = 150.0f, resHiHz = 10000.0f;
    float noBoostLoHz = 120.0f, noBoostHiHz = 500.0f; // the "mud zone": only cuts allowed here
};

const std::vector<Profile>& getProfiles();
int getReferenceProfileIndex();

float targetDbAt (const Profile& p, float hz);
} // namespace zetta
