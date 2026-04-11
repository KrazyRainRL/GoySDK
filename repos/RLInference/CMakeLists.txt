cmake_minimum_required(VERSION 3.18)
project(RLInference LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT TARGET torch)
    find_package(Torch REQUIRED)
endif()

add_library(RLInference STATIC
    src/Bot.cpp
    src/ObservationBuffer.cpp
    src/inference/InferenceEngine.cpp
    src/inference/RLGymPPOEngine.cpp
    src/inference/GigaLearnEngine.cpp
    src/internal/Common.cpp
)

target_include_directories(RLInference
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(RLInference
    PUBLIC
        ${TORCH_LIBRARIES}
)

target_compile_features(RLInference PUBLIC cxx_std_17)
target_compile_options(RLInference PRIVATE ${TORCH_CXX_FLAGS})
set_target_properties(RLInference PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_definitions(RLInference PUBLIC NOMINMAX)
    target_compile_options(RLInference PRIVATE /wd4267)
endif()

install(TARGETS RLInference DESTINATION lib)
install(DIRECTORY include/ DESTINATION include/RLInference)
