#ifndef DESKBUDDY_WOKWI
#include "integration_portal.h"
#include "device_config.h"
#include "ui_language.h"

#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <memory>

namespace {

constexpr char path[] = "/deskbuddy-devices";
constexpr const char* tuyaNames[] = {"Bedroom light", "Terrarium switch", "Fish tank switch", "Printer power plug"};

template <size_t N>
bool readField(const WebServer& server, const char* key, char (&target)[N]) {
  const auto& value = server.arg(key);
  if (!value.length()) return true;
  if (value.length() >= N || strlen(value.c_str()) != value.length()) return false;
  memset(target, 0, N);
  memcpy(target, value.c_str(), value.length());
  return true;
}

bool asciiAlnum(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool ipAddress(const char* text) {
  IPAddress address;
  return address.fromString(text) && address != IPAddress(0, 0, 0, 0);
}

bool printerHostValid(const char* host) {
  if (!*host) return false;
  for (; *host; ++host) {
    if (!asciiAlnum(*host) && *host != '.' && *host != '-') return false;
  }
  return true;
}

bool privateKeyValid(const char* key) {
  for (; *key; ++key) {
    if (*key < 33 || *key > 126) return false;
  }
  return true;
}

bool validPurifier(const PurifierConfig& config) {
  if (!ipAddress(config.address) || strlen(config.token) != 32) return false;
  for (const char* ch = config.token; *ch; ++ch) {
    if (!((*ch >= '0' && *ch <= '9') || (*ch >= 'a' && *ch <= 'f') || (*ch >= 'A' && *ch <= 'F')))
      return false;
  }
  return true;
}

struct EditedConfig {
  DeviceConfig device = deviceConfig();
  PurifierConfig purifier = purifierConfig();
  IntegrationConfig integrations = integrationConfig();

  bool readPrinter(const WebServer& server) {
    const auto& mode = server.arg("printer");
    if (mode == "clear") {
      memset(device.printerHost, 0, sizeof(device.printerHost));
      memset(integrations.printerApiKey, 0, sizeof(integrations.printerApiKey));
      memset(integrations.printerCa, 0, sizeof(integrations.printerCa));
      device.printerPort = 7125;
      integrations.printerEnabled = integrations.printerTls = false;
      return true;
    }
    if (mode == "off") {
      integrations.printerEnabled = false;
      return true;
    }
    if (mode == "http" || mode == "https") {
      const bool tls = mode == "https";
      if (integrations.printerTls != tls && !server.arg("port").length())
        device.printerPort = tls ? 443 : 7125;
      integrations.printerTls = tls;
      integrations.printerEnabled = true;
    } else if (mode != "keep") return false;

    if (!readField(server, "host", device.printerHost) ||
        !readField(server, "api", integrations.printerApiKey) ||
        !readField(server, "ca", integrations.printerCa)) return false;
    const auto& port = server.arg("port");
    if (port.length()) {
      char* end;
      const long number = strtol(port.c_str(), &end, 10);
      if (*end || number < 1 || number > 65535) return false;
      device.printerPort = number;
    }
    return (!*device.printerHost || printerHostValid(device.printerHost)) &&
           (!integrations.printerEnabled || *device.printerHost) &&
           privateKeyValid(integrations.printerApiKey) &&
           (!server.arg("api").length() || integrations.printerTls) &&
           (!*integrations.printerCa ||
            (strncmp(integrations.printerCa, "-----BEGIN CERTIFICATE-----", 27) == 0 &&
             strstr(integrations.printerCa, "-----END CERTIFICATE-----")));
  }

  bool readPurifier(const WebServer& server) {
    const auto& mode = server.arg("purifier");
    if (mode == "clear") {
      purifier.deviceId = 0;
      memset(purifier.address, 0, sizeof(purifier.address));
      memset(purifier.token, 0, sizeof(purifier.token));
      integrations.purifierEnabled = false;
      return true;
    }
    if (mode == "off") {
      integrations.purifierEnabled = false;
      return true;
    }
    if (mode != "on" && mode != "keep") return false;
    if (mode == "on") integrations.purifierEnabled = true;
    if (server.arg("purifier-ip").length() || server.arg("purifier-token").length()) purifier.deviceId = 0;
    return readField(server, "purifier-ip", purifier.address) &&
           readField(server, "purifier-token", purifier.token) &&
           ((!*purifier.address && !*purifier.token && !integrations.purifierEnabled) || validPurifier(purifier));
  }

  bool read(const WebServer& server) {
    if (!readPrinter(server) || !readPurifier(server) ||
        !readField(server, "timezone", integrations.weatherTimezone)) return false;
    for (const char* ch = integrations.weatherTimezone; *ch; ++ch) {
      if (!asciiAlnum(*ch) && *ch != '/' && *ch != '+' && *ch != '_' && *ch != '-') return false;
    }
    for (unsigned i = 0; i < 4; ++i) {
      char ip[] = "ip0", key[] = "key0", clear[] = "clear0";
      ip[2] += i;
      key[3] += i;
      clear[5] += i;
      auto& tuya = device.tuya[i];
      if (server.arg(clear) == "1") {
        tuya = {};
      } else if (server.arg(ip).length() || server.arg(key).length()) {
        if (!readField(server, ip, tuya.address) || !readField(server, key, tuya.key) ||
            !ipAddress(tuya.address) || strlen(tuya.key) != 16 || !privateKeyValid(tuya.key)) return false;
      }
    }
    return true;
  }
};

bool onSetupAp(WebServer& server) {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Frame-Options", "DENY");
  if (server.client().localIP() == WiFi.softAPIP()) return true;
  server.send(403, "text/plain; charset=utf-8", tr("Connect to DeskBuddy-Setup to open this page."));
  return false;
}

void showForm(WebServer& server, const String& nonce) {
  if (!onSetupAp(server)) return;
  String html;
  html.reserve(4200);
  html += F("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>");
  html += tr("Device connections");
  html += F("</title><h1>");
  html += tr("Device connections");
  html += F("</h1><p>");
  html += tr("Leave a field blank to keep its saved value. Choose Clear to remove saved connection details.");
  html += F("</p><form method=post><input type=hidden name=nonce value='");
  html += nonce;
  html += F("'><h2>");
  html += tr("3D printer");
  html += F("</h2><label>");
  html += tr("Connection");
  html += F(" <select name=printer><option value=keep>");
  html += tr("Keep current settings");
  html += F("</option><option value=https>");
  html += tr("HTTPS");
  html += F("</option><option value=http>");
  html += tr("HTTP (trusted network only)");
  html += F("</option><option value=off>");
  html += tr("Disable");
  html += F("</option><option value=clear>");
  html += tr("Clear saved details");
  html += F("</option></select></label><br><label>");
  html += tr("Printer address");
  html += F(" <input name=host maxlength=255></label> <label>");
  html += tr("Port");
  html += F(" <input name=port type=number min=1 max=65535></label><br><label>");
  html += tr("API key");
  html += F(" <input type=password name=api autocomplete=new-password maxlength=95></label><br><label>");
  html += tr("CA certificate (PEM)");
  html += F(" <textarea name=ca rows=3 maxlength=2047></textarea></label><h2>");
  html += tr("Xiaomi Purifier 4");
  html += F("</h2><label>");
  html += tr("Connection mode");
  html += F(" <select name=purifier><option value=keep>");
  html += tr("Keep current settings");
  html += F("</option><option value=on>");
  html += tr("Enable");
  html += F("</option><option value=off>");
  html += tr("Disable");
  html += F("</option><option value=clear>");
  html += tr("Clear saved details");
  html += F("</option></select></label><br><label>");
  html += tr("IP address");
  html += F(" <input name=purifier-ip maxlength=15></label> <label>");
  html += tr("Device token");
  html += F(" <input type=password name=purifier-token autocomplete=new-password maxlength=32></label><h2>");
  html += tr("Tuya devices on your network");
  html += F("</h2>");
  for (unsigned i = 0; i < 4; ++i) {
    html += F("<fieldset><legend>");
    html += tr(tuyaNames[i]);
    html += F("</legend><label>");
    html += tr("IP address");
    html += F(" <input name=ip");
    html += i;
    html += F(" maxlength=15></label> <label>");
    html += tr("Local key");
    html += F(" <input type=password name=key");
    html += i;
    html += F(" autocomplete=new-password maxlength=16></label> <label><input type=checkbox name=clear");
    html += i;
    html += F(" value=1> ");
    html += tr("Clear saved details");
    html += F("</label></fieldset>");
  }
  html += F("<h2>");
  html += tr("Weather forecast");
  html += F("</h2><label>");
  html += tr("Time zone (IANA name or auto)");
  html += F(" <input name=timezone maxlength=79></label><p><button>");
  html += tr("Save and restart");
  html += F("</button> <a href='/'>");
  html += tr("Back");
  html += F("</a></p></form>");
  server.send(200, "text/html", html);
}

}  // namespace

void registerIntegrationPortal(WebServer& server) {
  uint32_t randomToken[4];
  esp_fill_random(randomToken, sizeof(randomToken));
  char nonceText[33];
  snprintf(nonceText, sizeof(nonceText), "%08lx%08lx%08lx%08lx",
           static_cast<unsigned long>(randomToken[0]), static_cast<unsigned long>(randomToken[1]),
           static_cast<unsigned long>(randomToken[2]), static_cast<unsigned long>(randomToken[3]));
  const String nonce(nonceText);
  server.on(path, HTTP_GET, [&server, nonce] { showForm(server, nonce); });
  server.on(path, HTTP_POST, [&server, nonce] {
    if (!onSetupAp(server)) return;
    if (server.arg("nonce") != nonce) {
      server.send(403, "text/plain; charset=utf-8", tr("Reopen the setup form and try again."));
      return;
    }
    auto edit = std::unique_ptr<EditedConfig>(new (std::nothrow) EditedConfig);
    if (!edit || !edit->read(server)) {
      server.send(400, "text/plain; charset=utf-8", tr("Check the connection details, then save again."));
      return;
    }
    if (!saveDeviceConfig(edit->device, edit->purifier, edit->integrations)) {
      server.send(500, "text/plain; charset=utf-8", tr("Couldn't save changes. Your previous settings are still in use."));
      return;
    }
    server.send(200, "text/plain; charset=utf-8", tr("Settings saved. DeskBuddy is restarting."));
    delay(500);
    ESP.restart();
  });
}
#endif
