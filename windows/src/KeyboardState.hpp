#pragma once
// Pure C++17 keyboard lifecycle arbitration; no Win32 dependencies.
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <deque>
#include <algorithm>
#include <cmath>

namespace wininput {
inline bool validPacket(unsigned scan, unsigned vk) {
    return scan != 0xff && vk < 0xff;
}
inline unsigned normalizeScan(unsigned scan, bool e0, bool e1) {
    return (scan & 0xff) | (e1 ? 0xe100 : e0 ? 0xe000 : 0);
}
template<class Key> class KeyboardState {
    struct Hold { unsigned scan; bool owner; };
    struct Stamp {
        bool valid = false;
        uint32_t tick = 0;
        double received = -100;
        unsigned scan = 0, vk = 0;
    };
    struct State {
        std::unordered_map<uintptr_t, Hold> raw;
        bool hook = false, hookOwner = false, async = false;
        std::deque<Stamp> rawDown, hookDown;
        double released = -100, changed = -100;
    };
    std::unordered_map<Key, State> states_;
    static bool active(const State& s) {
        for (auto& h : s.raw) if (h.second.owner) return true;
        return (s.hook && s.hookOwner) || s.async;
    }
    static bool matches(const Stamp& s, uint32_t tick, double now, unsigned scan, unsigned vk) {
        // Signed subtraction also handles GetTickCount's 32-bit wraparound.
        return s.valid && std::abs(static_cast<int32_t>(tick - s.tick)) <= 30
            && std::abs(now - s.received) < 1.0 && s.scan == scan && s.vk == vk;
    }
public:
    bool active(Key key) const {
        auto it = states_.find(key);
        return it != states_.end() && active(it->second);
    }
    void event(Key key, bool raw, uintptr_t device, bool down, unsigned scan,
               unsigned vk, uint32_t tick, double now) {
        auto& s = states_[key];
        bool was = active(s);
        if (down) {
            bool repeated = raw ? s.raw.count(device) != 0 : s.hook;
            if (!repeated) {
                auto& other = raw ? s.hookDown : s.rawDown;
                auto& own = raw ? s.rawDown : s.hookDown;
                while (!other.empty() && now - other.front().received > 1.0) other.pop_front();
                while (!own.empty() && now - own.front().received > 1.0) own.pop_front();
                // Match closest event time, retaining older rapid taps until their other source arrives.
                auto match = other.end();
                for (auto it = other.begin(); it != other.end(); ++it)
                    if (matches(*it, tick, now, scan, vk) && (match == other.end()
                        || std::abs(static_cast<int32_t>(tick - it->tick)) < std::abs(static_cast<int32_t>(tick - match->tick)))) match = it;
                bool duplicate = match != other.end();
                bool owner = !duplicate || was;
                if (raw) {
                    s.raw[device] = {scan, owner};
                    // Transfer a fallback hold to Raw Input, leaving source state intact.
                    if (owner) s.hookOwner = false;
                } else {
                    s.hook = true;
                    s.hookOwner = owner && s.raw.empty();
                }
                if (duplicate) other.erase(match);
                else own.push_back({true, tick, now, scan, vk});
            }
        } else if (raw) {
            auto it = s.raw.find(device);
            if (it != s.raw.end() && it->second.scan == scan) s.raw.erase(it);
        } else {
            s.hook = false;
            s.hookOwner = false;
        }
        s.changed = now;
        if (was && !active(s)) s.released = now;
    }
    void poll(Key key, bool down, double now) {
        auto& s = states_[key];
        bool was = active(s);
        if (down) {
            if (!was && now - s.released >= .08 && now - s.changed >= .08) s.async = true;
        } else {
            s.async = false;
            // Only polling may repair missed releases, after a source quiet period.
            if (now - s.changed > .20) {
                s.raw.clear(); s.hook = s.hookOwner = false;
            }
        }
        if (was && !active(s)) s.released = now;
    }
    std::vector<Key> removeDevice(uintptr_t device, double now) {
        std::vector<Key> changed;
        for (auto& entry : states_) {
            auto& s = entry.second;
            if (s.raw.erase(device)) {
                s.changed = now;
                if (!active(s)) s.released = now;
                changed.push_back(entry.first);
            }
        }
        return changed;
    }
    void reset() { states_.clear(); }
};
} // namespace wininput
