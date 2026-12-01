#include "../../shared/CodexQuota.h"
#include <chrono>
#include <cassert>
#include <cstdio>
#include <string>
#include <thread>

// Print each visible state. The fake app server drives replies, pushes and disconnects.
int main(int argc, char* argv[]) {
    using namespace std::chrono;
    KuroQuotaHover hover{};
    const KuroQuotaPoint origin{100, 12};
    auto at = [&](double x, double y, double t) {
        kurocat_quota_hover(&hover, origin, 2, x, y, t);
        return hover.visible;
    };
    assert(at(119, 30, 1.0) == 0 && at(119, 30, 1.36) == 1);
    assert(at(200, 30, 1.37) == 0 && at(200, 30, 1.74) == 2);
    assert(at(200, 48, 1.75) == 0);
    kurocat_quota_start(argc > 1 ? argv[1] : nullptr);
    std::string previous;
    const auto deadline = steady_clock::now() + seconds(6);
    while (steady_clock::now() < deadline) {
        const auto badge = kurocat_quota_badge();
        if (badge.count == 2) {
            auto first = kurocat_quota_tip(badge.dials[0], 0, 1799996400);
            auto second = kurocat_quota_tip(badge.dials[1], 0, 1799996400);
            assert(std::string(first.heading) == "Codex · 5 小时额度");
            assert(std::string(first.usage).find("剩余 50%") != std::string::npos);
            assert(std::string(first.reset).find("2027-01-15 08:00") != std::string::npos);
            assert(std::string(second.reset).find("2027-01-16 08:00") != std::string::npos);
            assert(std::string(second.countdown).find("1 天 1 小时") != std::string::npos);
            assert(std::string(kurocat_quota_tip(badge.dials[0], 1, 1800000001).countdown).find("awaiting refresh") != std::string::npos);
        } else if (badge.dials[0].remaining == 100) {
            assert(std::string(kurocat_quota_tip(badge.dials[0], 0, 1800000000).reset) == "重置时间暂未提供");
        }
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
