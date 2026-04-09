#include "../../include/inference/RLGymPPOEngine.hpp"

#include <stdexcept>
#include <utility>

#include "../../include/internal/Common.hpp"

namespace RLInference {

RLGymPPOEngine::RLGymPPOEngine(const BotConfig& config)
    : initialized_(false), lookup_table_(internal::build_rlgym_lookup_table()) {
    try {
        if (!config.model_path.empty()) {
            actor_ = torch::jit::load(config.model_path, torch::kCPU);
        } else if (config.primary_model_data != nullptr && config.primary_model_size > 0) {
            std::string buffer(static_cast<const char*>(config.primary_model_data), config.primary_model_size);
            std::istringstream stream(buffer);
            actor_ = torch::jit::load(stream, torch::kCPU);
        } else {
            throw std::invalid_argument("RLGymPPO requires a model path or memory data");
        }
        actor_.to(torch::kCPU);
        actor_.eval();
        initialized_ = true;
    } catch (const std::exception&) {
        initialized_ = false;
    }
}

bool RLGymPPOEngine::is_initialized() const {
    return initialized_;
}

ActionOutput RLGymPPOEngine::infer(const torch::Tensor& obs) {
    ActionOutput output;
    last_debug_ = {};
    if (!initialized_) {
        return output;
    }

    torch::NoGradGuard no_grad;
    const std::vector<torch::Tensor> tensors = internal::split_rlgym_observation(obs);

    std::vector<torch::jit::IValue> tuple_inputs;
    tuple_inputs.emplace_back(c10::ivalue::Tuple::create(
        std::vector<torch::jit::IValue>(tensors.begin(), tensors.end())));

    const torch::jit::IValue model_output = actor_.forward(tuple_inputs);
    const torch::Tensor logits = internal::extract_tensor_output(model_output);
    const int action_index = internal::sample_action(logits, 1.0f);
    const torch::Tensor flat_logits = logits.flatten().to(torch::kFloat32).cpu().contiguous();
    last_debug_.available = true;
    last_debug_.action_index = action_index;
    last_debug_.logits.assign(flat_logits.data_ptr<float>(), flat_logits.data_ptr<float>() + flat_logits.numel());

    if (action_index < 0 || action_index >= static_cast<int>(lookup_table_.size())) {
        throw std::runtime_error("RLGymPPO model produced an action index outside the lookup table");
    }

    return internal::to_action_output(lookup_table_[static_cast<std::size_t>(action_index)]);
}

InferenceDebugInfo RLGymPPOEngine::get_last_debug() const {
    return last_debug_;
}

}  // namespace RLInference
