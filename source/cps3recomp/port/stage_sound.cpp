// SPDX-License-Identifier: GPL-3.0-only
#include "stage_sound.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#define STB_VORBIS_HEADER_ONLY // (it is in decoders.cpp)
#include "../third_party/stb_vorbis.c"

namespace port {
namespace {
constexpr double kPi = 3.14159265358979, kSoundsWay = 343; // (metres a second)
} // namespace

bool StageSound::Load(const std::string &path, double rate, std::string &error) {
    m_things.clear();
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) {
        error = path + ": not there";
        return false;
    }
    const auto read = [&](void *to, size_t size) { return size == 0 || fread(to, size, 1, f) == 1; };
    char name[4];
    float head[8];
    uint32_t things = 0;
    std::vector<std::vector<uint8_t>> packed; // (SND3: each sound as Ogg Vorbis, tools/stage3d/pack_sound.py)
    bool good = read(name, 4) && (!memcmp(name, "SND1", 4) || !memcmp(name, "SND2", 4) || !memcmp(name, "SND3", 4)) && read(head, sizeof head) && read(&things, 4) && things <= 256 && head[0] > 0 && head[2] > 0;
    if (good && std::fabs(head[1] - rate) > 1) {
        error = path + ": its samples are not at the game's rate";
        fclose(f);
        return false;
    }
    m_round = head[0], m_focal = head[2], m_still = head[3], m_feet = head[4], m_cos = head[5], m_sin = head[6], m_eye = head[7];
    for (uint32_t i = 0; good && i < things; i++) {
        Thing t;
        uint32_t clips = 0;
        good = read(t.place, 12) && read(&t.gain, 16) && (name[3] == '1' || read(&t.over, 4)) && read(&clips, 4) && clips <= 256;
        for (uint32_t k = 0; good && k < clips; k++) {
            Clip c;
            uint32_t keys = 0, count = 0;
            good = read(&c.start, 8) && read(&keys, 4) && keys <= 32 && read(&count, 4) && count > 1 && count < 20000000;
            if (good) {
                c.way.resize(keys);
                c.samples.resize(count);
                good = read(c.way.data(), keys * sizeof(Key));
                if (good && name[3] == '3') {
                    uint32_t bytes = 0;
                    good = read(&bytes, 4) && bytes > 0 && bytes < 40000000;
                    packed.emplace_back(good ? bytes : 0);
                    good = good && read(packed.back().data(), bytes);
                } else {
                    good = good && read(c.samples.data(), size_t{count} * 2);
                }
                t.clips.push_back(std::move(c));
            }
        }
        m_things.push_back(std::move(t));
    }
    fclose(f);
    if (good && !packed.empty()) { // (read all at once, by as many as the PC has: a fifth of a second)
        std::vector<std::vector<int16_t> *> to;
        for (Thing &t : m_things) {
            for (Clip &c : t.clips) {
                to.push_back(&c.samples);
            }
        }
        std::atomic<size_t> next = 0;
        std::atomic<bool> whole = true;
        const auto work = [&] {
            for (size_t i; (i = next++) < to.size();) {
                int failed = 0;
                stb_vorbis *v = stb_vorbis_open_memory(packed[i].data(), static_cast<int>(packed[i].size()), &failed, nullptr);
                size_t have = 0;
                for (int got = 1; v && got > 0 && have < to[i]->size(); have += static_cast<size_t>(got)) {
                    got = stb_vorbis_get_samples_short_interleaved(v, 1, to[i]->data() + have, static_cast<int>(to[i]->size() - have));
                }
                if (v) {
                    stb_vorbis_close(v);
                }
                if (have != to[i]->size()) {
                    whole = false;
                }
            }
        };
        std::vector<std::thread> others;
        for (unsigned k = 1; k < std::clamp(std::thread::hardware_concurrency(), 1u, 8u); k++) {
            others.emplace_back(work);
        }
        work();
        for (std::thread &t : others) {
            t.join();
        }
        good = whole;
    }
    if (!good) {
        m_things.clear();
        error = path + ": not a stage's sounds, or cut short";
        return false;
    }
    m_rate = rate;
    m_echo.Open(rate);
    m_level = 0;
    m_any = false;
    return true;
}

void StageSound::Echo::Open(double rate) {
    constexpr double kLong[8] = {0.0297, 0.0371, 0.0411, 0.0437, 0.0533, 0.0617, 0.0719, 0.0833}; // (seconds: a hall some 10 to 28 m across)
    for (int i = 0; i < 8; i++) {
        line[i].assign(static_cast<size_t>(kLong[i] * rate) | 1, 0.0f);
        damp[i] = 0;
    }
    for (std::vector<float> &e : early) {
        e.assign(static_cast<size_t>(0.09 * rate), 0.0f);
    }
    at = 0;
}

void StageSound::Echo::Run(double left, double right, double &outLeft, double &outRight) {
    // (first the ceiling, the far wall and the posts, one by one; then all of it together, its highs gone first)
    early[0][at % early[0].size()] = static_cast<float>(left);
    early[1][at % early[1].size()] = static_cast<float>(right);
    const auto tap = [&](int side, double part) { // (part of the longest)
        const std::vector<float> &e = early[side];
        return static_cast<double>(e[(at + e.size() - static_cast<size_t>(part * static_cast<double>(e.size() - 1))) % e.size()]);
    };
    const double first[2] = {0.62 * tap(0, 0.16) + 0.45 * tap(1, 0.31) + 0.36 * tap(0, 0.53) + 0.26 * tap(1, 0.86),
                             0.62 * tap(1, 0.19) + 0.45 * tap(0, 0.35) + 0.36 * tap(1, 0.59) + 0.26 * tap(0, 0.93)};
    double from[8], sum = 0;
    for (int i = 0; i < 8; i++) {
        const std::vector<float> &l = line[i];
        const double s = l[at % l.size()];
        damp[i] += (s - damp[i]) * 0.42;
        from[i] = damp[i];
        sum += from[i];
    }
    for (int i = 0; i < 8; i++) {
        std::vector<float> &l = line[i];
        // (each line's own loss: a second and a half to fall by 60 dB)
        const double loss = std::pow(0.001, static_cast<double>(l.size()) / 37287.0 / 1.5);
        l[at % l.size()] = static_cast<float>((from[i] - sum * 0.25) * loss + (i & 1 ? first[1] : first[0]) * 0.5);
    }
    outLeft = first[0] * 0.55 + (from[0] - from[2] + from[4] - from[6]) * 0.62;
    outRight = first[1] * 0.55 + (from[1] - from[3] + from[5] - from[7]) * 0.62;
    at++;
}

void StageSound::Mix(double *out, size_t frames, bool on, uint32_t time, double camera, int since_, bool music) {
    if (m_things.empty() || !frames) {
        return;
    }
    // (the stage's own time: a frame on, it goes on; put somewhere else, it comes in anew; stood still, as in the pause menu, it dies away)
    const bool goes = on && m_any && time == m_last + 1, jumps = on && !goes && !(m_any && time == m_last);
    if (jumps) {
        m_seconds = time / 60.0;
        m_level = 0;
        for (Thing &t : m_things) {
            for (Clip &c : t.clips) {
                c.heard = false;
            }
        }
    } else if (goes && m_level <= 0) {
        m_seconds = time / 60.0;
    }
    const bool plays = goes || jumps;
    m_any = on;
    m_last = time;
    const double from = m_seconds, to = from + 1.0 / 60, step = 1.0 / static_cast<double>(frames);
    m_seconds = to;
    // (from one way of hearing it to the other in a third of a second)
    const double was = jumps ? (music ? 1.0 : 0.0) : m_music, is = std::clamp(was + (music ? 0.05 : -0.05), 0.0, 1.0);
    m_music = is;
    static std::vector<double> dry, send;
    dry.assign(frames * 2, 0);
    send.assign(frames * 2, 0);
    if (m_level > 0 || plays) {
        for (Thing &t : m_things) {
            const double part0 = 1 + (t.over - 1) * was, part1 = 1 + (t.over - 1) * is;
            for (Clip &c : t.clips) {
                if (part0 <= 0 && part1 <= 0) {
                    c.heard = false;
                    continue;
                }
                const bool once = c.every < 0; // (as a match opens: in its own time, once)
                if (once && since_ < 0) {
                    c.heard = false;
                    continue;
                }
                const double opens = since_ / 60.0;
                const double count = static_cast<double>(c.samples.size()), period = once ? 1e12 : c.every > 0 ? count : m_round * m_rate;
                const auto since = [&](double seconds) { // (samples since it began, the last time it did)
                    const double s = (seconds - c.start) * m_rate;
                    return s - std::floor(s / period) * period;
                };
                const double now = once ? opens + 1.0 / 60 : to, before = once ? opens : from;
                const double begun = since(now);
                if (c.every == 0 && since_ >= 0 && begun > (since_ + 1.5) / 60 * m_rate) { // (it would have begun before the match opened: not from its middle on)
                    c.heard = false;
                    continue;
                }
                if (c.every <= 0 && begun > count + m_rate) { // (a second over: far things are heard late)
                    c.heard = false;
                    continue;
                }
                // ---- where its thing is at this frame's end, seen from the camera
                double x = t.place[0];
                if (!c.way.empty()) {
                    const double gone = now - c.start, s = once ? now : c.start + gone - std::floor(gone / m_round) * m_round; // (its keys may go over the round's end)
                    const Key *k = c.way.data();
                    const size_t n = c.way.size();
                    if (s <= k[0].at) {
                        x += k[0].along + (s - k[0].at) * k[0].speed;
                    } else if (s >= k[n - 1].at) {
                        x += k[n - 1].along + (s - k[n - 1].at) * k[n - 1].speed;
                    } else {
                        size_t i = 1;
                        while (s > k[i].at) {
                            i++;
                        }
                        const double wide = k[i].at - k[i - 1].at, u = (s - k[i - 1].at) / wide, v = 1 - u;
                        x += v * v * (1 + 2 * u) * k[i - 1].along + u * u * (3 - 2 * u) * k[i].along + u * v * v * wide * k[i - 1].speed - u * u * v * wide * k[i].speed;
                    }
                }
                const double y = t.place[1], deep = std::max(1.0, -x * m_sin + y * m_cos);
                // (the picture moves less than the camera the further off a thing is: relief.py's `still`; so does what is heard)
                const double right = x * m_cos + y * m_sin - camera / m_focal * (m_still * deep + (1 - m_still) * m_feet);
                const double up = t.place[2] - m_eye, away = std::sqrt(right * right + deep * deep + up * up);
                const double loud = t.gain * std::pow(std::max<double>(t.near_, 1) / std::max<double>(away, t.near_), t.fall);
                const double side = (std::clamp(std::atan2(right, deep) * 180 / kPi / 75, -1.0, 1.0) * 0.85 + 1) * kPi / 4;
                const double gain[2] = {loud * std::cos(side), loud * std::sin(side)}, late = away / kSoundsWay * m_rate;
                const double wet = t.wet * t.gain * std::pow(std::max<double>(t.near_, 1) / std::max<double>(away, t.near_), t.fall * 0.6);
                const double dull = 1 - std::exp(-2 * kPi * std::min(15000.0, 120000 / away) / m_rate);
                if (!c.heard) {
                    c.heard = true;
                    c.gain[0] = gain[0], c.gain[1] = gain[1], c.wet = wet, c.late = late, c.dull = dull;
                    c.low[0] = c.low[1] = 0;
                }
                // ---- its samples, as late as it is far
                double p = since(before);
                const double whole = c.every > 0 ? count : 0;
                for (size_t i = 0; i < frames; i++, p += m_rate / 60 * step) {
                    const double u = static_cast<double>(i) * step;
                    double at = p - (c.late + (late - c.late) * u);
                    if (whole > 0) {
                        at -= std::floor(at / whole) * whole;
                    } else if (p >= period) {
                        at -= period;
                    }
                    double s = 0;
                    if (at >= 0 && at < count) {
                        const size_t a = static_cast<size_t>(at), b = a + 1 < c.samples.size() ? a + 1 : whole > 0 ? 0 : a;
                        const double part = at - static_cast<double>(a);
                        s = (c.samples[a] * (1 - part) + c.samples[b] * part) / 32768;
                    }
                    const double k = c.dull + (dull - c.dull) * u;
                    c.low[0] += (s - c.low[0]) * k;
                    c.low[1] += (c.low[0] - c.low[1]) * k;
                    s = c.low[1] * (part0 + (part1 - part0) * u);
                    const double l = c.gain[0] + (gain[0] - c.gain[0]) * u, r = c.gain[1] + (gain[1] - c.gain[1]) * u, w = c.wet + (wet - c.wet) * u;
                    dry[i * 2] += s * l;
                    dry[i * 2 + 1] += s * r;
                    const double both = l + r > 0 ? w / (l + r) : 0;
                    send[i * 2] += s * (l * 0.7 + r * 0.3) * both;
                    send[i * 2 + 1] += s * (r * 0.7 + l * 0.3) * both;
                }
                c.gain[0] = gain[0], c.gain[1] = gain[1], c.wet = wet, c.late = late, c.dull = dull;
            }
        }
    }
    const double way = (plays ? 1 / 0.4 : -1 / 0.25) / m_rate; // (in, and out)
    for (size_t i = 0; i < frames; i++) {
        m_level = std::clamp(m_level + way, 0.0, 1.0);
        const double level = m_level * m_level * (3 - 2 * m_level);
        double l = 0, r = 0;
        m_echo.Run(send[i * 2] * level + 1e-18, send[i * 2 + 1] * level + 1e-18, l, r);
        out[i * 2] += dry[i * 2] * level + l;
        out[i * 2 + 1] += dry[i * 2 + 1] * level + r;
    }
}

} // namespace port
