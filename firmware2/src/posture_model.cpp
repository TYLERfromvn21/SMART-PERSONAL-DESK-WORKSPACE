#include "posture_model.h"
#include "posture_model_weights.h"

#include <algorithm>
#include <cmath>

namespace posture_model {

using posture_model_weights::kDistanceScale;
using posture_model_weights::kWeights;

static_assert(kWindowSamples == posture_model_weights::kWindowSamples, "Model window size mismatch");

Prediction predict(const float (&distances)[kWindowSamples], const uint8_t (&motions)[kWindowSamples]) {
  float sorted[kWindowSamples];
  std::copy_n(distances, kWindowSamples, sorted);
  std::sort(sorted, sorted + kWindowSamples);
  const float median = (sorted[kWindowSamples / 2 - 1] + sorted[kWindowSamples / 2]) / 2.0f;
  const float distance = 2.0f * std::min(median, kDistanceScale) / kDistanceScale - 1.0f;
  unsigned motion_count = 0;
  for (uint8_t motion : motions) motion_count += motion;
  const float motion = static_cast<float>(motion_count) / kWindowSamples - 0.5f;

  constexpr Label labels[] = {Label::Good, Label::TooClose, Label::Absent};
  constexpr size_t class_count = sizeof(labels) / sizeof(labels[0]);
  static_assert(class_count == sizeof(kWeights) / sizeof(kWeights[0]), "Model label count mismatch");
  float logits[class_count];
  for (size_t i = 0; i < class_count; i++) {
    logits[i] = kWeights[i][0] * distance + kWeights[i][1] * motion + kWeights[i][2];
  }
  const float* peak = std::max_element(logits, logits + class_count);
  float total = 0.0f;
  for (float logit : logits) total += std::exp(logit - *peak);
  return {labels[peak - logits], 1.0f / total};
}

const char* training_source() {
  return posture_model_weights::kSource;
}

}
