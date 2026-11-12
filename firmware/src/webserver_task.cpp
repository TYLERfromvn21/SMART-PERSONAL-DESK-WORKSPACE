// Web server tren thiet bi (T07): hien thi + dieu khien cuc bo, khong can Internet
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "global.h"
#include "control.h"
#include "web_page.h"
#include "tasks.h"

static WebServer server(80);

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
    JsonDocument d; state_to_json(state_snapshot(), d);
    d["ip"] = WiFi.localIP().toString(); d["fw"] = FW_VERSION;
    send_json(d);
  });
  server.on("/api/fan", HTTP_GET, []() { ctrl_set_fan(server.arg("on") == "1"); ok(); });
  server.on("/api/fan_auto", HTTP_GET, []() { ctrl_set_fan_auto(server.arg("on") == "1"); ok(); });
  server.on("/api/rgb", HTTP_GET, []() {
    String c = server.arg("color");
    if (c == "auto") ctrl_set_rgb_auto(); else ctrl_set_rgb(strtoul(c.c_str(), nullptr, 16));
    ok();
  });
  server.on("/api/reset", HTTP_GET, []() { ctrl_reset_pomodoro(); ok(); });
  server.on("/api/pomodoro", HTTP_GET, []() { ctrl_set_pomodoro_min(server.arg("min").toInt()); ok(); });
  server.on("/api/msg", HTTP_GET, []() { ctrl_show_message(server.arg("text").c_str(), 10); ok(); });
  server.begin();
  LOGF("[WEB] http://%s.local  (%s)\n", MDNS_NAME, WiFi.localIP().toString().c_str());

  for (;;) {
    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
