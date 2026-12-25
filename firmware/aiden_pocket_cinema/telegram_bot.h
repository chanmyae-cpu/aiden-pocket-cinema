#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <U8g2lib.h>

#include "security_core.h"
#include "aidv_vault.h"

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern bool radioA_ok, radioB_ok, radioC_ok;
extern uint8_t oledBrightness;
extern void applyOledContrast(uint8_t value);
extern void setPixelColor(uint8_t r, uint8_t g, uint8_t b);

// ============================================================
// Owner-Locked ESP32 Telegram Bot (HTTPS api.telegram.org)
// ============================================================
static Preferences tgPrefs;
static String tgToken = "";
static String tgChatId = "";
static bool tgEnabled = false;
static long tgLastUpdateId = 0;
static unsigned long tgLastPollMs = 0;

// Incoming /msg OLED notification popup
static String tgPopupMsg = "";
static unsigned long tgPopupUntilMs = 0;
static int tgUnreadCount = 0;

typedef void (*TgBossLockCallback)();
typedef void (*TgPlayClipCallback)(const char* clipName);
typedef String (*TgLanSummaryCallback)();

static TgBossLockCallback tgOnLockCb = nullptr;
static TgPlayClipCallback tgOnPlayCb = nullptr;
static TgLanSummaryCallback tgLanSummaryCb = nullptr;

static void initTelegramBot(TgBossLockCallback onLock, TgPlayClipCallback onPlay, TgLanSummaryCallback onLan) {
  tgOnLockCb = onLock;
  tgOnPlayCb = onPlay;
  tgLanSummaryCb = onLan;

  tgPrefs.begin("aiden_tg", true);
  tgToken = tgPrefs.getString("token", "");
  tgChatId = tgPrefs.getString("chat_id", "");
  tgEnabled = tgPrefs.getBool("enabled", false);
  tgPrefs.end();

  Serial.println("[TG] Bot config loaded: enabled=" + String(tgEnabled ? "ON" : "OFF") +
                 " paired=" + String(tgChatId.length() > 0 ? "YES" : "NO"));
}

static void saveTelegramConfig(const String& token, const String& chatId, bool enabled) {
  if (token.length() > 0 && token != "********") tgToken = token;
  tgChatId = chatId;
  tgEnabled = enabled;
  tgPrefs.begin("aiden_tg", false);
  tgPrefs.putString("token", tgToken);
  tgPrefs.putString("chat_id", tgChatId);
  tgPrefs.putBool("enabled", tgEnabled);
  tgPrefs.end();
}

static String urlEncodeMinimal(const String& s) {
  String out = "";
  const char* hex = "0123456789ABCDEF";
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else if (c == ' ') {
      out += '+';
    } else {
      out += '%';
      out += hex[(c >> 4) & 0x0F];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

static bool tgSendMessage(const String& chatId, const String& text) {
  if (tgToken.length() < 10 || chatId.length() == 0 || WiFi.status() != WL_CONNECTED) return false;
  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(3);
  if (!client.connect("api.telegram.org", 443)) return false;

  String body = "chat_id=" + urlEncodeMinimal(chatId) + "&text=" + urlEncodeMinimal(text);
  client.print("POST /bot" + tgToken + "/sendMessage HTTP/1.1\r\n");
  client.print("Host: api.telegram.org\r\n");
  client.print("Content-Type: application/x-www-form-urlencoded\r\n");
  client.print("Content-Length: " + String(body.length()) + "\r\n");
  client.print("Connection: close\r\n\r\n");
  client.print(body);

  unsigned long deadline = millis() + 2500;
  while (client.connected() && !client.available() && millis() < deadline) {
    delay(10);
    yield();
  }
  String statusLine = client.readStringUntil('\n');
  client.stop();
  return statusLine.indexOf("200") >= 0;
}

static String extractJsonStringField(const String& json, const char* key, int fromIdx) {
  String needle = String("\"") + key + "\":\"";
  int p = json.indexOf(needle, fromIdx);
  if (p < 0) return "";
  p += needle.length();
  String res = "";
  while (p < (int)json.length()) {
    char c = json[p++];
    if (c == '\\' && p < (int)json.length()) {
      char nx = json[p++];
      if (nx == 'n') res += '\n';
      else res += nx;
    } else if (c == '"') {
      break;
    } else {
      res += c;
    }
  }
  return res;
}

static long extractJsonNumberField(const String& json, const char* key, int fromIdx) {
  String needle = String("\"") + key + "\":";
  int p = json.indexOf(needle, fromIdx);
  if (p < 0) return -1;
  p += needle.length();
  while (p < (int)json.length() && (json[p] == ' ' || json[p] == '\t')) p++;
  return json.substring(p, p + 16).toInt();
}

static void handleTelegramCommand(const String& fromChatId, const String& rawText) {
  String text = rawText;
  text.trim();

  // First-time owner pairing via /pair <PIN>
  if (tgChatId.length() == 0) {
    if (text.startsWith("/pair ")) {
      String pinAttempt = text.substring(6);
      pinAttempt.trim();
      if (verifySecPin(pinAttempt)) {
        saveTelegramConfig(tgToken, fromChatId, tgEnabled);
        tgSendMessage(fromChatId, "AIDEN Pocket OS paired! Owner Chat ID locked: " + fromChatId + "\nSend /help for commands.");
      } else {
        tgSendMessage(fromChatId, "Invalid PIN.");
      }
    }
    return;
  }

  // Strict owner-only access control
  if (fromChatId != tgChatId) {
    return;
  }

  if (text == "/start" || text == "/help") {
    tgSendMessage(fromChatId,
      "AIDEN Pocket OS v4 Commands:\n"
      "/status - Hardware, Wi-Fi & Vault info\n"
      "/vault - List saved clips\n"
      "/play <clip> - Play clip on OLED\n"
      "/stop - Stop playback\n"
      "/msg <text> - Show popup on OLED\n"
      "/lock - Instant stealth Boss-Key\n"
      "/bright <25..255> - OLED brightness\n"
      "/led <r> <g> <b> - NeoPixel color\n"
      "/scan - LAN devices summary\n"
      "/wipe confirm - Emergency wipe Vault");
  } else if (text == "/status") {
    uint32_t usedK = vaultMounted ? (uint32_t)(LittleFS.usedBytes() / 1024) : 0;
    uint32_t totK  = vaultMounted ? (uint32_t)(LittleFS.totalBytes() / 1024) : 0;
    String s = "AIDEN Pocket OS v4\n";
    s += "IP: " + WiFi.localIP().toString() + " (" + String(WiFi.RSSI()) + " dBm)\n";
    s += "RAM Free: " + String(ESP.getFreeHeap() / 1024) + " KB\n";
    s += "Vault: " + String(usedK) + "/" + String(totK) + " KB (" + String(vaultClipCount) + " clips)\n";
    s += "NRF24 A:" + String(radioA_ok ? "OK" : "--") + " B:" + String(radioB_ok ? "OK" : "--") + " C:" + String(radioC_ok ? "OK" : "--");
    tgSendMessage(fromChatId, s);
  } else if (text == "/vault") {
    loadVaultList();
    if (vaultClipCount == 0) {
      tgSendMessage(fromChatId, "Vault is empty.");
    } else {
      String list = "Vault Clips (" + String(vaultClipCount) + "):\n";
      for (int i = 0; i < vaultClipCount; i++) {
        list += "- " + String(vaultClips[i].name) + " (" + String(vaultClips[i].size / 1024) + "KB v" + String(vaultClips[i].version) + ")\n";
      }
      tgSendMessage(fromChatId, list);
    }
  } else if (text.startsWith("/play ")) {
    String clip = text.substring(6);
    clip.trim();
    if (tgOnPlayCb) tgOnPlayCb(clip.c_str());
    tgSendMessage(fromChatId, "Playing on OLED: " + clip);
  } else if (text == "/stop") {
    remotePlayCtrl("stop", 0);
    tgSendMessage(fromChatId, "Playback stopped.");
  } else if (text.startsWith("/msg ")) {
    tgPopupMsg = text.substring(5);
    tgPopupMsg.trim();
    tgPopupUntilMs = millis() + 6000;
    tgUnreadCount++;
    setPixelColor(0, 22, 26);
    tgSendMessage(fromChatId, "Displayed on OLED: " + tgPopupMsg);
  } else if (text == "/lock") {
    if (tgOnLockCb) tgOnLockCb();
    tgSendMessage(fromChatId, "Stealth Boss-Key engaged. Vault locked.");
  } else if (text.startsWith("/bright ")) {
    int val = constrain(text.substring(8).toInt(), 25, 255);
    applyOledContrast((uint8_t)val);
    tgSendMessage(fromChatId, "OLED brightness set to " + String(val));
  } else if (text.startsWith("/led ")) {
    int r = 0, g = 0, b = 0;
    sscanf(text.c_str() + 5, "%d %d %d", &r, &g, &b);
    setPixelColor((uint8_t)constrain(r, 0, 255), (uint8_t)constrain(g, 0, 255), (uint8_t)constrain(b, 0, 255));
    tgSendMessage(fromChatId, "LED updated.");
  } else if (text == "/scan") {
    String summary = tgLanSummaryCb ? tgLanSummaryCb() : "No LAN scan data yet.";
    tgSendMessage(fromChatId, summary);
  } else if (text == "/wipe confirm") {
    wipeAllVaultClips();
    if (tgOnLockCb) tgOnLockCb();
    tgSendMessage(fromChatId, "Emergency Vault wipe complete.");
  } else {
    tgSendMessage(fromChatId, "Unknown command. Send /help");
  }
}

static void tickTelegramBot(bool busyStreaming) {
  if (!tgEnabled || tgToken.length() < 10 || WiFi.status() != WL_CONNECTED || busyStreaming) return;
  unsigned long now = millis();
  if (now - tgLastPollMs < 4000) return;
  tgLastPollMs = now;

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(2);
  if (!client.connect("api.telegram.org", 443)) return;

  String path = "/bot" + tgToken + "/getUpdates?limit=1&timeout=0";
  if (tgLastUpdateId > 0) path += "&offset=" + String(tgLastUpdateId + 1);

  client.print("GET " + path + " HTTP/1.1\r\n");
  client.print("Host: api.telegram.org\r\n");
  client.print("Connection: close\r\n\r\n");

  unsigned long deadline = millis() + 2200;
  while (client.connected() && !client.available() && millis() < deadline) {
    delay(5);
    yield();
  }

  // Skip HTTP headers
  while (client.available()) {
    String line = client.readStringUntil('\n');
    if (line == "\r" || line.length() == 0) break;
  }

  String body = "";
  body.reserve(1024);
  while (client.available() && body.length() < 1536) {
    body += (char)client.read();
  }
  client.stop();

  int updIdx = body.indexOf("\"update_id\":");
  if (updIdx < 0) return;

  long updId = extractJsonNumberField(body, "update_id", updIdx);
  if (updId <= tgLastUpdateId) return;
  tgLastUpdateId = updId;

  int chatIdx = body.indexOf("\"chat\":", updIdx);
  if (chatIdx < 0) return;
  long chatNum = extractJsonNumberField(body, "id", chatIdx);
  if (chatNum == -1) return;

  String txt = extractJsonStringField(body, "text", chatIdx);
  if (txt.length() > 0) {
    handleTelegramCommand(String(chatNum), txt);
  }
}

static void drawTelegramPopupIfActive() {
  if (tgPopupMsg.length() == 0 || millis() >= tgPopupUntilMs) return;
  u8g2.setDrawColor(0);
  u8g2.drawBox(4, 14, 120, 36);
  u8g2.setDrawColor(1);
  u8g2.drawFrame(4, 14, 120, 36);
  u8g2.drawBox(4, 14, 120, 10);
  u8g2.setDrawColor(0);
  u8g2.setFont(u8g2_font_5x8_tr);
  u8g2.drawStr(8, 22, "TELEGRAM MSG");
  u8g2.setDrawColor(1);
  char line1[23], line2[23];
  strncpy(line1, tgPopupMsg.c_str(), 22); line1[22] = '\0';
  u8g2.drawStr(8, 35, line1);
  if (tgPopupMsg.length() > 22) {
    strncpy(line2, tgPopupMsg.c_str() + 22, 22); line2[22] = '\0';
    u8g2.drawStr(8, 45, line2);
  }
  u8g2.sendBuffer();
}
