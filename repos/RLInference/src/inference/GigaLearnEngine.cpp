#include "../../include/inference/GigaLearnEngine.hpp"

#include <filesystem>
#include <sstream>
#include <stdexcept>

#include "../../include/internal/Common.hpp"

namespace RLInference {

namespace {

constexpr int kDiscreteActionCount = 90;

void append_linear_block(torch::nn::Sequential& model, int input_size, int output_size, bool leaky_relu) {
    model->push_back(torch::nn::Linear(static_cast<int64_t>(input_size), static_cast<int64_t>(output_size)));
    model->push_back(torch::nn::LayerNorm(
        torch::nn::LayerNormOptions(std::vector<int64_t>{static_cast<int64_t>(output_size)})));
    if (leaky_relu) {
        model->push_back(torch::nn::LeakyReLU(torch::nn::LeakyReLUOptions().negative_slope(0.01)));
    } else {
        model->push_back(torch::nn::ReLU());
    }
}

torch::Tensor forward_script_module(torch::jit::script::Module& module, const torch::Tensor& input) {
    std::vector<torch::jit::IValue> inputs;
    inputs.emplace_back(input);
    return module.forward(inputs).toTensor();
}

std::vector<float> tensor_to_vector(const torch::Tensor& tensor) {
    torch::Tensor flat = tensor.flatten().to(torch::kFloat32).cpu().contiguous();
    const float* data = flat.data_ptr<float>();
    return std::vector<float>(data, data + flat.numel());
}

}  // namespace

GigaLearnEngine::GigaLearnEngine(const BotConfig& config)
    : initialized_(false), use_script_modules_(false), lookup_table_(internal::build_gigalearn_lookup_table()) {
    if (config.secondary_model_path.empty() && config.secondary_model_data == nullptr) {
        throw std::invalid_argument("GigaLearn requires both model_path and secondary_model_path OR memory data");
    }

    const std::vector<int> shared_sizes = config.layer_sizes.empty() ? std::vector<int>{256, 256, 256} : config.layer_sizes;
    const std::vector<int> policy_sizes = config.policy_layer_sizes.empty() ? shared_sizes : config.policy_layer_sizes;
    const int feature_size = shared_sizes.back();
    const bool leaky = config.use_leaky_relu;

    shared_model_ = torch::nn::Sequential();
    policy_model_ = torch::nn::Sequential();

    int current_size = config.expected_obs_count;
    for (int layer_size : shared_sizes) {
        append_linear_block(shared_model_, current_size, layer_size, leaky);
        current_size = layer_size;
    }

    current_size = feature_size;
    for (int layer_size : policy_sizes) {
        append_linear_block(policy_model_, current_size, layer_size, leaky);
        current_size = layer_size;
    }
    policy_model_->push_back(torch::nn::Linear(static_cast<int64_t>(current_size), static_cast<int64_t>(kDiscreteActionCount)));

    auto execute_load = [&](torch::nn::Sequential& m, torch::jit::script::Module& s_m, const std::string& path, const void* data, size_t size) {
        if (!path.empty()) {
            try {
                torch::load(m, path, torch::kCPU);
            } catch(...) {
                s_m = torch::jit::load(path, torch::kCPU);
                use_script_modules_ = true;
            }
        } else if (data != nullptr && size > 0) {
            std::string buffer(static_cast<const char*>(data), size);
            std::istringstream stream(buffer);
            try {
                torch::load(m, stream, torch::kCPU);
            } catch(...) {
                std::istringstream script_stream(buffer);
                s_m = torch::jit::load(script_stream, torch::kCPU);
                use_script_modules_ = true;
            }
        } else {
            throw std::invalid_argument("No model data provided");
        }
    };

    try {
        execute_load(shared_model_, shared_script_model_, config.model_path, config.primary_model_data, config.primary_model_size);
        execute_load(policy_model_, policy_script_model_, config.secondary_model_path, config.secondary_model_data, config.secondary_model_size);

        if (!use_script_modules_) {
            shared_model_->to(torch::kCPU);
            policy_model_->to(torch::kCPU);
            shared_model_->eval();
            policy_model_->eval();
        } else {
            shared_script_model_.to(torch::kCPU);
            policy_script_model_.to(torch::kCPU);
            shared_script_model_.eval();
            policy_script_model_.eval();
        }
    } catch (const std::exception& error) {
        throw std::runtime_error(std::string("Failed to load GigaLearn models: ") + error.what());
    }

    initialized_ = true;
}

bool GigaLearnEngine::is_initialized() const {
    return initialized_;
}

ActionOutput GigaLearnEngine::infer(const torch::Tensor& obs) {
    ActionOutput output;
    last_debug_ = {};
    if (!initialized_) {
        return output;
    }

    torch::NoGradGuard no_grad;
    torch::Tensor input = obs.to(torch::TensorOptions().dtype(torch::kFloat32).device(torch::kCPU));
    if (input.dim() == 1) {
        input = input.unsqueeze(0);
    }

    const torch::Tensor shared_features = use_script_modules_
        ? forward_script_module(shared_script_model_, input)
        : shared_model_->forward(input);
    const torch::Tensor logits = use_script_modules_
        ? forward_script_module(policy_script_model_, shared_features)
        : policy_model_->forward(shared_features);
    const int action_index = logits.argmax(-1).item<int>();
    last_debug_.available = true;
    last_debug_.action_index = action_index;
    last_debug_.logits = tensor_to_vector(logits);

    if (action_index < 0 || action_index >= static_cast<int>(lookup_table_.size())) {
        throw std::runtime_error("GigaLearn model produced an action index outside the lookup table");
    }

    return internal::to_action_output(lookup_table_[static_cast<std::size_t>(action_index)]);
}

InferenceDebugInfo GigaLearnEngine::get_last_debug() const {
    return last_debug_;
}

}  // namespace RLInference
