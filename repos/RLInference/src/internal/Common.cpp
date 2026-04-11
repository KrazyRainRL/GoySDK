#include "../../include/internal/Common.hpp"

#include <cmath>
#include <stdexcept>

namespace RLInference::internal {

ActionOutput to_action_output(const RawAction& action) {
    ActionOutput output;
    output.throttle = action[0];
    output.steer = action[1];
    output.pitch = action[2];
    output.yaw = action[3];
    output.roll = action[4];
    output.jump = action[5] > 0.5f;
    output.boost = action[6] > 0.5f;
    output.handbrake = action[7] > 0.5f;
    return output;
}

std::vector<RawAction> build_rlgym_lookup_table() {
    std::vector<RawAction> lookup_table;

    for (int throttle = -1; throttle <= 1; ++throttle) {
        for (int steer = -1; steer <= 1; ++steer) {
            for (int boost = 0; boost <= 1; ++boost) {
                for (int handbrake = 0; handbrake <= 1; ++handbrake) {
                    if (boost == 1 && throttle != 1) {
                        continue;
                    }

                    lookup_table.push_back({
                        static_cast<float>(throttle != 0 ? throttle : boost),
                        static_cast<float>(steer),
                        0.0f,
                        static_cast<float>(steer),
                        0.0f,
                        0.0f,
                        static_cast<float>(boost),
                        static_cast<float>(handbrake),
                    });
                }
            }
        }
    }

    for (int pitch = -1; pitch <= 1; ++pitch) {
        for (int yaw = -1; yaw <= 1; ++yaw) {
            for (int roll = -1; roll <= 1; ++roll) {
                for (int jump = 0; jump <= 1; ++jump) {
                    for (int boost = 0; boost <= 1; ++boost) {
                        if (jump == 1 && yaw != 0) {
                            continue;
                        }
                        if (pitch == 0 && roll == 0 && jump == 0) {
                            continue;
                        }

                        const bool handbrake = jump == 1 && (pitch != 0 || yaw != 0 || roll != 0);
                        lookup_table.push_back({
                            static_cast<float>(boost),
                            static_cast<float>(yaw),
                            static_cast<float>(pitch),
                            static_cast<float>(yaw),
                            static_cast<float>(roll),
                            static_cast<float>(jump),
                            static_cast<float>(boost),
                            handbrake ? 1.0f : 0.0f,
                        });
                    }
                }
            }
        }
    }

    return lookup_table;
}

std::vector<RawAction> build_gigalearn_lookup_table() {
    std::vector<RawAction> lookup_table;
    constexpr float binary_values[] = {0.0f, 1.0f};
    constexpr float ternary_values[] = {-1.0f, 0.0f, 1.0f};

    for (float throttle : ternary_values) {
        for (float steer : ternary_values) {
            for (float boost : binary_values) {
                for (float handbrake : binary_values) {
                    if (boost == 1.0f && throttle != 1.0f) {
                        continue;
                    }

                    lookup_table.push_back({throttle, steer, 0.0f, steer, 0.0f, 0.0f, boost, handbrake});
                }
            }
        }
    }

    const int ground_actions = static_cast<int>(lookup_table.size());
    (void)ground_actions;

    for (float pitch : ternary_values) {
        for (float yaw : ternary_values) {
            for (float roll : ternary_values) {
                for (float jump : binary_values) {
                    for (float boost : binary_values) {
                        if (jump == 1.0f && yaw != 0.0f) {
                            continue;
                        }
                        if (pitch == roll && roll == jump && jump == 0.0f) {
                            continue;
                        }

                        const float handbrake = (jump == 1.0f) && (pitch != 0.0f || yaw != 0.0f || roll != 0.0f) ? 1.0f : 0.0f;
                        lookup_table.push_back({boost, yaw, pitch, yaw, roll, jump, boost, handbrake});
                    }
                }
            }
        }
    }

    return lookup_table;
}

int sample_action(const torch::Tensor& logits, float beta) {
    torch::Tensor logits_1d = logits.squeeze();

    if (beta == 1.0f) {
        return logits_1d.argmax().item<int>();
    }
    if (beta == -1.0f) {
        return logits_1d.argmin().item<int>();
    }

    torch::Tensor modified_logits = logits_1d.clone();
    if (beta == 0.0f) {
        modified_logits = torch::where(torch::isfinite(modified_logits), torch::zeros_like(modified_logits), modified_logits);
    } else {
        const float scale_factor = std::log((beta + 1.0f) / (1.0f - beta)) / std::log(3.0f);
        modified_logits *= scale_factor;
    }

    const torch::Tensor probs = torch::softmax(modified_logits, 0);
    const torch::Tensor sample = torch::multinomial(probs, 1, true);
    return sample.item<int>();
}

torch::Tensor extract_tensor_output(const torch::jit::IValue& value) {
    if (value.isTuple()) {
        return value.toTuple()->elements().at(0).toTensor();
    }
    return value.toTensor();
}

std::vector<torch::Tensor> split_rlgym_observation(const torch::Tensor& obs) {
    torch::Tensor flat = obs.to(torch::kFloat32).flatten().cpu();
    const int64_t total_values = flat.numel();

    if (total_values < kRLGymQuerySize) {
        throw std::runtime_error("RLGymPPO observation is too small to contain the query tensor");
    }

    const int64_t remaining_values = total_values - kRLGymQuerySize;
    if (remaining_values % (kRLGymEntitySize + 1) != 0) {
        throw std::runtime_error("RLGymPPO observation size does not match q/kv/m layout");
    }

    const int64_t entity_count = remaining_values / (kRLGymEntitySize + 1);
    torch::Tensor q = flat.slice(0, 0, kRLGymQuerySize)
                          .reshape(std::vector<int64_t>{1, 1, static_cast<int64_t>(kRLGymQuerySize)})
                          .clone();
    torch::Tensor kv = flat.slice(0, kRLGymQuerySize, kRLGymQuerySize + entity_count * kRLGymEntitySize)
                           .reshape(std::vector<int64_t>{1, entity_count, static_cast<int64_t>(kRLGymEntitySize)})
                           .clone();
    torch::Tensor m = flat.slice(0, kRLGymQuerySize + entity_count * kRLGymEntitySize, total_values)
                          .reshape(std::vector<int64_t>{1, entity_count})
                          .clone();

    return {q, kv, m};
}

torch::nn::Sequential build_feature_network(int input_size, const std::vector<int>& layer_sizes) {
    if (input_size <= 0) {
        throw std::invalid_argument("Feature network input size must be positive");
    }
    if (layer_sizes.empty()) {
        throw std::invalid_argument("Feature network requires at least one hidden layer");
    }

    torch::nn::Sequential model;
    int current_size = input_size;
    for (int layer_size : layer_sizes) {
        if (layer_size <= 0) {
            throw std::invalid_argument("Feature network hidden layer sizes must be positive");
        }

        model->push_back(torch::nn::Linear(static_cast<int64_t>(current_size), static_cast<int64_t>(layer_size)));
        model->push_back(torch::nn::LayerNorm(
            torch::nn::LayerNormOptions(std::vector<int64_t>{static_cast<int64_t>(layer_size)})));
        model->push_back(torch::nn::ReLU());
        current_size = layer_size;
    }

    return model;
}

torch::nn::Sequential build_mlp(int input_size, const std::vector<int>& layer_sizes, int output_size) {
    if (input_size <= 0) {
        throw std::invalid_argument("MLP input size must be positive");
    }

    torch::nn::Sequential model;
    int current_size = input_size;
    for (int layer_size : layer_sizes) {
        if (layer_size <= 0) {
            throw std::invalid_argument("MLP hidden layer sizes must be positive");
        }

        model->push_back(torch::nn::Linear(static_cast<int64_t>(current_size), static_cast<int64_t>(layer_size)));
        model->push_back(torch::nn::LayerNorm(
            torch::nn::LayerNormOptions(std::vector<int64_t>{static_cast<int64_t>(layer_size)})));
        model->push_back(torch::nn::ReLU());
        current_size = layer_size;
    }

    model->push_back(torch::nn::Linear(static_cast<int64_t>(current_size), static_cast<int64_t>(output_size)));
    return model;
}

}  // namespace RLInference::internal
