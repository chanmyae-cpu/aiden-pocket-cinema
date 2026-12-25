#pragma once

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <BLEHIDDevice.h>
#include <U8g2lib.h>

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern bool bleInited;

// ============================================================
// Native Bluetooth HID Phone Controller (Android & iOS)
// Standard Consumer Control Report (Report ID 1, 16-bit mask)
//   bit 0: Play/Pause (0xCD)
//   bit 1: Next Track (0xB5)
//   bit 2: Prev Track (0xB6)
//   bit 3: Volume Up  (0xE9)  -> Also native iOS/Android Camera Shutter!
//   bit 4: Volume Dn  (0xEA)
//   bit 5: Mute       (0xE2)
// ============================================================
static const uint16_t HID_KEY_PLAY_PAUSE = 0x0001;
static const uint16_t HID_KEY_NEXT_TRACK = 0x0002;
static const uint16_t HID_KEY_PREV_TRACK = 0x0004;
static const uint16_t HID_KEY_VOL_UP     = 0x0008;
static const uint16_t HID_KEY_VOL_DOWN   = 0x0010;
static const uint16_t HID_KEY_MUTE       = 0x0020;

static const uint8_t BLE_HID_REPORT_MAP[] = {
  0x05, 0x0C,       // Usage Page (Consumer)
  0x09, 0x01,       // Usage (Consumer Control)
  0xA1, 0x01,       // Collection (Application)
  0x85, 0x01,       //   Report ID (1)
  0x15, 0x00,       //   Logical Minimum (0)
  0x25, 0x01,       //   Logical Maximum (1)
  0x75, 0x01,       //   Report Size (1)
  0x95, 0x06,       //   Report Count (6)
  0x09, 0xCD,       //   Usage (Play/Pause)
  0x09, 0xB5,       //   Usage (Scan Next Track)
  0x09, 0xB6,       //   Usage (Scan Previous Track)
  0x09, 0xE9,       //   Usage (Volume Increment / Camera Shutter)
  0x09, 0xEA,       //   Usage (Volume Decrement)
  0x09, 0xE2,       //   Usage (Mute)
  0x81, 0x02,       //   Input (Data, Variable, Absolute)
  0x75, 0x01,       //   Report Size (1)
  0x95, 0x02,       //   Report Count (2 padding bits)
  0x81, 0x03,       //   Input (Constant)
  0x75, 0x08,       //   Report Size (8 padding bits -> 16-bit report)
  0x95, 0x01,       //   Report Count (1)
  0x81, 0x03,       //   Input (Constant)
  0xC0              // End Collection
};

static BLEServer* bleHidServer = nullptr;
static BLEHIDDevice* bleHidDev = nullptr;
static BLECharacteristic* bleHidInput = nullptr;
static bool bleHidInitialized = false;
static bool bleHidConnected = false;
static uint8_t bleRemoteMode = 0; // 0 = Media Remote, 1 = Camera Shutter
static String bleLastAction = "Ready";

class AidenHidCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    (void)s;
    bleHidConnected = true;
    bleLastAction = "Phone Paired!";
  }
  void onDisconnect(BLEServer* s) override {
    bleHidConnected = false;
    bleLastAction = "Waiting pair...";
    s->getAdvertising()->start();
  }
};

static void startBleRemote() {
  if (!bleHidInitialized) {
    if (!bleInited) {
      BLEDevice::init("AIDEN Remote");
      bleInited = true;
    }
    BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_NO_MITM);
    bleHidServer = BLEDevice::createServer();
    bleHidServer->setCallbacks(new AidenHidCallbacks());

    bleHidDev = new BLEHIDDevice(bleHidServer);
    bleHidInput = bleHidDev->inputReport(1);
    bleHidDev->manufacturer()->setValue("AIDEN Labs");
    bleHidDev->pnp(0x02, 0x05AC, 0x820A, 0x0100);
    bleHidDev->hidInfo(0x00, 0x01);

    BLESecurity* sec = new BLESecurity();
    sec->setAuthenticationMode(ESP_LE_AUTH_BOND);

    bleHidDev->reportMap((uint8_t*)BLE_HID_REPORT_MAP, sizeof(BLE_HID_REPORT_MAP));
    bleHidDev->startServices();
    bleHidDev->setBatteryLevel(100);

    BLEAdvertising* adv = bleHidServer->getAdvertising();
    adv->setAppearance(HID_KEYBOARD);
    adv->addServiceUUID(bleHidDev->hidService()->getUUID());
    adv->setScanResponse(true);
    bleHidInitialized = true;
  }
  bleHidServer->getAdvertising()->start();
  bleLastAction = bleHidConnected ? "Phone Paired!" : "Pair: AIDEN Remote";
  Serial.println("[BLE_HID] Advertising as 'AIDEN Remote'");
}

static void stopBleRemote() {
  if (bleHidInitialized && bleHidServer) {
    bleHidServer->getAdvertising()->stop();
  }
}

static void sendHidKey(uint16_t bitMask, const char* label) {
  if (!bleHidConnected || !bleHidInput) {
    bleLastAction = "Pair BT First!";
    return;
  }
  uint8_t report[2] = { (uint8_t)(bitMask & 0xFF), (uint8_t)((bitMask >> 8) & 0xFF) };
  bleHidInput->setValue(report, 2);
  bleHidInput->notify();
  delay(28);
  uint8_t release[2] = { 0, 0 };
  bleHidInput->setValue(release, 2);
  bleHidInput->notify();
  bleLastAction = String(label);
}

static void drawBleRemoteScreen() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_5x8_tr);

  char hdr[32];
  snprintf(hdr, sizeof(hdr), "BT REMOTE [%s]", bleHidConnected ? "PAIRED" : "WAIT");
  u8g2.drawStr(0, 7, hdr);
  u8g2.drawHLine(0, 9, 128);

  u8g2.setFont(u8g2_font_6x10_tf);
  if (bleRemoteMode == 0) {
    u8g2.drawStr(4, 21, "Mode: MEDIA CTRL");
    u8g2.setFont(u8g2_font_5x8_tr);
    u8g2.drawStr(4, 32, "OK: Play/Pause  R: Next");
    u8g2.drawStr(4, 41, "UP: Vol+  DOWN: Vol-");
  } else {
    u8g2.drawStr(4, 21, "Mode: CAM SHUTTER");
    u8g2.setFont(u8g2_font_5x8_tr);
    u8g2.drawStr(4, 32, "OK: Snap Photo / Rec");
    u8g2.drawStr(4, 41, "UP/DN: Zoom/Vol  R:Mode");
  }

  u8g2.drawFrame(0, 45, 128, 10);
  char st[28];
  snprintf(st, sizeof(st), "%.23s", bleLastAction.c_str());
  u8g2.drawStr(3, 53, st);

  u8g2.drawStr(0, 63, "R:Next/Mode   LEFT:Back");
  u8g2.sendBuffer();
}
