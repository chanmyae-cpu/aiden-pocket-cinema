#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <U8g2lib.h>

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;

// ============================================================
// Multi-Layer Security Core (4-Digit PIN, Session Token, AP Pass)
// ============================================================
static Preferences secPrefs;
static String secPin = "1337";
static bool secOledPinLock = false;
static bool secWebPinLock = true;
static String secApPass = "aiden1234";
static String secSessionToken = "";

// On-OLED 4-digit PIN entry keypad state
static int pinDigits[4] = { 1, 3, 3, 7 };
static int pinCursor = 0;
static bool pinWrongFlash = false;
static unsigned long pinWrongUntilMs = 0;

static void regenerateSessionToken() {
  char buf[17];
  uint32_t r1 = esp_random();
  uint32_t r2 = esp_random();
  snprintf(buf, sizeof(buf), "%08lx%08lx", (unsigned long)r1, (unsigned long)r2);
  secSessionToken = String(buf);
}

static void initSecurityCore() {
  secPrefs.begin("aiden_sec", true);
  secPin = secPrefs.getString("pin", "1337");
  secOledPinLock = secPrefs.getBool("oled_pin", false);
  secWebPinLock = secPrefs.getBool("web_pin", true);
  secApPass = secPrefs.getString("ap_pass", "aiden1234");
  secPrefs.end();

  if (secPin.length() != 4) secPin = "1337";
  if (secApPass.length() < 8) secApPass = "aiden1234";
  regenerateSessionToken();
  Serial.println("[SEC] Security core ready (WebPIN=" + String(secWebPinLock ? "ON" : "OFF") +
                 " OledPIN=" + String(secOledPinLock ? "ON" : "OFF") + ")");
}

static void saveSecurityConfig(const String& newPin, bool oledLock, bool webLock, const String& newApPass) {
  if (newPin.length() == 4) {
    bool allDig = true;
    for (int i = 0; i < 4; i++) {
      if (!isdigit((unsigned char)newPin[i])) allDig = false;
    }
    if (allDig) secPin = newPin;
  }
  secOledPinLock = oledLock;
  secWebPinLock = webLock;
  if (newApPass.length() >= 8 && newApPass.length() <= 32) {
    secApPass = newApPass;
  }
  secPrefs.begin("aiden_sec", false);
  secPrefs.putString("pin", secPin);
  secPrefs.putBool("oled_pin", secOledPinLock);
  secPrefs.putBool("web_pin", secWebPinLock);
  secPrefs.putString("ap_pass", secApPass);
  secPrefs.end();
}

static bool verifySecPin(const String& attempt) {
  return attempt == secPin;
}

static bool isHttpAuthed(WebServer& srv) {
  if (!secWebPinLock) return true;
  if (srv.hasHeader("X-AIDEN-TOKEN") && srv.header("X-AIDEN-TOKEN") == secSessionToken) {
    return true;
  }
  if (srv.hasArg("token") && srv.arg("token") == secSessionToken) {
    return true;
  }
  if (srv.hasHeader("Cookie")) {
    String ck = srv.header("Cookie");
    String needle = "aiden_tok=" + secSessionToken;
    if (ck.indexOf(needle) >= 0) return true;
  }
  return false;
}

// ============================================================
// On-OLED 4-Digit PIN Entry Keypad
// ============================================================
static void openPinKeypad() {
  pinDigits[0] = 0; pinDigits[1] = 0; pinDigits[2] = 0; pinDigits[3] = 0;
  pinCursor = 0;
  pinWrongFlash = false;
}

static void drawPinKeypad() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(20, 10, "VAULT PIN LOCK");
  u8g2.drawHLine(0, 13, 128);

  for (int i = 0; i < 4; i++) {
    int x = 18 + i * 24;
    if (i == pinCursor) {
      u8g2.drawBox(x - 2, 20, 18, 22);
      u8g2.setDrawColor(0);
    } else {
      u8g2.drawFrame(x - 2, 20, 18, 22);
    }
    u8g2.setFont(u8g2_font_ncenB14_tr);
    char ch[2] = { (char)('0' + pinDigits[i]), '\0' };
    u8g2.drawStr(x + 2, 37, ch);
    u8g2.setDrawColor(1);
  }

  u8g2.setFont(u8g2_font_5x8_tr);
  if (pinWrongFlash && millis() < pinWrongUntilMs) {
    u8g2.drawStr(32, 52, "WRONG PIN!");
  } else {
    u8g2.drawStr(8, 52, "U/D:Digit  R:Next");
  }
  u8g2.drawStr(10, 62, "OK:Unlock  L:Back");
  u8g2.sendBuffer();
}

// Returns: 0 = waiting, 1 = unlocked, -1 = cancelled
static int tickPinKeypad(bool up, bool down, bool ok, bool right, bool left) {
  if (left) return -1;
  bool redraw = false;
  if (up) {
    pinDigits[pinCursor] = (pinDigits[pinCursor] + 1) % 10;
    redraw = true;
  } else if (down) {
    pinDigits[pinCursor] = (pinDigits[pinCursor] + 9) % 10;
    redraw = true;
  } else if (right) {
    pinCursor = (pinCursor + 1) % 4;
    redraw = true;
  } else if (ok) {
    char entered[5];
    snprintf(entered, sizeof(entered), "%d%d%d%d", pinDigits[0], pinDigits[1], pinDigits[2], pinDigits[3]);
    if (verifySecPin(String(entered))) {
      return 1;
    } else {
      pinWrongFlash = true;
      pinWrongUntilMs = millis() + 1200;
      redraw = true;
    }
  }
  if (pinWrongFlash && millis() >= pinWrongUntilMs) {
    pinWrongFlash = false;
    redraw = true;
  }
  if (redraw) drawPinKeypad();
  return 0;
}
