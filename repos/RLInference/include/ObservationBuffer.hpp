#pragma once

#include <array>
#include <vector>

#include <torch/torch.h>

namespace RLInference {

class ObservationBuffer {
public:
    explicit ObservationBuffer(int expected_count = 0);

    void push_back(float value);
    void push_back(const std::array<float, 3>& vec);
    void push_back(float x, float y, float z);
    void clear();

    bool is_complete() const;
    int size() const;
    int expected_size() const;
    const std::vector<float>& get_data() const;
    torch::Tensor to_tensor() const;

private:
    void update_complete_flag();

    std::vector<float> obs_;
    int expected_count_;
    bool is_complete_;
};

}  // namespace RLInference
