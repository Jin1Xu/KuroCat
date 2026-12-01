#include "../../shared/CodexQuota.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

// Print each visible state. The fake app server drives replies, pushes and disconnects.
int main() {
    using namespace std::chrono;
    kurocat_quota_start();
    std::string previous;
    const auto deadline = steady_clock::now() + seconds(6);
    while (steady_clock::now() < deadline) {
        std::string value = kurocat_quota_windows();
        if (value != previous) {
            std::puts(value.c_str());
            previous = value;
            if (value == "--") break;
        }
        std::this_thread::sleep_for(milliseconds(10));
    }
    kurocat_quota_stop();
}
