#pragma once

namespace RLInference {

struct ActionOutput {
    float throttle;
    float steer;
    float pitch;
    float yaw;
    float roll;
    bool jump;
    bool boost;
    bool handbrake;

    ActionOutput()
        : throttle(0.0f),
          steer(0.0f),
          pitch(0.0f),
          yaw(0.0f),
          roll(0.0f),
          jump(false),
          boost(false),
          handbrake(false) {}
};

}  // namespace RLInference
