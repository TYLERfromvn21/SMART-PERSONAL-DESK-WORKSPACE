// Virtual relays: no relay board is available, so each channel drives an LED / the fan pin / the RGB LED, or nothing.
#include <Arduino.h>
#include <atomic>
#include <ctype.h>
#include <string.h>
#include <Adafruit_NeoPixel.h>
#include "global.h"
#include "node_config.h"
#include "relays.h"

static std::atomic<uint8_t>  relay_bits(0);
static std::atomic<uint32_t> relay_change_count(0);
static const int relay_pins[RELAY_COUNT] = { RELAY1_PIN, RELAY2_PIN, RELAY3_PIN, RELAY4_PIN };
static constexpr uint8_t ALL_RELAYS_MASK = (1u << RELAY_COUNT) - 1;

uint8_t relays_get() { return relay_bits.load(); }
uint32_t relays_version() { return relay_change_count.load(); }

static void store_bits(uint8_t (*next)(uint8_t, uint8_t), uint8_t arg) {
  uint8_t old_bits = relay_bits.load();
  uint8_t new_bits;
  do {
    new_bits = next(old_bits, arg);
    if (new_bits == old_bits) return;
  } while (!relay_bits.compare_exchange_weak(old_bits, new_bits));
  relay_change_count.fetch_add(1);
}

static uint8_t bits_set(uint8_t bits, uint8_t mask) { return bits | mask; }
static uint8_t bits_clear(uint8_t bits, uint8_t mask) { return bits & ~mask; }

void relays_set(int channel, bool on) {
  if (channel < 1 || channel > RELAY_COUNT) return;
  store_bits(on ? bits_set : bits_clear, static_cast<uint8_t>(1u << (channel - 1)));
}

void relays_set_all(bool on) {
  store_bits(on ? bits_set : bits_clear, ALL_RELAYS_MASK);
}

bool relays_apply_command(const char* data, size_t length, const char* source) {
  char cmd[16];
  size_t n = 0;
  for (size_t i = 0; i < length; i++) {
    const char c = data[i];
    if (c == '\0') break;
    if (isspace(static_cast<unsigned char>(c))) continue;
    if (n >= sizeof(cmd) - 1) {
      LOGF("[RELAY] %s: command too long, ignored\n", source);
      return false;
    }
    cmd[n++] = static_cast<char>(toupper(static_cast<unsigned char>(c)));
  }
  cmd[n] = '\0';

  const char* eq = strchr(cmd, '=');
  if (!eq || (eq[1] != '0' && eq[1] != '1') || eq[2] != '\0') {
    LOGF("[RELAY] %s: invalid command '%s'\n", source, cmd);
    return false;
  }
  const bool on = eq[1] == '1';
  const size_t key_length = static_cast<size_t>(eq - cmd);

  if (key_length == 3 && strncmp(cmd, "ALL", 3) == 0) {
    relays_set_all(on);
  } else if (key_length == 2 && cmd[0] == 'R' && cmd[1] >= '1' && cmd[1] < '1' + RELAY_COUNT) {
    relays_set(cmd[1] - '0', on);
  } else {
    LOGF("[RELAY] %s: unknown target '%s'\n", source, cmd);
    return false;
  }
  LOGF("[RELAY] %s: %s -> relays=0x%X\n", source, cmd, relays_get());
  return true;
}

void relays_task(void* pv) {
  (void)pv;
  for (int i = 0; i < RELAY_COUNT; i++) {
    if (relay_pins[i] < 0) continue;
    pinMode(relay_pins[i], OUTPUT);
    digitalWrite(relay_pins[i], RELAY_ACTIVE_HIGH ? LOW : HIGH);
  }

#if RELAY_NEOPIXEL_CH > 0
  Adafruit_NeoPixel strip(NEO_COUNT, NEO_PIN, NEO_GRB + NEO_KHZ800);
  strip.begin();
  strip.setBrightness(60);
  strip.clear();
  strip.show();
#endif

  int applied = -1;
  for (;;) {
    const uint8_t bits = relays_get();
    if (bits != applied) {
      applied = bits;
      for (int i = 0; i < RELAY_COUNT; i++) {
        if (relay_pins[i] < 0) continue;
        const bool on = bits & (1u << i);
        digitalWrite(relay_pins[i], on == RELAY_ACTIVE_HIGH ? HIGH : LOW);
      }
#if RELAY_NEOPIXEL_CH > 0
      const uint32_t color = (bits & (1u << (RELAY_NEOPIXEL_CH - 1))) ? RELAY_NEOPIXEL_COLOR : 0;
      for (int i = 0; i < NEO_COUNT; i++) strip.setPixelColor(i, color);
      strip.show();
#endif
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
