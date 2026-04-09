#pragma once

#include <array>
#include <vector>

#include <torch/script.h>
#include <torch/serialize.h>
#include <torch/torch.h>

#include "../BotConfig.hpp"
#include "../InferenceDebugInfo.hpp"
#include "InferenceEngine.hpp"

namespace RLInference {

class GigaLearnEngine : public InferenceEngine {
public:
    explicit GigaLearnEngine(const BotConfig& config);

    bool is_initialized() const override;
    ActionOutput infer(const torch::Tensor& obs) override;
    InferenceDebugInfo get_last_debug() const override;

private:
    torch::nn::Sequential shared_model_;
    torch::nn::Sequential policy_model_;
    torch::jit::script::Module shared_script_model_;
    torch::jit::script::Module policy_script_model_;
    bool initialized_;
    bool use_script_modules_;
    std::vector<std::array<float, 8>> lookup_table_;
    InferenceDebugInfo last_debug_;
};

}  // namespace RLInference
