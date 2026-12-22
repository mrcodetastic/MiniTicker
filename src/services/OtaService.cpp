#include "OtaService.hpp"

#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <Updater.h>
#include <cstring>

namespace {

void copyStr(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, cap - 1);
  dst[cap - 1] = '\0';
}

bool endsWithIgnoreCase(const char* str, const char* suffix) {
  if (!str || !suffix) return false;
  size_t slen = strlen(str);
  size_t suflen = strlen(suffix);
  if (suflen > slen) return false;
  return strcasecmp(str + slen - suflen, suffix) == 0;
}

}  // namespace

OtaService::OtaService()
    : arduinoOtaActive_(false),
      uploadActive_(false),
      uploadOk_(false),
      uploadNeedsReboot_(false),
      uploadWritten_(0),
      uploadTotal_(0),
      lastPercent_(0) {
  copyStr(status_, sizeof(status_), "idle");
  error_[0] = '\0';
}

void OtaService::notifyProgress(uint8_t pct) {
  if (pct != lastPercent_) {
    lastPercent_ = pct;
    if (progressCb_) {
      progressCb_(pct);
    }
  }
}

void OtaService::begin(const char* hostname, std::function<void(uint8_t)> progressCb) {
  progressCb_ = progressCb;
  if (hostname && *hostname) {
    ArduinoOTA.setHostname(hostname);
  }
  ArduinoOTA.onStart([this]() {
    arduinoOtaActive_ = true;
    lastPercent_ = 255;
    notifyProgress(0);
    copyStr(status_, sizeof(status_), "arduino_ota");
  });
  ArduinoOTA.onProgress([this](unsigned int progress, unsigned int total) {
    if (total > 0) {
      notifyProgress(static_cast<uint8_t>((progress * 100U) / total));
    }
  });
  ArduinoOTA.onEnd([this]() {
    arduinoOtaActive_ = false;
    notifyProgress(100);
    copyStr(status_, sizeof(status_), "done");
  });
  ArduinoOTA.onError([this](ota_error_t err) {
    arduinoOtaActive_ = false;
    snprintf(error_, sizeof(error_), "OTA err %d", static_cast<int>(err));
    copyStr(status_, sizeof(status_), "error");
  });
  ArduinoOTA.begin();
}

void OtaService::loop() {
  ArduinoOTA.handle();
}

void OtaService::handleUploadChunk(ESP8266WebServer& server) {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    uploadActive_ = true;
    uploadOk_ = false;
    uploadNeedsReboot_ = false;
    uploadWritten_ = 0;
    uploadTotal_ = upload.totalSize;
    if (uploadTotal_ == 0 && server.hasHeader("Content-Length")) {
      uploadTotal_ = static_cast<size_t>(server.header("Content-Length").toInt());
    }
    lastPercent_ = 255;
    notifyProgress(0);
    error_[0] = '\0';

    bool isFs = endsWithIgnoreCase(upload.filename.c_str(), "littlefs.bin") ||
                endsWithIgnoreCase(upload.filename.c_str(), "spiffs.bin") ||
                server.arg("type") == "fs";

    copyStr(status_, sizeof(status_), isFs ? "uploading_fs" : "uploading_fw");

    if (isFs) {
      LittleFS.end();
      size_t fsSize = reinterpret_cast<size_t>(&_FS_end) - reinterpret_cast<size_t>(&_FS_start);
      if (!Update.begin(fsSize, U_FS)) {
        snprintf(error_, sizeof(error_), "FS begin failed");
        uploadActive_ = false;
        return;
      }
    } else {
      uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
      if (!Update.begin(maxSketchSpace, U_FLASH)) {
        snprintf(error_, sizeof(error_), "FW begin failed");
        uploadActive_ = false;
        return;
      }
    }
    uploadOk_ = true;
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (uploadOk_) {
      if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
        snprintf(error_, sizeof(error_), "Write failed");
        uploadOk_ = false;
      } else {
        uploadWritten_ += upload.currentSize;
        if (uploadTotal_ > 0) {
          uint32_t pct = (uploadWritten_ * 100UL) / uploadTotal_;
          if (pct > 99) pct = 99;
          notifyProgress(static_cast<uint8_t>(pct));
        }
      }
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (uploadOk_) {
      if (Update.end(true)) {
        uploadNeedsReboot_ = true;
        notifyProgress(100);
        copyStr(status_, sizeof(status_), "rebooting");
      } else {
        snprintf(error_, sizeof(error_), "End failed");
        uploadOk_ = false;
        copyStr(status_, sizeof(status_), "error");
      }
    }
    uploadActive_ = false;
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.end(false);
    uploadActive_ = false;
    uploadOk_ = false;
    copyStr(error_, sizeof(error_), "Aborted");
    copyStr(status_, sizeof(status_), "error");
  }
  yield();
}

void OtaService::handleUploadComplete(ESP8266WebServer& server) {
  StaticJsonDocument<192> doc;
  doc["ok"] = uploadOk_;
  doc["rebooting"] = uploadNeedsReboot_;
  if (error_[0] != '\0') {
    doc["error"] = error_;
  }
  String json;
  serializeJson(doc, json);
  server.send(uploadOk_ ? 200 : 500, "application/json", json);

  if (uploadNeedsReboot_) {
    delay(400);
    ESP.restart();
  }
}

void OtaService::toJson(JsonObject& out) const {
  out["version"] = MINITICKER_FW_VERSION;
  out["busy"] = busy();
  out["progress"] = lastPercent_;
  out["status"] = status_;
  out["error"] = error_;
}
