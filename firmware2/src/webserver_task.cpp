// On-device web server (T07) for monitoring and control over the local network.
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "global.h"
#include "control.h"
#include "web_page.h"
#include "tasks.h"

static WebServer server(80);

static void bad(const char* why) {
  JsonDocument d; d["ok"] = false; d["error"] = why;
  String out; serializeJson(d, out);
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(400, "application/json", out);
}

static void send_json(JsonDocument& d) {
  String out; serializeJson(d, out);
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", out);
}

static void ok() { JsonDocument d; d["ok"] = true; send_json(d); }

void webserver_task(void* pv) {
  while (WiFi.status() != WL_CONNECTED) vTaskDelay(pdMS_TO_TICKS(500));
  if (MDNS.begin(MDNS_NAME)) MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", INDEX_HTML); });
  server.on("/api/state", HTTP_GET, []() {
    const DeskState state = state_snapshot();
    JsonDocument d; state_to_json(state, d);
    if (state.sample_id[0]) d["sample_id"] = state.sample_id;
    d["ip"] = WiFi.localIP().toString(); d["fw"] = FW_VERSION;
    send_json(d);
  });
  server.on("/api/fan", HTTP_GET, []() {
    if (!server.hasArg("on")) return bad("on required");
    ctrl_set_fan(server.arg("on") == "1"); ok();
  });
  server.on("/api/fan_auto", HTTP_GET, []() {
    if (!server.hasArg("on")) return bad("on required");
    ctrl_set_fan_auto(server.arg("on") == "1"); ok();
  });
  server.on("/api/rgb", HTTP_GET, []() {
    String c = server.arg("color");
    if (c == "auto") { ctrl_set_rgb_auto(); return ok(); }
    if (c.startsWith("#")) c.remove(0, 1);
    char* end = nullptr;
    unsigned long v = strtoul(c.c_str(), &end, 16);
    if (c.isEmpty() || *end || v > 0xFFFFFF) return bad("color must be auto or hex RRGGBB");
    ctrl_set_rgb((uint32_t)v); ok();
  });
  server.on("/api/pomodoro", HTTP_GET, []() {
    if (!server.hasArg("min")) return bad("min required");
    ctrl_set_pomodoro_min(server.arg("min").toInt()); ok();
  });
  server.on("/api/msg", HTTP_GET, []() {
    if (!server.hasArg("text")) return bad("text required");
    ctrl_show_message(server.arg("text").c_str(), 10); ok();
  });
  server.on("/api/reset", HTTP_GET, []() { ctrl_reset_pomodoro(); ok(); });
  server.on("/api/relay", HTTP_GET, []() {   // Sensor Node virtual relays over BLE: /api/relay?ch=1&on=1 (ch=all)
    if (!server.hasArg("ch") || !server.hasArg("on")) return bad("ch and on required");
    const bool on = server.arg("on") == "1";
    const bool sent = server.arg("ch") == "all" ? ctrl_set_all_remote_relays(on)
                                                : ctrl_set_remote_relay(server.arg("ch").toInt(), on);
    if (!sent) return bad("BLE link down or bad channel");
    ok();
  });
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  server.begin();
  LOGF("[WEB] http://%s.local  (%s)\n", MDNS_NAME, WiFi.localIP().toString().c_str());

  for (;;) {
    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
