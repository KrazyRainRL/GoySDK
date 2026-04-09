#pragma once

#include <vector>

namespace RLInference {

struct InferenceDebugInfo {
    bool available = false;
    int action_index = -1;
    std::vector<float> logits;
};

}  // namespace RLInference
