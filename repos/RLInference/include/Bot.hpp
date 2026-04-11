#pragma once

#include <array>
#include <functional>
#include <memory>

#include "ActionOutput.hpp"
#include "BotConfig.hpp"
#include "InferenceDebugInfo.hpp"
#include "ObservationBuffer.hpp"

namespace RLInference {

class InferenceEngine;

class Bot {
public:
    using ActionCallback = std::function<void(const ActionOutput&)>;

    Bot(const BotConfig& config, ActionCallback callback);
    ~Bot();

    ObservationBuffer& obs();
    const ObservationBuffer& obs() const;

    void push_obs(float value);
    void push_obs(float x, float y, float z);
    void push_obs(const std::array<float, 3>& vec);

    bool forward();

    bool is_initialized() const;
    const BotConfig& get_config() const;
    ActionOutput get_last_output() const;
    InferenceDebugInfo get_last_debug() const;
    int get_tick_count() const;

private:
    BotConfig config_;
    ObservationBuffer obs_;
    std::unique_ptr<InferenceEngine> engine_;
    ActionCallback callback_;
    bool initialized_;
    ActionOutput last_output_;
    InferenceDebugInfo last_debug_;
    int tick_counter_;
};

}  // namespace RLInference
