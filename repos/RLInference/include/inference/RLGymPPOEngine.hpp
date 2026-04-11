#pragma once

#include <array>
#include <string>
#include <vector>

#include <torch/script.h>

#include "../BotConfig.hpp"
#include "../InferenceDebugInfo.hpp"
#include "InferenceEngine.hpp"

namespace RLInference {

class RLGymPPOEngine : public InferenceEngine {
public:
    explicit RLGymPPOEngine(const BotConfig& config);

    bool is_initialized() const override;
    ActionOutput infer(const torch::Tensor& obs) override;
    InferenceDebugInfo get_last_debug() const override;

private:
    torch::jit::script::Module actor_;
    bool initialized_;
    std::vector<std::array<float, 8>> lookup_table_;
    InferenceDebugInfo last_debug_;
};

}  // namespace RLInference
