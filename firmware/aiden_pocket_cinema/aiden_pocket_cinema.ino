#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <EEPROM.h>
#include <WiFi.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <RF24.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>
#include <math.h>
#include <time.h>

#include "icon.h"
#include "aidv_vault.h"
#include "security_core.h"
#include "ble_remote.h"
#include "telegram_bot.h"
#include "lan_companion.h"

// ============================================================
// Pin definitions (Yellow Purple / nRFBox v2.5.0 schematic)
// Verified live on COM6:
//   OLED: I2C SDA=21, SCL=22, addr=0x3C (100 kHz)
//   RadioA (CE=5,  CSN=17): CONNECTED
//   RadioB (CE=16, CSN=4 ): NOT_DETECTED (check wiring)
//   RadioC (CE=15, CSN=2 ): CONNECTED
//   Buttons (INPUT_PULLUP): UP=26, OK=32, DOWN=33, RIGHT=27, LEFT=25
//   NeoPixel: GPIO 14
// ============================================================

#define OLED_SDA_PIN    21
#define OLED_SCL_PIN    22
#define OLED_I2C_ADDR   0x3C
#define OLED_I2C_CLOCK  100000

#define NEOPIXEL_PIN    14

#define BTN_UP_PIN      26
#define BTN_OK_PIN      32
#define BTN_DOWN_PIN    33
#define BTN_RIGHT_PIN   27
#define BTN_LEFT_PIN    25

#define SPI_SCK_PIN     18
#define SPI_MISO_PIN    19
#define SPI_MOSI_PIN    23

#define CE_PIN_A        5
#define CSN_PIN_A       17
#define CE_PIN_B        16
#define CSN_PIN_B       4
#define CE_PIN_C        15
#define CSN_PIN_C       2

#define EEPROM_SIZE           512
#define EEPROM_ADDR_NEOPIXEL  0
#define EEPROM_ADDR_BRIGHT    1

#define MIN_OLED_CONTRAST     25
#define DEFAULT_OLED_BRIGHT   255

// Hardware objects
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);
Adafruit_NeoPixel pixel(1, NEOPIXEL_PIN, NEO_GRB + NEO_KHZ800);

RF24 radioA(CE_PIN_A, CSN_PIN_A, 2000000);
RF24 radioB(CE_PIN_B, CSN_PIN_B, 2000000);
RF24 radioC(CE_PIN_C, CSN_PIN_C, 2000000);

// Hardware detection state
int radioB_ce  = CE_PIN_B;
int radioB_csn = CSN_PIN_B;
uint8_t radioB_rawStatus = 0xFF;
bool radioA_ok = false;
bool radioB_ok = false;
bool radioC_ok = false;
bool oledAckOk = false;

// Settings
bool neoPixelActive = true;
uint8_t oledBrightness = DEFAULT_OLED_BRIGHT;

// Button edge tracking
struct ButtonState {
  int pin;
  bool lastRaw;
  unsigned long lastChangeMs;
};

ButtonState btnUp    = { BTN_UP_PIN,    true, 0 };
ButtonState btnDown  = { BTN_DOWN_PIN,  true, 0 };
ButtonState btnOk    = { BTN_OK_PIN,    true, 0 };
ButtonState btnRight = { BTN_RIGHT_PIN, true, 0 };
ButtonState btnLeft  = { BTN_LEFT_PIN,  true, 0 };

bool pressedEdge(ButtonState& b) {
  bool raw = digitalRead(b.pin); // LOW = pressed (INPUT_PULLUP)
  unsigned long now = millis();
  if (raw != b.lastRaw && (now - b.lastChangeMs) > 40) {
    b.lastChangeMs = now;
    b.lastRaw = raw;
    if (raw == LOW) {
      return true;
    }
  }
  return false;
}

// NeoPixel helper
void setPixelColor(uint8_t r, uint8_t g, uint8_t b) {
  if (!neoPixelActive) {
    pixel.setPixelColor(0, 0);
    pixel.show();
    return;
  }
  pixel.setPixelColor(0, pixel.Color(r, g, b));
  pixel.show();
}

// SPI helpers (receive-only / powered-down idle)
void setSpiIdle() {
  pinMode(CE_PIN_A, OUTPUT);  digitalWrite(CE_PIN_A, LOW);
  pinMode(CE_PIN_B, OUTPUT);  digitalWrite(CE_PIN_B, LOW);
  pinMode(CE_PIN_C, OUTPUT);  digitalWrite(CE_PIN_C, LOW);
  pinMode(radioB_ce, OUTPUT); digitalWrite(radioB_ce, LOW);

  pinMode(CSN_PIN_A, OUTPUT);  digitalWrite(CSN_PIN_A, HIGH);
  pinMode(CSN_PIN_B, OUTPUT);  digitalWrite(CSN_PIN_B, HIGH);
  pinMode(CSN_PIN_C, OUTPUT);  digitalWrite(CSN_PIN_C, HIGH);
  pinMode(radioB_csn, OUTPUT); digitalWrite(radioB_csn, HIGH);
}

void restoreNonRadioPins() {
  const int btnPins[] = { BTN_UP_PIN, BTN_OK_PIN, BTN_DOWN_PIN, BTN_RIGHT_PIN, BTN_LEFT_PIN };
  for (int i = 0; i < 5; i++) {
    if (btnPins[i] != radioB_csn && btnPins[i] != radioB_ce) {
      pinMode(btnPins[i], INPUT_PULLUP);
    }
  }
  if (NEOPIXEL_PIN != radioB_csn && NEOPIXEL_PIN != radioB_ce) {
    pixel.begin();
    setPixelColor(0, 18, 0);
  }
}

uint8_t rawNrfReadReg(int csnPin, uint8_t reg) {
  digitalWrite(csnPin, LOW);
  delayMicroseconds(5);
  SPI.transfer(reg & 0x1F);
  uint8_t val = SPI.transfer(0xFF);
  digitalWrite(csnPin, HIGH);
  delayMicroseconds(5);
  return val;
}

void rawNrfWriteReg(int csnPin, uint8_t reg, uint8_t val) {
  digitalWrite(csnPin, LOW);
  delayMicroseconds(5);
  SPI.transfer(0x20 | (reg & 0x1F));
  SPI.transfer(val);
  digitalWrite(csnPin, HIGH);
  delayMicroseconds(5);
}

bool rawProbeNrfCsn(const char* label, int csnPin, uint8_t* statusOut = nullptr) {
  setSpiIdle();
  pinMode(csnPin, OUTPUT);
  digitalWrite(csnPin, HIGH);
  delayMicroseconds(50);

  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));

  // Read STATUS via NOP (0xFF)
  digitalWrite(csnPin, LOW);
  delayMicroseconds(5);
  uint8_t status = SPI.transfer(0xFF);
  digitalWrite(csnPin, HIGH);
  delayMicroseconds(5);

  if (statusOut) *statusOut = status;

  uint8_t cfg     = rawNrfReadReg(csnPin, 0x00);
  uint8_t setupAw = rawNrfReadReg(csnPin, 0x03);
  uint8_t rfCh    = rawNrfReadReg(csnPin, 0x05);
  uint8_t rfSetup = rawNrfReadReg(csnPin, 0x06);

  // Non-RF register echo test while powered down (CONFIG & ~PWR_UP)
  rawNrfWriteReg(csnPin, 0x00, cfg & ~0x02);
  rawNrfWriteReg(csnPin, 0x05, 83);
  uint8_t val1 = rawNrfReadReg(csnPin, 0x05);
  rawNrfWriteReg(csnPin, 0x05, 76);
  uint8_t val2 = rawNrfReadReg(csnPin, 0x05);
  // Restore original RF_CH if not echoing
  if (!(val1 == 83 && val2 == 76)) {
    rawNrfWriteReg(csnPin, 0x05, rfCh);
  }

  SPI.endTransaction();

  bool echoed = (val1 == 83 && val2 == 76);
  Serial.print("[SPI_RAW] ");
  Serial.print(label);
  Serial.print(" CSN=");
  Serial.print(csnPin);
  Serial.print(": STATUS=0x");
  if (status < 0x10) Serial.print("0");
  Serial.print(status, HEX);
  Serial.print(" CONFIG=0x");
  if (cfg < 0x10) Serial.print("0");
  Serial.print(cfg, HEX);
  Serial.print(" SETUP_AW=0x");
  if (setupAw < 0x10) Serial.print("0");
  Serial.print(setupAw, HEX);
  Serial.print(" RF_SETUP=0x");
  if (rfSetup < 0x10) Serial.print("0");
  Serial.print(rfSetup, HEX);
  Serial.print(" RF_CH_ECHO=(");
  Serial.print(val1);
  Serial.print(",");
  Serial.print(val2);
  Serial.print(") -> ");
  Serial.println(echoed ? "REAL_NRF24" : "NO_ECHO");
  return echoed;
}

bool probeRadioPassive(const char* label, RF24& radio, int cePin, int csnPin) {
  bool began = radio.begin(cePin, csnPin);
  bool connected = radio.isChipConnected();
  // Strictly receive-only / powered down when idle
  radio.stopListening();
  radio.powerDown();

  Serial.print("[NRF24] ");
  Serial.print(label);
  Serial.print(" (");
  Serial.print(cePin);
  Serial.print(",");
  Serial.print(csnPin);
  Serial.print("): begin=");
  Serial.print(began ? "OK" : "FAIL");
  Serial.print(" connected=");
  Serial.println(connected ? "CONNECTED" : "NOT_DETECTED");
  return began && connected;
}

void refreshRadios() {
  setSpiIdle();
  SPI.begin(SPI_SCK_PIN, SPI_MISO_PIN, SPI_MOSI_PIN);
  delay(20);

  // Raw register diagnostics on standard CSN pins first
  rawProbeNrfCsn("A", CSN_PIN_A);
  rawProbeNrfCsn("B", CSN_PIN_B, &radioB_rawStatus);
  rawProbeNrfCsn("C", CSN_PIN_C);

  radioA_ok = probeRadioPassive("RadioA", radioA, CE_PIN_A, CSN_PIN_A);
  radioB_ok = probeRadioPassive("RadioB", radioB, radioB_ce, radioB_csn);
  radioC_ok = probeRadioPassive("RadioC", radioC, CE_PIN_C, CSN_PIN_C);

  // Auto-discover swapped or off-by-one shifted CSN pin for RadioB
  if (!radioB_ok) {
    Serial.println("[NRF_SCAN] RadioB missing on standard pin. Scanning candidate CSN pins...");
    const int candidates[] = { 16, 0, 13, 12, 14, 27, 25, 26, 32, 33 };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
      int candCsn = candidates[i];
      int candCe  = (candCsn == 16) ? 4 : 16;

      // Temporarily hold CE LOW while probing candidate CSN
      pinMode(candCe, OUTPUT);
      digitalWrite(candCe, LOW);

      bool found = rawProbeNrfCsn("CAND", candCsn);
      if (found) {
        radioB_csn = candCsn;
        radioB_ce  = candCe;
        radioB_ok  = probeRadioPassive("RadioB_AUTO", radioB, radioB_ce, radioB_csn);
        if (radioB_ok) {
          Serial.print("[NRF_AUTOFIX] Found RadioB on CE=");
          Serial.print(radioB_ce);
          Serial.print(", CSN=");
          Serial.print(radioB_csn);
          Serial.println("! Auto-remapped!");
          break;
        }
      } else {
        // Restore input/button/neopixel state if not an nRF24
        if (candCsn == BTN_UP_PIN || candCsn == BTN_OK_PIN || candCsn == BTN_DOWN_PIN ||
            candCsn == BTN_RIGHT_PIN || candCsn == BTN_LEFT_PIN) {
          pinMode(candCsn, INPUT_PULLUP);
        } else if (candCsn == NEOPIXEL_PIN) {
          pixel.begin();
        } else {
          pinMode(candCsn, INPUT);
        }
      }
    }
  }

  setSpiIdle();
  restoreNonRadioPins();
}

bool checkOledAck() {
  Wire.beginTransmission(OLED_I2C_ADDR);
  return Wire.endTransmission() == 0;
}

void applyOledContrast(uint8_t value) {
  if (value < MIN_OLED_CONTRAST) {
    value = MIN_OLED_CONTRAST;
  }
  oledBrightness = value;
  u8g2.setContrast(oledBrightness);
}

// App screens
enum ScreenMode {
  SCR_MENU = 0,
  SCR_BLE_REMOTE,
  SCR_CLOCK,
  SCR_RF_RADAR,
  SCR_SCANNER,
  SCR_ANALYZER,
  SCR_BLE,
  SCR_WIFI,
  SCR_WIFI_KB,
  SCR_LAN_HUB,
  SCR_LAN_SCAN,
  SCR_HWCHECK,
  SCR_ABOUT,
  SCR_SETTINGS,
  SCR_PIN_LOCK,
  SCR_VAULT,
  SCR_PLAYER,
  SCR_LIVE
};

ScreenMode currentScreen = SCR_MENU;

// Secret unlock sequence on About: UP -> DOWN -> UP -> RIGHT
int aboutSecretIdx = 0;

void onAidvPlayFromSerial() {
  currentScreen = SCR_PLAYER;
  renderPlayerFrame(true);
}

void onLanLiveFrame() {
  currentScreen = SCR_LIVE;
}

void drawMenu();
void onAidvTransferDone() {
  currentScreen = SCR_MENU;
  drawMenu();
}

void enterRpdMode();
void runScannerFrame();

void onTgBossLock() {
  stopPlayer(true);
  closeThumbFile();
  setVaultLed(0, 0, 0);
  currentScreen = SCR_SCANNER;
  enterRpdMode();
  runScannerFrame();
}

void onTgPlayClip(const char* name) {
  if (openPlayerClip(name, false)) {
    currentScreen = SCR_PLAYER;
    renderPlayerFrame(true);
  }
}

static const int MENU_COUNT = 11;

static const char* MENU_ITEMS[MENU_COUNT] = {
  "Phone Remote",
  "Desk Clock",
  "LAN Hub",
  "RF Radar",
  "Scanner",
  "Analyzer",
  "BLE Scan",
  "WiFi Scan",
  "Hardware",
  "About",
  "Setting"
};

static const unsigned char* MENU_ICONS[MENU_COUNT] = {
  bitmap_icon_ble,
  bitmap_icon_stat,
  bitmap_icon_signal,
  bitmap_icon_analyzer,
  bitmap_icon_scanner,
  bitmap_icon_analyzer,
  bitmap_icon_ble,
  bitmap_icon_wifi,
  bitmap_icon_stat,
  bitmap_icon_about,
  bitmap_icon_setting
};

int menuIndex = 0;

// Passive 2.4GHz RPD state
static const int SCAN_CHANNELS = 64;
static const int ANALYZER_CHANNELS = 128;
byte sensorArray[128];
uint8_t analyzerValues[ANALYZER_CHANNELS];
bool rpdInitialized = false;

RF24* getActiveRxRadio() {
  if (radioA_ok) return &radioA;
  if (radioC_ok) return &radioC;
  if (radioB_ok) return &radioB;
  return nullptr;
}

const char* getActiveRxRadioName() {
  if (radioA_ok) return "A";
  if (radioC_ok) return "C";
  if (radioB_ok) return "B";
  return "NONE";
}

void enterRpdMode() {
  memset(sensorArray, 0, sizeof(sensorArray));
  memset(analyzerValues, 0, sizeof(analyzerValues));
  rpdInitialized = false;
  RF24* r = getActiveRxRadio();
  if (r) {
    r->powerUp();
    r->setAutoAck(false);
    r->startListening(); // strictly receive-only
    rpdInitialized = true;
    Serial.print("[RPD] Started passive RX on Radio ");
    Serial.println(getActiveRxRadioName());
  }
}

void exitRpdMode() {
  RF24* r = getActiveRxRadio();
  if (r) {
    r->stopListening();
    r->powerDown();
  }
  rpdInitialized = false;
  setPixelColor(0, 18, 0);
}

// Original-style right-to-left scrolling 2.4GHz Scanner
void runScannerFrame() {
  u8g2.clearBuffer();

  if (!rpdInitialized) {
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(10, 30, "No nRF24 Detected");
    u8g2.setFont(u8g2_font_5x8_tr);
    u8g2.drawStr(10, 46, "Check SPI / 3.3V");
    u8g2.sendBuffer();
    return;
  }

  RF24* r = getActiveRxRadio();
  int maxPct = 0;
  const int samplesPerChannel = 12;

  for (int i = 0; i < SCAN_CHANNELS; i++) {
    int ch = (126 * i) / SCAN_CHANNELS;
    r->setChannel(ch);
    int hits = 0;
    for (int j = 0; j < samplesPerChannel; j++) {
      r->startListening();
      delayMicroseconds(100);
      r->stopListening();
      if (r->testRPD()) {
        hits++;
      }
    }
    int pct = (hits * 100) / samplesPerChannel;
    if (pct > maxPct) {
      maxPct = pct;
    }
  }

  byte drawHeight = map(constrain(maxPct, 0, 64), 0, 64, 0, 63);
  for (int count = 127; count > 0; count--) {
    sensorArray[count] = sensorArray[count - 1];
  }
  sensorArray[0] = drawHeight;

  // Original frame with 10px ruler ticks and dots
  u8g2.drawLine(0, 0, 0, 63);
  u8g2.drawLine(127, 0, 127, 63);

  for (byte count = 0; count < 64; count += 10) {
    u8g2.drawLine(127, count, 122, count);
    u8g2.drawLine(0, count, 5, count);
  }

  for (byte count = 10; count < 127; count += 10) {
    u8g2.drawPixel(count, 0);
    u8g2.drawPixel(count, 63);
  }

  // Right-to-left scrolling graph
  if (maxPct > 0) {
    setPixelColor(12, 0, 12); // dim purple activity pulse
  } else {
    setPixelColor(0, 0, 0);
  }

  for (byte count = 0; count < 127; count++) {
    if (sensorArray[count] > 0) {
      u8g2.drawLine(127 - count, 63, 127 - count, 63 - sensorArray[count]);
    }
  }

  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.setCursor(12, 12);
  u8g2.print("[");
  u8g2.print(maxPct);
  u8g2.print("]");

  u8g2.sendBuffer();
}

// Original-style 128-channel passive Spectrum Analyzer
void runAnalyzerFrame() {
  if (!rpdInitialized) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(10, 30, "No nRF24 Detected");
    u8g2.setFont(u8g2_font_5x8_tr);
    u8g2.drawStr(10, 46, "Check SPI / 3.3V");
    u8g2.sendBuffer();
    return;
  }

  RF24* r = getActiveRxRadio();
  memset(analyzerValues, 0, sizeof(analyzerValues));
  setPixelColor(10, 0, 10);

  const int passes = 12;
  for (int n = 0; n < passes; n++) {
    for (int ch = 0; ch < ANALYZER_CHANNELS; ch++) {
      r->setChannel(ch > 125 ? 125 : ch);
      r->startListening();
      delayMicroseconds(128);
      r->stopListening();
      if (r->testRPD()) {
        analyzerValues[ch]++;
      }
    }
  }
  setPixelColor(0, 0, 0);

  u8g2.clearBuffer();
  for (int i = 0; i < ANALYZER_CHANNELS; i++) {
    int h = analyzerValues[i] * 5;
    if (h > 53) h = 53;
    if (h > 0) {
      u8g2.drawVLine(i, 53 - h, h);
    }
  }

  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.setCursor(0, 64);
  u8g2.print("1...5...10...25..50...80...128");
  u8g2.sendBuffer();
}

// WiFi scan state
int wifiCount = -1;
int wifiSel = 0;
int wifiScroll = 0;
bool wifiDetail = false;

void runWifiScan() {
  wifiDetail = false;
  wifiSel = 0;
  wifiScroll = 0;

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(10, 30, "Scanning WiFi...");
  u8g2.sendBuffer();
  setPixelColor(0, 0, 15);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(50);
  wifiCount = WiFi.scanNetworks(/*async=*/false, /*show_hidden=*/false);
  setPixelColor(0, 15, 0);
  Serial.print("[WIFI] Found ");
  Serial.print(wifiCount);
  Serial.println(" networks");
}

void drawWifiScreen() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tr);

  if (wifiCount <= 0) {
    u8g2.drawStr(0, 8, "WiFi Scan");
    u8g2.drawHLine(0, 10, 128);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(10, 32, "No networks found");
    u8g2.setFont(u8g2_font_5x8_tr);
    u8g2.drawStr(0, 62, "OK:Rescan  LEFT:Back");
    u8g2.sendBuffer();
    return;
  }

  if (wifiDetail) {
    String ssid = WiFi.SSID(wifiSel);
    if (ssid.length() == 0) ssid = "<hidden>";
    u8g2.drawStr(0, 8, "WiFi Details");
    u8g2.drawHLine(0, 10, 128);
    char buf[36];
    snprintf(buf, sizeof(buf), "SSID: %.18s", ssid.c_str());
    u8g2.drawStr(0, 22, buf);
    snprintf(buf, sizeof(buf), "RSSI: %d dBm", WiFi.RSSI(wifiSel));
    u8g2.drawStr(0, 32, buf);
    snprintf(buf, sizeof(buf), "CH: %d", WiFi.channel(wifiSel));
    u8g2.drawStr(0, 42, buf);
    snprintf(buf, sizeof(buf), "ENC: %s", WiFi.encryptionType(wifiSel) == WIFI_AUTH_OPEN ? "OPEN" : "SECURED");
    u8g2.drawStr(0, 52, buf);
    u8g2.drawStr(0, 63, "OK:Connect  LEFT:List");
  } else {
    char header[28];
    snprintf(header, sizeof(header), "WiFi (%d) OK:Info", wifiCount);
    u8g2.drawStr(0, 8, header);
    u8g2.drawHLine(0, 10, 128);
    for (int i = 0; i < 5; i++) {
      int idx = wifiScroll + i;
      if (idx >= wifiCount) break;
      String ssid = WiFi.SSID(idx);
      if (ssid.length() > 14) ssid = ssid.substring(0, 14);
      char line[32];
      snprintf(line, sizeof(line), "%c%-14s %3d", idx == wifiSel ? '>' : ' ', ssid.c_str(), WiFi.RSSI(idx));
      u8g2.drawStr(0, 20 + i * 9, line);
    }
    u8g2.drawStr(0, 63, "RIGHT:Rescan LEFT:Back");
  }
  u8g2.sendBuffer();
}

// BLE scan state
struct BleItem {
  String name;
  String addr;
  int rssi;
};
static const int MAX_BLE_ITEMS = 25;
BleItem bleItems[MAX_BLE_ITEMS];
int bleCount = 0;
int bleSel = 0;
int bleScroll = 0;
bool bleDetail = false;
bool bleInited = false;

void runBleScan() {
  bleDetail = false;
  bleSel = 0;
  bleScroll = 0;
  bleCount = 0;

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(10, 30, "Scanning BLE (4s)...");
  u8g2.sendBuffer();
  setPixelColor(0, 0, 15);

  if (!bleInited) {
    BLEDevice::init("");
    bleInited = true;
  }
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  scan->clearResults();
  BLEScanResults results = scan->start(4, false);
  int total = results.getCount();
  for (int i = 0; i < total && bleCount < MAX_BLE_ITEMS; i++) {
    BLEAdvertisedDevice dev = results.getDevice(i);
    String n = dev.getName().c_str();
    if (n.length() == 0) n = "Unnamed";
    bleItems[bleCount].name = n;
    bleItems[bleCount].addr = dev.getAddress().toString().c_str();
    bleItems[bleCount].rssi = dev.getRSSI();
    bleCount++;
  }
  scan->stop();
  setPixelColor(0, 15, 0);
  Serial.print("[BLE] Found ");
  Serial.print(bleCount);
  Serial.println(" devices");
}

void drawBleScreen() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tr);

  if (bleCount == 0) {
    u8g2.drawStr(0, 8, "BLE Scan");
    u8g2.drawHLine(0, 10, 128);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(12, 32, "No BLE devices");
    u8g2.setFont(u8g2_font_5x8_tr);
    u8g2.drawStr(0, 62, "OK:Rescan  LEFT:Back");
    u8g2.sendBuffer();
    return;
  }

  if (bleDetail) {
    u8g2.drawStr(0, 8, "BLE Details");
    u8g2.drawHLine(0, 10, 128);
    char buf[36];
    snprintf(buf, sizeof(buf), "Name: %.17s", bleItems[bleSel].name.c_str());
    u8g2.drawStr(0, 23, buf);
    snprintf(buf, sizeof(buf), "Addr: %s", bleItems[bleSel].addr.c_str());
    u8g2.drawStr(0, 35, buf);
    snprintf(buf, sizeof(buf), "RSSI: %d dBm", bleItems[bleSel].rssi);
    u8g2.drawStr(0, 47, buf);
    u8g2.drawStr(0, 63, "LEFT: List");
  } else {
    char header[28];
    snprintf(header, sizeof(header), "BLE (%d) OK:Info", bleCount);
    u8g2.drawStr(0, 8, header);
    u8g2.drawHLine(0, 10, 128);
    for (int i = 0; i < 5; i++) {
      int idx = bleScroll + i;
      if (idx >= bleCount) break;
      String nm = bleItems[idx].name;
      if (nm.length() > 14) nm = nm.substring(0, 14);
      char line[32];
      snprintf(line, sizeof(line), "%c%-14s %3d", idx == bleSel ? '>' : ' ', nm.c_str(), bleItems[idx].rssi);
      u8g2.drawStr(0, 20 + i * 9, line);
    }
    u8g2.drawStr(0, 63, "RIGHT:Rescan LEFT:Back");
  }
  u8g2.sendBuffer();
}

// Hardware Check screen
void drawHwCheckScreen() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tr);
  u8g2.drawStr(0, 7, "Hardware Check");
  u8g2.drawHLine(0, 9, 128);

  char line[32];
  snprintf(line, sizeof(line), "OLED: 0x%02X %s (21,22)", OLED_I2C_ADDR, checkOledAck() ? "OK" : "ERR");
  u8g2.drawStr(0, 19, line);

  snprintf(line, sizeof(line), "NRF-A (5,17):  %s", radioA_ok ? "OK" : "MISSING");
  u8g2.drawStr(0, 28, line);

  snprintf(line, sizeof(line), "NRF-B (%d,%d): %s", radioB_ce, radioB_csn, radioB_ok ? "OK" : "MISSING");
  u8g2.drawStr(0, 37, line);

  snprintf(line, sizeof(line), "NRF-C (15,2):  %s", radioC_ok ? "OK" : "MISSING");
  u8g2.drawStr(0, 46, line);

  if (!radioB_ok) {
    snprintf(line, sizeof(line), "B MISO=0x%02X BTN:%d%d%d%d%d",
             radioB_rawStatus,
             !digitalRead(BTN_UP_PIN),
             !digitalRead(BTN_OK_PIN),
             !digitalRead(BTN_DOWN_PIN),
             !digitalRead(BTN_RIGHT_PIN),
             !digitalRead(BTN_LEFT_PIN));
  } else {
    snprintf(line, sizeof(line), "BTN U%d O%d D%d R%d L%d",
             !digitalRead(BTN_UP_PIN),
             !digitalRead(BTN_OK_PIN),
             !digitalRead(BTN_DOWN_PIN),
             !digitalRead(BTN_RIGHT_PIN),
             !digitalRead(BTN_LEFT_PIN));
  }
  u8g2.drawStr(0, 55, line);

  u8g2.drawStr(0, 63, "OK:Re-test  LEFT:Back");
  u8g2.sendBuffer();
}

// About screen
void drawAboutScreen() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB10_tr);
  int16_t titleW = u8g2.getUTF8Width("nRF-BOX v2.5.0");
  u8g2.setCursor((128 - titleW) / 2, 18);
  u8g2.print("nRF-BOX v2.5.0");

  u8g2.setFont(u8g2_font_ncenB08_tr);
  int16_t nameW = u8g2.getUTF8Width("AIDEN");
  u8g2.setCursor((128 - nameW) / 2, 34);
  u8g2.print("AIDEN");

  char line[32];
  snprintf(line, sizeof(line), "NRF A:%s B:%s C:%s",
           radioA_ok ? "OK" : "--",
           radioB_ok ? "OK" : "--",
           radioC_ok ? "OK" : "--");
  u8g2.setFont(u8g2_font_6x10_tf);
  int16_t nrfW = u8g2.getUTF8Width(line);
  u8g2.setCursor((128 - nrfW) / 2, 49);
  u8g2.print(line);

  u8g2.setFont(u8g2_font_5x8_tr);
  u8g2.drawStr(22, 62, "OK / LEFT: Back");
  u8g2.sendBuffer();
}

// Settings screen
int settingsIndex = 0;

void drawSettingsScreen() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 10, "Settings");
  u8g2.drawHLine(0, 12, 128);

  char line[32];
  snprintf(line, sizeof(line), "%c NeoPixel: %s",
           settingsIndex == 0 ? '>' : ' ',
           neoPixelActive ? "ON" : "OFF");
  u8g2.drawStr(0, 28, line);

  int pct = map(oledBrightness, 0, 255, 0, 100);
  pct = ((pct + 5) / 10) * 10;
  snprintf(line, sizeof(line), "%c Bright:   %d%%",
           settingsIndex == 1 ? '>' : ' ',
           pct);
  u8g2.drawStr(0, 40, line);

  snprintf(line, sizeof(line), "%c PIN Lock: %s",
           settingsIndex == 2 ? '>' : ' ',
           secOledPinLock ? "ON" : "OFF");
  u8g2.drawStr(0, 52, line);

  u8g2.setFont(u8g2_font_5x8_tr);
  u8g2.drawStr(0, 63, "OK:Toggle  LEFT:Back");
  u8g2.sendBuffer();
}

// Desk Clock & Pocket OS Live Telemetry HUD
void drawClockScreen() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_5x8_tr);

  char top[32];
  if (WiFi.status() == WL_CONNECTED) {
    snprintf(top, sizeof(top), "WIFI:%s TG:%s", WiFi.localIP().toString().c_str(), tgEnabled ? "ON" : "--");
  } else {
    snprintf(top, sizeof(top), "AIDEN OS v4  TG:%s", tgEnabled ? "WAIT" : "OFF");
  }
  u8g2.drawStr(0, 7, top);
  u8g2.drawHLine(0, 9, 128);

  struct tm tmNow;
  char clk[16];
  if (getLocalTime(&tmNow, 5)) {
    snprintf(clk, sizeof(clk), "%02d:%02d:%02d", tmNow.tm_hour, tmNow.tm_min, tmNow.tm_sec);
  } else {
    unsigned long sec = millis() / 1000UL;
    snprintf(clk, sizeof(clk), "%02lu:%02lu:%02lu", (sec / 3600UL) % 24UL, (sec / 60UL) % 60UL, sec % 60UL);
  }
  u8g2.setFont(u8g2_font_ncenB18_tr);
  int16_t cw = u8g2.getUTF8Width(clk);
  u8g2.drawStr((128 - cw) / 2, 34, clk);

  u8g2.setFont(u8g2_font_5x8_tr);
  uint32_t freeK = vaultMounted ? (uint32_t)((LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024) : 0;
  char mid[34];
  snprintf(mid, sizeof(mid), "Vault:%d (%luK free)", vaultClipCount, (unsigned long)freeK);
  u8g2.drawStr(0, 48, mid);

  char bot[34];
  snprintf(bot, sizeof(bot), "RF A:%s C:%s  MSG:%d",
           radioA_ok ? "OK" : "--", radioC_ok ? "OK" : "--", tgUnreadCount);
  u8g2.drawStr(0, 60, bot);
  u8g2.sendBuffer();
}

// Passive 2.4 GHz Cleanest-Channel RF Radar (using working Radio A/C RX only)
void runRfRadarFrame() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  if (!rpdInitialized) {
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(10, 30, "No nRF24 Detected");
    u8g2.sendBuffer();
    return;
  }
  RF24* r = getActiveRxRadio();
  int bestCh = 1;
  int bestScore = 999;
  int scores[13];
  for (int ch = 1; ch <= 13; ch++) {
    int nrfCenter = 12 + (ch - 1) * 5;
    int hits = 0;
    for (int off = -2; off <= 2; off++) {
      r->setChannel(constrain(nrfCenter + off, 0, 125));
      for (int s = 0; s < 5; s++) {
        r->startListening();
        delayMicroseconds(110);
        r->stopListening();
        if (r->testRPD()) hits++;
      }
    }
    scores[ch - 1] = hits;
    if (hits < bestScore) { bestScore = hits; bestCh = ch; }
  }

  u8g2.setFont(u8g2_font_5x8_tr);
  char hdr[32];
  snprintf(hdr, sizeof(hdr), "RF RADAR  BEST CH:%d", bestCh);
  u8g2.drawStr(0, 7, hdr);
  u8g2.drawHLine(0, 9, 128);

  for (int i = 0; i < 13; i++) {
    int x = 4 + i * 9;
    int h = constrain(scores[i] * 2, 2, 38);
    u8g2.drawBox(x, 51 - h, 6, h);
    if ((i + 1) == bestCh) {
      u8g2.drawTriangle(x + 3, 12, x, 16, x + 6, 16);
    }
  }
  u8g2.drawStr(0, 62, "1  3  5  7  9 11 13 L:Bk");
  u8g2.sendBuffer();
}

// Smooth 60 FPS Eased Graphical Icon Menu
void drawMenuOffset(int yOff) {
  int prev = (menuIndex - 1 + MENU_COUNT) % MENU_COUNT;
  int next = (menuIndex + 1) % MENU_COUNT;

  u8g2.clearBuffer();
  u8g2.drawXBMP(0, 22, 128, 21, bitmap_item_sel_outline);

  u8g2.setFont(u8g_font_7x14);
  u8g2.drawStr(25, 15 + yOff, MENU_ITEMS[prev]);
  u8g2.drawXBMP(4, 2 + yOff, 16, 16, MENU_ICONS[prev]);

  u8g2.setFont(u8g_font_7x14B);
  u8g2.drawStr(25, 37 + yOff, MENU_ITEMS[menuIndex]);
  u8g2.drawXBMP(4, 24 + yOff, 16, 16, MENU_ICONS[menuIndex]);

  u8g2.setFont(u8g_font_7x14);
  u8g2.drawStr(25, 59 + yOff, MENU_ITEMS[next]);
  u8g2.drawXBMP(4, 46 + yOff, 16, 16, MENU_ICONS[next]);

  u8g2.drawXBMP(128 - 8, 0, 8, 64, bitmap_scrollbar_background);
  int barH = max(5, 64 / MENU_COUNT);
  u8g2.drawBox(125, (64 * menuIndex) / MENU_COUNT, 3, barH);
  u8g2.sendBuffer();
}

void drawMenuAnimated(int dir) {
  const int steps[4] = { 10, 5, 2, 0 };
  for (int i = 0; i < 4; i++) {
    drawMenuOffset(dir * steps[i]);
  }
}

// Original nRFBox graphical icon + outline + scrollbar menu
void drawMenu() {
  int prev = (menuIndex - 1 + MENU_COUNT) % MENU_COUNT;
  int next = (menuIndex + 1) % MENU_COUNT;

  u8g2.clearBuffer();
  u8g2.drawXBMP(0, 22, 128, 21, bitmap_item_sel_outline);

  u8g2.setFont(u8g_font_7x14);
  u8g2.drawStr(25, 15, MENU_ITEMS[prev]);
  u8g2.drawXBMP(4, 2, 16, 16, MENU_ICONS[prev]);

  u8g2.setFont(u8g_font_7x14B);
  u8g2.drawStr(25, 37, MENU_ITEMS[menuIndex]);
  u8g2.drawXBMP(4, 24, 16, 16, MENU_ICONS[menuIndex]);

  u8g2.setFont(u8g_font_7x14);
  u8g2.drawStr(25, 59, MENU_ITEMS[next]);
  u8g2.drawXBMP(4, 46, 16, 16, MENU_ICONS[next]);

  u8g2.drawXBMP(128 - 8, 0, 8, 64, bitmap_scrollbar_background);
  u8g2.drawBox(125, (64 * menuIndex) / MENU_COUNT, 3, 64 / MENU_COUNT);
  u8g2.sendBuffer();
}

// Safe clipped drawing helpers (prevents unsigned wrap when zoomed past screen edges)
static inline void drawClippedPixel(int x, int y) {
  if ((unsigned)x < 128 && (unsigned)y < 64) {
    u8g2.drawPixel(x, y);
  }
}

static inline void drawClippedVLine(int x, int y0, int y1) {
  if ((unsigned)x >= 128) return;
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
  if (y1 < 0 || y0 >= 64) return;
  if (y0 < 0) y0 = 0;
  if (y1 > 63) y1 = 63;
  u8g2.drawVLine(x, y0, y1 - y0 + 1);
}

static void drawClippedDisc(int cx, int cy, int r) {
  if (r <= 0) { drawClippedPixel(cx, cy); return; }
  int r2 = r * r;
  for (int dx = -r; dx <= r; dx++) {
    int h = (int)sqrtf((float)(r2 - dx * dx));
    drawClippedVLine(cx + dx, cy - h, cy + h);
  }
}

// Draw a fierce almond eye with vertical pupil + glint; side = -1 (left), +1 (right)
static void drawPredatorEye(float cx, float cy, float halfW, float halfH, float openness, int side) {
  int xStart = (int)floorf(cx - halfW);
  int xEnd   = (int)ceilf(cx + halfW);
  float openH = halfH * openness;

  if (openH < 0.8f) {
    // Closed eyelid slit line
    u8g2.setDrawColor(1);
    for (int x = xStart; x <= xEnd; x++) {
      float nx = (x - cx) / (halfW > 0.1f ? halfW : 1.0f);
      if (nx < -1.0f || nx > 1.0f) continue;
      int tilt = (int)(nx * (-side) * (halfW * 0.16f));
      drawClippedVLine(x, (int)cy + tilt, (int)cy + tilt + 1);
    }
    return;
  }

  // 1) White glowing sclera
  u8g2.setDrawColor(1);
  for (int x = xStart; x <= xEnd; x++) {
    float nx = (x - cx) / halfW;
    if (nx < -1.0f || nx > 1.0f) continue;
    float shape = 1.0f - nx * nx; // smooth parabolic almond curve
    float tilt  = nx * (-side) * (halfW * 0.18f); // fierce inward brow angle
    int yTop = (int)roundf(cy + tilt - openH * shape);
    int yBot = (int)roundf(cy + tilt + openH * shape * 0.88f);
    drawClippedVLine(x, yTop, yBot);
  }

  // 2) Dark iris & sharp vertical slit pupil (carved out in black)
  if (openness > 0.18f) {
    u8g2.setDrawColor(0);
    float pupilW = fmaxf(1.5f, halfW * 0.22f);
    float pupilH = openH * 0.82f;
    float pxCenter = cx - side * (halfW * 0.08f); // focused dead ahead
    for (int x = (int)(pxCenter - pupilW); x <= (int)(pxCenter + pupilW); x++) {
      float pnx = (x - pxCenter) / pupilW;
      if (pnx < -1.0f || pnx > 1.0f) continue;
      float pShape = sqrtf(fmaxf(0.0f, 1.0f - pnx * pnx));
      int py0 = (int)roundf(cy - pupilH * pShape);
      int py1 = (int)roundf(cy + pupilH * pShape);
      drawClippedVLine(x, py0, py1);
    }

    // 3) Bright eye catchlight glint
    u8g2.setDrawColor(1);
    int glintR = (halfW > 18.0f) ? 2 : 1;
    drawClippedDisc((int)(pxCenter - pupilW * 0.45f), (int)(cy - openH * 0.28f), glintR);
  }
  u8g2.setDrawColor(1);
}

static void drawTeardrop(int x, int y, int r) {
  drawClippedDisc(x, y, r);
  // Tapered dripping tail above the drop
  for (int dy = 1; dy <= r * 2 + 2; dy++) {
    int half = (r * (r * 2 + 2 - dy)) / (r * 2 + 2);
    for (int dx = -half; dx <= half; dx++) {
      drawClippedPixel(x + dx, y - dy);
    }
  }
}

static inline bool skipIntroRequested() {
  return (digitalRead(BTN_OK_PIN) == LOW || digitalRead(BTN_LEFT_PIN) == LOW || Serial.available() > 0);
}

void playAidenIntro() {
  const uint32_t FRAME_US = 16667; // 60 FPS (16.67 ms per frame)

  u8g2.setFont(u8g2_font_ncenB18_tr);
  const char* word = "AIDEN";
  int16_t wordW = u8g2.getUTF8Width(word);
  int16_t wordX = (128 - wordW) / 2;
  int16_t wordY = 41;

  // =========================================================================
  // PHASE 1: Glowing eyes moving toward camera & closing (~1.6s @ 60 FPS)
  // =========================================================================
  const int EYE_FRAMES = 96;
  for (int f = 0; f < EYE_FRAMES; f++) {
    if (skipIntroRequested()) return;
    uint32_t t0 = micros();
    float t = (float)f / (float)(EYE_FRAMES - 1);

    // Exponential rush toward the viewer
    float zoom = 0.28f + 2.05f * (t * t * t * 0.75f + t * 0.25f);
    float sep   = 11.0f + 26.0f * zoom * 0.55f;
    float halfW = 7.5f * zoom;
    float halfH = 4.6f * zoom;

    // Blink mid-approach, widen close-up, then close tightly before blood splash
    float openness = 1.0f;
    if (t < 0.15f) {
      openness = t / 0.15f; // eyes open in the dark
    } else if (t > 0.38f && t < 0.52f) {
      float bt = fabsf((t - 0.45f) / 0.07f); // quick menacing blink
      openness = 0.12f + 0.88f * bt;
    } else if (t > 0.72f) {
      // Eyes slowly close as they reach right in front of the screen
      float ct = (t - 0.72f) / 0.28f;
      openness = fmaxf(0.0f, 1.0f - ct * ct * (3.0f - 2.0f * ct));
    }

    // Subtle heartbeat / rush tremor as eyes get close
    int shakeX = (t > 0.55f && t < 0.85f) ? ((f % 2 == 0) ? 1 : -1) : 0;
    int shakeY = (t > 0.60f && t < 0.85f) ? (((f / 2) % 2 == 0) ? 1 : 0) : 0;

    u8g2.clearBuffer();
    drawPredatorEye(64.0f - sep + shakeX, 32.0f + shakeY, halfW, halfH, openness, -1);
    drawPredatorEye(64.0f + sep + shakeX, 32.0f + shakeY, halfW, halfH, openness, +1);
    u8g2.sendBuffer();

    while ((micros() - t0) < FRAME_US) { yield(); }
  }

  // =========================================================================
  // PHASE 2: Sudden blood spill / splatter onto the screen (~0.65s @ 60 FPS)
  // =========================================================================
  struct Splat {
    float x, y, vx, vy, r, streak;
  };
  Splat splats[22];
  uint32_t seed = 0xA1DE2026;
  auto nextRand = [&]() -> float {
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (seed & 0xFFFF) / 65535.0f;
  };

  for (int i = 0; i < 22; i++) {
    float ang = nextRand() * 6.2831853f;
    float spd = 1.2f + nextRand() * 4.8f;
    splats[i].x = 64.0f + (nextRand() - 0.5f) * 18.0f;
    splats[i].y = 32.0f + (nextRand() - 0.5f) * 10.0f;
    splats[i].vx = cosf(ang) * spd * 1.35f;
    splats[i].vy = sinf(ang) * spd * 0.85f;
    splats[i].r  = 2.0f + nextRand() * 7.5f;
    splats[i].streak = 0.0f;
  }

  const int SPLAT_FRAMES = 38;
  for (int f = 0; f < SPLAT_FRAMES; f++) {
    if (skipIntroRequested()) return;
    uint32_t t0 = micros();
    u8g2.clearBuffer();
    u8g2.setDrawColor(1);

    // Initial impact slash flash on first 5 frames
    if (f < 5) {
      for (int k = -2; k <= 2; k++) {
        u8g2.drawLine(0, 56 + k, 127, 8 + k);
      }
    }

    // Splatter bursts outward, hits glass, expands & starts streaking down
    for (int i = 0; i < 22; i++) {
      if (f < 10) {
        splats[i].x += splats[i].vx;
        splats[i].y += splats[i].vy;
        splats[i].vx *= 0.82f;
        splats[i].vy *= 0.82f;
      } else {
        splats[i].streak += (0.45f + (i % 5) * 0.22f);
      }
      int sx = (int)splats[i].x;
      int sy = (int)splats[i].y;
      int sr = (int)(splats[i].r + (f > 8 ? (f - 8) * 0.28f : 0.0f));
      drawClippedDisc(sx, sy, sr);

      // Viscous streak running down from each blood splat
      int streakLen = (int)splats[i].streak;
      if (streakLen > 0) {
        int sw = sr > 3 ? (sr / 2) : 1;
        for (int dx = -sw; dx <= sw; dx++) {
          drawClippedVLine(sx + dx, sy, sy + streakLen);
        }
        drawClippedDisc(sx, sy + streakLen, sw);
      }
    }

    // Top blood surge flooding the screen at end of splatter
    if (f > 14) {
      int floodY = ((f - 14) * 68) / (SPLAT_FRAMES - 15);
      for (int x = 0; x < 128; x++) {
        int wave = (int)(sinf(x * 0.14f + f * 0.2f) * 5.0f + cosf(x * 0.31f) * 3.0f);
        drawClippedVLine(x, 0, floodY + wave);
      }
    }

    u8g2.sendBuffer();
    while ((micros() - t0) < FRAME_US) { yield(); }
  }

  // =========================================================================
  // PHASE 3: Blood pours & drips off screen, leaving ONLY "AIDEN" (~2.3s)
  // =========================================================================
  float colTop[128];
  float colBot[128];
  float colSpeed[128];

  for (int x = 0; x < 128; x++) {
    // Organic viscous blood tendrils across all 128 columns
    float wave = sinf(x * 0.11f) * 7.0f + cosf(x * 0.27f) * 5.0f + sinf(x * 0.53f) * 3.0f;
    colTop[x]   = -18.0f - fabsf(wave) * 1.4f;
    colBot[x]   = 64.0f + 10.0f + wave;
    colSpeed[x] = 0.72f + (sinf(x * 0.19f + 1.2f) + 1.0f) * 0.26f;
  }

  // Detached falling blood drops
  struct Drop {
    float x, y, vy;
    int r;
    bool active;
  };
  Drop drops[12];
  for (int i = 0; i < 12; i++) {
    drops[i].x = 12.0f + i * 9.5f;
    drops[i].y = -10.0f - (i % 4) * 14.0f;
    drops[i].vy = 0.8f + (i % 3) * 0.35f;
    drops[i].r = (i % 3 == 0) ? 3 : 2;
    drops[i].active = true;
  }

  // 5 final drops that drip directly off the letters of "AIDEN"
  Drop letterDrops[5];
  for (int i = 0; i < 5; i++) {
    letterDrops[i].x = wordX + 8 + i * ((wordW - 14) / 4.0f);
    letterDrops[i].y = wordY + 1;
    letterDrops[i].vy = 0.0f;
    letterDrops[i].r = 2;
    letterDrops[i].active = false;
  }

  const int DRIP_FRAMES = 140;
  for (int f = 0; f < DRIP_FRAMES; f++) {
    if (skipIntroRequested()) return;
    uint32_t t0 = micros();
    u8g2.clearBuffer();

    // 1) Draw "AIDEN" underneath so the draining blood reveals it on screen
    u8g2.setDrawColor(1);
    u8g2.setFont(u8g2_font_ncenB18_tr);
    u8g2.drawStr(wordX, wordY, word);

    // 2) Update & draw draining viscous blood curtain
    for (int x = 0; x < 128; x++) {
      colTop[x] += colSpeed[x] * 1.12f;
      colBot[x] += colSpeed[x] * 1.38f;

      int y0 = (int)colTop[x];
      int y1 = (int)colBot[x];
      if (y0 < 64 && y1 >= 0 && y1 >= y0) {
        // Carve a 2px black separator right above the draining top edge
        // so "AIDEN" pops cleanly out of the receding blood sheet
        u8g2.setDrawColor(0);
        drawClippedVLine(x, y0 - 2, y0 - 1);

        u8g2.setDrawColor(1);
        drawClippedVLine(x, y0, y1);
      }
    }

    // 3) Detached falling blood drops with gravity
    u8g2.setDrawColor(1);
    for (int i = 0; i < 12; i++) {
      if (!drops[i].active) continue;
      drops[i].vy += 0.11f;
      drops[i].y  += drops[i].vy;
      if (drops[i].y > 0 && drops[i].y < 72) {
        drawTeardrop((int)drops[i].x, (int)drops[i].y, drops[i].r);
      }
      if (drops[i].y >= 74) {
        drops[i].active = false;
      }
    }

    // 4) Final blood drops beading & falling off the letters of "AIDEN"
    for (int i = 0; i < 5; i++) {
      int triggerFrame = 62 + i * 11;
      if (f == triggerFrame) {
        letterDrops[i].active = true;
        letterDrops[i].vy = 0.15f;
      }
      if (letterDrops[i].active) {
        if (f < triggerFrame + 10) {
          // Bead swelling under the letter before detaching
          letterDrops[i].y += 0.18f;
        } else {
          // Detach and fall off the bottom of the screen
          letterDrops[i].vy += 0.16f;
          letterDrops[i].y  += letterDrops[i].vy;
        }
        if (letterDrops[i].y < 72) {
          drawTeardrop((int)letterDrops[i].x, (int)letterDrops[i].y, letterDrops[i].r);
        } else {
          letterDrops[i].active = false;
        }
      }
    }

    u8g2.sendBuffer();
    while ((micros() - t0) < FRAME_US) { yield(); }
  }

  // =========================================================================
  // PHASE 4: Only "AIDEN" left clean on pitch-black screen (2 seconds)
  // =========================================================================
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_ncenB18_tr);
  u8g2.drawStr(wordX, wordY, word);
  u8g2.sendBuffer();
  unsigned long holdStart = millis();
  while (millis() - holdStart < 2000) {
    if (skipIntroRequested()) return;
    delay(10);
  }
}

void setup() {
  Serial.setRxBufferSize(4096);
  Serial.begin(921600);
  delay(400);
  Serial.println();
  Serial.println("========================================");
  Serial.println("nRF-BOX v2.5.0 - AIDEN (Passive UI)");
  Serial.println("========================================");

  // Initialize buttons
  pinMode(BTN_UP_PIN, INPUT_PULLUP);
  pinMode(BTN_OK_PIN, INPUT_PULLUP);
  pinMode(BTN_DOWN_PIN, INPUT_PULLUP);
  pinMode(BTN_RIGHT_PIN, INPUT_PULLUP);
  pinMode(BTN_LEFT_PIN, INPUT_PULLUP);

  // Load & validate EEPROM settings (prevents zero-contrast blank OLED)
  EEPROM.begin(EEPROM_SIZE);
  uint8_t rawNeo = EEPROM.read(EEPROM_ADDR_NEOPIXEL);
  uint8_t rawBright = EEPROM.read(EEPROM_ADDR_BRIGHT);
  Serial.print("[EEPROM] raw neo=");
  Serial.print(rawNeo);
  Serial.print(" raw bright=");
  Serial.println(rawBright);

  neoPixelActive = (rawNeo == 0xFF) ? true : (rawNeo != 0);
  if (rawBright == 0 || rawBright == 0xFF || rawBright < MIN_OLED_CONTRAST) {
    oledBrightness = DEFAULT_OLED_BRIGHT;
    EEPROM.write(EEPROM_ADDR_BRIGHT, oledBrightness);
    EEPROM.write(EEPROM_ADDR_NEOPIXEL, neoPixelActive ? 1 : 0);
    EEPROM.commit();
    Serial.println("[EEPROM] Fixed invalid/zero OLED brightness -> 255");
  } else {
    oledBrightness = rawBright;
  }

  // Initialize NeoPixel
  pixel.begin();
  setPixelColor(0, 0, 15);

  // Initialize SPI and probe all 3 radios passively
  setSpiIdle();
  SPI.begin(SPI_SCK_PIN, SPI_MISO_PIN, SPI_MOSI_PIN);
  delay(20);
  refreshRadios();

  // Probe highest reliable I2C speed for smooth 60 FPS intro: 800k -> 400k -> 100k
  const uint32_t candidateClocks[] = { 800000, 400000, OLED_I2C_CLOCK };
  uint32_t selectedClock = OLED_I2C_CLOCK;
  oledAckOk = false;
  for (size_t i = 0; i < 3; i++) {
    Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN, candidateClocks[i]);
    Wire.setTimeOut(50);
    delay(10);
    if (checkOledAck()) {
      selectedClock = candidateClocks[i];
      oledAckOk = true;
      break;
    }
    Wire.end();
  }
  Serial.print("[OLED] I2C ACK on (21,22) 0x3C @ ");
  Serial.print(selectedClock / 1000);
  Serial.print("kHz: ");
  Serial.println(oledAckOk ? "OK" : "FAIL");

  u8g2.setI2CAddress(OLED_I2C_ADDR << 1);
  u8g2.setBusClock(selectedClock);
  u8g2.begin();
  u8g2.setPowerSave(0);
  applyOledContrast(oledBrightness);
  u8g2.setBitmapMode(1);

  Serial.print("[OLED] Initialized contrast=");
  Serial.println(oledBrightness);

  // Mount LittleFS Private Video Vault, Security Core, Telegram Bot & LAN Companion
  initSecurityCore();
  initAidvVault(onAidvPlayFromSerial, onAidvTransferDone);
  initLanCompanion(onAidvPlayFromSerial, onLanLiveFrame);
  initTelegramBot(onTgBossLock, onTgPlayClip, buildLanTextSummary);

  // 60 FPS Eyes -> Blood Splatter -> Dripping Blood -> "AIDEN" intro
  Serial.println("[INTRO] Starting 60fps AIDEN intro...");
  playAidenIntro();

  setPixelColor(0, 18, 0);
  drawMenu();
  Serial.println("[BOOT] AIDEN intro complete. Menu ready.");
}

unsigned long lastDrawMs = 0;

void loop() {
  // Always service USB Serial vault protocol (921600 baud), Wi-Fi Phone Hub, and Telegram Bot
  handleAidvSerial();
  handleLanServer();
  if (aidvUploading) return;
  tickTelegramBot(playActive || currentScreen == SCR_LIVE || lanScanning);
  drawTelegramPopupIfActive();

  bool up    = pressedEdge(btnUp);
  bool down  = pressedEdge(btnDown);
  bool ok    = pressedEdge(btnOk);
  bool right = pressedEdge(btnRight);
  bool left  = pressedEdge(btnLeft);

  switch (currentScreen) {
    case SCR_MENU:
      if (up) {
        menuIndex = (menuIndex - 1 + MENU_COUNT) % MENU_COUNT;
        drawMenuAnimated(-1);
      } else if (down) {
        menuIndex = (menuIndex + 1) % MENU_COUNT;
        drawMenuAnimated(1);
      } else if (ok || right) {
        if (menuIndex == 0) {
          currentScreen = SCR_BLE_REMOTE;
          startBleRemote();
          drawBleRemoteScreen();
        } else if (menuIndex == 1) {
          currentScreen = SCR_CLOCK;
          drawClockScreen();
        } else if (menuIndex == 2) {
          currentScreen = SCR_LAN_HUB;
          lanHubMenuIdx = 0;
          drawLanHubScreen();
        } else if (menuIndex == 3) {
          currentScreen = SCR_RF_RADAR;
          enterRpdMode();
        } else if (menuIndex == 4) {
          currentScreen = SCR_SCANNER;
          enterRpdMode();
        } else if (menuIndex == 5) {
          currentScreen = SCR_ANALYZER;
          enterRpdMode();
        } else if (menuIndex == 6) {
          currentScreen = SCR_BLE;
          runBleScan();
          drawBleScreen();
        } else if (menuIndex == 7) {
          currentScreen = SCR_WIFI;
          runWifiScan();
          drawWifiScreen();
        } else if (menuIndex == 8) {
          currentScreen = SCR_HWCHECK;
          refreshRadios();
          drawHwCheckScreen();
        } else if (menuIndex == 9) {
          aboutSecretIdx = 0;
          currentScreen = SCR_ABOUT;
          drawAboutScreen();
        } else if (menuIndex == 10) {
          currentScreen = SCR_SETTINGS;
          drawSettingsScreen();
        }
      }
      break;

    case SCR_BLE_REMOTE:
      if (left) {
        stopBleRemote();
        currentScreen = SCR_MENU;
        drawMenu();
      } else if (ok) {
        if (bleRemoteMode == 0) {
          sendHidKey(HID_KEY_PLAY_PAUSE, "Sent: Play/Pause");
        } else {
          setPixelColor(20, 20, 20);
          sendHidKey(HID_KEY_VOL_UP, "Snap: Shutter!");
          setPixelColor(0, 18, 0);
        }
        drawBleRemoteScreen();
      } else if (up) {
        sendHidKey(HID_KEY_VOL_UP, "Sent: Vol+");
        drawBleRemoteScreen();
      } else if (down) {
        sendHidKey(HID_KEY_VOL_DOWN, "Sent: Vol-");
        drawBleRemoteScreen();
      } else if (right) {
        if (bleRemoteMode == 0 && bleHidConnected) {
          sendHidKey(HID_KEY_NEXT_TRACK, "Sent: Next Track");
        } else {
          bleRemoteMode = (bleRemoteMode + 1) % 2;
          bleLastAction = bleRemoteMode ? "Camera Mode" : "Media Mode";
        }
        drawBleRemoteScreen();
      } else if (millis() - lastDrawMs >= 500) {
        lastDrawMs = millis();
        drawBleRemoteScreen();
      }
      break;

    case SCR_CLOCK:
      if (left || ok) {
        tgUnreadCount = 0;
        currentScreen = SCR_MENU;
        drawMenu();
      } else if (millis() - lastDrawMs >= 500) {
        lastDrawMs = millis();
        drawClockScreen();
      }
      break;

    case SCR_RF_RADAR:
      if (left || ok) {
        exitRpdMode();
        currentScreen = SCR_MENU;
        drawMenu();
      } else {
        runRfRadarFrame();
      }
      break;

    case SCR_SCANNER:
      if (left || ok) {
        exitRpdMode();
        currentScreen = SCR_MENU;
        drawMenu();
      } else {
        runScannerFrame();
      }
      break;

    case SCR_ANALYZER:
      if (left || ok) {
        exitRpdMode();
        currentScreen = SCR_MENU;
        drawMenu();
      } else {
        runAnalyzerFrame();
      }
      break;

    case SCR_BLE:
      if (left) {
        if (bleDetail) {
          bleDetail = false;
          drawBleScreen();
        } else {
          currentScreen = SCR_MENU;
          drawMenu();
        }
      } else if (right || (ok && bleCount == 0)) {
        runBleScan();
        drawBleScreen();
      } else if (bleCount > 0 && !bleDetail) {
        if (up && bleSel > 0) {
          bleSel--;
          if (bleSel < bleScroll) bleScroll = bleSel;
          drawBleScreen();
        } else if (down && bleSel < bleCount - 1) {
          bleSel++;
          if (bleSel >= bleScroll + 5) bleScroll = bleSel - 4;
          drawBleScreen();
        } else if (ok) {
          bleDetail = true;
          drawBleScreen();
        }
      }
      break;

    case SCR_WIFI:
      if (left) {
        if (wifiDetail) {
          wifiDetail = false;
          drawWifiScreen();
        } else {
          currentScreen = SCR_MENU;
          drawMenu();
        }
      } else if (wifiDetail && ok && wifiCount > 0) {
        String ssid = WiFi.SSID(wifiSel);
        if (WiFi.encryptionType(wifiSel) == WIFI_AUTH_OPEN) {
          u8g2.clearBuffer();
          u8g2.setFont(u8g2_font_6x10_tf);
          u8g2.drawStr(12, 32, "Connecting WiFi...");
          u8g2.sendBuffer();
          saveWifiCreds(ssid, "");
          connectWifiSta(ssid, "", 9000);
          startPhoneHub();
          currentScreen = SCR_LAN_HUB;
          drawLanHubScreen();
        } else {
          openWifiKeyboard(ssid);
          currentScreen = SCR_WIFI_KB;
          drawWifiKeyboard();
        }
      } else if (right || (ok && wifiCount <= 0)) {
        runWifiScan();
        drawWifiScreen();
      } else if (wifiCount > 0 && !wifiDetail) {
        if (up && wifiSel > 0) {
          wifiSel--;
          if (wifiSel < wifiScroll) wifiScroll = wifiSel;
          drawWifiScreen();
        } else if (down && wifiSel < wifiCount - 1) {
          wifiSel++;
          if (wifiSel >= wifiScroll + 5) wifiScroll = wifiSel - 4;
          drawWifiScreen();
        } else if (ok) {
          wifiDetail = true;
          drawWifiScreen();
        }
      }
      break;

    case SCR_WIFI_KB:
      if (up || down) {
        kbOnAction = !kbOnAction;
        drawWifiKeyboard();
      } else if (left) {
        if (kbOnAction) {
          kbActionIdx = (kbActionIdx + 3) % 4;
        } else {
          int len = (int)strlen(KB_SETS[kbSetIdx]);
          kbCharIdx = (kbCharIdx + len - 1) % len;
        }
        drawWifiKeyboard();
      } else if (right) {
        if (kbOnAction) {
          kbActionIdx = (kbActionIdx + 1) % 4;
        } else {
          int len = (int)strlen(KB_SETS[kbSetIdx]);
          kbCharIdx = (kbCharIdx + 1) % len;
        }
        drawWifiKeyboard();
      } else if (ok) {
        if (!kbOnAction) {
          size_t plen = strlen(kbPassword);
          if (plen + 1 < sizeof(kbPassword)) {
            kbPassword[plen] = KB_SETS[kbSetIdx][kbCharIdx];
            kbPassword[plen + 1] = '\0';
          }
          drawWifiKeyboard();
        } else if (kbActionIdx == 0) { // JOIN
          u8g2.clearBuffer();
          u8g2.setFont(u8g2_font_6x10_tf);
          u8g2.drawStr(12, 32, "Connecting WiFi...");
          u8g2.sendBuffer();
          saveWifiCreds(String(kbTargetSsid), String(kbPassword));
          bool okConn = connectWifiSta(String(kbTargetSsid), String(kbPassword), 9000);
          if (okConn) {
            registerLanRoutes();
            lanServer.begin();
            hubActive = true;
          } else {
            u8g2.clearBuffer();
            u8g2.setFont(u8g2_font_6x10_tf);
            u8g2.drawStr(18, 32, "Connect Failed!");
            u8g2.sendBuffer();
            delay(1200);
          }
          currentScreen = SCR_LAN_HUB;
          drawLanHubScreen();
        } else if (kbActionIdx == 1) { // DEL
          size_t plen = strlen(kbPassword);
          if (plen > 0) kbPassword[plen - 1] = '\0';
          drawWifiKeyboard();
        } else if (kbActionIdx == 2) { // aA#
          kbSetIdx = (kbSetIdx + 1) % 3;
          kbCharIdx = 0;
          drawWifiKeyboard();
        } else { // ESC
          currentScreen = SCR_WIFI;
          drawWifiScreen();
        }
      }
      break;

    case SCR_LAN_HUB:
      if (left) {
        currentScreen = SCR_MENU;
        drawMenu();
      } else if (up) {
        lanHubMenuIdx = (lanHubMenuIdx + 3) % 4;
        drawLanHubScreen();
      } else if (down) {
        lanHubMenuIdx = (lanHubMenuIdx + 1) % 4;
        drawLanHubScreen();
      } else if (ok || right) {
        if (lanHubMenuIdx == 0) {
          u8g2.clearBuffer();
          u8g2.setFont(u8g2_font_6x10_tf);
          u8g2.drawStr(10, 32, "Starting Hub...");
          u8g2.sendBuffer();
          startPhoneHub();
          drawLanHubScreen();
        } else if (lanHubMenuIdx == 1) {
          startSetupAp();
          drawLanHubScreen();
        } else if (lanHubMenuIdx == 2) {
          if (WiFi.status() != WL_CONNECTED) {
            u8g2.clearBuffer();
            u8g2.setFont(u8g2_font_6x10_tf);
            u8g2.drawStr(8, 28, "Connect WiFi First");
            u8g2.setFont(u8g2_font_5x8_tr);
            u8g2.drawStr(8, 44, "WiFi Scan -> Join");
            u8g2.sendBuffer();
            delay(1300);
            drawLanHubScreen();
          } else {
            startLanScan();
            currentScreen = SCR_LAN_SCAN;
            drawLanScanScreen();
          }
        } else {
          if (hubActive) stopPhoneHub();
          currentScreen = SCR_MENU;
          drawMenu();
        }
      }
      break;

    case SCR_LAN_SCAN:
      if (left) {
        lanScanning = false;
        currentScreen = SCR_LAN_HUB;
        drawLanHubScreen();
      } else if (!lanScanning && ok) {
        startLanScan();
        drawLanScanScreen();
      } else if (lanScanning) {
        stepLanScan();
        if (millis() - lastDrawMs >= 160 || !lanScanning) {
          lastDrawMs = millis();
          drawLanScanScreen();
        }
      }
      break;

    case SCR_LIVE:
      if (left) {
        // Instant Boss-Key Panic Hide + stop phone stream!
        pushRemoteCmd("stop");
        setVaultLed(0, 0, 0);
        currentScreen = SCR_SCANNER;
        enterRpdMode();
        runScannerFrame();
      } else if (ok) {
        pushRemoteCmd("toggle");
      } else if (right) {
        pushRemoteCmd("fwd10");
      } else if (down) {
        pushRemoteCmd("back10");
      } else if (up) {
        pushRemoteCmd("volup");
      }
      break;

    case SCR_HWCHECK:
      if (left) {
        currentScreen = SCR_MENU;
        drawMenu();
      } else if (ok || right) {
        refreshRadios();
        drawHwCheckScreen();
      } else if (millis() - lastDrawMs >= 150) {
        lastDrawMs = millis();
        drawHwCheckScreen();
      }
      break;

    case SCR_ABOUT:
      if (left || ok) {
        aboutSecretIdx = 0;
        currentScreen = SCR_MENU;
        drawMenu();
      } else if (up) {
        aboutSecretIdx = (aboutSecretIdx == 0 || aboutSecretIdx == 2) ? aboutSecretIdx + 1 : 1;
      } else if (down) {
        aboutSecretIdx = (aboutSecretIdx == 1) ? 2 : 0;
      } else if (right) {
        if (aboutSecretIdx == 3) {
          aboutSecretIdx = 0;
          if (secOledPinLock) {
            openPinKeypad();
            currentScreen = SCR_PIN_LOCK;
            drawPinKeypad();
          } else {
            loadVaultList();
            vaultActionModal = false;
            setVaultLed(0, 0, 0); // Stealth LED OFF in Vault
            currentScreen = SCR_VAULT;
            drawVaultScreen();
          }
        } else {
          aboutSecretIdx = 0;
        }
      }
      break;

    case SCR_PIN_LOCK: {
      int r = tickPinKeypad(up, down, ok, right, left);
      if (r == 1) {
        loadVaultList();
        vaultActionModal = false;
        setVaultLed(0, 0, 0);
        currentScreen = SCR_VAULT;
        drawVaultScreen();
      } else if (r == -1) {
        currentScreen = SCR_MENU;
        drawMenu();
      }
      break;
    }

    case SCR_VAULT:
      if (vaultActionModal) {
        if (up) {
          vaultActionIdx = (vaultActionIdx + 3) % 4;
          drawVaultScreen();
        } else if (down) {
          vaultActionIdx = (vaultActionIdx + 1) % 4;
          drawVaultScreen();
        } else if (left) {
          vaultActionModal = false;
          drawVaultScreen();
        } else if (ok || right) {
          vaultActionModal = false;
          if (vaultActionIdx == 0 && vaultClipCount > 0) {
            if (openPlayerClip(vaultClips[vaultSelIdx].name, false)) {
              currentScreen = SCR_PLAYER;
              renderPlayerFrame(true);
            }
          } else if (vaultActionIdx == 1 && vaultClipCount > 0) {
            deleteVaultClip(vaultClips[vaultSelIdx].name);
            drawVaultScreen();
          } else if (vaultActionIdx == 2) {
            wipeAllVaultClips();
            drawVaultScreen();
          } else {
            drawVaultScreen();
          }
        }
      } else {
        if (left) {
          closeThumbFile();
          setPixelColor(0, 18, 0);
          currentScreen = SCR_MENU;
          drawMenu();
        } else if (up && vaultClipCount > 0) {
          vaultSelIdx = (vaultSelIdx - 1 + vaultClipCount) % vaultClipCount;
          if (vaultSelIdx < vaultScroll) vaultScroll = vaultSelIdx;
          if (vaultSelIdx >= vaultScroll + 4) vaultScroll = vaultSelIdx - 3;
          drawVaultScreen();
        } else if (down && vaultClipCount > 0) {
          vaultSelIdx = (vaultSelIdx + 1) % vaultClipCount;
          if (vaultSelIdx >= vaultScroll + 4) vaultScroll = vaultSelIdx - 3;
          if (vaultSelIdx < vaultScroll) vaultScroll = vaultSelIdx;
          drawVaultScreen();
        } else if (ok && vaultClipCount > 0) {
          if (openPlayerClip(vaultClips[vaultSelIdx].name, true)) {
            currentScreen = SCR_PLAYER;
            renderPlayerFrame(true);
          }
        } else if (right && vaultClipCount > 0) {
          vaultActionModal = true;
          vaultActionIdx = 0;
          drawVaultScreen();
        } else if (vaultClipCount > 0) {
          unsigned long prevThumbFrame = thumbFrameIdx;
          updateVaultThumbnail();
          if (thumbFrameIdx != prevThumbFrame) {
            drawVaultScreen();
          }
        }
      }
      break;

    case SCR_PLAYER:
      if (left) {
        // Instant Boss-Key Panic Hide (<15 ms) -> live 2.4G Scanner!
        stopPlayer(true);
        setVaultLed(0, 0, 0);
        currentScreen = SCR_SCANNER;
        enterRpdMode();
        runScannerFrame();
      } else {
        tickPlayer(up, down, ok, right);
      }
      break;

    case SCR_SETTINGS:
      if (left) {
        currentScreen = SCR_MENU;
        drawMenu();
      } else if (up) {
        settingsIndex = (settingsIndex + 2) % 3;
        drawSettingsScreen();
      } else if (down) {
        settingsIndex = (settingsIndex + 1) % 3;
        drawSettingsScreen();
      } else if (ok || right) {
        if (settingsIndex == 0) {
          neoPixelActive = !neoPixelActive;
          EEPROM.write(EEPROM_ADDR_NEOPIXEL, neoPixelActive ? 1 : 0);
          EEPROM.commit();
          setPixelColor(0, 18, 0);
        } else if (settingsIndex == 1) {
          int pct = map(oledBrightness, 0, 255, 0, 100);
          pct = ((pct + 5) / 10) * 10;
          pct += 10;
          if (pct > 100) pct = 10; // clamp >= 10% so OLED never blanks out
          uint8_t nextVal = map(pct, 0, 100, 0, 255);
          applyOledContrast(nextVal);
          EEPROM.write(EEPROM_ADDR_BRIGHT, oledBrightness);
          EEPROM.commit();
          Serial.print("[SETTINGS] Brightness=");
          Serial.print(pct);
          Serial.print("% contrast=");
          Serial.println(oledBrightness);
        } else {
          saveSecurityConfig("", !secOledPinLock, secWebPinLock, "");
        }
        drawSettingsScreen();
      }
      break;
  }
}
