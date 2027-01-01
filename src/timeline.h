// ---------------------------------------------------------------------------
//  timeline.h  -  playback state machine, deliberately free of any UI or GL code
//  so the seek / play / pause rules can be tested without a window.
// ---------------------------------------------------------------------------
#ifndef TIMELINE_H
#define TIMELINE_H

#include <cmath>

struct Timeline {
    float duration;   // clip length in seconds
    float time;       // current playhead
    bool  playing;
    bool  loop;

    Timeline() : duration(0.0f), time(0.0f), playing(false), loop(true) {}

    void SetDuration(float d) {
        duration = (d > 0.0f) ? d : 0.0f;
        if (time > duration) time = duration;
        if (duration <= 0.0f) playing = false;
    }

    // Advances the playhead. Returns true when the reachable end stopped playback.
    bool Advance(float dt) {
        if (!playing || duration <= 0.0f) return false;
        time += dt;
        if (time >= duration) {
            if (loop) {
                float over = time - duration;
                time = std::fmod(over, duration);
                if (time < 0.0f) time += duration;
                return false;
            }
            time = duration;
            playing = false;
            return true;
        }
        return false;
    }

    // Play / pause. Pressing play while parked at the very end restarts from 0.
    void Toggle() {
        if (duration <= 0.0f) return;
        if (!playing && time >= duration - 1e-4f) time = 0.0f;
        playing = !playing;
    }

    void Replay() {
        time = 0.0f;
        playing = (duration > 0.0f);
    }

    void Seek(float t) {
        if (t < 0.0f) t = 0.0f;
        if (t > duration) t = duration;
        time = t;
    }

    float Progress() const {
        if (duration <= 0.0f) return 0.0f;
        float p = time / duration;
        if (p < 0.0f) p = 0.0f;
        if (p > 1.0f) p = 1.0f;
        return p;
    }
};

#endif // TIMELINE_H
