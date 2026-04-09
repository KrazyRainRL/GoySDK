#include <RLInference.hpp>

#include <iostream>

int main() {
    RLInference::InferenceDebugInfo info;
    if (info.available) {
        std::cerr << "expected default debug info to be unavailable\n";
        return 1;
    }
    if (info.action_index != -1) {
        std::cerr << "expected default action index to be -1\n";
        return 1;
    }
    if (!info.logits.empty()) {
        std::cerr << "expected default logits to be empty\n";
        return 1;
    }
    return 0;
}
