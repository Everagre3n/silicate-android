// Silicate macro core: frame-indexed input recording, dependency-free and natively tested.
// A "frame" is one fixed physics tick (see kTps). Replay is exact because the Geode layer
// drives the game at a fixed tick rate and feeds these inputs at the same tick they were recorded.
#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace silicate {

constexpr uint32_t kTps = 240;

struct Action {
    uint32_t frame = 0;
    uint8_t button = 1;  // GD PlayerButton: 1 = jump, 2 = left, 3 = right
    bool down = false;
    bool p1 = true;      // false = player 2
    bool operator==(Action const& o) const {
        return frame == o.frame && button == o.button && down == o.down && p1 == o.p1;
    }
};

struct Macro {
    uint32_t tps = kTps;
    std::vector<Action> actions;  // sorted by frame (stable within a frame)

    void record(uint32_t frame, uint8_t button, bool down, bool p1) {
        // Drop redundant events (pressing an already-held button, releasing an unheld one).
        if (held(button, p1, frame) == down) return;
        actions.push_back({frame, button, down, p1});
    }

    // Is (button, player) held just before the actions of `frame` are applied?
    bool held(uint8_t button, bool p1, uint32_t frame) const {
        bool h = false;
        for (auto const& a : actions) {
            if (a.frame >= frame) break;
            if (a.button == button && a.p1 == p1) h = a.down;
        }
        // same-frame earlier events count too (recording appends in order)
        for (auto it = actions.rbegin(); it != actions.rend(); ++it) {
            if (it->frame != frame) { if (it->frame < frame) break; continue; }
            if (it->button == button && it->p1 == p1) return it->down;
        }
        return h;
    }

    // Keep only actions strictly before `frame` (used when rewinding to a practice checkpoint).
    void truncate(uint32_t frame) {
        actions.erase(std::remove_if(actions.begin(), actions.end(),
                                     [&](Action const& a) { return a.frame >= frame; }),
                      actions.end());
    }

    uint32_t lastFrame() const { return actions.empty() ? 0 : actions.back().frame; }

    // Actions at exactly `frame`, scanning from cursor (advanced past anything earlier).
    template <class F>
    void at(size_t& cursor, uint32_t frame, F&& fn) const {
        while (cursor < actions.size() && actions[cursor].frame < frame) ++cursor;
        while (cursor < actions.size() && actions[cursor].frame == frame) fn(actions[cursor++]);
    }

    // Binary format: "SMAC" u8 version, u16 tps, varint count, then per action
    // varint frameDelta, u8 flags (bit0 down, bit1 p1, bits2-7 button).
    std::string serialize() const {
        std::string out = "SMAC";
        out.push_back(1);
        out.push_back((char)(tps & 0xff));
        out.push_back((char)(tps >> 8));
        putVar(out, actions.size());
        uint32_t prev = 0;
        for (auto const& a : actions) {
            putVar(out, a.frame - prev);
            prev = a.frame;
            out.push_back((char)((a.down ? 1 : 0) | (a.p1 ? 2 : 0) | (a.button << 2)));
        }
        return out;
    }

    static Macro deserialize(std::string const& s) {
        if (s.size() < 8 || s.compare(0, 4, "SMAC") != 0) throw std::runtime_error("not a Silicate macro");
        if (s[4] != 1) throw std::runtime_error("unsupported macro version");
        Macro m;
        m.tps = (uint8_t)s[5] | ((uint8_t)s[6] << 8);
        if (m.tps == 0) throw std::runtime_error("bad tps");
        size_t i = 7;
        uint64_t n = getVar(s, i);
        if (n > s.size()) throw std::runtime_error("corrupt macro");
        uint32_t frame = 0;
        for (uint64_t k = 0; k < n; ++k) {
            frame += (uint32_t)getVar(s, i);
            if (i >= s.size()) throw std::runtime_error("truncated macro");
            uint8_t f = (uint8_t)s[i++];
            m.actions.push_back({frame, (uint8_t)(f >> 2), (f & 1) != 0, (f & 2) != 0});
        }
        return m;
    }

private:
    static void putVar(std::string& o, uint64_t v) {
        while (v >= 0x80) { o.push_back((char)(v | 0x80)); v >>= 7; }
        o.push_back((char)v);
    }
    static uint64_t getVar(std::string const& s, size_t& i) {
        uint64_t v = 0; int sh = 0;
        while (true) {
            if (i >= s.size() || sh > 56) throw std::runtime_error("truncated macro");
            uint8_t b = (uint8_t)s[i++];
            v |= (uint64_t)(b & 0x7f) << sh;
            if (!(b & 0x80)) return v;
            sh += 7;
        }
    }
};

// Fixed-step clock: turns variable real frame times into whole 1/tps ticks so physics never
// depends on the display frame rate. `speed` scales game time (slow-motion for hard sections).
struct StepClock {
    double acc = 0;
    uint32_t tps = kTps;
    double speed = 1.0;
    uint32_t maxPerFrame = 32;  // spiral-of-death guard

    uint32_t advance(double realDt) {
        acc += realDt * speed;
        double step = 1.0 / tps;
        uint32_t n = 0;
        while (acc >= step - 1e-9 && n < maxPerFrame) { acc -= step; ++n; }
        if (n == maxPerFrame) acc = 0;
        return n;
    }
};

}  // namespace silicate
