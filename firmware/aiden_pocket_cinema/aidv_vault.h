#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>
#include <math.h>

// External display & LED instances from main sketch
extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern Adafruit_NeoPixel pixel;
extern bool neoPixelActive;

// ============================================================
// .aidv v1/v2/v3 Micro-Codec Constants
// ============================================================
static const uint8_t  AIDV_MAGIC[4]     = { 'A', 'I', 'D', 'V' };
static const uint8_t  AIDV_VERSION      = 1;
static const uint8_t  AIDV_VERSION_V2   = 2;
static const uint8_t  AIDV_VERSION_V3   = 3;
static const uint32_t AIDV_SUBFRAME_US  = 12500UL; // ~80 Hz sub-frame cycle at 800 kHz I2C
static const uint16_t AIDV_WIDTH        = 128;
static const uint16_t AIDV_HEIGHT       = 64;
static const size_t   AIDV_FRAME_BYTES  = 1024;
static const size_t   AIDV_HEADER_SIZE  = 32;
static const size_t   AIDV_PKT_HDR_SIZE = 6;
static const uint8_t  AIDV_FLAG_KEY     = 0x01;
static const uint8_t  AIDV_FLAG_RAW     = 0x02;

static inline int planesForVersion(uint8_t v) {
  return (v == AIDV_VERSION_V3) ? 3 : ((v == AIDV_VERSION_V2) ? 2 : 1);
}

static const int MAX_VAULT_CLIPS = 24;
static const int MAX_KEYFRAMES   = 256;

struct VaultClip {
  char name[28];   // basename e.g. "demo.aidv"
  char title[16];  // display title
  uint32_t size;
  uint32_t frameCount;
  uint8_t fps;
  uint8_t version; // 1 = 1-bit, 2 = 3-shade temporal grayscale, 3 = 4-shade phase-staggered HD
  uint16_t kfInterval;
};

struct KeyframeEntry {
  uint32_t frameIdx;
  uint32_t byteOffset;
};

// Vault state
static bool vaultMounted = false;
static VaultClip vaultClips[MAX_VAULT_CLIPS];
static int vaultClipCount = 0;
static int vaultSelIdx = 0;
static int vaultScroll = 0;
static bool vaultActionModal = false;
static int vaultActionIdx = 0; // 0=Play From Start, 1=Delete Clip, 2=Wipe All, 3=Cancel

// Active thumbnail preview state (40x24 box inside vault)
static File thumbFile;
static int thumbClipIdx = -1;
static uint32_t thumbFrameIdx = 0;
static uint32_t thumbFrameCount = 0;
static uint8_t thumbFps = 15;
static uint8_t thumbVersion = 1;
static unsigned long thumbNextMs = 0;
static uint8_t thumbFrameBuf[AIDV_FRAME_BYTES];

// Active full-screen player state
static File playFile;
static bool playActive = false;
static char playClipName[28] = "";
static char playTitle[16] = "";
static uint32_t playFrameCount = 0;
static uint32_t playFrameIdx = 0;
static uint8_t playFps = 15;
static uint8_t playVersion = 1;
static uint16_t playKfInterval = 15;
static uint32_t playNextFrameUs = 0;
static uint32_t playNextPhaseUs = 0;
static uint8_t playPhaseIdx = 0;
static bool playPaused = false;
static uint8_t playSpeedMode = 0;   // 0=1.0x, 1=1.5x, 2=0.5x
static uint8_t playVisualMode = 0;  // 0=Stealth(LED off), 1=Ambilight, 2=Invert
static unsigned long playOsdUntilMs = 0;
static uint8_t playLastR = 0, playLastG = 0, playLastB = 0;

static KeyframeEntry playKeyframes[MAX_KEYFRAMES];
static int playKfCount = 0;

// Boss-key resume memory (RAM only for stealth)
static char resumeClipName[28] = "";
static uint32_t resumeFrameIdx = 0;

// Shared codec & serial transfer buffers
static uint8_t aidvFrameBuf[AIDV_FRAME_BYTES];
static uint8_t aidvFrameBufB[AIDV_FRAME_BYTES];
static uint8_t aidvFrameBufC[AIDV_FRAME_BYTES];
static uint8_t aidvPayloadBuf[AIDV_FRAME_BYTES];
static uint8_t aidvDiffBuf[AIDV_FRAME_BYTES];
static uint8_t aidvLiveBuf[AIDV_FRAME_BYTES + 3];

// USB Upload state
static bool aidvUploading = false;
static File aidvUploadFile;
static char aidvUploadPath[36] = "";
static uint32_t aidvUploadExpected = 0;
static uint32_t aidvUploadReceived = 0;
static unsigned long aidvUploadLastUiMs = 0;

// Callback provided by main sketch for screen transitions
typedef void (*AidvOnPlayCallback)();
typedef void (*AidvOnTransferDoneCallback)();
static AidvOnPlayCallback aidvOnPlayCb = nullptr;
static AidvOnTransferDoneCallback aidvOnDoneCb = nullptr;

// ============================================================
// Little-endian helpers
// ============================================================
static inline uint16_t readU16LE(const uint8_t* p) {
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static inline uint32_t readU32LE(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void writeU16LE(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static inline void writeU32LE(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static inline void setVaultLed(uint8_t r, uint8_t g, uint8_t b) {
  // Inside vault stealth mode ignores menu neoPixelActive when turning OFF
  if (r == 0 && g == 0 && b == 0) {
    pixel.setPixelColor(0, 0);
    pixel.show();
    return;
  }
  pixel.setPixelColor(0, pixel.Color(r, g, b));
  pixel.show();
}

// ============================================================
// Filename sanitizer -> "/<alnum_- max 20>.aidv"
// ============================================================
static void sanitizeAidvName(const char* raw, char* outBase, size_t baseSz, char* outPath, size_t pathSz) {
  char clean[21];
  int k = 0;
  // Strip leading slash if any
  const char* p = (raw && raw[0] == '/') ? raw + 1 : (raw ? raw : "clip");
  // Strip trailing .aidv if present
  size_t len = strlen(p);
  if (len > 5 && strcasecmp(p + len - 5, ".aidv") == 0) {
    len -= 5;
  }
  for (size_t i = 0; i < len && k < 20; i++) {
    char c = p[i];
    if (isalnum((unsigned char)c) || c == '_' || c == '-') {
      clean[k++] = (char)tolower((unsigned char)c);
    } else if (c == ' ') {
      clean[k++] = '_';
    }
  }
  if (k == 0) {
    strcpy(clean, "clip");
  } else {
    clean[k] = '\0';
  }
  snprintf(outBase, baseSz, "%s.aidv", clean);
  snprintf(outPath, pathSz, "/%s", outBase);
}

// ============================================================
// Byte-RLE Encoder (used for procedural demo clip)
// ============================================================
static bool encodeAidvRle(const uint8_t* diff, uint8_t* out, uint16_t* outLen) {
  size_t pos = 0;
  size_t i = 0;
  while (i < AIDV_FRAME_BYTES) {
    uint8_t b = diff[i];
    if (b == 0) {
      size_t run = 1;
      while (i + run < AIDV_FRAME_BYTES && diff[i + run] == 0 && run < 128) run++;
      if (pos + 1 >= AIDV_FRAME_BYTES) { *outLen = AIDV_FRAME_BYTES; return true; }
      out[pos++] = (uint8_t)(run - 1);
      i += run;
      continue;
    }
    size_t run = 1;
    while (i + run < AIDV_FRAME_BYTES && diff[i + run] == b && run < 65) run++;
    if (run >= 2) {
      if (pos + 2 >= AIDV_FRAME_BYTES) { *outLen = AIDV_FRAME_BYTES; return true; }
      out[pos++] = (uint8_t)(0x80 + (run - 2));
      out[pos++] = b;
      i += run;
      continue;
    }
    size_t litStart = i;
    i++;
    while (i < AIDV_FRAME_BYTES && (i - litStart) < 64) {
      uint8_t cur = diff[i];
      if (cur == 0) break;
      if (i + 1 < AIDV_FRAME_BYTES && diff[i + 1] == cur) break;
      i++;
    }
    size_t litLen = i - litStart;
    if (pos + 1 + litLen >= AIDV_FRAME_BYTES) { *outLen = AIDV_FRAME_BYTES; return true; }
    out[pos++] = (uint8_t)(0xC0 + (litLen - 1));
    memcpy(out + pos, diff + litStart, litLen);
    pos += litLen;
  }
  if (pos >= AIDV_FRAME_BYTES) {
    *outLen = AIDV_FRAME_BYTES;
    return true;
  }
  *outLen = (uint16_t)pos;
  return false;
}

// ============================================================
// Byte-RLE Decoder -> applies directly to dst[1024]
// ============================================================
static bool decodeAidvPayloadInto(
    uint8_t* dst,
    const uint8_t* payload,
    uint16_t payloadLen,
    uint8_t flags) {
  bool isKey = (flags & AIDV_FLAG_KEY) != 0;
  bool isRaw = (flags & AIDV_FLAG_RAW) != 0;

  if (isRaw) {
    if (payloadLen != AIDV_FRAME_BYTES) return false;
    if (isKey) {
      memcpy(dst, payload, AIDV_FRAME_BYTES);
    } else {
      for (size_t i = 0; i < AIDV_FRAME_BYTES; i++) dst[i] ^= payload[i];
    }
    return true;
  }

  size_t inPos = 0;
  size_t outPos = 0;
  while (inPos < payloadLen && outPos < AIDV_FRAME_BYTES) {
    uint8_t ctrl = payload[inPos++];
    if (ctrl <= 0x7F) {
      size_t count = (size_t)ctrl + 1;
      if (outPos + count > AIDV_FRAME_BYTES) count = AIDV_FRAME_BYTES - outPos;
      if (isKey) {
        memset(dst + outPos, 0, count);
      }
      outPos += count;
    } else if (ctrl <= 0xBF) {
      if (inPos >= payloadLen) return false;
      uint8_t val = payload[inPos++];
      size_t count = (size_t)(ctrl - 0x80) + 2;
      if (outPos + count > AIDV_FRAME_BYTES) count = AIDV_FRAME_BYTES - outPos;
      if (isKey) {
        memset(dst + outPos, val, count);
      } else {
        for (size_t k = 0; k < count; k++) dst[outPos + k] ^= val;
      }
      outPos += count;
    } else {
      size_t count = (size_t)(ctrl - 0xC0) + 1;
      if (inPos + count > payloadLen) return false;
      if (outPos + count > AIDV_FRAME_BYTES) count = AIDV_FRAME_BYTES - outPos;
      if (isKey) {
        memcpy(dst + outPos, payload + inPos, count);
      } else {
        for (size_t k = 0; k < count; k++) dst[outPos + k] ^= payload[inPos + k];
      }
      inPos += count;
      outPos += count;
    }
  }
  return outPos == AIDV_FRAME_BYTES;
}

static bool readAidvHeader(File& f, VaultClip& clip) {
  uint8_t hdr[AIDV_HEADER_SIZE];
  if (f.read(hdr, AIDV_HEADER_SIZE) != AIDV_HEADER_SIZE) return false;
  if (memcmp(hdr, AIDV_MAGIC, 4) != 0) return false;
  if (hdr[4] != AIDV_VERSION && hdr[4] != AIDV_VERSION_V2 && hdr[4] != AIDV_VERSION_V3) return false;
  uint16_t w = readU16LE(hdr + 6);
  uint16_t h = readU16LE(hdr + 8);
  if (w != AIDV_WIDTH || h != AIDV_HEIGHT) return false;
  clip.version = hdr[4];
  clip.fps = hdr[5] == 0 ? 15 : hdr[5];
  clip.frameCount = readU32LE(hdr + 10);
  clip.kfInterval = readU16LE(hdr + 14);
  if (clip.kfInterval == 0) clip.kfInterval = 15;
  memcpy(clip.title, hdr + 16, 15);
  clip.title[15] = '\0';
  if (clip.title[0] == '\0') {
    strncpy(clip.title, clip.name, 15);
    clip.title[15] = '\0';
  }
  return true;
}

// ============================================================
// Vault file management
// ============================================================
static void closeThumbFile() {
  if (thumbFile) thumbFile.close();
  thumbClipIdx = -1;
}

static void closePlayFile() {
  if (playFile) playFile.close();
}

static void loadVaultList() {
  vaultClipCount = 0;
  if (!vaultMounted) return;
  closeThumbFile();

  File root = LittleFS.open("/");
  if (!root || !root.isDirectory()) return;

  File entry = root.openNextFile();
  while (entry && vaultClipCount < MAX_VAULT_CLIPS) {
    if (!entry.isDirectory()) {
      const char* full = entry.name();
      const char* base = strrchr(full, '/');
      base = base ? base + 1 : full;
      size_t len = strlen(base);
      if (len > 5 && strcasecmp(base + len - 5, ".aidv") == 0) {
        VaultClip& c = vaultClips[vaultClipCount];
        memset(&c, 0, sizeof(c));
        strncpy(c.name, base, sizeof(c.name) - 1);
        c.size = (uint32_t)entry.size();
        entry.seek(0);
        if (readAidvHeader(entry, c)) {
          vaultClipCount++;
        }
      }
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.close();

  if (vaultSelIdx >= vaultClipCount) vaultSelIdx = vaultClipCount > 0 ? vaultClipCount - 1 : 0;
  if (vaultScroll > vaultSelIdx) vaultScroll = vaultSelIdx;
}

// Procedural clean 4-shade HD demo animation ("AIDEN HD DEMO") seeded only if vault is empty
static void createDefaultDemoIfEmpty() {
  if (!vaultMounted || vaultClipCount > 0) return;

  File f = LittleFS.open("/demo.aidv", "w");
  if (!f) return;

  const uint32_t totalFrames = 75; // 5s @ 15 FPS
  const uint8_t fps = 15;
  const uint16_t kfInterval = 15;

  uint8_t hdr[AIDV_HEADER_SIZE];
  memset(hdr, 0, sizeof(hdr));
  memcpy(hdr, AIDV_MAGIC, 4);
  hdr[4] = AIDV_VERSION_V3;
  hdr[5] = fps;
  writeU16LE(hdr + 6, AIDV_WIDTH);
  writeU16LE(hdr + 8, AIDV_HEIGHT);
  writeU32LE(hdr + 10, totalFrames);
  writeU16LE(hdr + 14, kfInterval);
  strncpy((char*)(hdr + 16), "AIDEN HD DEMO", 15);
  f.write(hdr, AIDV_HEADER_SIZE);

  uint8_t prevA[AIDV_FRAME_BYTES];
  uint8_t prevB[AIDV_FRAME_BYTES];
  uint8_t prevC[AIDV_FRAME_BYTES];
  memset(prevA, 0, sizeof(prevA));
  memset(prevB, 0, sizeof(prevB));
  memset(prevC, 0, sizeof(prevC));

  uint8_t* planes[3] = { aidvFrameBuf, aidvFrameBufB, aidvFrameBufC };
  uint8_t* prevs[3]  = { prevA, prevB, prevC };

  for (uint32_t i = 0; i < totalFrames; i++) {
    float ang = (i * 6.2831853f) / (float)totalFrames;
    float lx = cosf(ang) * 0.72f;
    float ly = -0.35f + sinf(ang * 2.0f) * 0.2f;
    float lz = 0.65f + sinf(ang) * 0.25f;
    float lnorm = sqrtf(lx * lx + ly * ly + lz * lz);
    lx /= lnorm; ly /= lnorm; lz /= lnorm;

    memset(aidvFrameBuf, 0, AIDV_FRAME_BYTES);
    memset(aidvFrameBufB, 0, AIDV_FRAME_BYTES);
    memset(aidvFrameBufC, 0, AIDV_FRAME_BYTES);

    // 4-shade ray-lit floating sphere with cinema vignette & horizon glow
    for (int y = 0; y < 64; y++) {
      int page = y >> 3;
      uint8_t bit = 1 << (y & 7);
      for (int x = 0; x < 128; x++) {
        float dx = (x - 64.0f) / 21.0f;
        float dy = (y - 29.0f) / 21.0f;
        float d2 = dx * dx + dy * dy;
        float lum = 0.0f;
        if (d2 <= 1.0f) {
          float dz = sqrtf(1.0f - d2);
          float diff = dx * lx + dy * ly + dz * lz;
          if (diff < 0.0f) diff = 0.0f;
          float rim = powf(1.0f - dz, 2.2f) * 0.48f;
          lum = 0.14f + diff * 0.78f + rim;
        } else {
          // Subtle cinema orbital ring & floor reflection
          float rx = (x - 64.0f) / 44.0f;
          float ry = (y - 30.0f) / 11.0f;
          float ring = fabsf(sqrtf(rx * rx + ry * ry) - 1.0f);
          if (ring < 0.09f) {
            lum = 0.42f + 0.35f * (1.0f - ring / 0.09f);
          } else if (y > 46 && d2 < 3.6f) {
            lum = (1.0f - (y - 46) / 18.0f) * 0.36f;
          } else if ((x < 10 || x > 117) && (y < 8 || y > 55)) {
            if (x == 2 || x == 125 || y == 2 || y == 61) lum = 0.95f;
          }
        }
        int shade = 0;
        if (lum >= 0.76f) shade = 3;
        else if (lum >= 0.46f) shade = 2;
        else if (lum >= 0.22f) shade = 1;

        int idx = page * 128 + x;
        int phase = (x + y * 2) % 3;
        if (shade == 3) {
          aidvFrameBuf[idx] |= bit;
          aidvFrameBufB[idx] |= bit;
          aidvFrameBufC[idx] |= bit;
        } else if (shade == 2) {
          if (phase != 0) aidvFrameBuf[idx] |= bit;
          if (phase != 1) aidvFrameBufB[idx] |= bit;
          if (phase != 2) aidvFrameBufC[idx] |= bit;
        } else if (shade == 1) {
          if (phase == 0) aidvFrameBuf[idx] |= bit;
          else if (phase == 1) aidvFrameBufB[idx] |= bit;
          else aidvFrameBufC[idx] |= bit;
        }
      }
    }

    // Crisp title overlay stamped solid white into all 3 planes
    u8g2.clearBuffer();
    u8g2.setDrawColor(1);
    u8g2.setFont(u8g2_font_6x10_tf);
    int16_t tw = u8g2.getUTF8Width("AIDEN 4-SHADE");
    u8g2.drawStr((128 - tw) / 2, 60, "AIDEN 4-SHADE");
    const uint8_t* txt = u8g2.getBufferPtr();
    for (size_t b = 0; b < AIDV_FRAME_BYTES; b++) {
      aidvFrameBuf[b]  |= txt[b];
      aidvFrameBufB[b] |= txt[b];
      aidvFrameBufC[b] |= txt[b];
    }

    bool isKey = (i % kfInterval == 0);
    uint8_t rCol = (uint8_t)(16 + (16 * (sinf(ang) + 1.0f)) / 2.0f);
    uint8_t gCol = (uint8_t)(8 + (16 * (sinf(ang + 2.1f) + 1.0f)) / 2.0f);
    uint8_t bCol = (uint8_t)(14 + (20 * (cosf(ang) + 1.0f)) / 2.0f);

    for (int p = 0; p < 3; p++) {
      if (isKey) {
        memcpy(aidvDiffBuf, planes[p], AIDV_FRAME_BYTES);
      } else {
        for (size_t b = 0; b < AIDV_FRAME_BYTES; b++) {
          aidvDiffBuf[b] = planes[p][b] ^ prevs[p][b];
        }
      }
      uint16_t plen = 0;
      bool isRaw = encodeAidvRle(aidvDiffBuf, aidvPayloadBuf, &plen);
      uint8_t pktHdr[AIDV_PKT_HDR_SIZE];
      pktHdr[0] = (isKey ? AIDV_FLAG_KEY : 0) | (isRaw ? AIDV_FLAG_RAW : 0);
      pktHdr[1] = rCol;
      pktHdr[2] = gCol;
      pktHdr[3] = bCol;
      writeU16LE(pktHdr + 4, plen);
      f.write(pktHdr, AIDV_PKT_HDR_SIZE);
      f.write(isRaw ? aidvDiffBuf : aidvPayloadBuf, plen);
      memcpy(prevs[p], planes[p], AIDV_FRAME_BYTES);
    }
  }

  f.flush();
  f.close();
  loadVaultList();
  Serial.println("[VAULT] Created default 4-shade HD /demo.aidv (75f @ 15fps v3)");
}

static bool initAidvVault(AidvOnPlayCallback onPlay, AidvOnTransferDoneCallback onDone) {
  aidvOnPlayCb = onPlay;
  aidvOnDoneCb = onDone;

  vaultMounted = LittleFS.begin(true, "/littlefs", 10, "spiffs");
  if (!vaultMounted) {
    Serial.println("[VAULT] LittleFS mount FAILED");
    return false;
  }
  Serial.print("[VAULT] LittleFS mounted: ");
  Serial.print(LittleFS.usedBytes());
  Serial.print("/");
  Serial.print(LittleFS.totalBytes());
  Serial.println(" bytes");

  loadVaultList();
  createDefaultDemoIfEmpty();
  return true;
}

// ============================================================
// Thumbnail Preview (40x24 box inside Vault menu)
// ============================================================
static void updateVaultThumbnail() {
  if (vaultClipCount == 0) {
    closeThumbFile();
    return;
  }
  if (thumbClipIdx != vaultSelIdx || !thumbFile) {
    closeThumbFile();
    char path[36];
    snprintf(path, sizeof(path), "/%s", vaultClips[vaultSelIdx].name);
    thumbFile = LittleFS.open(path, "r");
    if (!thumbFile) return;
    VaultClip tmp;
    strncpy(tmp.name, vaultClips[vaultSelIdx].name, sizeof(tmp.name) - 1);
    if (!readAidvHeader(thumbFile, tmp)) {
      thumbFile.close();
      return;
    }
    thumbClipIdx = vaultSelIdx;
    thumbFrameIdx = 0;
    thumbFrameCount = tmp.frameCount;
    thumbFps = tmp.fps == 0 ? 15 : tmp.fps;
    thumbVersion = tmp.version;
    memset(thumbFrameBuf, 0, sizeof(thumbFrameBuf));
    thumbNextMs = 0;
  }

  if (thumbFrameCount == 0) return;
  unsigned long now = millis();
  if (now < thumbNextMs) return;
  thumbNextMs = now + (1000UL / thumbFps);

  if (thumbFrameIdx >= thumbFrameCount) {
    thumbFile.seek(AIDV_HEADER_SIZE);
    thumbFrameIdx = 0;
    memset(thumbFrameBuf, 0, sizeof(thumbFrameBuf));
  }

  uint8_t pktHdr[AIDV_PKT_HDR_SIZE];
  if (thumbFile.read(pktHdr, AIDV_PKT_HDR_SIZE) != AIDV_PKT_HDR_SIZE) {
    thumbFile.seek(AIDV_HEADER_SIZE);
    thumbFrameIdx = 0;
    return;
  }
  uint8_t flags = pktHdr[0];
  uint16_t plen = readU16LE(pktHdr + 4);
  if (plen == 0 || plen > AIDV_FRAME_BYTES || thumbFile.read(aidvPayloadBuf, plen) != plen) {
    thumbFile.seek(AIDV_HEADER_SIZE);
    thumbFrameIdx = 0;
    return;
  }
  decodeAidvPayloadInto(thumbFrameBuf, aidvPayloadBuf, plen, flags);
  int extraPlanes = planesForVersion(thumbVersion) - 1;
  for (int p = 0; p < extraPlanes; p++) {
    if (thumbFile.read(pktHdr, AIDV_PKT_HDR_SIZE) == AIDV_PKT_HDR_SIZE) {
      uint16_t plenExtra = readU16LE(pktHdr + 4);
      thumbFile.seek(thumbFile.position() + plenExtra);
    }
  }
  thumbFrameIdx++;
}

static void drawVaultScreen() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_5x8_tr);

  uint32_t usedKB = vaultMounted ? (uint32_t)(LittleFS.usedBytes() / 1024) : 0;
  uint32_t totalKB = vaultMounted ? (uint32_t)(LittleFS.totalBytes() / 1024) : 0;
  char hdr[32];
  snprintf(hdr, sizeof(hdr), "VAULT  %lu/%luK", (unsigned long)usedKB, (unsigned long)totalKB);
  u8g2.drawStr(0, 7, hdr);
  u8g2.drawHLine(0, 9, 128);

  if (vaultClipCount == 0) {
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(14, 32, "Vault is Empty");
    u8g2.setFont(u8g2_font_5x8_tr);
    u8g2.drawStr(6, 46, "Send via Cinema Studio");
    u8g2.drawStr(6, 62, "LEFT: Lock & Exit");
    u8g2.sendBuffer();
    return;
  }

  // Left 40x24 miniature animated preview box
  u8g2.drawFrame(1, 14, 42, 26);
  for (int ty = 0; ty < 24; ty++) {
    int sy = (ty * 64) / 24;
    int page = sy >> 3;
    uint8_t mask = 1 << (sy & 7);
    for (int tx = 0; tx < 40; tx++) {
      int sx = (tx * 128) / 40;
      if (thumbFrameBuf[page * 128 + sx] & mask) {
        u8g2.drawPixel(2 + tx, 15 + ty);
      }
    }
  }

  // Metadata under thumbnail
  const VaultClip& sel = vaultClips[vaultSelIdx];
  uint32_t durSec = sel.fps > 0 ? (sel.frameCount / sel.fps) : 0;
  const char* fmtTag = (sel.version == AIDV_VERSION_V3) ? "4G" : ((sel.version == AIDV_VERSION_V2) ? "3G" : "1B");
  char meta[24];
  snprintf(meta, sizeof(meta), "%luK %lus %s", (unsigned long)(sel.size / 1024), (unsigned long)durSec, fmtTag);
  u8g2.drawStr(1, 49, meta);

  // Right clip list (5 visible rows)
  for (int i = 0; i < 4; i++) {
    int idx = vaultScroll + i;
    if (idx >= vaultClipCount) break;
    char row[18];
    snprintf(row, sizeof(row), "%c%.13s", idx == vaultSelIdx ? '>' : ' ', vaultClips[idx].title);
    u8g2.drawStr(46, 20 + i * 10, row);
  }

  u8g2.drawHLine(0, 53, 128);
  if (vaultActionModal) {
    u8g2.setDrawColor(0);
    u8g2.drawBox(16, 12, 96, 44);
    u8g2.setDrawColor(1);
    u8g2.drawFrame(16, 12, 96, 44);
    const char* actions[4] = { "Play From Start", "Delete Clip", "Wipe All Vault", "Cancel" };
    for (int i = 0; i < 4; i++) {
      char line[22];
      snprintf(line, sizeof(line), "%c %s", i == vaultActionIdx ? '>' : ' ', actions[i]);
      u8g2.drawStr(20, 22 + i * 10, line);
    }
  } else {
    u8g2.drawStr(0, 62, "OK:Play R:Opt L:Lock");
  }
  u8g2.sendBuffer();
}

// ============================================================
// Full-screen Streaming Video Player
// ============================================================
static void buildKeyframeIndex() {
  playKfCount = 0;
  if (!playFile) return;

  uint32_t pos = AIDV_HEADER_SIZE;
  playFile.seek(pos);
  uint8_t pktHdr[AIDV_PKT_HDR_SIZE];
  int planesPerFrame = planesForVersion(playVersion);

  for (uint32_t i = 0; i < playFrameCount; i++) {
    uint32_t frameStart = pos;
    bool ok = true;
    for (int p = 0; p < planesPerFrame; p++) {
      if (playFile.read(pktHdr, AIDV_PKT_HDR_SIZE) != AIDV_PKT_HDR_SIZE) { ok = false; break; }
      uint8_t flags = pktHdr[0];
      uint16_t plen = readU16LE(pktHdr + 4);
      if (p == 0 && (flags & AIDV_FLAG_KEY) && playKfCount < MAX_KEYFRAMES) {
        playKeyframes[playKfCount].frameIdx = i;
        playKeyframes[playKfCount].byteOffset = frameStart;
        playKfCount++;
      }
      pos += AIDV_PKT_HDR_SIZE + plen;
      if (!playFile.seek(pos)) { ok = false; break; }
    }
    if (!ok) break;
  }
  playFile.seek(AIDV_HEADER_SIZE);
}

static bool seekToFrame(uint32_t targetFrame) {
  if (!playFile || playKfCount == 0) return false;
  int kf = 0;
  for (int i = 0; i < playKfCount; i++) {
    if (playKeyframes[i].frameIdx <= targetFrame) kf = i;
    else break;
  }
  playFile.seek(playKeyframes[kf].byteOffset);
  playFrameIdx = playKeyframes[kf].frameIdx;
  memset(aidvFrameBuf, 0, sizeof(aidvFrameBuf));
  memset(aidvFrameBufB, 0, sizeof(aidvFrameBufB));
  memset(aidvFrameBufC, 0, sizeof(aidvFrameBufC));

  int planesPerFrame = planesForVersion(playVersion);
  uint8_t pktHdr[AIDV_PKT_HDR_SIZE];
  while (playFrameIdx < targetFrame && playFrameIdx < playFrameCount) {
    for (int p = 0; p < planesPerFrame; p++) {
      if (playFile.read(pktHdr, AIDV_PKT_HDR_SIZE) != AIDV_PKT_HDR_SIZE) return false;
      uint16_t plen = readU16LE(pktHdr + 4);
      if (plen == 0 || plen > AIDV_FRAME_BYTES || playFile.read(aidvPayloadBuf, plen) != plen) return false;
      uint8_t* dstPlane = (p == 0) ? aidvFrameBuf : ((p == 1) ? aidvFrameBufB : aidvFrameBufC);
      decodeAidvPayloadInto(dstPlane, aidvPayloadBuf, plen, pktHdr[0]);
    }
    playFrameIdx++;
  }
  return true;
}

static bool openPlayerClip(const char* baseName, bool allowResume) {
  closeThumbFile();
  closePlayFile();

  char safeBase[28], path[36];
  sanitizeAidvName(baseName, safeBase, sizeof(safeBase), path, sizeof(path));
  playFile = LittleFS.open(path, "r");
  if (!playFile) {
    Serial.print("[PLAYER] Cannot open ");
    Serial.println(path);
    return false;
  }

  VaultClip meta;
  memset(&meta, 0, sizeof(meta));
  strncpy(meta.name, safeBase, sizeof(meta.name) - 1);
  if (!readAidvHeader(playFile, meta) || meta.frameCount == 0) {
    playFile.close();
    return false;
  }

  strncpy(playClipName, safeBase, sizeof(playClipName) - 1);
  strncpy(playTitle, meta.title, sizeof(playTitle) - 1);
  playFrameCount = meta.frameCount;
  playFps = meta.fps == 0 ? 15 : meta.fps;
  playVersion = meta.version;
  playKfInterval = meta.kfInterval;
  playPaused = false;
  playActive = true;
  playPhaseIdx = 0;
  playSpeedMode = 0;
  playVisualMode = 0; // Stealth LED OFF by default!
  setVaultLed(0, 0, 0);

  buildKeyframeIndex();

  uint32_t startFrame = 0;
  if (allowResume && strcmp(resumeClipName, safeBase) == 0 && resumeFrameIdx > 0 && resumeFrameIdx < playFrameCount) {
    startFrame = resumeFrameIdx;
  }
  if (startFrame > 0) {
    seekToFrame(startFrame);
  } else {
    playFile.seek(AIDV_HEADER_SIZE);
    playFrameIdx = 0;
    memset(aidvFrameBuf, 0, sizeof(aidvFrameBuf));
    memset(aidvFrameBufB, 0, sizeof(aidvFrameBufB));
    memset(aidvFrameBufC, 0, sizeof(aidvFrameBufC));
  }

  uint32_t nowUs = micros();
  playNextFrameUs = nowUs;
  playNextPhaseUs = nowUs + AIDV_SUBFRAME_US;
  playOsdUntilMs = millis() + 1500;
  Serial.print("[PLAYER] Playing ");
  Serial.print(path);
  Serial.print(" v");
  Serial.print(playVersion);
  Serial.print(" frame=");
  Serial.print(playFrameIdx);
  Serial.print("/");
  Serial.print(playFrameCount);
  Serial.print(" fps=");
  Serial.println(playFps);
  return true;
}

static void stopPlayer(bool saveResume) {
  if (saveResume && playClipName[0] != '\0') {
    strncpy(resumeClipName, playClipName, sizeof(resumeClipName) - 1);
    resumeFrameIdx = playFrameIdx;
  }
  playActive = false;
  closePlayFile();
  setVaultLed(0, 0, 0);
}

static float getPlaySpeedMultiplier() {
  if (playSpeedMode == 1) return 1.5f;
  if (playSpeedMode == 2) return 0.5f;
  return 1.0f;
}

static String getPlayStateJson() {
  float sec = (playFps > 0) ? ((float)playFrameIdx / (float)playFps) : 0.0f;
  String json = "{\"playing\":";
  json += (playActive && playFile) ? "true" : "false";
  json += ",\"paused\":";
  json += playPaused ? "true" : "false";
  json += ",\"clip\":\"";
  json += playClipName;
  json += "\",\"title\":\"";
  for (int k = 0; playTitle[k] != '\0'; k++) {
    char c = playTitle[k];
    if (c == '"' || c == '\\') json += '\\';
    json += c;
  }
  json += "\",\"frame\":";
  json += playFrameIdx;
  json += ",\"total\":";
  json += playFrameCount;
  json += ",\"fps\":";
  json += playFps;
  json += ",\"ver\":";
  json += playVersion;
  json += ",\"sec\":";
  json += String(sec, 2);
  json += ",\"speed\":";
  json += String(getPlaySpeedMultiplier(), 2);
  json += "}";
  return json;
}

static void remotePlayCtrl(const String& action, float seekSec) {
  if (action == "play") {
    playPaused = false;
    playNextFrameUs = micros();
    playOsdUntilMs = millis() + 1000;
  } else if (action == "pause") {
    playPaused = true;
    playOsdUntilMs = millis() + 1500;
  } else if (action == "toggle") {
    playPaused = !playPaused;
    playNextFrameUs = micros();
    playOsdUntilMs = millis() + 1500;
  } else if (action == "seek" && playFile && playFps > 0) {
    int32_t target = (int32_t)(seekSec * playFps);
    if (target < 0) target = 0;
    if ((uint32_t)target >= playFrameCount) target = playFrameCount > 0 ? playFrameCount - 1 : 0;
    seekToFrame((uint32_t)target);
    playNextFrameUs = micros();
    playOsdUntilMs = millis() + 1000;
  } else if (action == "stop") {
    stopPlayer(true);
    if (aidvOnDoneCb) aidvOnDoneCb();
  }
}

static void renderLiveFrame(const uint8_t* frame1024, uint8_t r, uint8_t g, uint8_t b) {
  memcpy(u8g2.getBufferPtr(), frame1024, AIDV_FRAME_BYTES);
  u8g2.sendBuffer();
  if (r || g || b) {
    setVaultLed(r >> 2, g >> 2, b >> 2);
  }
}

static uint32_t effectiveFrameIntervalUs() {
  uint32_t base = 1000000UL / (playFps > 0 ? playFps : 15);
  if (playSpeedMode == 1) return (base * 2) / 3; // 1.5x faster
  if (playSpeedMode == 2) return base * 2;       // 0.5x slower
  return base;
}

static void renderPlayerFrame(bool drawOsd) {
  uint8_t* fb = u8g2.getBufferPtr();
  int planes = planesForVersion(playVersion);
  uint8_t phase = (planes > 1) ? (playPhaseIdx % planes) : 0;
  const uint8_t* src = (phase == 0) ? aidvFrameBuf : ((phase == 1) ? aidvFrameBufB : aidvFrameBufC);
  if (playVisualMode == 2) {
    for (size_t i = 0; i < AIDV_FRAME_BYTES; i++) fb[i] = ~src[i];
  } else {
    memcpy(fb, src, AIDV_FRAME_BYTES);
  }

  if (playVisualMode == 1) {
    setVaultLed(playLastR >> 2, playLastG >> 2, playLastB >> 2);
  } else {
    setVaultLed(0, 0, 0);
  }

  if (drawOsd) {
    u8g2.setDrawColor(0);
    u8g2.drawBox(0, 52, 128, 12);
    u8g2.setDrawColor(1);
    u8g2.drawHLine(0, 52, 128);
    u8g2.setFont(u8g2_font_4x6_tf);

    uint32_t curSec = playFps > 0 ? (playFrameIdx / playFps) : 0;
    uint32_t totSec = playFps > 0 ? (playFrameCount / playFps) : 0;
    const char* spd = (playSpeedMode == 1) ? "1.5x" : (playSpeedMode == 2 ? "0.5x" : "1.0x");
    const char* mod = (playVisualMode == 1) ? "LED" : (playVisualMode == 2 ? "INV" : "STL");
    const char* fmt = (playVersion == AIDV_VERSION_V3) ? " 4G" : ((playVersion == AIDV_VERSION_V2) ? " 3G" : "");
    char osd[40];
    snprintf(osd, sizeof(osd), "%s %02lu:%02lu/%02lu:%02lu %s %s%s",
             playPaused ? "||" : "|>",
             (unsigned long)(curSec / 60), (unsigned long)(curSec % 60),
             (unsigned long)(totSec / 60), (unsigned long)(totSec % 60),
             spd, mod, fmt);
    u8g2.drawStr(2, 60, osd);

    int progW = playFrameCount > 0 ? (int)((playFrameIdx * 128UL) / playFrameCount) : 0;
    if (progW > 128) progW = 128;
    u8g2.drawHLine(0, 63, progW);
  }

  u8g2.sendBuffer();
}

static void tickPlayer(bool up, bool down, bool ok, bool right) {
  if (!playFile || playFrameCount == 0) return;

  bool redraw = false;
  if (ok) {
    playPaused = !playPaused;
    playOsdUntilMs = millis() + 1500;
    playNextFrameUs = micros();
    redraw = true;
  }
  if (right) {
    uint32_t jump = (uint32_t)playFps * 5;
    uint32_t target = playFrameIdx + jump;
    if (target >= playFrameCount) target = 0;
    seekToFrame(target);
    playOsdUntilMs = millis() + 1200;
    playNextFrameUs = micros();
    redraw = true;
  }
  if (down) {
    playSpeedMode = (playSpeedMode + 1) % 3;
    playOsdUntilMs = millis() + 1200;
    playNextFrameUs = micros();
    redraw = true;
  }
  if (up) {
    playVisualMode = (playVisualMode + 1) % 3;
    playOsdUntilMs = millis() + 1200;
    redraw = true;
  }

  uint32_t nowUs = micros();
  int planesPerFrame = planesForVersion(playVersion);
  if (!playPaused) {
    if ((int32_t)(nowUs - playNextFrameUs) >= 0) {
      if (playFrameIdx >= playFrameCount) {
        playFile.seek(AIDV_HEADER_SIZE);
        playFrameIdx = 0;
        memset(aidvFrameBuf, 0, sizeof(aidvFrameBuf));
        memset(aidvFrameBufB, 0, sizeof(aidvFrameBufB));
        memset(aidvFrameBufC, 0, sizeof(aidvFrameBufC));
      }

      uint8_t pktHdr[AIDV_PKT_HDR_SIZE];
      bool frameOk = true;
      for (int p = 0; p < planesPerFrame; p++) {
        if (playFile.read(pktHdr, AIDV_PKT_HDR_SIZE) == AIDV_PKT_HDR_SIZE) {
          uint8_t flags = pktHdr[0];
          if (p == 0) {
            playLastR = pktHdr[1];
            playLastG = pktHdr[2];
            playLastB = pktHdr[3];
          }
          uint16_t plen = readU16LE(pktHdr + 4);
          uint8_t* dstPlane = (p == 0) ? aidvFrameBuf : ((p == 1) ? aidvFrameBufB : aidvFrameBufC);
          if (plen > 0 && plen <= AIDV_FRAME_BYTES && playFile.read(aidvPayloadBuf, plen) == plen) {
            decodeAidvPayloadInto(dstPlane, aidvPayloadBuf, plen, flags);
          } else {
            frameOk = false;
            break;
          }
        } else {
          frameOk = false;
          break;
        }
      }
      if (frameOk) {
        playFrameIdx++;
        playPhaseIdx = 0;
        playNextPhaseUs = nowUs + AIDV_SUBFRAME_US;
        redraw = true;
      } else {
        playFrameIdx = playFrameCount;
      }
      playNextFrameUs = nowUs + effectiveFrameIntervalUs();
    }
  }

  // ~80 Hz sub-frame cycle for v2 (3-shade) and v3 (4-shade) — stays active while paused!
  if (planesPerFrame > 1 && (int32_t)(nowUs - playNextPhaseUs) >= 0) {
    playPhaseIdx = (uint8_t)((playPhaseIdx + 1) % planesPerFrame);
    playNextPhaseUs = nowUs + AIDV_SUBFRAME_US;
    redraw = true;
  }

  if (redraw) {
    renderPlayerFrame(millis() < playOsdUntilMs);
  }
}

// ============================================================
// Wipe & Delete helpers
// ============================================================
static bool deleteVaultClip(const char* baseName) {
  if (!vaultMounted) return false;
  closeThumbFile();
  closePlayFile();
  char safeBase[28], path[36];
  sanitizeAidvName(baseName, safeBase, sizeof(safeBase), path, sizeof(path));
  bool ok = LittleFS.remove(path);
  if (strcmp(resumeClipName, safeBase) == 0) {
    resumeClipName[0] = '\0';
    resumeFrameIdx = 0;
  }
  loadVaultList();
  return ok;
}

static void wipeAllVaultClips() {
  if (!vaultMounted) return;
  closeThumbFile();
  closePlayFile();

  // Collect filenames first before deleting to avoid iterator quirks
  char names[MAX_VAULT_CLIPS][32];
  int count = 0;
  File root = LittleFS.open("/");
  if (root && root.isDirectory()) {
    File entry = root.openNextFile();
    while (entry && count < MAX_VAULT_CLIPS) {
      if (!entry.isDirectory()) {
        const char* full = entry.name();
        const char* base = strrchr(full, '/');
        base = base ? base + 1 : full;
        size_t len = strlen(base);
        if (len > 5 && strcasecmp(base + len - 5, ".aidv") == 0) {
          snprintf(names[count++], 32, "/%s", base);
        }
      }
      entry.close();
      entry = root.openNextFile();
    }
    root.close();
  }
  for (int i = 0; i < count; i++) {
    LittleFS.remove(names[i]);
  }
  resumeClipName[0] = '\0';
  resumeFrameIdx = 0;
  loadVaultList();
}

// ============================================================
// USB Upload OLED progress overlay
// ============================================================
static void drawUploadProgress(uint32_t received, uint32_t total) {
  unsigned long now = millis();
  if (received != 0 && received < total && (now - aidvUploadLastUiMs) < 120) return;
  aidvUploadLastUiMs = now;

  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_6x10_tf);
  int pct = total > 0 ? (int)((received * 100ULL) / total) : 0;
  char line[28];
  snprintf(line, sizeof(line), "USB RECEIVING %d%%", pct);
  u8g2.drawStr((128 - u8g2.getUTF8Width(line)) / 2, 24, line);

  u8g2.drawFrame(12, 34, 104, 10);
  int fillW = total > 0 ? (int)((received * 100ULL) / total) : 0;
  if (fillW > 100) fillW = 100;
  u8g2.drawBox(14, 36, fillW, 6);

  u8g2.setFont(u8g2_font_5x8_tr);
  snprintf(line, sizeof(line), "%lu / %lu KB",
           (unsigned long)(received / 1024), (unsigned long)(total / 1024));
  u8g2.drawStr((128 - u8g2.getUTF8Width(line)) / 2, 56, line);
  u8g2.sendBuffer();
}

// ============================================================
// USB Serial Protocol Server (921600 baud)
// ============================================================
static bool readSerialLine(char* buf, size_t maxLen, uint32_t timeoutMs = 150) {
  size_t idx = 0;
  unsigned long deadline = millis() + timeoutMs;
  while (millis() < deadline) {
    while (Serial.available()) {
      int ch = Serial.read();
      if (ch == '\r') continue;
      if (ch == '\n') {
        buf[idx] = '\0';
        return idx > 0;
      }
      if (idx + 1 < maxLen) {
        buf[idx++] = (char)ch;
      }
      deadline = millis() + timeoutMs;
    }
    yield();
  }
  buf[idx] = '\0';
  return idx > 0;
}

static bool readExactBytes(uint8_t* dst, size_t len, uint32_t timeoutMs = 2000) {
  size_t got = 0;
  unsigned long deadline = millis() + timeoutMs;
  while (got < len && millis() < deadline) {
    int avail = Serial.available();
    if (avail > 0) {
      size_t want = len - got;
      if ((size_t)avail < want) want = (size_t)avail;
      int n = Serial.readBytes(dst + got, want);
      if (n > 0) {
        got += (size_t)n;
        deadline = millis() + timeoutMs;
      }
    } else {
      yield();
    }
  }
  return got == len;
}

static String getVaultInfoJson() {
  if (!vaultMounted) {
    return "{\"ok\":false,\"error\":\"no_fs\"}";
  }
  loadVaultList();
  String json = "{\"ok\":true,\"total\":";
  json += (uint32_t)LittleFS.totalBytes();
  json += ",\"used\":";
  json += (uint32_t)LittleFS.usedBytes();
  json += ",\"files\":[";
  for (int i = 0; i < vaultClipCount; i++) {
    if (i > 0) json += ",";
    json += "{\"name\":\"";
    json += vaultClips[i].name;
    json += "\",\"size\":";
    json += vaultClips[i].size;
    json += ",\"title\":\"";
    for (int k = 0; vaultClips[i].title[k] != '\0'; k++) {
      char c = vaultClips[i].title[k];
      if (c == '"' || c == '\\') json += '\\';
      json += c;
    }
    json += "\",\"frames\":";
    json += vaultClips[i].frameCount;
    json += ",\"fps\":";
    json += vaultClips[i].fps;
    json += ",\"ver\":";
    json += vaultClips[i].version;
    json += "}";
  }
  json += "]}";
  return json;
}

static void sendVaultInfoJson() {
  Serial.println(getVaultInfoJson());
}

static void handleAidvSerial() {
  if (!Serial.available()) return;

  char line[128];
  if (!readSerialLine(line, sizeof(line), 250)) return;

  if (strcmp(line, "AIDV_PING") == 0) {
    Serial.println("AIDV_PONG");
    return;
  }

  if (strcmp(line, "AIDV_INFO") == 0) {
    sendVaultInfoJson();
    return;
  }

  if (strcmp(line, "AIDV_STATE") == 0) {
    Serial.println(getPlayStateJson());
    return;
  }

  if (strncmp(line, "AIDV_CTRL ", 10) == 0) {
    char act[24] = "";
    float sec = 0.0f;
    sscanf(line + 10, "%23s %f", act, &sec);
    remotePlayCtrl(String(act), sec);
    Serial.println(getPlayStateJson());
    return;
  }

  if (strncmp(line, "AIDV_LIVE ", 10) == 0) {
    unsigned int expectedSum = 0;
    if (sscanf(line + 10, "%u", &expectedSum) != 1) {
      Serial.println("NAK");
      return;
    }
    if (!readExactBytes(aidvLiveBuf, AIDV_FRAME_BYTES + 3, 1500)) {
      Serial.println("NAK");
      return;
    }
    uint16_t sum = 0;
    for (size_t i = 0; i < AIDV_FRAME_BYTES + 3; i++) {
      sum = (uint16_t)(sum + aidvLiveBuf[i]);
    }
    if (sum != (uint16_t)(expectedSum & 0xFFFF)) {
      Serial.println("NAK");
      return;
    }
    renderLiveFrame(aidvLiveBuf, aidvLiveBuf[1024], aidvLiveBuf[1025], aidvLiveBuf[1026]);
    Serial.println("ACK");
    return;
  }

  if (strncmp(line, "AIDV_BEGIN ", 11) == 0) {
    if (!vaultMounted) {
      Serial.println("ERR no_fs");
      return;
    }
    char rawName[64] = "";
    uint32_t totalBytes = 0;
    if (sscanf(line + 11, "%63s %lu", rawName, (unsigned long*)&totalBytes) != 2 || totalBytes < AIDV_HEADER_SIZE) {
      Serial.println("ERR bad_args");
      return;
    }

    closeThumbFile();
    closePlayFile();
    if (aidvUploadFile) aidvUploadFile.close();

    char safeBase[28];
    sanitizeAidvName(rawName, safeBase, sizeof(safeBase), aidvUploadPath, sizeof(aidvUploadPath));

    uint32_t existingSize = 0;
    if (LittleFS.exists(aidvUploadPath)) {
      File ex = LittleFS.open(aidvUploadPath, "r");
      if (ex) {
        existingSize = (uint32_t)ex.size();
        ex.close();
      }
    }
    uint32_t fsTotal = (uint32_t)LittleFS.totalBytes();
    uint32_t fsUsed  = (uint32_t)LittleFS.usedBytes();
    uint32_t avail   = (fsTotal > fsUsed ? fsTotal - fsUsed : 0) + existingSize;
    if (avail < 8192 || totalBytes > (avail - 8192)) {
      Serial.println("ERR no_space");
      return;
    }

    aidvUploadFile = LittleFS.open(aidvUploadPath, "w");
    if (!aidvUploadFile) {
      Serial.println("ERR open_fail");
      return;
    }
    aidvUploading = true;
    aidvUploadExpected = totalBytes;
    aidvUploadReceived = 0;
    aidvUploadLastUiMs = 0;
    drawUploadProgress(0, aidvUploadExpected);
    Serial.println("READY");
    return;
  }

  if (strncmp(line, "AIDV_CHUNK ", 11) == 0) {
    if (!aidvUploading || !aidvUploadFile) {
      Serial.println("ERR not_uploading");
      return;
    }
    unsigned int chunkLen = 0;
    unsigned int expectedSum = 0;
    if (sscanf(line + 11, "%u %u", &chunkLen, &expectedSum) != 2 || chunkLen == 0 || chunkLen > AIDV_FRAME_BYTES) {
      Serial.println("NAK");
      return;
    }
    if (!readExactBytes(aidvPayloadBuf, chunkLen, 2000)) {
      Serial.println("NAK");
      return;
    }
    uint16_t sum = 0;
    for (unsigned int i = 0; i < chunkLen; i++) {
      sum = (uint16_t)(sum + aidvPayloadBuf[i]);
    }
    if (sum != (uint16_t)(expectedSum & 0xFFFF)) {
      Serial.println("NAK");
      return;
    }
    size_t written = aidvUploadFile.write(aidvPayloadBuf, chunkLen);
    if (written != chunkLen) {
      Serial.println("ERR write_fail");
      return;
    }
    aidvUploadReceived += written;
    drawUploadProgress(aidvUploadReceived, aidvUploadExpected);
    Serial.println("ACK");
    return;
  }

  if (strcmp(line, "AIDV_END") == 0) {
    if (!aidvUploading || !aidvUploadFile) {
      Serial.println("ERR not_uploading");
      return;
    }
    aidvUploadFile.flush();
    aidvUploadFile.close();
    aidvUploading = false;
    loadVaultList();
    Serial.println("DONE");
    if (aidvOnDoneCb) aidvOnDoneCb();
    return;
  }

  if (strncmp(line, "AIDV_PLAY ", 10) == 0) {
    if (openPlayerClip(line + 10, false)) {
      Serial.println("OK");
      if (aidvOnPlayCb) aidvOnPlayCb();
    } else {
      Serial.println("ERR open_fail");
    }
    return;
  }

  if (strncmp(line, "AIDV_DEL ", 9) == 0) {
    if (deleteVaultClip(line + 9)) {
      Serial.println("OK");
    } else {
      Serial.println("ERR not_found");
    }
    return;
  }

  if (strcmp(line, "AIDV_WIPE") == 0) {
    wipeAllVaultClips();
    Serial.println("OK");
    return;
  }
}
