#include "Profiles.h"
#include <cmath>

namespace zetta
{
// Target curves are tuned for modern electronic / dance / trap production.
// They are a starting point: tweak them by ear and they become "the Zetta sound".
static std::vector<Profile> makeProfiles()
{
    std::vector<Profile> v;

    auto add = [&v] (std::string name, bool group,
                     std::vector<std::pair<float, float>> t,
                     float hpf, float lpf, float lo, float hi,
                     float boost, float cut, int bands = 6)
    {
        Profile p;
        p.name = std::move (name); p.isGroup = group; p.target = std::move (t);
        p.hpfHz = hpf; p.lpfHz = lpf; p.fitLoHz = lo; p.fitHiHz = hi;
        p.maxBoostDb = boost; p.maxCutDb = cut; p.maxBands = bands;
        v.push_back (std::move (p));
    };

    // ---------------- Instruments ----------------
    add ("Kick", false,
         { {30, 0}, {50, 3}, {65, 3}, {90, 1}, {130, -3}, {250, -9}, {400, -12},
           {800, -15}, {2000, -14}, {4000, -15}, {8000, -22}, {16000, -32} },
         25, 0, 30, 12000, 4, 9);

    add ("Sub Bass", false,
         { {25, -2}, {40, 0}, {60, 0}, {100, -3}, {200, -14}, {400, -28}, {1000, -40} },
         22, 0, 25, 1500, 3, 9);

    add ("Bass", false,
         { {30, -2}, {45, 0}, {70, 0}, {110, -1}, {200, -5}, {400, -9}, {800, -13},
           {2000, -18}, {5000, -26}, {10000, -34} },
         28, 0, 30, 8000, 4, 8);

    add ("Snare", false,
         { {100, -8}, {180, 0}, {250, -1}, {500, -6}, {1000, -6}, {2000, -5},
           {4000, -5}, {8000, -8}, {12000, -12}, {18000, -20} },
         80, 0, 90, 16000, 4, 8);

    add ("Clap", false,
         { {100, -18}, {200, -10}, {400, -6}, {1000, 0}, {2000, 1}, {4000, 0},
           {8000, -2}, {12000, -5}, {18000, -12} },
         150, 0, 160, 16000, 4, 8);

    add ("Closed Hats", false,
         { {300, -30}, {1000, -18}, {3000, -6}, {6000, 0}, {10000, 0}, {14000, -2}, {18000, -8} },
         400, 0, 450, 18000, 3, 8);

    add ("Open Hats", false,
         { {300, -26}, {1000, -14}, {3000, -5}, {6000, 0}, {10000, 0}, {14000, -2}, {18000, -7} },
         300, 0, 350, 18000, 3, 8);

    add ("Percussion", false,
         { {100, -12}, {200, -4}, {500, -2}, {1000, 0}, {3000, -1}, {6000, -3}, {12000, -8}, {18000, -14} },
         100, 0, 110, 16000, 4, 8);

    add ("Lead", false,
         { {100, -14}, {200, -8}, {400, -4}, {1000, 0}, {2000, 0}, {4000, -1},
           {8000, -5}, {12000, -9}, {18000, -17} },
         120, 0, 130, 16000, 4, 7);

    add ("Pad", false,
         { {100, -10}, {200, -5}, {400, -4}, {800, -4}, {1500, -4}, {3000, -5},
           {6000, -7}, {10000, -10}, {16000, -16} },
         150, 0, 160, 16000, 3, 7);

    add ("Arp / Pluck", false,
         { {150, -14}, {300, -7}, {600, -3}, {1200, 0}, {2500, 0}, {5000, -2},
           {10000, -6}, {16000, -12} },
         180, 0, 190, 16000, 4, 7);

    add ("Strings", false,
         { {80, -12}, {150, -6}, {300, -3}, {600, -2}, {1200, -2}, {2500, -3},
           {5000, -6}, {10000, -10}, {16000, -16} },
         90, 0, 100, 16000, 3, 7);

    add ("Keys / Piano", false,
         { {60, -12}, {120, -6}, {250, -3}, {500, -3}, {1000, -3}, {2000, -4},
           {4000, -6}, {8000, -9}, {16000, -16} },
         60, 0, 70, 16000, 3, 7);

    add ("Guitar", false,
         { {80, -12}, {150, -5}, {300, -3}, {600, -3}, {1500, -2}, {3000, -3},
           {6000, -7}, {10000, -12}, {16000, -20} },
         90, 0, 100, 14000, 4, 7);

    add ("Lead Vocal", false,
         { {80, -18}, {150, -6}, {250, -4}, {500, -5}, {1000, -4}, {2000, -3},
           {3500, -2}, {6000, -4}, {10000, -6}, {14000, -9}, {18000, -16} },
         90, 0, 100, 16000, 4, 7);

    add ("Backing Vocals", false,
         { {150, -12}, {300, -6}, {600, -5}, {1500, -4}, {3000, -3}, {6000, -4},
           {10000, -6}, {16000, -12} },
         160, 0, 170, 16000, 3, 7);

    // ---------------- Groups (buses) ----------------
    add ("Drums (Group)", true,
         { {30, -1}, {50, 1}, {80, 0}, {150, -3}, {300, -7}, {600, -9}, {1200, -9},
           {3000, -8}, {6000, -8}, {10000, -9}, {16000, -14} },
         20, 0, 25, 16000, 3, 6);

    add ("Bass (Group)", true,
         { {30, -2}, {50, 0}, {80, 0}, {150, -3}, {300, -7}, {700, -11}, {1500, -13},
           {3000, -15}, {6000, -21}, {12000, -30} },
         25, 0, 28, 8000, 3, 6);

    add ("Percussion (Group)", true,
         { {100, -14}, {250, -7}, {600, -4}, {1500, -2}, {3000, 0}, {6000, 0},
           {10000, -3}, {16000, -9} },
         100, 0, 110, 16000, 3, 6);

    add ("Vocals (Group)", true,
         { {80, -18}, {150, -7}, {250, -4}, {500, -5}, {1000, -4}, {2000, -3},
           {3500, -2}, {6000, -4}, {10000, -6}, {14000, -9}, {18000, -16} },
         100, 0, 110, 16000, 3, 6);

    add ("Synths / Music (Group)", true,
         { {60, -8}, {120, -4}, {250, -4}, {500, -5}, {1000, -6}, {2000, -7},
           {4000, -8}, {8000, -10}, {16000, -15} },
         50, 0, 60, 16000, 3, 6);

    add ("Mix Bus", true,
         { {30, 2}, {60, 3}, {120, 0}, {250, -4}, {500, -7}, {1000, -10},
           {2000, -13}, {4000, -16}, {8000, -20}, {16000, -28} },
         20, 0, 25, 16000, 2, 3, 5);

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
