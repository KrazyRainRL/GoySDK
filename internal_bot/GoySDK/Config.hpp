#pragma once
#include <array>
#include <string>
#include <vector>

namespace GoySDK {

// Input injection method — how bot actions are delivered to the game.
enum class InputMethod { Internal, ViGem };

// Model profile - predefined configs for each trained model.
// Using fixed-size arrays for constexpr compatibility.
struct ModelProfile {
    const char* name;
    const char* description;
    const char* supportedModes;   // "1v1", "2v2", "1v1, 2v2", etc.
    const char* sharedHeadPath;
    const char* policyPath;
    int sharedHeadResId;
    int policyResId;
    int sharedHeadSizes[5];       // Fixed max 5 layers.
    int policySizes[5];           // Fixed max 5 layers.
    int sharedHeadLayerCount;
    int policyLayerCount;
    bool useLeakyRelu;
    int tickSkip;
    int teamSize;
    float recommendedHumanize;

    std::vector<int> GetSharedHeadSizes() const {
        return std::vector<int>(sharedHeadSizes, sharedHeadSizes + sharedHeadLayerCount);
    }

    std::vector<int> GetPolicySizes() const {
        return std::vector<int>(policySizes, policySizes + policyLayerCount);
    }
};

// Predefined profiles.
constexpr std::array<ModelProfile, 2> kModelProfiles = {{
    {
        "MechModel",
        "MARS mech bundle | 3v3 | Aggressive",
        "3v3",
        "models/MechModel/SHARED_HEAD.lt",
        "models/MechModel/POLICY.lt",
        101, // IDR_MechModel_HEAD
        102, // IDR_MechModel_POLICY
        {1024, 1024, 1024, 1024, 512},
        {1024, 1024, 1024, 1024, 512},
        5,
        5,
        false,
        8,
        3,
        0.0f
    },
    {
        "DefensiveModel",
        "305M steps | ~GC1 | Defensive",
        "1v1",
        "models/DefensiveModel/SHARED_HEAD.lt",
        "models/DefensiveModel/POLICY.lt",
        103, // IDR_FROST_HEAD
        104, // IDR_FROST_POLICY
        {1024, 1024, 1024, 1024, 0},
        {1024, 1024, 1024, 1024, 0},
        4,
        4,
        false,
        8,
        1,
        0.0f
    }
}};

struct Config {
    // Active model profile index.
    int activeProfileIdx = 0;

    // Model checkpoint files (set by LoadProfile).
    std::string sharedHeadPath = kModelProfiles[0].sharedHeadPath;
    std::string policyPath     = kModelProfiles[0].policyPath;
    int sharedHeadResId        = kModelProfiles[0].sharedHeadResId;
    int policyResId            = kModelProfiles[0].policyResId;

    // Architecture - set by LoadProfile.
    std::vector<int> sharedHeadSizes;
    std::vector<int> policySizes;
    bool useLeakyRelu = kModelProfiles[0].useLeakyRelu;

    // Game mode (players per team).
    int teamSize = 1;

    // Inference.
    int tickSkip = 8;
    int kickoffTickSkip = 4;

    // Humanizer (RevoBot-style EMA + jitter).
    float smoothFactor = 0.30f;
    float deadzone = 0.02f;
    float jitterAmount = 0.005f;
    bool humanize = false;

    // Computed obs size: 9 ball + 8 prev_action + 34 pads + 29 * totalPlayers.
    int GetExpectedObsCount() const {
        return 9 + 8 + 34 + 29 * (teamSize * 2);
    }

    // Load a model profile by index.
    void LoadProfile(int idx) {
        if (idx < 0 || idx >= static_cast<int>(kModelProfiles.size())) return;
        activeProfileIdx = idx;
        const auto& p = kModelProfiles[idx];
        sharedHeadPath = p.sharedHeadPath;
        policyPath = p.policyPath;
        sharedHeadResId = p.sharedHeadResId;
        policyResId = p.policyResId;
        sharedHeadSizes = p.GetSharedHeadSizes();
        policySizes = p.GetPolicySizes();
        useLeakyRelu = p.useLeakyRelu;
        tickSkip = p.tickSkip;
        teamSize = p.teamSize;
    }

    // Get current profile name.
    const char* GetProfileName() const {
        if (activeProfileIdx >= 0 && activeProfileIdx < static_cast<int>(kModelProfiles.size()))
            return kModelProfiles[activeProfileIdx].name;
        return "Unknown";
    }
};

}  // namespace GoySDK
