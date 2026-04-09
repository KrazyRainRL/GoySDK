#include "../GoySDK/StateSemantics.hpp"

#include <iostream>

int main() {
    if (!GoySDK::ComputeObservedOnGround(true)) {
        std::cerr << "expected grounded cars to stay grounded\n";
        return 1;
    }

    if (GoySDK::ComputeObservedOnGround(false)) {
        std::cerr << "expected airborne cars to stay airborne\n";
        return 1;
    }

    return 0;
}
