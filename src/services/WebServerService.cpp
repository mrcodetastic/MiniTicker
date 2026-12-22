#include "WebServerService.hpp"

#include <ArduinoJson.h>
#include <LittleFS.h>

WebServerService::WebServerService()
    : server_(80),
      config_(nullptr),
      network_(nullptr),
      data_(nullptr),
      brightness_(nullptr),
      pomodoro_(nullptr),
      ota_(nullptr),
      display_(nullptr) {}

void WebServerService::begin(AppConfig& config,
                             NetworkService& network,
                             ProxyDataService& data,
                             BrightnessService& brightness,
                             PomodoroService& pomodoro,
                             OtaService& ota,
                             DisplayService& display) {
  config_ = &config;
  network_ = &network;
  data_ = &data;
  brightness_ = &brightness;
  pomodoro_ = &pomodoro;
  ota_ = &ota;
  display_ = &display;

  server_.collectHeaders("Content-Length");

  registerRoutes();
  server_.begin();
}

void WebServerService::loop() {
  server_.handleClient();
}

void WebServerService::registerRoutes() {
  server_.on("/", HTTP_GET, [this]() {
    if (!serveStaticFile("/www/index.html", "text/html")) {
      server_.send(200, "text/plain", "MiniTicker UI missing. Upload LittleFS.");
    }
  });
  server_.on("/style.css", HTTP_GET, [this]() {
    serveStaticFile("/www/style.css", "text/css");
  });
  server_.on("/app.js", HTTP_GET, [this]() {
    serveStaticFile("/www/app.js", "application/javascript");
  });

  server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/api/config", HTTP_GET, [this]() { handleGetConfig(); });
  server_.on("/api/config", HTTP_POST, [this]() { handlePostConfig(); });
  server_.on("/api/wifi/scan", HTTP_GET, [this]() { handleWifiScan(); });
  server_.on("/api/wifi/save", HTTP_POST, [this]() { handleWifiSave(); });
  server_.on("/api/pomodoro", HTTP_POST, [this]() { handlePomodoro(); });
  server_.on("/api/refresh", HTTP_POST, [this]() { handleRefresh(); });
  server_.on("/api/reboot", HTTP_POST, [this]() { handleReboot(); });
  server_.on("/api/factory-reset", HTTP_POST, [this]() { handleFactoryReset(); });

  server_.on(
      "/api/ota/upload", HTTP_POST,
      [this]() { ota_->handleUploadComplete(server_); },
      [this]() { ota_->handleUploadChunk(server_); });

  server_.onNotFound([this]() { handleNotFound(); });
}

bool WebServerService::serveStaticFile(const char* path, const char* contentType) {
  if (!LittleFS.exists(path)) {
    return false;
  }
  File f = LittleFS.open(path, "r");
  if (!f) {
    return false;
  }
  server_.streamFile(f, contentType);
  f.close();
  return true;
}

void WebServerService::handleStatus() {
  DynamicJsonDocument doc(1024);
  doc["fwVersion"] = MINITICKER_FW_VERSION;
  doc["apMode"] = network_->isApMode();
  doc["connected"] = network_->isConnected();
  doc["ip"] = network_->ip();
  doc["rssi"] = network_->rssi();
  doc["freeHeap"] = ESP.getFreeHeap();
  doc["uptimeSec"] = millis() / 1000UL;
  doc["currentText"] = display_->currentText();
  doc["ldr"] = brightness_->ldrAverage();
  doc["brightness"] = brightness_->targetBrightness();
  doc["quietHours"] = brightness_->isQuietHours();
  doc["darkOff"] = brightness_->isDarkOff();

  JsonObject pomo = doc.createNestedObject("pomodoro");
  pomodoro_->toJson(pomo);

  JsonObject otaObj = doc.createNestedObject("ota");
  ota_->toJson(otaObj);

  JsonObject dataObj = doc.createNestedObject("data");
  data_->toJson(dataObj);

  String out;
  serializeJson(doc, out);
  server_.send(200, "application/json", out);
}

void WebServerService::handleGetConfig() {
  DynamicJsonDocument doc(2560);
  JsonObject root = doc.to<JsonObject>();
  config_->toJson(root, true);

  String out;
  serializeJson(doc, out);
  server_.send(200, "application/json", out);
}

void WebServerService::handlePostConfig() {
  if (!server_.hasArg("plain")) {
    server_.send(400, "application/json", "{\"ok\":false,\"error\":\"missing body\"}");
    return;
  }
  DynamicJsonDocument doc(2560);
  DeserializationError err = deserializeJson(doc, server_.arg("plain"));
  if (err) {
    server_.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid json\"}");
    return;
  }

  config_->fromJson(doc.as<JsonObjectConst>());
  bool saved = config_->save();

  display_->applyConfig(config_->display);
  brightness_->applyConfig(config_->display);
  data_->applyConfig(config_->proxy);

  server_.send(200, "application/json", saved ? "{\"ok\":true}" : "{\"ok\":false}");
}

void WebServerService::handleWifiScan() {
  DynamicJsonDocument doc(1536);
  JsonArray arr = doc.to<JsonArray>();
  network_->scanNetworksJson(arr);

  String out;
  serializeJson(doc, out);
  server_.send(200, "application/json", out);
}

void WebServerService::handleWifiSave() {
  if (!server_.hasArg("plain")) {
    server_.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  StaticJsonDocument<384> doc;
  if (deserializeJson(doc, server_.arg("plain"))) {
    server_.send(400, "application/json", "{\"ok\":false}");
    return;
  }

  const char* ssid = doc["ssid"] | "";
  const char* password = doc["password"] | "";
  if (*ssid == '\0') {
    server_.send(400, "application/json", "{\"ok\":false,\"error\":\"ssid required\"}");
    return;
  }

  strncpy(config_->wifi.ssid, ssid, sizeof(config_->wifi.ssid) - 1);
  config_->wifi.ssid[sizeof(config_->wifi.ssid) - 1] = '\0';
  strncpy(config_->wifi.password, password, sizeof(config_->wifi.password) - 1);
  config_->wifi.password[sizeof(config_->wifi.password) - 1] = '\0';

  Serial.printf("[web] saving Wi-Fi ssid='%s'\n", config_->wifi.ssid);
  if (!config_->save()) {
    server_.send(500, "application/json", "{\"ok\":false,\"error\":\"save failed\"}");
    return;
  }

  server_.send(200, "application/json", "{\"ok\":true,\"rebooting\":true}");
  delay(400);
  ESP.restart();
}

void WebServerService::handlePomodoro() {
  StaticJsonDocument<256> doc;
  if (server_.hasArg("plain")) {
    deserializeJson(doc, server_.arg("plain"));
  }
  const char* action = doc["action"] | "start";
  uint16_t workMin = doc["workMin"] | 25;
  uint16_t breakMin = doc["breakMin"] | 5;

  if (strcmp(action, "start") == 0) {
    pomodoro_->start(workMin, breakMin);
  } else if (strcmp(action, "pause") == 0) {
    pomodoro_->pause();
  } else if (strcmp(action, "resume") == 0) {
    pomodoro_->resume();
  } else if (strcmp(action, "reset") == 0) {
    pomodoro_->reset();
  }

  StaticJsonDocument<192> resp;
  resp["ok"] = true;
  JsonObject p = resp.createNestedObject("pomodoro");
  pomodoro_->toJson(p);
  String out;
  serializeJson(resp, out);
  server_.send(200, "application/json", out);
}

void WebServerService::handleRefresh() {
  data_->requestRefresh();
  server_.send(200, "application/json", "{\"ok\":true}");
}

void WebServerService::handleReboot() {
  server_.send(200, "application/json", "{\"ok\":true}");
  delay(300);
  ESP.restart();
}

void WebServerService::handleFactoryReset() {
  config_->resetDefaults();
  config_->save();
  server_.send(200, "application/json", "{\"ok\":true}");
  delay(300);
  ESP.restart();
}

void WebServerService::handleNotFound() {
  if (network_->isApMode()) {
    server_.sendHeader("Location", "http://192.168.4.1/", true);
    server_.send(302, "text/plain", "");
    return;
  }
  server_.send(404, "text/plain", "Not found");
}
