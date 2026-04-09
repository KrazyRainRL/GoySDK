# Splitscreen Fix, ViGEm Fix, Visuals & Automation Tabs

Fix splitscreen to only work from main menu, fix ViGEm controller mapping for default RL bindings, add Visuals and Automation GUI tabs with toggles.

---

## Problem #1 — Splitscreen Guard & Dynamic Model Selection

### Files: `GoySDKModule.cpp`, `GUI.cpp`

**A. Reverse the game-event guard** (`AddSplitscreen`, `RemoveSplitscreen`):
- Current: `if (!gameEvent_) { error; return; }` — blocks from menu (wrong)
- Fix: `if (gameEvent_) { error "Cannot modify splitscreen during a game"; return; }` — blocks in-game only
- Update both Internal (`ssadd`/`ssremove`) and ViGEm paths

**B. Fix console log messages** to reflect what's actually happening:
- `AddSplitscreen` Internal: "Adding splitscreen player via ssadd..."
- `AddSplitscreen` ViGEm: "Adding splitscreen player via ViGEm pad N..."
- `RemoveSplitscreen`: Match the same pattern

**C. Dynamic bot model selection in GUI** (`DrawMainTab`):
- **1 player (no splitscreen):** Show top "Model (Slot 0)" dropdown as-is. Splitscreen section: Add button only, NO per-player list.
- **2+ players:** Hide top "Model (Slot 0)" dropdown. Splitscreen section: show per-player dropdown for each `localPlayerCount` player, plus Add/Remove buttons.
- Add button disabled when `numSlots >= kMaxSlots`.
- Buttons grayed out if `gameEvent_` is set (in-game).

---

## Problem #2 — ViGEm Input Not Working

### Files: `ViGemController.cpp`, `GoySDKModule.cpp`

**A. Root cause — slot 0 always uses Internal:**
- Current `ApplySlotInput` sends ALL slots (including slot 0) through ViGEm when toggled. But the virtual controller for slot 0 isn't assigned to any player in RL — only the real KB/controller is.
- Fix: In `ApplySlotInput`, **slot 0 always uses Internal SDK** (`bOverrideInput`) regardless of `inputMethod_`. Only slots 1+ use ViGEm when `inputMethod_ == ViGem`.

**B. Fix `SendInput` mapping for default RL Xbox bindings:**

Current (broken) mapping:
| Output | Current Target | Problem |
|--------|---------------|---------|
| steer | Left Stick X | ✓ OK |
| pitch | Left Stick Y (negated) | ✓ OK |
| yaw | Right Stick X | ✗ Camera axis! |
| roll | Right Stick Y | ✗ Camera axis! |

Fixed mapping (matches default RL bindings):
| Output | Target | Notes |
|--------|--------|-------|
| throttle | RT (+) / LT (-) | Unchanged |
| steer/yaw | Left Stick X | Use `steer`; game maps to yaw in air automatically |
| pitch | Left Stick Y (negated) | Unchanged, correct direction |
| roll | Left Stick X + X button | When `handbrake` or `|roll| > 0.1`: hold X (air roll modifier), Left Stick X = `roll` |
| jump | A button | Unchanged |
| boost | B button | Unchanged |
| handbrake | X button | Unchanged; also serves as air roll modifier |

Key logic in `SendInput`:
```
bool wantAirRoll = handbrake || (std::abs(roll) > 0.1f);
float stickX = wantAirRoll ? roll : steer;
bool pressX = wantAirRoll || handbrake;
```

Remove Right Stick X/Y assignments entirely (they control camera only).

---

## Addition #1 — Visuals Tab

### Files: `Example.hpp`, `Example.cpp`, `GUI.cpp`

**A. Add toggle flags to `ExampleModule`:**
- `static bool showMyBoost` = true
- `static bool showEnemyBoost` = true
- `static bool drawBallCenter` = true
- `static bool drawHitbox` = false — placeholder, no rendering yet
- `static bool drawBallPrediction` = false — placeholder
- `static bool drawBoostTimers` = false — placeholder

**B. Tag car boost data with ownership:**
- Add `bool isLocalCar` and `bool isEnemy` to `CarBoostData` struct
- In `PlayerTickCalled`: compare `car == localPlayerController->Car` for isLocalCar, compare team index for isEnemy

**C. Filter rendering in `OnRender`:**
- Own car boost: skip if `!showMyBoost`
- Enemy boost: skip if `!showEnemyBoost`  
- Teammate boost: skip always (user didn't request it)
- Ball center dot: skip if `!drawBallCenter`

**D. GUI `DrawVisualsTab()`:**
- Toggle switches for Show My Boost, Show Enemy Boost, Draw Ball Center
- Placeholder items for Draw Hitbox, Draw Ball Prediction, Draw Boost Timers with "(coming soon)"

---

## Addition #2 — Automation Tab

### Files: `GoySDKModule.hpp`, `GoySDKModule.cpp`, `GUI.cpp`

**A. Add automation state to `GoySDKModule`:**
```cpp
static bool autoSkipReplay_;    // default false
static bool autoForfeit_;       // default false
static int  autoForfeitScoreDiff_;   // default 5
static int  autoForfeitTimeSec_;     // default 30
static bool autoRequeue_;       // default false — placeholder
static bool autoChat_;          // default false — placeholder
```
- Public static getters/setters + references for GUI sliders

**B. Auto Skip Replay:**
- In `PlayerTickCalled`, when `gameEvent_` exists: read `gameEvent_->IsInReplayPlayback()` (or check member variable at offset `0x0808` bit flags)
- If replay active AND `autoSkipReplay_`: set `bOverrideInput.bJump = 1` for one tick on slot 0's PC to trigger skip
- Add cooldown counter to avoid spamming

**C. Auto Forfeit:**
- In `PlayerTickCalled`: read `gameEvent_->SecondsRemaining` and compute team score difference from `gameEvent_->Teams` array
- If `SecondsRemaining < autoForfeitTimeSec_` AND opposing team leads by > `autoForfeitScoreDiff_`: call `localTeam->VoteToForfeit(localPRI)` once
- One-shot flag per match to avoid re-triggering

**D. Auto Requeue & Auto Chat — placeholders:**
- UI toggles present, logged as "Not yet implemented" in console if toggled on
- Auto Chat: user will implement later; shows "(placeholder)" in GUI

**E. GUI `DrawAutomationTab()`:**
- Section: Replay — toggle for Auto Skip Replay
- Section: Forfeit — toggle + sliders for score diff threshold and time threshold
- Section: Matchmaking — toggle for Auto Requeue with "(coming soon)"
- Section: Chat — toggle for Auto Chat "What a save!" with "(placeholder — not implemented)"

---

## GUI Tab Bar Update

### File: `GUI.cpp`

- Tab array: `{"Main", "Visuals", "Automation", "Settings", "Console"}` (5 tabs)
- Add `DrawVisualsTab()` and `DrawAutomationTab()` to switch statement
- Keep window at 760×460; will increase width to ~820 only if 5 tabs look cramped

---

## Implementation Order

1. **Problem #2** — ViGEm fix (ApplySlotInput slot 0 always Internal + SendInput remapping)
2. **Problem #1** — Splitscreen guard reversal + log messages
3. **Problem #1 cont.** — Dynamic model selection in GUI
4. **Addition #1** — Visuals tab (Example.hpp/cpp toggles + GUI tab)
5. **Addition #2** — Automation tab (GoySDKModule state + hooks + GUI tab)
6. **Tab bar** — Update to 5 tabs
7. **Build & verify** — `cmake --build ... --config Release`

---

## Files Modified (summary)

| File | Changes |
|------|---------|
| `GoySDKModule.hpp` | Add automation static vars + getters |
| `GoySDKModule.cpp` | Reverse splitscreen guards, fix logs, slot 0 always Internal in ApplySlotInput, add automation tick logic |
| `ViGemController.cpp` | Remap SendInput to default RL bindings |
| `GUI.cpp` | Dynamic model selection, Visuals tab, Automation tab, 5-tab bar |
| `Example.hpp` | Add visual toggle flags + isEnemy to CarBoostData |
| `Example.cpp` | Filter rendering by toggle flags + car ownership |
