#pragma once
#include <cmath>
#include <random>
#include <array>

namespace GoySDK {

// RevoBot-style input humanization: EMA smoothing + deadzone + jitter
class Humanizer {
public:
    Humanizer(float smoothFactor = 0.80f, float deadzone = 0.08f, float jitter = 0.015f)
        : smooth_(smoothFactor), dead_(deadzone), jitter_(jitter),
          rng_(std::random_device{}()), dist_(-1.f, 1.f) {}

    // Smooth a single analog axis value. Call once per tick per axis.
    float Smooth(float target, float& prev) const {
        float alpha = 1.f - smooth_;
        float val = prev + (target - prev) * alpha;

        // Deadzone: small values clamp to 0
        if (fabsf(val) < dead_) val = 0.f;

        // Jitter: add noise on high-magnitude inputs to appear human
        if (fabsf(val) > 0.95f && jitter_ > 0.f) {
            val += dist_(rng_) * jitter_;
            if (val >  1.f) val =  1.f;
            if (val < -1.f) val = -1.f;
        }

        prev = val;
        return val;
    }

    // Process all 5 analog axes (throttle, steer, pitch, yaw, roll) in-place.
    void ProcessAnalog(float& throttle, float& steer, float& pitch, float& yaw, float& roll) {
        throttle = Smooth(throttle, prev_[0]);
        steer    = Smooth(steer,    prev_[1]);
        pitch    = Smooth(pitch,    prev_[2]);
        yaw      = Smooth(yaw,     prev_[3]);
        roll     = Smooth(roll,    prev_[4]);
    }

    void Reset() { prev_.fill(0.f); }

private:
    float smooth_, dead_, jitter_;
    mutable std::mt19937 rng_;
    mutable std::uniform_real_distribution<float> dist_;
    std::array<float, 5> prev_{};
};

}  // namespace GoySDK
