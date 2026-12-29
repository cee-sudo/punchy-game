// SPDX-License-Identifier: GPL-3.0-only
//
// solo: what the things of a 3D stage sound like (port/stage3d.h). Nothing plays that is not somebody's: each sound comes
// from a thing one sees, from where it is, and goes with it: louder as it comes near, duller far off, its pitch falling as
// it passes (the sound's own way to the ear), from the side it is on, whatever the fight's camera does. And the place
// answers: an echo of concrete and tiles. Heard only: it reads the stage's time and the camera and changes nothing.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace port {

// Its file (SND2, made by the stage's sound/objects.py; SND3, the same a tenth as large: tools/stage3d/pack_sound.py): beside the scene's, .snd in place of .s3d
class StageSound {
public:
    bool Load(const std::string &path, double rate, std::string &error);
    bool Loaded() const {
        return !m_things.empty();
    }
    // The next `frames` of it, left and right in turn, added to `out`. `on`: the stage is seen and goes on; `time`: its frame
    // (stage3d: sceneTime; 60 are a second), `camera`: how many columns the fight's camera is right of the middle
    // `since`: Machine::SceneHeard. `music`: the game's music plays too: only the stage's big things are heard, each as loud as its file says for that
    void Mix(double *out, size_t frames, bool on, uint32_t time, double camera, int since = -1, bool music = false);

private:
    struct Key {
        float at, along, speed;
    };
    struct Clip {
        float start = 0, every = 0; // (seconds; every: again and again after so long, its samples just that; 0: once a round; -1: once, as a match opens, seconds from then)
        std::vector<Key> way;       // where its thing is then, along the tracks: before the first and after the last it goes on as it went
        std::vector<int16_t> samples;
        double gain[2] = {}, wet = 0, late = 0, dull = 1, low[2] = {}; // (as it was at the last frame's end)
        bool heard = false;
    };
    struct Thing {
        float place[3], gain, near_, fall, wet, over = 0; // (over: how many times as loud with the music on; 0: not heard then)
        std::vector<Clip> clips;
    };
    // The place's echo: eight lines, each fed by all
    struct Echo {
        std::vector<float> line[8], early[2];
        size_t at = 0;
        double damp[8] = {};
        void Open(double rate);
        void Run(double left, double right, double &outLeft, double &outRight);
    };
    std::vector<Thing> m_things;
    Echo m_echo;
    double m_rate = 0, m_level = 0, m_seconds = 0, m_music = 0;
    float m_round = 0, m_focal = 475, m_still = 1, m_feet = 6.7f, m_cos = 1, m_sin = 0, m_eye = 0;
    uint32_t m_last = 0;
    bool m_any = false;
};

} // namespace port
