# RLInference
made with love by Snayck, @tvyt on discord.

`RLInference` is a standalone static library for single-agent Rocket League bot inference.

It does not build observations for you. Instead, each `Bot` instance owns an `ObservationBuffer`, validates the expected observation count, converts values into LibTorch tensors, runs model inference, decodes the result into controller-style output, and sends that output through a callback.

All inference runs on CPU. `RLInference` does not require or use GPU inference.

## Supported bot types

- `RLGymPPO` for Nexto-style TorchScript actor models.
- `GigaLearn` for shared-head plus policy checkpoints loaded from two files.

## Requirements

- C++17
- LibTorch
- CMake 3.18+

## Build

```bash
cmake -S RLInference -B build/RLInference -DCMAKE_PREFIX_PATH="C:/Libraries/libtorch"
cmake --build build/RLInference --config Release
```

## Basic usage

```cpp
#include <RLInference/RLInference.hpp>

RLInference::BotConfig config(
    RLInference::BotType::GigaLearn,
    "SHARED_HEAD.lt",
    "POLICY.lt",
    {1024, 1024, 1024},
    8,
    true,
    109);

RLInference::Bot bot(config, [](const RLInference::ActionOutput& action) {
    // Forward action to your own controller handler.
});

bot.push_obs(0.1f);
bot.push_obs(1.0f, 2.0f, 3.0f);

const bool ok = bot.forward();
```

## Notes

- `expected_obs_count` must exactly match the number of values pushed before `forward()`.
- If `auto_tick_skip` is enabled, `Bot` only performs inference every `tick_skip` calls to `forward()`.
- `GigaLearn` uses `model_path` and `secondary_model_path`.
- `RLGymPPO` uses only `model_path`.
- `RLGymPPO` is not directly for the legacy PPO models but rather structured for use with Nexto.

This project was made with the assistance of ChatGPT 5.4.