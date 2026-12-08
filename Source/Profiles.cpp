#include "Profiles.h"
#include <cmath>

namespace zetta
{
// Target curves = long-term average spectrum of a well-mixed source of this type,
// tuned for modern electronic / dance / trap production (relative dB, 0 = loudest region).
// These are educated starting points and are meant to be tuned by ear.
static std::vector<Profile> makeProfiles()
{
    std::vector<Profile> v;

    auto add = [&v] (std::string name, bool group,
                     std::vector<std::pair<float, float>> t,
                     float hpf, float lo, float hi,
                     float boost, float cut, bool res, float resLo = 150.0f, float resHi = 10000.0f)
    {
        Profile p;
        p.name = std::move (name); p.isGroup = group; p.target = std::move (t);
        p.hpfHz = hpf; p.lpfHz = 0; p.fitLoHz = lo; p.fitHiHz = hi;
        p.maxBoostDb = boost; p.maxCutDb = cut; p.maxBands = 6;
        p.fixResonances = res; p.resLoHz = resLo; p.resHiHz = resHi;
        v.push_back (std::move (p));
    };

    // ---------------- Instruments ----------------
    add ("Kick", false,
         { {30, -4}, {45, 0}, {60, 0}, {80, -1}, {120, -6}, {200, -12}, {300, -16}, {500, -21},
           {1000, -24}, {2000, -25}, {3500, -24}, {6000, -29}, {10000, -36}, {16000, -48} },
         25, 30, 12000, 3, 5, true, 150, 8000);

    add ("Sub Bass", false,
         { {30, -3}, {45, 0}, {70, 0}, {100, -4}, {150, -12}, {250, -24}, {500, -38} },
         22, 25, 1000, 2, 4, false);

    add ("Bass", false,
         { {35, -2}, {50, 0}, {80, 0}, {120, -3}, {250, -9}, {500, -14}, {1000, -19},
           {2000, -24}, {4000, -30}, {8000, -38} },
         28, 30, 8000, 3, 4, false);

    // Snare and clap get their body around 180-250 Hz, so they may be boosted there.
    add ("Snare", false,
         { {150, -6}, {200, 0}, {300, -3}, {500, -8}, {1000, -10}, {2000, -10}, {4000, -11},
           {7000, -13}, {12000, -18}, {18000, -28} },
         80, 90, 16000, 3, 5, true, 250, 10000);
    v.back().noBoostLoHz = 300.0f; v.back().noBoostHiHz = 600.0f;

    add ("Clap", false,
         { {200, -16}, {400, -8}, {800, -3}, {1200, 0}, {2000, 0}, {4000, -3}, {8000, -8},
           {12000, -12}, {18000, -22} },
         150, 160, 16000, 3, 5, true, 300, 10000);

    add ("Closed Hats", false,
         { {500, -34}, {1000, -26}, {3000, -12}, {6000, -3}, {9000, 0}, {12000, -2},
           {16000, -8}, {20000, -16} },
         400, 450, 18000, 2, 5, true, 1500, 14000);

    add ("Open Hats", false,
         { {500, -30}, {1000, -22}, {3000, -10}, {6000, -3}, {9000, 0}, {12000, -2},
           {16000, -7}, {20000, -14} },
         300, 350, 18000, 2, 5, true, 1500, 14000);

    add ("Percussion", false,
         { {100, -14}, {250, -4}, {500, 0}, {1000, -2}, {2000, -5}, {4000, -8}, {8000, -12}, {16000, -22} },
         100, 110, 16000, 3, 5, true, 200, 10000);

    add ("Lead", false,
         { {150, -12}, {250, -5}, {400, -2}, {700, 0}, {1200, -1}, {2000, -3}, {4000, -7},
           {8000, -12}, {12000, -16}, {18000, -26} },
         120, 130, 16000, 3, 4, false);

    add ("Pad", false,
         { {150, -8}, {250, -3}, {500, 0}, {1000, -3}, {2000, -6}, {4000, -10}, {8000, -15}, {16000, -24} },
         150, 160, 16000, 2, 4, false);

    add ("Arp / Pluck", false,
         { {200, -12}, {400, -4}, {800, 0}, {1500, -1}, {3000, -4}, {6000, -8}, {10000, -12}, {16000, -20} },
         180, 190, 16000, 3, 4, false);

    add ("Strings", false,
         { {100, -10}, {200, -3}, {400, 0}, {800, -2}, {1500, -5}, {3000, -9}, {6000, -13},
           {10000, -17}, {16000, -25} },
         90, 100, 16000, 2, 4, false);

    add ("Keys / Piano", false,
         { {80, -10}, {150, -4}, {300, 0}, {600, -2}, {1200, -5}, {2500, -9}, {5000, -13},
           {10000, -19}, {16000, -27} },
         60, 70, 16000, 2, 4, false);

    add ("Guitar", false,
         { {100, -10}, {200, -3}, {400, 0}, {800, -2}, {1500, -3}, {3000, -6}, {6000, -12},
           {10000, -20}, {16000, -30} },
         90, 100, 14000, 3, 4, true, 200, 6000);

    add ("Lead Vocal", false,
         { {100, -16}, {150, -6}, {250, -1}, {400, 0}, {800, -2}, {1500, -4}, {3000, -5},
           {5000, -7}, {8000, -10}, {12000, -13}, {16000, -20} },
         90, 100, 16000, 3, 5, true, 200, 9000);

    add ("Backing Vocals", false,
         { {150, -14}, {300, -3}, {500, 0}, {1000, -3}, {2000, -5}, {4000, -7}, {8000, -10},
           {12000, -14}, {16000, -22} },
         160, 170, 16000, 2, 5, true, 250, 9000);

    // ---------------- Groups (buses) ----------------
    add ("Drums (Group)", true,
         { {40, -2}, {60, 0}, {90, -1}, {150, -6}, {300, -12}, {600, -15}, {1200, -16},
           {2500, -16}, {5000, -17}, {10000, -20}, {16000, -28} },
         20, 25, 16000, 2, 3, true, 200, 8000);

    add ("Bass (Group)", true,
         { {35, -2}, {50, 0}, {80, 0}, {120, -3}, {250, -9}, {500, -14}, {1000, -19},
           {2000, -24}, {4000, -30}, {8000, -38} },
         25, 28, 8000, 2, 3, false);

    add ("Percussion (Group)", true,
         { {150, -12}, {300, -5}, {700, -1}, {1500, 0}, {3000, -1}, {6000, -3}, {10000, -7}, {16000, -15} },
         100, 110, 16000, 2, 3, true, 300, 10000);

    add ("Vocals (Group)", true,
         { {100, -16}, {150, -6}, {250, -1}, {400, 0}, {800, -2}, {1500, -4}, {3000, -5},
           {5000, -7}, {8000, -10}, {12000, -13}, {16000, -20} },
         100, 110, 16000, 2, 3, true, 200, 9000);

    add ("Synths / Music (Group)", true,
         { {80, -10}, {150, -4}, {300, -1}, {600, 0}, {1200, -2}, {2500, -5}, {5000, -9},
           {10000, -14}, {16000, -22} },
         50, 60, 16000, 2, 3, false);

    add ("Mix Bus", true,
         { {30, -1}, {50, 0}, {80, 0}, {150, -4}, {300, -8}, {600, -11}, {1200, -14},
           {2500, -17}, {5000, -20}, {10000, -25}, {16000, -33} },
         20, 25, 16000, 1.5f, 2, false);

    return v;
}

const std::vector<Profile>& getProfiles()
{
    static const std::vector<Profile> profiles = makeProfiles();
    return profiles;
}

int getNumInstrumentProfiles()
{
    int n = 0;
    for (auto& p : getProfiles())
        if (! p.isGroup) ++n;
    return n;
}

float targetDbAt (const Profile& p, float hz)
{
    const auto& t = p.target;
    if (t.empty()) return 0.0f;
    if (hz <= t.front().first) return t.front().second;
    if (hz >= t.back().first) return t.back().second;

    for (size_t i = 1; i < t.size(); ++i)
    {
        if (hz <= t[i].first)
        {
            const float l0 = std::log2 (t[i - 1].first), l1 = std::log2 (t[i].first);
            const float a = (std::log2 (hz) - l0) / (l1 - l0);
            return t[i - 1].second + a * (t[i].second - t[i - 1].second);
        }
    }
    return t.back().second;
}
} // namespace zetta
