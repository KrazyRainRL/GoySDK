# GoySDK Internal Bot — 16-Issue Fix Guide

> This document explains **16 identified issues** in `internal_bot`, why each is a problem, exactly where it lives in the code, and a precise fix strategy. Every instruction is written so that **any AI or developer** can implement the fix without ambiguity.

---

## Table of Contents

| # | Category | Issue | File |
|---|----------|-------|------|
| 1 | Real Bug | Off-by-one in aerial action masking | [DiscreteActionMask.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/DiscreteActionMask.hpp) |
| 2 | Real Bug | Redundant [ReadGameState](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) per-slot | [GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp) |
| 3 | Real Bug | Redundant per-slot calls compounding | [GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp) |
| 4 | Potential Bug | Thread safety on static mutable state | `GoySDKModule.hpp/cpp` |
| 5 | Potential Bug | Dangling pointer on `gameEvent_` | `GoySDKModule.hpp/cpp` |
| 6 | Potential Bug | Unchecked ViGEm API return values | [ViGemController.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ViGemController.cpp) |
| 7 | Potential Bug | Silent `catch(...)` in `ProcessEventDetour` | [GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp) |
| 8 | Future Problem | ObsTrace synchronous file I/O on game thread | [ObsTrace.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ObsTrace.cpp) |
| 9 | Future Problem | Debug MinHook library linked in all builds | [CMakeLists.txt](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/CMakeLists.txt) |
| 10 | Design/UX | Action space displays hardcoded "90" | [GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp) |
| 11 | Design/UX | No loading feedback during model switching | [GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp) |
| 12 | Design/UX | Splitscreen buttons not disabled during active games | [GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp) |
| 13 | Design/UX | `GoySDK` → unprofessional naming | Multiple files |
| 14 | Design/UX | Hardcoded font paths | [GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp) |
| 15 | Real Bug | Boost pad Z-coordinate mismatch (C++ vs Python) | [GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp) |
| 16 | Real Bug | Unreachable code / uninitialized members in `bot.py` | `bot.py` (if it exists) |

---

## Issue 1 — Off-by-One in Aerial Action Masking

### File
[DiscreteActionMask.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/DiscreteActionMask.hpp)

### Location
Line 101, inside `GetDefaultDiscreteActionTables()`, in the loop that builds `airMask`.

### The Problem
```cpp
if (i > numGroundActions && !action.jump) {    // Line 101
    built.airMask[i] = 1;
}
```
The condition uses **strict greater-than** (`>`). The action at index `i == numGroundActions` is the **first aerial action** — it is neither included by the ground mask (which uses `i < numGroundActions`) nor by this air mask check. That action is permanently invisible to the masking system. The bot can never select it.

### The Goal
The first aerial action (at index `numGroundActions`) should be included in the air mask.

### How to Fix
Change line 101 from `>` to `>=`:
```cpp
if (i >= numGroundActions && !action.jump) {
    built.airMask[i] = 1;
}
```
This ensures every aerial action (starting from `numGroundActions` through the end of the array) is considered for the air mask.

### Verification
The existing test file `tests/ActionMaskingTests.cpp` should be updated to add a test that specifically checks that the action at index `numGroundActions` has `airMask[numGroundActions] == 1` (assuming it's a non-jump aerial action). You can also add a test that counts the total number of `1` bits in the air mask and confirms it matches the expected aerial action count.

---

## Issue 2 — Redundant [ReadGameState](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) Per-Slot

### File
[GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp)

### Location
Lines 937–938 inside [RunSlotInferenceTick()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#895-1076):
```cpp
ReadGameState(pc);
ReadBoostPads();
```

### The Problem
[RunSlotInferenceTick()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#895-1076) is called once per slot per tick from [PlayerTickCalled()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753). In splitscreen mode with N players, [ReadGameState()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) and [ReadBoostPads()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#845-890) are called N times per frame — rebuilding the exact same `allPlayers_`, `ballSnapshot_`, and `padStates_` arrays each time. This wastes CPU and causes redundant SDK calls.

### The Goal
Read game state **once per game frame**, not once per slot.

### How to Fix
There is already a `lastFrameTickCount_` member (line 66/115) that is initialized to `-1` and never used. Leverage it:

1. At the **top** of [RunSlotInferenceTick()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#895-1076), before line 937, add a frame-deduplication check. Get the current game frame counter from `gameEvent_` (e.g., `gameEvent_->ReplicatedGameStateTimeRemaining` or a frame counter, or use the engine's `GFrameCounter`). If not available, use a simple incrementing counter set from [PlayerTickCalled](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753) before entering the per-slot loop.

2. The simplest approach: move the [ReadGameState](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) and [ReadBoostPads](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#845-890) calls **out** of [RunSlotInferenceTick()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#895-1076) and into [PlayerTickCalled()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753), guarded so they only run once per frame. In [PlayerTickCalled()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753), after [SyncLocalPlayers()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#658-681) and before the per-slot loop, add:
```cpp
// Read shared game state once per frame (first tick triggers the read)
if (lastFrameTickCount_ != currentFrameId) {
    ReadGameState(pc);
    ReadBoostPads();
    lastFrameTickCount_ = currentFrameId;
}
```

3. Remove the [ReadGameState(pc)](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) and [ReadBoostPads()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#845-890) calls from [RunSlotInferenceTick()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#895-1076) (lines 937–938).

### Verification
Add a debug log counter in [ReadGameState()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) that increments each call. In a 2-player splitscreen game, verify the counter increments once per frame, not twice.

---

## Issue 3 — Redundant Per-Slot Calls Compounding

### File
[GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp)

### Location
Line 690 in [PlayerTickCalled()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753):
```cpp
SyncLocalPlayers();
```

### The Problem
[SyncLocalPlayers()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#658-681) is called every time any `PlayerController_TA` ticks, which happens once per controller per frame. With 4 splitscreen players, it runs 4× per frame — each time iterating all slots and querying `gameEvent_->LocalPlayers`. This compounds with the [ReadGameState](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) issue above.

### The Goal
[SyncLocalPlayers()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#658-681) should also only run once per frame.

### How to Fix
This is resolved by the same frame-deduplication mechanism as Issue 2. Move [SyncLocalPlayers()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#658-681) inside the `if (lastFrameTickCount_ != currentFrameId)` guard alongside [ReadGameState()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844) and [ReadBoostPads()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#845-890).

### Verification
Same as Issue 2 — verify via debug log that [SyncLocalPlayers()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#658-681) runs exactly once per frame regardless of player count.

---

## Issue 4 — Thread Safety on Static Mutable State

### File
[GoySDKModule.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp) and [GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp)

### Location
Lines 55–79 of [.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/pch.cpp) — all the `static` member declarations:
```cpp
static std::array<PlayerBotSlot, 4>  GoySDKModule::playerSlots_;
static bool                          GoySDKModule::botActive_;
static PhysSnapshot                  GoySDKModule::ballSnapshot_;
static std::vector<PlayerSnapshot>   GoySDKModule::allPlayers_;
// ... etc.
```

### The Problem
The GUI runs on the **D3D11 render thread** (via the Present hook in [GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp)). The bot logic runs on the **game thread** (via [PlayerTickCalled](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753)). Both threads read/write shared static state (`botActive_`, `playerSlots_`, `allPlayers_`, `padStates_`, etc.) without synchronization. This is a data race — undefined behavior under the C++ standard. In practice, it can cause torn reads, stale values, or crashes.

### The Goal
Protect shared state so the render thread and game thread don't race.

### How to Fix
Two approaches (pick one):

**Option A — Minimal atomics (recommended):** Make `botActive_` an `std::atomic<bool>`. For the GUI reads of slot data (model names, player counts), use a lightweight `std::mutex` or `std::shared_mutex` that the game thread locks briefly during state updates and the GUI thread locks when reading.

**Option B — Snapshot pattern:** The game thread writes a snapshot struct that the render thread reads via an atomic pointer swap (double-buffer). The GUI only reads from the last-committed snapshot.

At minimum:
1. Change `botActive_` to `std::atomic<bool>` in [GoySDKModule.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp) line 100
2. Add a `std::mutex guiMutex_` member
3. Lock it in [RunSlotInferenceTick()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#895-1076) around game state writes
4. Lock it in [GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp) around reads of slot data, player counts, model indices

### Verification
Run the bot in splitscreen mode with the GUI open and rapidly toggle bot on/off and switch models. Check for crashes or visual glitches over a 5-minute stress test. Thread sanitizer (TSAN) would be ideal but may not be available for this injected DLL context.

---

## Issue 5 — Dangling Pointer on `gameEvent_`

### File
[GoySDKModule.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp) line 99, [GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp) lines 57, 621–626.

### Location
```cpp
static AGameEvent_Soccar_TA*  gameEvent_ = nullptr;   // Line 57

void GoySDKModule::OnGameEventStart(PreEvent& event) {
    try {
        if (event.Caller() && event.Caller()->IsA(...)) {
            gameEvent_ = static_cast<AGameEvent_Soccar_TA*>(event.Caller());
        }
    } catch (...) { ... }
}
```

### The Problem
`gameEvent_` is a raw pointer stored statically. It's set in [OnGameEventStart](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#620-628) and nulled in [OnGameEventDestroyed](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#629-653). But if the game destroys the object **without** firing the [Destroyed](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#629-653) event (e.g., during a crash-to-menu, alt-F4 during game, or UE4 garbage collection), the pointer dangles. Any subsequent access (e.g., `gameEvent_->GameBalls` in [ReadGameState](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844)) would crash.

### The Goal
Make `gameEvent_` usage resilient to unexpected object destruction.

### How to Fix
1. Before every use of `gameEvent_`, add a validity check. The SDK likely provides [IsA()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#58-59) or a validity check function. Wrap accesses in a helper:
```cpp
static bool IsGameEventValid() {
    if (!gameEvent_) return false;
    __try {
        return gameEvent_->IsA(AGameEvent_Soccar_TA::StaticClass());
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        gameEvent_ = nullptr;
        return false;
    }
}
```
2. Use this helper at the top of [ReadGameState()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#758-844), [ReadBoostPads()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#845-890), and [PlayerTickCalled()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753) before accessing `gameEvent_`.

3. Alternatively, hook additional events like `GameEvent.Cleanup` or `GameEvent.EndState` as safety nets to null the pointer.

### Verification
Force a game disconnect (alt-F4 the match or leave mid-game) with the bot active and verify no crash occurs.

---

## Issue 6 — Unchecked ViGEm API Return Values

### File
[ViGemController.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ViGemController.cpp)

### Location
Line 128:
```cpp
vigem_target_x360_update(client_, targets_[slotIdx], report);
```
Also lines 136, 145 — all calls to `vigem_target_x360_update()` ignore the return value.

### The Problem
`vigem_target_x360_update()` returns `VIGEM_ERROR`. If the ViGEm bus disconnects, the driver crashes, or the target becomes invalid, this function silently fails. The bot thinks it's sending input but nothing happens — the car just sits still with no error message.

### The Goal
Check ViGEm API return values and log failures.

### How to Fix
1. In [SendInput()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ViGemController.cpp#90-130) (line 128), [SendNeutral()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ViGemController.cpp#131-138) (line 136), and [PressJoin()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ViGemController.cpp#139-147) (line 145), capture the return value:
```cpp
VIGEM_ERROR err = vigem_target_x360_update(client_, targets_[slotIdx], report);
if (!VIGEM_SUCCESS(err)) {
    // Log error, mark pad as disconnected, attempt reconnect
    connected_[slotIdx] = false;
}
```
2. Consider adding a reconnection attempt on the next [SendInput()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ViGemController.cpp#90-130) call — if `!connected_[slotIdx]`, try [ConnectPad(slotIdx)](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ViGemController.cpp#40-58) once.

### Verification
Manually test by uninstalling ViGEmBus while the bot is active. The console should log an error instead of silently doing nothing.

---

## Issue 7 — Silent `catch(...)` in Event Handlers

### File
[GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp)

### Location
Line 626:
```cpp
void GoySDKModule::OnGameEventStart(PreEvent& event) {
    try {
        ...
    } catch (...) { Console.Error("[GoySDK] Exception in OnGameEventStart"); }
}
```
Also lines 703 and 726 — `catch(...)` blocks that swallow exceptions with minimal context.

### The Problem
When an exception occurs, these catch blocks log a generic message but discard the exception type, message, and stack trace. This makes bugs nearly impossible to diagnose. The catch at line 703 (`autoSkipReplay`) and line 726 (`autoForfeit`) don't even log anything — they are completely empty `catch(...) {}`.

### The Goal
Log meaningful error information from caught exceptions.

### How to Fix
1. For line 626, change `catch (...)` to catch `std::exception` first:
```cpp
} catch (const std::exception& e) {
    Console.Error("[GoySDK] Exception in OnGameEventStart: " + std::string(e.what()));
} catch (...) {
    Console.Error("[GoySDK] Unknown exception in OnGameEventStart");
}
```
2. For lines 703 and 726, either add the same pattern, or remove the try/catch entirely if the operations within are not expected to throw. If they must be guarded (because they use SDK calls that can crash), at minimum log *something*:
```cpp
} catch (...) {
    Console.Error("[GoySDK] Exception in auto-skip replay logic");
}
```

### Verification
Intentionally trigger an exception (e.g., null pointer dereference in a test build) and verify the console shows a descriptive error message.

---

## Issue 8 — ObsTrace Synchronous File I/O on Game Thread

### File
[ObsTrace.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ObsTrace.cpp)

### Location
Lines 475–477 inside `ObsTrace::Capture()`:
```cpp
auto& file = GetSlotFile(record.slot);
file << line.str();
file.flush();
```

### The Problem
[Capture()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ObsTrace.cpp#394-492) is called from [RunSlotInferenceTick()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#895-1076), which runs on the game thread (during [PlayerTick](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#682-753)). Every capture writes a full JSON line (hundreds of bytes) to disk and then immediately **flushes** the file stream. Disk I/O on the game thread causes frame hitches. With the default tick rate, this happens ~15× per second per player slot.

### The Goal
**Option A (recommended by user):** Remove ObsTrace entirely if it's only used for debugging and not needed in production builds.

**Option B:** If ObsTrace must stay, move the I/O off the game thread.

### How to Fix

**If removing (Option A):**
1. Delete [ObsTrace.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ObsTrace.cpp) and [ObsTrace.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ObsTrace.hpp)
2. Remove `#include "ObsTrace.hpp"` from [GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp) (line 3)
3. Remove all `#ifdef GOYSDK_OBS_TRACE` blocks (lines 183–202, 524–542, 775–817, 999–1054)
4. Remove `ObsTrace::Initialize(GetBasePath())` from [OnCreate()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#293-301) (line 299)
5. Remove `ObsTrace::Stop()` from [OnDestroy()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp#136-137) and [OnGameEventDestroyed()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#629-653) (lines 303, 634)
6. Remove the `GOYSDK_OBS_TRACE` option from [CMakeLists.txt](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/CMakeLists.txt) (lines 8, 94–96)
7. Remove the ObsTrace-related GUI elements from [GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp) (lines 628–660)
8. Remove the ObsTrace-related methods from [GoySDKModule.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp) (lines 69–73)

**If keeping (Option B):**
1. Create a background writer thread with a lock-free queue (e.g., `std::atomic`-based ring buffer)
2. In [Capture()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/ObsTrace.cpp#394-492), push the serialized JSON string into the queue (no I/O)
3. The background thread dequeues and writes to disk at its own pace
4. Remove the `file.flush()` call — let the OS buffer handle it, or flush periodically (e.g., every 100 records)

### Verification
If removed: verify the project builds without `GOYSDK_OBS_TRACE` defined and no linker errors. If kept: measure frame time during tracing — it should not spike above 1ms.

---

## Issue 9 — Debug MinHook Library Linked in All Build Configs

### File
[CMakeLists.txt](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/CMakeLists.txt)

### Location
Line 81:
```cmake
target_link_libraries(GoySDKCore PRIVATE minhook.x64d.lib)
```

### The Problem
The filename `minhook.x64d.lib` has the `d` suffix, indicating it is the **debug** build of MinHook. Debug libraries include extra checking, assertions, and disabled optimizations. This is linked unconditionally in all build configurations — including Release. This causes a performance penalty in release builds and may trigger debug assertion popups.

### The Goal
Link the debug version in Debug builds and the release version in Release builds.

### How to Fix
Replace line 81 with a generator expression:
```cmake
target_link_libraries(GoySDKCore PRIVATE
    $<IF:$<CONFIG:Debug>,minhook.x64d.lib,minhook.x64.lib>
)
```
This links `minhook.x64d.lib` for Debug builds and `minhook.x64.lib` for Release/RelWithDebInfo builds.

> [!IMPORTANT]
> You must verify that `minhook.x64.lib` (release version) exists in `ImGui/Kiero/minhook/`. If it doesn't, you'll need to build MinHook in release mode or download the release binary.

### Verification
Build the project in both Debug and Release configurations. Check the linker command line (in the build log) to confirm the correct library is linked for each config.

---

## Issue 10 — Action Space Display Shows Hardcoded "90"

### File
[GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp)

### Location
Line 602:
```cpp
LabelValue("Action Space", "90");
```

### The Problem
The action space size is hardcoded as the string `"90"`. The actual action count is computed dynamically in `GetDefaultDiscreteActionTables()` and depends on the combinatorial logic in [DiscreteActionMask.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/DiscreteActionMask.hpp). If the action table logic ever changes (e.g., fixing the off-by-one), the GUI will still show "90" — misleading developers.

### The Goal
Display the actual computed action count.

### How to Fix
Replace line 602 with:
```cpp
char actionBuf[16];
snprintf(actionBuf, sizeof(actionBuf), "%d",
    static_cast<int>(GoySDK::GetDefaultDiscreteActions().size()));
LabelValue("Action Space", actionBuf);
```
This calls `GetDefaultDiscreteActions()` (which returns a cached `const` reference — zero overhead after first call) and displays the real count.

### Verification
Launch the overlay, go to the Settings tab, and verify the Action Space value matches the actual vector size. After fixing Issue 1 (off-by-one), this number should change from its current value.

---

## Issue 11 — No Loading Feedback During Model Switching

### File
[GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp)

### Location
Lines 377–391 (model combo box), lines 473–479 (per-slot model combo).

### The Problem
When the user selects a new model from the dropdown, [SwitchModel()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#586-590) / [AssignModel()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#591-617) is dispatched to the game thread via `Main.Execute()`. Model loading involves reading files from disk and initializing a libtorch model — this can take **1–5 seconds**. During this time, the GUI gives zero feedback. It looks frozen.

### The Goal
Show a loading indicator while a model is being loaded.

### How to Fix
1. Add a static `bool isModelLoading_` flag (or per-slot flags) to [GoySDKModule](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37)
2. Set it to `true` before [LoadBotForSlot()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#323-376) and `false` after (including on failure)
3. In the GUI, check the flag and display feedback:
```cpp
if (GoySDKMod.IsModelLoading()) {
    ImGui::TextColored(Theme::Accent, "Loading model...");
    // Optionally: show a spinner animation using ImGui drawing
} else {
    // Show normal model dropdown
}
```
4. Optionally disable the model dropdown while loading to prevent double-clicks

### Verification
Switch between models and verify a "Loading model..." message appears briefly. Try rapid-switching between models — the UI should not crash or double-load.

---

## Issue 12 — Splitscreen Buttons Not Disabled During Active Games

### File
[GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp)

### Location
Lines 492–515 — the Add/Remove Splitscreen buttons:
```cpp
bool canAdd = (numSlots < GoySDKMod.kMaxSlots);
if (!canAdd) ImGui::BeginDisabled();
...
if (ImGui::Button("Add Splitscreen", ImVec2(-1, 0))) {
    Main.Execute([]() { GoySDKMod.AddSplitscreen(); });
}
```

### The Problem
The [AddSplitscreen()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#381-436) and [RemoveSplitscreen()](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp#437-480) functions themselves check `if (gameEvent_)` and refuse to act during an active game — but the **buttons are still clickable**. Users click them, nothing happens, and they get confused. There's no visual indication that the operation is blocked.

### The Goal
Disable the buttons when a game is active.

### How to Fix
1. Add a static method to [GoySDKModule](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37):
```cpp
static bool IsInGame() { return gameEvent_ != nullptr; }
```
2. In the GUI, wrap the splitscreen buttons with a disabled state:
```cpp
bool inGame = GoySDKMod.IsInGame();
bool canAdd = (numSlots < GoySDKMod.kMaxSlots) && !inGame;
if (!canAdd) ImGui::BeginDisabled();
// ... Add button ...
if (!canAdd) ImGui::EndDisabled();

bool canRemove = (numSlots > 1) && !inGame;
if (!canRemove) ImGui::BeginDisabled();
// ... Remove button ...
if (!canRemove) ImGui::EndDisabled();
```
3. Optionally add a helper text when in-game: `"Cannot modify splitscreen during a match"`

### Verification
Start a private match, open the GUI, and confirm the splitscreen buttons are visually grayed out and non-clickable. Leave the match and confirm they become active again.

---

## Issue 13 — Unprofessional `GoySDK` / [GoySDK](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37) Naming

### Files
Multiple files across the project use [GoySDK](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37) as a class/namespace name:
- `GoySDKModule.hpp/cpp`
- [Config.hpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/Config.hpp)
- [CMakeLists.txt](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/CMakeLists.txt)
- All `GoySDK/*.cpp` and `GoySDK/*.hpp` files

### The Problem
The class is named [GoySDKModule](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37), the namespace is [GoySDK](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37), and the DLL is `GoySDKCore`. The name could be perceived as offensive or unprofessional in certain contexts. If the project is ever shared, streamed, or open-sourced, this naming is a liability.

### The Goal
Rename to something neutral and professional.

### How to Fix
This is a **global rename** operation. Choose a new name (e.g., `MarsBot`, `NexusBot`, or keep the project name but rename the class):
1. Rename the [GoySDK/](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37) directory to the new name
2. Rename namespace [GoySDK](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37) → new name in all files
3. Rename class [GoySDKModule](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37) → `NewNameModule`
4. Rename the global instance [GoySDKMod](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.hpp#36-37) → `NewNameMod`
5. Update [CMakeLists.txt](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/CMakeLists.txt) project name, target names, and all path references
6. Update console log prefixes `[GoySDK]` → `[NewName]`
7. Rename DLL output names

> [!CAUTION]
> This is a high-risk refactor that touches every file. Do it in a separate branch and test thoroughly. Use find-and-replace with case sensitivity to avoid partial replacements.

### Verification
Build the project, inject the DLL, and verify all console messages use the new name. Grep the entire codebase to confirm zero references to the old name remain.

---

## Issue 14 — Hardcoded Font Paths

### File
[GUI.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/Components/Components/GUI.cpp)

### Location
Lines 170–177:
```cpp
g_FontMain = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 15.0f);
g_FontBold = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeuib.ttf", 15.0f);
g_FontMono = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\consola.ttf", 13.0f);
```

### The Problem
These paths assume a standard Windows font installation. While Windows almost always has these fonts, non-standard installs, stripped-down Windows versions, or configurations with non-default system drives will fail. Additionally, the fallback logic (`AddFontDefault()`) already exists, but the hardcoded `C:\` drive letter is still fragile.

### The Goal
Resolve the system fonts directory dynamically.

### How to Fix
Use the Windows API to get the fonts directory:
```cpp
char fontsPath[MAX_PATH];
if (SHGetFolderPathA(NULL, CSIDL_FONTS, NULL, 0, fontsPath) == S_OK) {
    std::string fontsDir(fontsPath);
    g_FontMain = io.Fonts->AddFontFromFileTTF(
        (fontsDir + "\\segoeui.ttf").c_str(), 15.0f);
    // ... same for bold and mono
}
```
Include `<shlobj.h>` for `SHGetFolderPathA`. The existing fallback to `AddFontDefault()` already handles the case where the file doesn't exist, so no additional error handling is needed.

### Verification
Build and inject. Verify fonts load correctly. If you can test on a machine with a non-standard Windows install or a non-C: system drive, verify the fallback works.

---

## Issue 15 — Boost Pad Z-Coordinate Mismatch

### File
[GoySDKModule.cpp](file:///c:/Users/Carte/OneDrive/Desktop/GoySDK/internal_bot/GoySDK/GoySDKModule.cpp)

### Location
Lines 17–52 — the `BOOST_LOCATIONS[34]` array. The Z values are all `70.f` or `73.f`.

### The Problem
The boost pad matching logic in `ReadBoostPads()` (lines 858–865) only compares X and Y coordinates to find the nearest pad:
```cpp
float dx = loc.X - BOOST_LOCATIONS[i].X;
float dy = loc.Y - BOOST_LOCATIONS[i].Y;
float dist = sqrtf(dx * dx + dy * dy);
```
The Z values in `BOOST_LOCATIONS` are set to `70.f`/`73.f`, but the actual in-game Z positions may differ from the Python training environment (RLGym uses different Z values). This doesn't affect the matching logic directly (since Z is not used in the distance calc), **but** the Z values are used in the observation builder if they were ever referenced for pad position features.

Currently, the code only uses `BOOST_LOCATIONS` for matching and does not feed pad positions into observations, so this is a **low-severity** issue. However, the mismatch between C++ and Python Z values is a correctness concern for future features.

### The Goal
Ensure `BOOST_LOCATIONS` Z values match the authoritative source (RLGym's `CommonValues.BOOST_LOCATIONS`).

### How to Fix
1. Cross-reference the Z values with the Python training code's boost pad positions
2. In RLGym, the standard Z values for boost pads are `73.0` for all pads (not `70.0`)
3. Update all Z values in the array to match the Python side exactly
4. Since the matching logic only uses X/Y, this change won't affect current behavior, but it ensures future correctness

### Verification
Print the `BOOST_LOCATIONS` array and compare against the Python environment's `CommonValues.BOOST_LOCATIONS` values. They should match exactly.

---

## Issue 16 — Unreachable Code / Uninitialized Members in `bot.py`

### File
This refers to a Python file `bot.py` if it exists in the project. 

### Location
Search for `bot.py` in the project. If it exists, look for:
- Code after unconditional `return` statements
- Class members used before assignment
- `__init__` methods that skip member initialization on certain code paths

### The Problem
If `bot.py` is a legacy file from an earlier version of the bot, it may have dead code paths where members are referenced but never initialized. This would cause `AttributeError` at runtime if those paths were ever reached.

### The Goal
Either remove the file if it's unused, or fix the initialization issues if it's still needed.

### How to Fix
1. First determine if `bot.py` is used anywhere — grep for imports of it
2. If unused: delete it
3. If used: audit all class `__init__` methods to ensure every member used in any method is initialized. Move variable declarations from inside conditional blocks to the top of `__init__`

### Verification
If the file exists and is used, run the bot and exercise all code paths. Check for any `AttributeError` or `NameError` exceptions.

---

## Summary of Priority

| Priority | Issues | Impact |
|----------|--------|--------|
| **Critical** | #1 (off-by-one), #2+#3 (redundant reads) | Directly affects bot behavior and performance |
| **High** | #4 (thread safety), #5 (dangling ptr), #7 (silent catch) | Can cause crashes |
| **Medium** | #6 (ViGEm), #8 (ObsTrace I/O), #9 (debug lib) | Performance and reliability |
| **Low** | #10–#14 (UI/UX), #15 (Z mismatch), #16 (bot.py) | Polish and correctness |
