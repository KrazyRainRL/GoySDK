#include "../GoySDK/DiscreteActionMask.hpp"

#include <iostream>
#include <vector>

namespace {

int FindActionIndex(const std::vector<GoySDK::DiscreteAction>& actions,
                    bool (*predicate)(const GoySDK::DiscreteAction&)) {
    for (int i = 0; i < static_cast<int>(actions.size()); ++i) {
        if (predicate(actions[i])) {
            return i;
        }
    }
    return -1;
}

bool IsSimpleGroundDrive(const GoySDK::DiscreteAction& action) {
    return action.throttle == 1.0f && action.steer == 0.0f && action.pitch == 0.0f &&
           action.yaw == 0.0f && action.roll == 0.0f && !action.jump &&
           !action.boost && !action.handbrake;
}

bool IsBoostedGroundDrive(const GoySDK::DiscreteAction& action) {
    return action.throttle == 1.0f && action.steer == 0.0f && action.pitch == 0.0f &&
           action.yaw == 0.0f && action.roll == 0.0f && !action.jump &&
           action.boost && !action.handbrake;
}

bool IsAirJumpAction(const GoySDK::DiscreteAction& action) {
    return action.jump && action.pitch == -1.0f && action.yaw == 0.0f && action.roll == -1.0f;
}

bool IsAirNoJumpAction(const GoySDK::DiscreteAction& action) {
    return !action.jump && action.pitch == -1.0f && action.yaw == 0.0f &&
           action.roll == -1.0f && !action.boost;
}

}  // namespace

int main() {
    const auto& actions = GoySDK::GetDefaultDiscreteActions();
    const int groundIdx = FindActionIndex(actions, IsSimpleGroundDrive);
    const int boostedGroundIdx = FindActionIndex(actions, IsBoostedGroundDrive);
    const int airJumpIdx = FindActionIndex(actions, IsAirJumpAction);
    const int airNoJumpIdx = FindActionIndex(actions, IsAirNoJumpAction);

    if (groundIdx < 0 || boostedGroundIdx < 0 || airJumpIdx < 0 || airNoJumpIdx < 0) {
        std::cerr << "failed to find expected discrete actions\n";
        return 1;
    }

    {
        GoySDK::PlayerSnapshot player{};
        player.isOnGround = true;
        player.boost = 100.0f;
        player.hasFlipOrJump = true;

        std::vector<float> logits(actions.size(), -100.0f);
        logits[airNoJumpIdx] = 10.0f;
        logits[groundIdx] = 5.0f;

        const int selected = GoySDK::SelectMaskedDiscreteActionIndex(logits, player);
        if (selected != groundIdx) {
            std::cerr << "ground player should reject air no-jump action\n";
            return 1;
        }
    }

    {
        GoySDK::PlayerSnapshot player{};
        player.isOnGround = false;
        player.boost = 100.0f;
        player.hasFlipOrJump = false;

        std::vector<float> logits(actions.size(), -100.0f);
        logits[airJumpIdx] = 10.0f;
        logits[airNoJumpIdx] = 5.0f;

        const int selected = GoySDK::SelectMaskedDiscreteActionIndex(logits, player);
        if (selected != airNoJumpIdx) {
            std::cerr << "airborne player without flip should reject jump action\n";
            return 1;
        }
    }

    {
        GoySDK::PlayerSnapshot player{};
        player.isOnGround = true;
        player.boost = 0.0f;
        player.hasFlipOrJump = true;

        std::vector<float> logits(actions.size(), -100.0f);
        logits[boostedGroundIdx] = 10.0f;
        logits[groundIdx] = 5.0f;

        const int selected = GoySDK::SelectMaskedDiscreteActionIndex(logits, player);
        if (selected != groundIdx) {
            std::cerr << "player without boost should reject boost action\n";
            return 1;
        }
    }

    return 0;
}
