#pragma once

#include <string>
#include <vector>

namespace RLInference {

enum class BotType {
    RLGymPPO,
    GigaLearn,
};

struct BotConfig {
    BotType bot_type;
    std::string model_path;
    std::string secondary_model_path;
    std::vector<int> layer_sizes;
    std::vector<int> policy_layer_sizes;  // Separate policy sizes (GigaLearn only, empty = use layer_sizes)
    int tick_skip;
    bool auto_tick_skip;
    int expected_obs_count;
    bool use_leaky_relu;  // Match Siege's LeakyReLU activation

    // Memory Loading (if model_path is empty, engine will try to load from these buffers)
    const void* primary_model_data = nullptr;
    size_t primary_model_size = 0;
    const void* secondary_model_data = nullptr;
    size_t secondary_model_size = 0;

    BotConfig(
        BotType type = BotType::RLGymPPO,
        std::string primary_model_path = {},
        std::string secondary_path = {},
        std::vector<int> layers = {256, 256, 256},
        int tick_skip_frames = 8,
        bool enable_auto_tick_skip = true,
        int obs_count = 0,
        std::vector<int> policy_layers = {},
        bool leaky_relu = false)
        : bot_type(type),
          model_path(std::move(primary_model_path)),
          secondary_model_path(std::move(secondary_path)),
          layer_sizes(std::move(layers)),
          policy_layer_sizes(std::move(policy_layers)),
          tick_skip(tick_skip_frames),
          auto_tick_skip(enable_auto_tick_skip),
          expected_obs_count(obs_count),
          use_leaky_relu(leaky_relu) {}
};

}  // namespace RLInference
