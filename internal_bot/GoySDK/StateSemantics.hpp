#pragma once

namespace GoySDK {

// Match the training-side meaning exactly: grounded is whatever RL reports this frame.
inline bool ComputeObservedOnGround(bool rawOnGround) {
    return rawOnGround;
}

}  // namespace GoySDK
