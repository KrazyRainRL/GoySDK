cmake_minimum_required(VERSION 3.18)
project(GoySDK LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(CTest)



# =============================================================================
# Dependencies
# =============================================================================

# LibTorch (CPU only for inference — no CUDA needed)
# Set CMAKE_PREFIX_PATH to your libtorch directory, e.g.:
#   cmake -DCMAKE_PREFIX_PATH=C:/libtorch-cpu ..
find_package(Torch REQUIRED)

# ViGEmClient — build as static subproject (no runtime DLL needed)
if(NOT DEFINED VIGEM_DIR)
    set(VIGEM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/ViGEmClient")
endif()
add_subdirectory(${VIGEM_DIR} ${CMAKE_BINARY_DIR}/ViGEmClient)

# =============================================================================
# RLInference (static library from repos)
# =============================================================================
set(RLINFERENCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../repos/RLInference")
add_subdirectory(${RLINFERENCE_DIR} ${CMAKE_BINARY_DIR}/RLInference)

# =============================================================================
# GoySDKCore DLL — TNTsTemplate base + GoySDKCore module
# =============================================================================

file(GLOB_RECURSE TNTS_SOURCES
    "Components/*.cpp"
    "Modules/*.cpp"
    "Extensions/*.cpp"
    "ImGui/*.cpp"
    "RLSDK/*.cpp"
    "Example.cpp"
    "pch.cpp"
)

file(GLOB_RECURSE GOYSDK_SOURCES
    "GoySDK/*.cpp"
)

add_library(GoySDKCore SHARED
    dllmain.cpp
    resources.rc
    ${TNTS_SOURCES}
    ${GOYSDK_SOURCES}
)

# Precompiled header
target_precompile_headers(GoySDKCore PRIVATE pch.hpp)

# Include paths
target_include_directories(GoySDKCore PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/RLSDK
    ${RLINFERENCE_DIR}/include
    ${VIGEM_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/Detours
    ${CMAKE_CURRENT_SOURCE_DIR}/ImGui/Kiero/minhook
)

# Link libraries
target_link_libraries(GoySDKCore PRIVATE
    RLInference
    ${TORCH_LIBRARIES}
    ViGEmClient
)

# Detours library
target_link_directories(GoySDKCore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Detours)
target_link_libraries(GoySDKCore PRIVATE detours.lib)

# MinHook (only debug lib available)
target_link_directories(GoySDKCore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ImGui/Kiero/minhook)
target_link_libraries(GoySDKCore PRIVATE minhook.x64d.lib)

# Windows libs
target_link_libraries(GoySDKCore PRIVATE psapi.lib setupapi.lib)


# MSVC settings
if(MSVC)
    target_compile_definitions(GoySDKCore PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(GoySDKCore PRIVATE /wd4267 /wd4244 /wd4005)
    # Structured exception handling for SafeRead/SafeWrite
    target_compile_options(GoySDKCore PRIVATE /EHa)
endif()





# Copy torch DLLs to output
if(MSVC)
    file(GLOB TORCH_DLLS "${TORCH_INSTALL_PREFIX}/lib/*.dll")
    foreach(dll ${TORCH_DLLS})
        add_custom_command(TARGET GoySDKCore POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${dll} $<TARGET_FILE_DIR:GoySDKCore>)
    endforeach()
endif()





if(BUILD_TESTING)
    add_executable(GoySDKModelProfilesTests
        tests/ModelProfilesTests.cpp
        GoySDK/LiveObsBuilder.cpp
    )
    target_include_directories(GoySDKModelProfilesTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/RLSDK
        ${CMAKE_CURRENT_SOURCE_DIR}/Detours
        ${CMAKE_CURRENT_SOURCE_DIR}/ImGui/Kiero/minhook
    )
    add_test(NAME GoySDKModelProfilesTests COMMAND GoySDKModelProfilesTests)

    add_executable(GoySDKSemanticsTests
        tests/StateSemanticsTests.cpp
    )
    target_include_directories(GoySDKSemanticsTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    add_test(NAME GoySDKSemanticsTests COMMAND GoySDKSemanticsTests)

    add_executable(GoySDKInferenceDebugTests
        tests/InferenceDebugTests.cpp
    )
    target_include_directories(GoySDKInferenceDebugTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${RLINFERENCE_DIR}/include
    )
    target_link_libraries(GoySDKInferenceDebugTests PRIVATE
        RLInference
        ${TORCH_LIBRARIES}
    )
    add_test(NAME GoySDKInferenceDebugTests COMMAND GoySDKInferenceDebugTests)

    add_executable(GoySDKActionMaskingTests
        tests/ActionMaskingTests.cpp
    )
    target_include_directories(GoySDKActionMaskingTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${RLINFERENCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/RLSDK
        ${CMAKE_CURRENT_SOURCE_DIR}/Detours
        ${CMAKE_CURRENT_SOURCE_DIR}/ImGui/Kiero/minhook
    )
    add_test(NAME GoySDKActionMaskingTests COMMAND GoySDKActionMaskingTests)
endif()


# =============================================================================
# GoySDK.dll - Tiny loader that sets DLL search path, then loads GoySDKCore.dll.
# =============================================================================
add_library(GoySDK SHARED GoySDKLoader.cpp)
target_link_libraries(GoySDK PRIVATE kernel32.lib)
if(MSVC)
    target_compile_options(GoySDK PRIVATE /wd4267 /wd4244)
endif()

# Ensure loader DLL is built into the same directory as GoySDKCore
set_target_properties(GoySDK PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY $<TARGET_FILE_DIR:GoySDKCore>
    LIBRARY_OUTPUT_DIRECTORY $<TARGET_FILE_DIR:GoySDKCore>
)
