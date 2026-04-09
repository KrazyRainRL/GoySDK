#pragma once
#include <cstdint>

// Forward-declare ViGEm types to avoid header dependency at include time.
// The actual ViGEm/Client.h is included only in the .cpp.
typedef struct _VIGEM_CLIENT_T* PVIGEM_CLIENT;
typedef struct _VIGEM_TARGET_T* PVIGEM_TARGET;

namespace GoySDK {

// Manages up to kMaxPads virtual Xbox 360 controllers via ViGEmBus.
// One shared bus client, with independently connectable pads per slot.
class ViGemController {
public:
    ViGemController();
    ~ViGemController();

    // Initialize the ViGEm bus client. Must be called before any pad operations.
    bool Initialize();
    void Shutdown();
    bool IsInitialized() const { return client_ != nullptr; }

    // Connect/disconnect a virtual Xbox 360 pad for the given slot index.
    bool ConnectPad(int slotIdx);
    void DisconnectPad(int slotIdx);
    void DisconnectAll();
    bool IsPadConnected(int slotIdx) const;
    int  ConnectedPadCount() const;

    // Send action to a specific pad's virtual controller.
    // Analog values are [-1, 1] for steer/pitch/yaw/roll, [-1, 1] for throttle.
    void SendInput(int slotIdx, float throttle, float steer, float pitch, float yaw, float roll,
                   bool jump, bool boost, bool handbrake);

    // Send neutral (zeroed) input — used when disabling bot to release controls.
    void SendNeutral(int slotIdx);

    // Press Start button — used to trigger splitscreen auto-join.
    void PressJoin(int slotIdx);

    static constexpr int kMaxPads = 4;

private:
    PVIGEM_CLIENT  client_ = nullptr;
    PVIGEM_TARGET  targets_[kMaxPads] = {};
    bool           connected_[kMaxPads] = {};
};

}  // namespace GoySDK
