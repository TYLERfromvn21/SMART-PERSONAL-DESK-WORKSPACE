#pragma once

#include <stddef.h>
#include <stdint.h>

namespace posture_model {

constexpr size_t kWindowSamples = 20;
enum class Label : uint8_t { Good, TooClose, Absent };

struct Prediction {
  Label label;
  float confidence;
};

Prediction predict(const float (&distances)[kWindowSamples], const uint8_t (&motions)[kWindowSamples]);
const char* training_source();

}
