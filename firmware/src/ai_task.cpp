// Phan loai tu the ngoi: good / too_close / absent
//  - Mac dinh: rule-based (chay duoc ngay, dung de test)
//  - Khi build env yolo_uno_ei (-D USE_EDGE_IMPULSE): dung model TinyML export tu Edge Impulse (T04)
#include "global.h"
#include "tasks.h"

#ifdef USE_EDGE_IMPULSE
  #include EI_HEADER
  #define WIN EI_CLASSIFIER_RAW_SAMPLE_COUNT
  static float ei_buf[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
#else
  #define WIN AI_WINDOW
#endif

static float   win_d[WIN];
static uint8_t win_m[WIN];

struct Result { Posture p; float conf; };

#ifdef USE_EDGE_IMPULSE
static Result classify(const float* d, const uint8_t* m) {
  const int axes = EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME;   // 1 = chi khoang cach, 2 = khoang cach + PIR
  for (int i = 0; i < WIN; i++) {
    ei_buf[i * axes] = d[i];
    if (axes > 1) ei_buf[i * axes + 1] = m[i];
  }
  signal_t signal;
  numpy::signal_from_buffer(ei_buf, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);
  ei_impulse_result_t r;
  if (run_classifier(&signal, &r, false) != EI_IMPULSE_OK) return { POSTURE_UNKNOWN, 0 };
  size_t best = 0;
  for (size_t i = 1; i < EI_CLASSIFIER_LABEL_COUNT; i++)
    if (r.classification[i].value > r.classification[best].value) best = i;
  const char* lb = r.classification[best].label;   // dat ten label: good / too_close / absent
  Posture p = POSTURE_UNKNOWN;
  if (!strcmp(lb, "good")) p = POSTURE_GOOD;
  else if (!strcmp(lb, "too_close")) p = POSTURE_TOO_CLOSE;
  else if (!strcmp(lb, "absent")) p = POSTURE_ABSENT;
  return { p, r.classification[best].value };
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

  for (;;) {
    if (xQueueReceive(g_sample_queue, &s, portMAX_DELAY) != pdTRUE) continue;
    win_d[head] = s.dist;
    win_m[head] = s.motion;
    head = (head + 1) % WIN;
    if (count < WIN) count++;
    since++;
    if (count < WIN || since < AI_STRIDE) continue;
    since = 0;

    for (int i = 0; i < WIN; i++) {            // sap xep tu cu -> moi
      int idx = (head + i) % WIN;
      od[i] = win_d[idx];
      om[i] = win_m[idx];
    }
    Result r = classify(od, om);

    // Chong nhay: can 2 ket qua lien tiep giong nhau moi doi trang thai
    if (r.p == pending) pendingCnt++; else { pending = r.p; pendingCnt = 1; }
    if (pendingCnt >= 2 || g_state.posture == POSTURE_UNKNOWN) {
      STATE_LOCK();
      g_state.posture = r.p;
      g_state.posture_conf = r.conf;
      g_state.present = (r.p == POSTURE_GOOD || r.p == POSTURE_TOO_CLOSE);
      STATE_UNLOCK();
    }
  }
}
