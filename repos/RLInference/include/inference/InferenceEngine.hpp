#pragma once

#include <torch/torch.h>

#include "../ActionOutput.hpp"
#include "../InferenceDebugInfo.hpp"

namespace RLInference {

class InferenceEngine {
public:
    virtual ~InferenceEngine() = default;

    virtual bool is_initialized() const = 0;
    virtual ActionOutput infer(const torch::Tensor& obs) = 0;
    virtual InferenceDebugInfo get_last_debug() const = 0;
};

}  // namespace RLInference
