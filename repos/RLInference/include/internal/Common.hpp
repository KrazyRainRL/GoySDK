#pragma once

#include <array>
#include <vector>

#include <torch/script.h>
#include <torch/torch.h>

#include "../ActionOutput.hpp"

namespace RLInference::internal {

constexpr int kActionDimensions = 8;
constexpr int kRLGymQuerySize = 32;
constexpr int kRLGymEntitySize = 24;

using RawAction = std::array<float, kActionDimensions>;

ActionOutput to_action_output(const RawAction& action);
std::vector<RawAction> build_rlgym_lookup_table();
std::vector<RawAction> build_gigalearn_lookup_table();
int sample_action(const torch::Tensor& logits, float beta = 1.0f);
torch::Tensor extract_tensor_output(const torch::jit::IValue& value);
std::vector<torch::Tensor> split_rlgym_observation(const torch::Tensor& obs);
torch::nn::Sequential build_feature_network(int input_size, const std::vector<int>& layer_sizes);
torch::nn::Sequential build_mlp(int input_size, const std::vector<int>& layer_sizes, int output_size);

}  // namespace RLInference::internal
