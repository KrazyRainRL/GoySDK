#include "../include/ObservationBuffer.hpp"

namespace RLInference {

ObservationBuffer::ObservationBuffer(int expected_count)
    : expected_count_(expected_count), is_complete_(expected_count == 0) {
    if (expected_count_ > 0) {
        obs_.reserve(static_cast<std::size_t>(expected_count_));
    }
}

void ObservationBuffer::push_back(float value) {
    obs_.push_back(value);
    update_complete_flag();
}

void ObservationBuffer::push_back(const std::array<float, 3>& vec) {
    push_back(vec[0], vec[1], vec[2]);
}

void ObservationBuffer::push_back(float x, float y, float z) {
    obs_.push_back(x);
    obs_.push_back(y);
    obs_.push_back(z);
    update_complete_flag();
}

void ObservationBuffer::clear() {
    obs_.clear();
    is_complete_ = false;
}

bool ObservationBuffer::is_complete() const {
    return is_complete_;
}

int ObservationBuffer::size() const {
    return static_cast<int>(obs_.size());
}

int ObservationBuffer::expected_size() const {
    return expected_count_;
}

const std::vector<float>& ObservationBuffer::get_data() const {
    return obs_;
}

torch::Tensor ObservationBuffer::to_tensor() const {
    if (obs_.empty()) {
        return torch::empty({0}, torch::TensorOptions().dtype(torch::kFloat32));
    }

    return torch::tensor(obs_, torch::TensorOptions().dtype(torch::kFloat32));
}

void ObservationBuffer::update_complete_flag() {
    is_complete_ = expected_count_ > 0 && static_cast<int>(obs_.size()) == expected_count_;
}

}  // namespace RLInference
