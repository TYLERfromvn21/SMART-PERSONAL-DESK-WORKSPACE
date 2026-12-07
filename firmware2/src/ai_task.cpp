// Desk posture classification. yolo_uno_ei runs the exported Edge Impulse model.
#include "global.h"
#include "tasks.h"

#ifdef USE_EDGE_IMPULSE
  #include EI_HEADER
  #define WIN EI_CLASSIFIER_RAW_SAMPLE_COUNT
  static_assert(EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME == 2, "Expected dist and motion axes");
  static_assert(WIN == AI_WINDOW &&
                EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE == WIN * 2, "Expected 20 samples and 40 inputs");
  static_assert(EI_CLASSIFIER_INTERVAL_MS == SAMPLE_PERIOD_MS, "Expected a 200 ms sample interval");
  static_assert(EI_CLASSIFIER_LABEL_COUNT == 3, "Expected three posture classes");
  static float ei_buf[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
#else
  #define WIN AI_WINDOW
#endif

static float   win_d[WIN];
static uint8_t win_m[WIN];

struct Result { Posture p; float conf; };

#ifdef USE_EDGE_IMPULSE
static Result classify(const float* d, const uint8_t* m, uint32_t span_ms) {
  for (int i = 0; i < WIN; i++) {
    ei_buf[i * 2] = d[i];
    ei_buf[i * 2 + 1] = m[i];
  }
  signal_t signal{};
  const int signal_error = numpy::signal_from_buffer(ei_buf, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);
  if (signal_error != 0) {
    LOGF("[AI] Edge Impulse signal error=%d\n", signal_error);
    return { POSTURE_UNKNOWN, 0 };
  }

  ei_impulse_result_t r{};
  const uint32_t started_ms = millis();
  const EI_IMPULSE_ERROR error = run_classifier(&signal, &r, false);
  const uint32_t elapsed_ms = millis() - started_ms;
  if (error != EI_IMPULSE_OK) {
    LOGF("[AI] Edge Impulse error=%d\n", static_cast<int>(error));
    return { POSTURE_UNKNOWN, 0 };
  }

  Result best{ POSTURE_UNKNOWN, -1.0f };
  unsigned labels = 0;
  for (const auto& entry : r.classification) {
    Posture p = POSTURE_UNKNOWN;
    if (entry.label && !strcmp(entry.label, "good")) p = POSTURE_GOOD;
    else if (entry.label && !strcmp(entry.label, "too_close")) p = POSTURE_TOO_CLOSE;
    else if (entry.label && !strcmp(entry.label, "absent")) p = POSTURE_ABSENT;
    const unsigned bit = 1u << p;
    if (p == POSTURE_UNKNOWN || (labels & bit) ||
        !isfinite(entry.value) || entry.value < 0.0f || entry.value > 1.0f) {
      LOGF("[AI] Edge Impulse returned an invalid label or score\n");
      return { POSTURE_UNKNOWN, 0 };
    }
    labels |= bit;
    if (entry.value > best.conf) best = { p, entry.value };
  }
  LOGF("[AI] posture=%s, confidence=%.3f, inference_ms=%lu, ble_span_ms=%lu\n",
       posture_name(best.p), best.conf, static_cast<unsigned long>(elapsed_ms),
       static_cast<unsigned long>(span_ms));
  return best;
}
#else
static Result classify(const float* d, const uint8_t* m) {
  float mean = 0;
  for (int i = 0; i < WIN; i++) mean += d[i];
  mean /= WIN;
  if (mean >= ABSENT_CM)   return { POSTURE_ABSENT, 0.9f };
  if (mean < TOO_CLOSE_CM) return { POSTURE_TOO_CLOSE, 0.9f };
  return { POSTURE_GOOD, 0.9f };
}
#endif

void ai_task(void* pv) {
  int head = 0, count = 0, since = 0;
  Posture pending = POSTURE_UNKNOWN;
  int pendingCnt = 0;
  AiSample s;
  static float   od[WIN];
  static uint8_t om[WIN];

#ifdef USE_EDGE_IMPULSE
  if (strcmp(EI_CLASSIFIER_FUSION_AXES_STRING, "dist + motion") != 0) {
    LOGF("[AI] Edge Impulse requires model axes dist + motion\n");
    vTaskDelete(nullptr);
    return;
  }
  LOGF("[AI] Edge Impulse mode: 20 samples, 200 ms interval, 5-sample stride\n");
  static uint32_t received_ms[WIN];
  AiSample previous{};
#else
  LOGF("[AI] Rule-based development mode\n");
#endif

  for (;;) {
    if (xQueueReceive(g_sample_queue, &s, portMAX_DELAY) != pdTRUE) continue;
#ifdef USE_EDGE_IMPULSE
    const uint32_t interval_ms = s.received_ms - previous.received_ms;
    if (count && (s.seq != previous.seq + 1u ||
                  interval_ms < SAMPLE_PERIOD_MS / 2 || interval_ms > SAMPLE_PERIOD_MS * 3 / 2)) {
      if (count == WIN) LOGF("[AI] BLE sample gap (interval_ms=%lu); restarting window\n",
                            static_cast<unsigned long>(interval_ms));
      head = count = since = pendingCnt = 0;
      pending = POSTURE_UNKNOWN;
    }
    previous = s;
    received_ms[head] = s.received_ms;
#endif
    win_d[head] = s.dist;
    win_m[head] = s.motion;
    head = (head + 1) % WIN;
    if (count < WIN) count++;
    since++;
    if (count < WIN || since < AI_STRIDE) continue;
    since = 0;

    for (int i = 0; i < WIN; i++) {            // Oldest to newest.
      int idx = (head + i) % WIN;
      od[i] = win_d[idx];
      om[i] = win_m[idx];
    }
#ifdef USE_EDGE_IMPULSE
    Result r = classify(od, om, s.received_ms - received_ms[head]);
    if (r.p == POSTURE_UNKNOWN) {
      pending = POSTURE_UNKNOWN;
      pendingCnt = 0;
      continue;
    }
#else
    Result r = classify(od, om);
#endif

    // Require two matching results before changing an established posture.
    if (r.p != pending) { pending = r.p; pendingCnt = 1; }
    else if (pendingCnt < 2) pendingCnt++;
    STATE_LOCK();
    if (pendingCnt >= 2 || g_state.posture == POSTURE_UNKNOWN) {
      g_state.posture = r.p;
      g_state.posture_conf = r.conf;
      g_state.present = (r.p == POSTURE_GOOD || r.p == POSTURE_TOO_CLOSE);
    }
    STATE_UNLOCK();
  }
}
