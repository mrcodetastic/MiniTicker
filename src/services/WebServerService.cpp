#include "WebServerService.hpp"

#include <ArduinoJson.h>
#include <LittleFS.h>

#include "util/Log.hpp"

namespace {

const char kMimeJson[] PROGMEM = "application/json";
const char kMimeText[] PROGMEM = "text/plain";
const char kRespOkTrue[] PROGMEM = "{\"ok\":true}";
const char kRespOkFalse[] PROGMEM = "{\"ok\":false}";

}  // namespace

WebServerService::WebServerService()
    : server_(80),
      ctx_(nullptr) {}

void WebServerService::begin(AppContext& ctx) {
  ctx_ = &ctx;

  server_.collectHeaders("Content-Length");

  registerRoutes();
  server_.begin();
}

void WebServerService::loop() {
  server_.handleClient();
}

void WebServerService::registerRoutes() {
  // Register API routes before serveStatic("/") so /api/* always matches first.
  server_.on(F("/api/status"), HTTP_GET, [this]() { handleStatus(); });
  server_.on(F("/api/config"), HTTP_GET, [this]() { handleGetConfig(); });
  server_.on(F("/api/config"), HTTP_POST, [this]() { handlePostConfig(); });
  server_.on(F("/api/wifi/scan"), HTTP_GET, [this]() { handleWifiScan(); });
  server_.on(F("/api/wifi/save"), HTTP_POST, [this]() { handleWifiSave(); });
  server_.on(F("/api/pomodoro"), HTTP_POST, [this]() { handlePomodoro(); });
  server_.on(F("/api/refresh"), HTTP_POST, [this]() { handleRefresh(); });
  server_.on(F("/api/reboot"), HTTP_POST, [this]() { handleReboot(); });
  server_.on(F("/api/factory-reset"), HTTP_POST, [this]() { handleFactoryReset(); });

  server_.on(
      F("/api/ota/upload"), HTTP_POST,
      [this]() { ctx_->ota.handleUploadComplete(server_); },
      [this]() { ctx_->ota.handleUploadChunk(server_); });

  // Built-in static handler adds Cache-Control and transparently serves .gz assets.
  server_.serveStatic("/", LittleFS, "/www/", "max-age=86400");

  server_.onNotFound([this]() { handleNotFound(); });
}

void WebServerService::handleStatus() {
  StaticJsonDocument<768> doc;
  char ipBuf[16];
  ctx_->network.formatIp(ipBuf, sizeof(ipBuf));

  doc[F("fwVersion")] = F(MINITICKER_FW_VERSION);
  doc[F("apMode")] = ctx_->network.isApMode();
  doc[F("connected")] = ctx_->network.isConnected();
  doc[F("ip")] = static_cast<const char*>(ipBuf);
  doc[F("rssi")] = ctx_->network.rssi();
  doc[F("freeHeap")] = ESP.getFreeHeap();
  doc[F("uptimeSec")] = millis() / 1000UL;
  doc[F("currentText")] = ctx_->display.currentText();
  doc[F("ldr")] = ctx_->brightness.ldrAverage();
  doc[F("brightness")] = ctx_->brightness.targetBrightness();
  doc[F("quietHours")] = ctx_->brightness.isQuietHours();
  doc[F("darkOff")] = ctx_->brightness.isDarkOff();

  JsonObject pomo = doc.createNestedObject(F("pomodoro"));
  ctx_->pomodoro.toJson(pomo);

  JsonObject otaObj = doc.createNestedObject(F("ota"));
  ctx_->ota.toJson(otaObj);

  JsonObject dataObj = doc.createNestedObject(F("data"));
  ctx_->data.toJson(dataObj);

  char out[512];
  size_t len = serializeJson(doc, out, sizeof(out));
  server_.send_P(200, kMimeJson, out, len);
}

void WebServerService::handleGetConfig() {
  DynamicJsonDocument doc(2560);
  JsonObject root = doc.to<JsonObject>();
  ctx_->config.toJson(root);

  char ssidBuf[33];
  if (ctx_->network.getSavedSsid(ssidBuf, sizeof(ssidBuf))) {
    root[F("wifi")][F("ssid")] = static_cast<const char*>(ssidBuf);
  } else {
    root[F("wifi")][F("ssid")] = "";
  }

  String out;
  out.reserve(1024);
  serializeJson(doc, out);
  server_.send(200, FPSTR(kMimeJson), out);
}

void WebServerService::handlePostConfig() {
  if (!server_.hasArg(F("plain"))) {
    server_.send_P(400, kMimeJson, PSTR("{\"ok\":false,\"error\":\"missing body\"}"));
    return;
  }
  DynamicJsonDocument doc(2560);
  DeserializationError err = deserializeJson(doc, server_.arg(F("plain")));
  if (err) {
    server_.send_P(400, kMimeJson, PSTR("{\"ok\":false,\"error\":\"invalid json\"}"));
    return;
  }

  ctx_->config.fromJson(doc.as<JsonObjectConst>());
  bool saved = ctx_->config.save();
  ctx_->notifyConfigChanged();

  server_.send_P(200, kMimeJson, saved ? kRespOkTrue : kRespOkFalse);
}

void WebServerService::handleWifiScan() {
  DynamicJsonDocument doc(1536);
  JsonArray arr = doc.to<JsonArray>();
  WifiScanState state = ctx_->network.pollScanNetworksJson(arr);
  if (state == WifiScanState::Scanning) {
    server_.send_P(202, kMimeJson, PSTR("{\"scanning\":true}"));
    return;
  }
  if (state == WifiScanState::Failed) {
    server_.send_P(500, kMimeJson, PSTR("{\"ok\":false,\"error\":\"scan failed\"}"));
    return;
  }

  String out;
  out.reserve(768);
  serializeJson(doc, out);
  server_.send(200, FPSTR(kMimeJson), out);
}

void WebServerService::handleWifiSave() {
  if (!server_.hasArg(F("plain"))) {
    server_.send_P(400, kMimeJson, kRespOkFalse);
    return;
  }
  StaticJsonDocument<384> doc;
  if (deserializeJson(doc, server_.arg(F("plain")))) {
    server_.send_P(400, kMimeJson, kRespOkFalse);
    return;
  }

  const char* ssid = doc[F("ssid")] | "";
  const char* password = doc[F("password")] | "";
  if (*ssid == '\0') {
    server_.send_P(400, kMimeJson, PSTR("{\"ok\":false,\"error\":\"ssid required\"}"));
    return;
  }

  LOGF("[web] saving Wi-Fi ssid='%s' to flash\n", ssid);
  if (!ctx_->network.saveCredentials(ssid, password)) {
    server_.send_P(500, kMimeJson, PSTR("{\"ok\":false,\"error\":\"save failed\"}"));
    return;
  }

  server_.send_P(200, kMimeJson, PSTR("{\"ok\":true,\"rebooting\":true}"));
  delay(400);
  ESP.restart();
}

void WebServerService::handlePomodoro() {
  StaticJsonDocument<256> doc;
  if (server_.hasArg(F("plain"))) {
    deserializeJson(doc, server_.arg(F("plain")));
  }
  const char* action = doc[F("action")] | "start";
  uint16_t workMin = doc[F("workMin")] | 25;
  uint16_t breakMin = doc[F("breakMin")] | 5;

  if (strcmp_P(action, PSTR("start")) == 0) {
    ctx_->pomodoro.start(workMin, breakMin);
  } else if (strcmp_P(action, PSTR("pause")) == 0) {
    ctx_->pomodoro.pause();
  } else if (strcmp_P(action, PSTR("resume")) == 0) {
    ctx_->pomodoro.resume();
  } else if (strcmp_P(action, PSTR("reset")) == 0) {
    ctx_->pomodoro.reset();
  }

  StaticJsonDocument<256> resp;
  resp[F("ok")] = true;
  JsonObject p = resp.createNestedObject(F("pomodoro"));
  ctx_->pomodoro.toJson(p);

  char out[192];
  size_t len = serializeJson(resp, out, sizeof(out));
  server_.send_P(200, kMimeJson, out, len);
}

void WebServerService::handleRefresh() {
  ctx_->data.requestRefresh();
  server_.send_P(200, kMimeJson, kRespOkTrue);
}

void WebServerService::handleReboot() {
  server_.send_P(200, kMimeJson, kRespOkTrue);
  delay(300);
  ESP.restart();
}

void WebServerService::handleFactoryReset() {
  ctx_->config.resetDefaults();
  ctx_->config.save();
  ctx_->network.clearCredentials();
  server_.send_P(200, kMimeJson, kRespOkTrue);
  delay(300);
  ESP.restart();
}

void WebServerService::handleNotFound() {
  if (server_.uri() == F("/")) {
    server_.send_P(200, kMimeText, PSTR("MiniTicker UI missing. Upload LittleFS."));
    return;
  }
  if (ctx_->network.isApMode()) {
    server_.sendHeader(F("Location"), F("http://192.168.4.1/"), true);
    server_.send_P(302, kMimeText, PSTR(""));
    return;
  }
  server_.send_P(404, kMimeText, PSTR("Not found"));
}
