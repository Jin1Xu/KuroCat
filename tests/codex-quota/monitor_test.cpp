#include "../../shared/CodexQuota.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

// Print each visible state. The fake app server drives replies, pushes and disconnects.
int main(int argc, char* argv[]) {
    using namespace std::chrono;
    kurocat_quota_start(argc > 1 ? argv[1] : nullptr);
    std::string previous;
    const auto deadline = steady_clock::now() + seconds(6);
    while (steady_clock::now() < deadline) {
        const auto badge = kurocat_quota_badge();
        std::string value;
        for (int i = 0; i < badge.count; ++i) {
            const auto& dial = badge.dials[i];
            char color[8];
            std::snprintf(color, sizeof(color), "%06x", dial.rgb);
            if (i) value += " / ";
            value += std::string(dial.title) + " " + dial.value + " #" + color;
        }
        if (value != previous) {
            std::puts(value.c_str());
            previous = value;
            if (badge.dials[0].remaining == -1) break;
        }
        std::this_thread::sleep_for(milliseconds(10));
    }
    kurocat_quota_stop();
}
