#include "../include/Bot.hpp"

#include <stdexcept>

#include "../include/inference/GigaLearnEngine.hpp"
#include "../include/inference/InferenceEngine.hpp"
#include "../include/inference/RLGymPPOEngine.hpp"

namespace RLInference {

namespace {

std::unique_ptr<InferenceEngine> create_engine(const BotConfig& config) {
    switch (config.bot_type) {
        case BotType::RLGymPPO:
            return std::make_unique<RLGymPPOEngine>(config);
        case BotType::GigaLearn:
            return std::make_unique<GigaLearnEngine>(config);
    }

    throw std::invalid_argument("Unsupported bot type");
}

}  // namespace

Bot::Bot(const BotConfig& config, ActionCallback callback)
    : config_(config),
      obs_(config.expected_obs_count),
      engine_(create_engine(config)),
      callback_(std::move(callback)),
      initialized_(false),
      last_output_(),
      last_debug_(),
      tick_counter_(0) {
    initialized_ = engine_ != nullptr && engine_->is_initialized();
}

Bot::~Bot() = default;

ObservationBuffer& Bot::obs() {
    return obs_;
}

const ObservationBuffer& Bot::obs() const {
    return obs_;
}

void Bot::push_obs(float value) {
    obs_.push_back(value);
}

void Bot::push_obs(float x, float y, float z) {
    obs_.push_back(x, y, z);
}

void Bot::push_obs(const std::array<float, 3>& vec) {
    obs_.push_back(vec);
}

bool Bot::forward() {
    if (!initialized_ || engine_ == nullptr) {
        return false;
    }

    if (config_.auto_tick_skip) {
        ++tick_counter_;
        const int tick_skip = config_.tick_skip <= 0 ? 1 : config_.tick_skip;
        if (tick_counter_ % tick_skip != 0) {
            obs_.clear();
            if (callback_) {
                callback_(last_output_);
            }
            return true;
        }
    } else {
        ++tick_counter_;
    }

    if (obs_.size() != config_.expected_obs_count || !obs_.is_complete()) {
        return false;
    }

    const torch::Tensor tensor = obs_.to_tensor();
    last_output_ = engine_->infer(tensor);
    last_debug_ = engine_->get_last_debug();
    if (callback_) {
        callback_(last_output_);
    }
    obs_.clear();
    return true;
}

bool Bot::is_initialized() const {
    return initialized_;
}

const BotConfig& Bot::get_config() const {
    return config_;
}

ActionOutput Bot::get_last_output() const {
    return last_output_;
}

InferenceDebugInfo Bot::get_last_debug() const {
    return last_debug_;
}

int Bot::get_tick_count() const {
    return tick_counter_;
}

}  // namespace RLInference
