# GoySDK

GoySDK is an advanced SDK and internal injection framework designed to test and bridge reinforcement learning models (such as those trained via RLGym) into local application environments. It demonstrates custom memory-loading techniques, input interception (via SDK overriding or ViGEm bus simulation), and multi-agent processing for complex inference scenarios using LibTorch.

## Disclaimer & Educational Purpose

> **WARNING:** This project is provided **STRICTLY for educational and learning purposes only**.
> I do not condone, endorse, or support hacking, cheating, or any form of abuse in organized online games. 
> This SDK is intended for studying software engineering, artificial intelligence inference pipelines, and memory optimization. 
> **Do not use this to harm others' experiences in multiplayer games.**

## Features
- **Zero-Dependency Single-Payload Injection:** Uses a dynamic loader pattern to circumvent Windows limitations around delay-loading data-heavy exported DLLs (like PyTorch’s `c10.dll`).
- **Memory Model Loading:** Bypasses the filesystem entirely by compiling `.lt` binary model weights directly into the DLL as raw Windows RC resources. Models are loaded directly via `std::istringstream` wrapping the raw memory buffer.
- **Multithreaded Inference:** Splits inference tasks across threads for each independent simulated agent.
- **Dual Input Methods:** Supports standard Internal SDK input overriding or fully robust external controller emulation via the ViGEmBus client.
- **Model Agnostic:** Fully supports standard RLGym PPO models as well as advanced Multi-head Continuous models.

## Usage

### 1. Requirements
* MSVC / Visual Studio Build Tools
* CMake
* LibTorch (CPU version)
* ViGEmClient SDK (included in `deps/`)

### 2. Adding Models
**Note:** AI models (`*.lt`) are **NOT** included in this repository. 
To build the SDK, you must provide your own TorchScript `.lt` model files. 

1. Create a `models/` directory in the project structure.
2. Edit `internal_bot/resources.rc` to point to your `.lt` files:
   ```rc
   // example:
   IDR_YOURMODEL_HEAD RCDATA "models/YourModel/SHARED_HEAD.lt"
   ```
3. Update `GoySDK/Config.hpp` to map your model metadata.

### 3. Build
Simply run the included build script:
```bat
BUILD.bat
```
This automatically configures CMake, links PyTorch, compiles the RC resources, and compiles the core engine and loaders into `build/GoySDK.dll`.
