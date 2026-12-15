#include <math.h>
#include <stdio.h>
#include "global.h"
#include "node_payload.h"
#include "relays.h"

static void fmt_number_or_null(char* out, size_t size, float value, bool valid) {
  if (valid && !isnan(value)) snprintf(out, size, "%.1f", value);
  else snprintf(out, size, "null");
}

size_t node_payload_build(char* out, size_t size, uint32_t seq, bool newline, const char* sample_id) {
  const DeskState s = state_snapshot();
  char distance[16], temperature[16], humidity[16];
  fmt_number_or_null(distance, sizeof(distance), s.distance, s.distance >= 0);
  fmt_number_or_null(temperature, sizeof(temperature), s.temperature, true);
  fmt_number_or_null(humidity, sizeof(humidity), s.humidity, true);

  const int n = snprintf(out, size,
      "{\"seq\":%lu,\"distance_cm\":%s,\"motion\":%u,\"temperature_c\":%s,"
      "\"humidity_pct\":%s,\"light_pct\":%d,\"relays\":%u%s%s%s}%s",
      static_cast<unsigned long>(seq), distance, s.motion ? 1u : 0u, temperature,
      humidity, s.light, static_cast<unsigned>(relays_get()),
      sample_id ? ",\"sample_id\":\"" : "", sample_id ? sample_id : "",
      sample_id ? "\"" : "", newline ? "\n" : "");
  if (n <= 0 || static_cast<size_t>(n) >= size) return 0;
  return static_cast<size_t>(n);
}
