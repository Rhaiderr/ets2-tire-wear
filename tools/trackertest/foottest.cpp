// foottest: synthetic check of the foot pair rule (player_tracker), no capture needed.
//
// A parked unit seen by the main camera from beside its left side, only two
// of its wheels drawn, the camera walking towards them. Scenarios (argv[1],
// one per run: the tracker keeps global state):
//   (none)    ETS2-like 4x2 truck, front and rear left wheels: claimed after the steady frames;
//   moving    the same truck driving: never claimed;
//   ats       ATS-like 6x4 truck (long wheelbase, rear tandem), front left + first rear left: claimed;
//   ambiguous the truck's left tandem with a trailer of the same tandem spacing attached: never claimed
//             (it would give the truck's tires the trailer's wear or the reverse).
//
// Build: c++ -std=c++17 -I src tools/trackertest/foottest.cpp src/player_tracker.cpp -o foottest

#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/player_tracker.h"

namespace {

void SetWheels(tracker::Unit& u, const float (*w)[3], int n) {
    u.wheel_count = n;
    for (int k = 0; k < n; ++k)
        for (int c = 0; c < 3; ++c) u.wheel[k][c] = w[k][c];
    u.placed = true;
}

// Returns the first frame a drawn wheel is claimed, -1 when never.
int Run(const std::string& mode) {
    tracker::Unit units[tracker::kMaxUnits];
    const float ets2[4][3] = {{-1.0f, 0.5f, -1.8f}, {1.0f, 0.5f, -1.8f}, {-0.9f, 0.5f, 2.0f}, {0.9f, 0.5f, 2.0f}};
    const float ats[6][3] = {{-1.05f, 0.5f, -3.0f}, {1.05f, 0.5f, -3.0f}, {-0.95f, 0.5f, 2.9f},
                             {0.95f, 0.5f, 2.9f},   {-0.95f, 0.5f, 4.2f}, {0.95f, 0.5f, 4.2f}};
    const float tandem[6][3] = {{-1.0f, 0.5f, -1.8f}, {1.0f, 0.5f, -1.8f}, {-0.9f, 0.5f, 2.0f},
                                {0.9f, 0.5f, 2.0f},   {-0.9f, 0.5f, 3.3f}, {0.9f, 0.5f, 3.3f}};
    const float trailer[4][3] = {{-0.82f, 0.5f, 4.0f}, {0.82f, 0.5f, 4.0f}, {-0.82f, 0.5f, 5.31f},
                                 {0.82f, 0.5f, 5.31f}};
    int drawn[2] = {0, 2};
    const float(*w)[3] = ets2;
    if (mode == "ats") {
        SetWheels(units[0], ats, 6), w = ats;
    } else if (mode == "ambiguous") {
        SetWheels(units[0], tandem, 6), w = tandem, drawn[0] = 2, drawn[1] = 4;
        SetWheels(units[1], trailer, 4);
        units[1].pos[2] = 8.0;  // somewhere behind; only its layout matters here
    } else {
        SetWheels(units[0], ets2, 4);
    }
    const float area = 3440.f * 1440.f;
    const float vp[4] = {0, 0, 3440, 1440};
    const void* cam = tracker::ViewportKey(vp, 0);
    const float axle[3] = {1, 0, 0};
    int first_claim = -1;
    for (int frame = 0; frame < 30; ++frame) {
        if (mode == "moving") units[0].pos[2] += 0.05;  // ~29 km/h at 160 fps
        tracker::SetUnits(units, tracker::kMaxUnits);
        tracker::SetMainViewportArea(area);
        const float cx = -4.0f + 0.01f * frame;  // camera walks towards the left side
        for (int k : drawn) {
            const float p[3] = {w[k][0] - cx, w[k][1] - 1.6f, w[k][2] - 0.5f};
            if (tracker::Classify(cam, p, nullptr, area, axle) >= 0 && first_claim < 0) first_claim = frame;
        }
        tracker::EndFrame();
    }
    return first_claim;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    const int claim = Run(mode);
    std::printf("%s: first claimed at frame %d\n", mode.empty() ? "parked" : mode.c_str(), claim);
    if (mode == "moving" || mode == "ambiguous") return claim >= 0;  // must stay the game's tire
    return claim < 0 || claim > 12;                                  // claimed after the steady frames
}
