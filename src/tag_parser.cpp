#include "tag_parser.h"
#include "tigertag_runtime.h"
#include <ArduinoJson.h>

void TagParser::clear(SpoolInfo &info) {
  memset(&info, 0, sizeof(info));
  info.present = false;
  info.tagReadSuccess = false;
}

bool TagParser::parse(uint8_t* data, uint16_t length, const char* uid, SpoolInfo &info) {
  info.present = true;
  info.tagReadSuccess = false;
  if (uid && uid != info.uid) {
    strncpy(info.uid, uid, sizeof(info.uid) - 1);
    info.uid[sizeof(info.uid) - 1] = '\0';
  } else if (uid == info.uid) {
    info.uid[sizeof(info.uid) - 1] = '\0';
  }

  if (length < BAMBU_HEADER_SIZE) {
    strcpy(info.materialType, "Data too short");
    return false;
  }

  if (parseTigerTag(data, length, uid, info)) return true;

  for (uint16_t i = 0; i + 5 < length; i++) {
    if (data[i] == '{') {
      int cl = (length - i) < 255 ? (length - i) : 254;
      char tmp[256]; memcpy(tmp, (const char*)&data[i], cl); tmp[cl] = '\0';
      StaticJsonDocument<256> jd;
      if (deserializeJson(jd, tmp) == DeserializationError::Ok && jd.containsKey("protocol")) {
        const char* proto = jd["protocol"] | "";
        const char* jtype = jd["type"] | "";
        if (jtype[0]) strncpy(info.materialType, jtype, sizeof(info.materialType) - 1);
        info.totalGrams = info.remainingGrams = jd["weight"] | 0;
        info.nozzleTempMin = jd["min_temp"] | 0; info.nozzleTempMax = jd["max_temp"] | 0;
        const char* ch = jd["color_hex"] | "";
        if (ch[0]) snprintf(info.colorHex, sizeof(info.colorHex), "%sFF", ch);
        const char* br = jd["brand"] | "";
        if (br[0]) strncpy(info.manufacturer, br, sizeof(info.manufacturer) - 1);
        snprintf(info.detailedType, sizeof(info.detailedType), "%s",
                 strcmp(proto, "openspool") == 0 ? "OpenSpool" :
                 strcmp(proto, "opentag3d") == 0 ? "OpenTag3D" : proto);
        info.tagReadSuccess = true;
        return true;
      }
    }
  }

  if (data[0] == BAMBU_TAG_MAGIC && data[1] == BAMBU_TAG_VERSION) {
    return parseBambuTLV(data + BAMBU_HEADER_SIZE, length - BAMBU_HEADER_SIZE, info);
  }

  return parseRawNTAG(data, length, uid, info);
}

static uint32_t readU32BE(const uint8_t* d, int off) {
  return ((uint32_t)d[off] << 24) | ((uint32_t)d[off+1] << 16) | ((uint32_t)d[off+2] << 8) | d[off+3];
}
static uint16_t readU16BE(const uint8_t* d, int off) {
  return ((uint16_t)d[off] << 8) | d[off+1];
}

static const char* ttLookupMatLabel(uint32_t id) {
  const char* r = ttDbMaterialLabel(id);
  return r ? r : "";
}
static const char* ttLookupBrand(uint32_t id) {
  const char* r = ttDbBrand(id);
  return r ? r : "";
}
static const char* ttLookupAspect(uint8_t id) {
  const char* r = ttDbAspect(id);
  return r ? r : "";
}
static const char* ttLookupTypeLabel(uint8_t id) {
  const char* r = ttDbTypeLabel(id);
  return r ? r : "";
}
static float ttLookupDiameter(uint8_t id) {
  bool found = false;
  float mm = ttDbDiameter(id, &found);
  return found ? mm : 0.0f;
}
static uint16_t ttClampU16(float v) {
  if (v < 0.0f) return 0;
  if (v > 65535.0f) return 65535;
  return (uint16_t)(v + 0.5f);
}
// Convert a raw TigerTag measure value using its ID Unit:
// weights -> grams, volumes -> millilitres; unknown/unset units default to g.
static float ttConvertMeasure(uint32_t raw, uint8_t unitId, char* unitOut, size_t unitOutSize) {
  const char* label = ttDbUnitLabel(unitId);
  if (!label) label = "";
  float v = (float)raw;
  const char* out = "g";
  if (strcmp(label, "mg") == 0)      { v /= 1000.0f; out = "g"; }
  else if (strcmp(label, "kg") == 0) { v *= 1000.0f; out = "g"; }
  else if (strcmp(label, "g") == 0)  { out = "g"; }
  else if (strcmp(label, "ml") == 0) { out = "ml"; }
  else if (strcmp(label, "cl") == 0) { v *= 10.0f; out = "ml"; }
  else if (strcmp(label, "L") == 0)  { v *= 1000.0f; out = "ml"; }
  else if (label[0])                 { out = label; }
  if (unitOut && unitOutSize) {
    strncpy(unitOut, out, unitOutSize - 1);
    unitOut[unitOutSize - 1] = '\0';
  }
  return v;
}
// Copy a fixed-size NUL/space padded UTF-8 field (28-byte custom message)
// without cutting a multi-byte character in half.
static void copyUtf8Field(char* dst, size_t dstSize, const uint8_t* src, size_t srcLen) {
  if (!dstSize) return;
  size_t maxLen = srcLen < dstSize - 1 ? srcLen : dstSize - 1;
  size_t n = 0;
  while (n < maxLen && src[n] != 0) n++;
  while (n > 0 && src[n - 1] == ' ') n--;
  if (n > 0) {
    size_t start = n;
    while (start > 0 && (src[start - 1] & 0xC0) == 0x80) start--;
    if (start > 0) {
      uint8_t lead = src[start - 1];
      size_t seq = (lead >= 0xF0) ? 4 : (lead >= 0xE0) ? 3 : (lead >= 0xC0) ? 2 : 1;
      if (start - 1 + seq > n) n = start - 1;
    } else {
      n = 0;
    }
  }
  memcpy(dst, src, n);
  dst[n] = '\0';
}

static int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
static bool parseUidHex7(const char* uid, uint8_t out[7]) {
  if (!uid) return false;
  if (strlen(uid) < 14) return false;
  for (int i = 0; i < 7; i++) {
    int hi = hexNibble(uid[i * 2]);
    int lo = hexNibble(uid[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return true;
}

bool TagParser::parseTigerTag(uint8_t* data, uint16_t length, const char* uid, SpoolInfo &info) {
  if (length < 48) return false;
  uint32_t magic = readU32BE(data, 0);
  if (magic != 0x5BF59264 && magic != 0xBC0FCB97 && magic != 0x6C41A2E1) return false;

  bool isInit = (magic == 0x6C41A2E1);
  uint32_t productId = readU32BE(data, 4);
  // Naming per spec: TigerTag+ is defined by a catalogue ID Product
  // != 0xFFFFFFFF, not by the format id and not by a signature.
  const char* ttLabel = isInit ? "TigerTag Init"
                      : (productId != 0xFFFFFFFFUL ? "TigerTag+" : "TigerTag");
  snprintf(info.detailedType, sizeof(info.detailedType), "%s", ttLabel);
  info.productId = productId;

  uint8_t idType = data[12];
  bool resin = (idType == 173);
  info.ttIdType = idType;
  const char* typeLabel = ttLookupTypeLabel(idType);
  if (typeLabel[0]) snprintf(info.ttTypeLabel, sizeof(info.ttTypeLabel), "%s", typeLabel);
  else snprintf(info.ttTypeLabel, sizeof(info.ttTypeLabel), "%u", (unsigned)idType);

  uint8_t r = data[16], g = data[17], b = data[18], a = data[19];
  snprintf(info.colorHex, sizeof(info.colorHex), "%02X%02X%02X%02X", r, g, b, a);
  snprintf(info.color, sizeof(info.color), "#%02X%02X%02X", r, g, b);
  info.ttColorAlpha = a;

  uint16_t matId = readU16BE(data, 8);
  const char* matName = ttLookupMatLabel(matId);
  if (matName[0]) snprintf(info.materialType, sizeof(info.materialType), "%s", matName);
  else snprintf(info.materialType, sizeof(info.materialType), "%u", (unsigned)matId);

  uint8_t asp1Id = data[10], asp2Id = data[11];
  const char* asp1 = ttLookupAspect(asp1Id);
  const char* asp2 = ttLookupAspect(asp2Id);
  bool a1 = asp1Id != 0 && asp1Id != 255 && asp1[0] && strcmp(asp1, "-") != 0 && strcmp(asp1, "None") != 0;
  bool a2 = asp2Id != 0 && asp2Id != 255 && asp2[0] && strcmp(asp2, "-") != 0 && strcmp(asp2, "None") != 0;
  info.aspects[0] = '\0';
  if (a1 && a2) snprintf(info.aspects, sizeof(info.aspects), "%s / %s", asp1, asp2);
  else if (a1) snprintf(info.aspects, sizeof(info.aspects), "%s", asp1);
  else if (a2) snprintf(info.aspects, sizeof(info.aspects), "%s", asp2);

  uint16_t brandId = readU16BE(data, 14);
  const char* brandName = ttLookupBrand(brandId);
  if (brandName[0]) snprintf(info.manufacturer, sizeof(info.manufacturer), "%s", brandName);
  else snprintf(info.manufacturer, sizeof(info.manufacturer), "%u", (unsigned)brandId);

  uint32_t wRaw = ((uint32_t)data[20] << 16) | ((uint32_t)data[21] << 8) | data[22];
  uint8_t unitId = data[23];
  char unit[8] = {0};
  info.totalGrams = ttClampU16(ttConvertMeasure(wRaw, unitId, unit, sizeof(unit)));
  strncpy(info.measureUnit, unit, sizeof(info.measureUnit) - 1);
  info.measureUnit[sizeof(info.measureUnit) - 1] = '\0';
  if (length >= 79) {
    uint32_t availRaw = ((uint32_t)data[76] << 16) | ((uint32_t)data[77] << 8) | data[78];
    info.remainingGrams = ttClampU16(ttConvertMeasure(availRaw, unitId, nullptr, 0));
  } else {
    info.remainingGrams = info.totalGrams;
  }

  info.nozzleTempMin = readU16BE(data, 24);
  info.nozzleTempMax = readU16BE(data, 26);
  info.twinTimestamp = readU32BE(data, 32);
  if (length >= 40) {
    info.ttTagIndex = data[39] >> 4;
    info.ttTagCount = data[39] & 0x0F;
  }
  info.color2Hex[0] = '\0';
  info.color3Hex[0] = '\0';
  info.ttColor2R = info.ttColor2G = info.ttColor2B = 0;
  info.ttColor3R = info.ttColor3G = info.ttColor3B = 0;
  info.transmissionDistanceRaw = 0;
  info.diameterMm = 0.0f;
  if (!resin && !isInit) {
    info.diameterMm = ttLookupDiameter(data[13]);
    if (length >= 39) {
      info.ttColor2R = data[36]; info.ttColor2G = data[37]; info.ttColor2B = data[38];
      if (info.ttColor2R || info.ttColor2G || info.ttColor2B)
        snprintf(info.color2Hex, sizeof(info.color2Hex), "%02X%02X%02X", info.ttColor2R, info.ttColor2G, info.ttColor2B);
    }
    if (length >= 43) {
      info.ttColor3R = data[40]; info.ttColor3G = data[41]; info.ttColor3B = data[42];
      if (info.ttColor3R || info.ttColor3G || info.ttColor3B)
        snprintf(info.color3Hex, sizeof(info.color3Hex), "%02X%02X%02X", info.ttColor3R, info.ttColor3G, info.ttColor3B);
    }
    if (length >= 46) info.transmissionDistanceRaw = readU16BE(data, 44);
  }
  info.customMessage[0] = '\0';
  if (length >= 76) copyUtf8Field(info.customMessage, sizeof(info.customMessage), data + 48, 28);

  // Offline ECDSA-P256 verification: SHA-256(UID7 || ID TigerTag || ID Product)
  // over the raw 64-byte r||s signature at user-data offset +80..+143.
  uint8_t sigStatus = TT_SIG_NONE;
  if (!isInit) {
    sigStatus = TT_SIG_UNVERIFIED;
    if (length >= 144) {
      uint8_t uid7[7];
      if (parseUidHex7(uid, uid7))
        sigStatus = ttVerifySignature(uid7, magic, productId, data + 80);
    }
  }
  info.ttSigStatus = sigStatus;
  snprintf(info.detailedType, sizeof(info.detailedType), "%s",
           isInit ? "TigerTag Init"
                  : (productId != 0xFFFFFFFFUL
                         ? (sigStatus == TT_SIG_VALID ? "TigerTag+ Certified" : "TigerTag+")
                         : "TigerTag"));

  info.tagReadSuccess = true;
  return true;
}

bool TagParser::parseBambuTLV(uint8_t* data, uint16_t length, SpoolInfo &info) {
  uint16_t pos = 0;
  while (pos + 2 <= length) {
    uint8_t type = data[pos]; uint8_t len = data[pos + 1]; pos += 2;
    if (pos + len > length) break;
    switch (type) {
      case BAMBU_TLV_TYPE_MATERIAL: if (len >= 1) { strncpy(info.materialType, materialName(data[pos]), sizeof(info.materialType) - 1); } break;
      case BAMBU_TLV_TYPE_COLOR:
        if (len >= 4) { bytesToHex(&data[pos], 3, info.colorHex); snprintf(info.color, sizeof(info.color), "#%s", info.colorHex); }
        else if (len >= 3) { bytesToHex(&data[pos], 3, info.colorHex); snprintf(info.color, sizeof(info.color), "#%s", info.colorHex); }
        break;
      case BAMBU_TLV_TYPE_WEIGHT:
        if (len >= 4) { info.remainingGrams = (data[pos] << 8) | data[pos + 1]; info.totalGrams = (data[pos + 2] << 8) | data[pos + 3]; }
        else if (len >= 2) { info.remainingGrams = (data[pos] << 8) | data[pos + 1]; }
        break;
      case BAMBU_TLV_TYPE_BATCH: if (len > 0) { uint8_t cl = len < (sizeof(info.batchNumber) - 1) ? len : (sizeof(info.batchNumber) - 1); memcpy(info.batchNumber, &data[pos], cl); info.batchNumber[cl] = '\0'; } break;
      case BAMBU_TLV_TYPE_MFG: if (len > 0) { uint8_t cl = len < (sizeof(info.manufacturer) - 1) ? len : (sizeof(info.manufacturer) - 1); memcpy(info.manufacturer, &data[pos], cl); info.manufacturer[cl] = '\0'; } break;
      default: break;
    }
    pos += len;
  }
  info.tagReadSuccess = (info.materialType[0] != '\0');
  return info.tagReadSuccess;
}

bool TagParser::parseRawNTAG(uint8_t* data, uint16_t length, const char* uid, SpoolInfo &info) {
  uint16_t pos = 0;
  while (pos + 2 <= length) {
    uint8_t tlvType = data[pos]; pos++;
    if (tlvType == 0x00 || tlvType == 0xFE) continue;
    if (tlvType == 0x03) {
      if (pos >= length) break;
      uint8_t ndefLen = data[pos]; pos++;
      int ndefEnd = pos + ndefLen;
      if (ndefEnd > length) break;
      if (pos + 2 <= length) {
        uint8_t ndefFlags = data[pos];
        uint8_t typeLen = data[pos + 1];
        uint8_t payloadLen = data[pos + 2];
        pos += 3;

        if (typeLen == 2 && pos + typeLen <= length && data[pos] == 'T' && data[pos + 1] == 'a') {
          pos += typeLen + 1;
          if (payloadLen > 0 && pos + payloadLen <= length) {
            int cl = payloadLen < (int)(sizeof(info.materialType) - 1) ? payloadLen : (int)(sizeof(info.materialType) - 1);
            memcpy(info.materialType, &data[pos], cl); info.materialType[cl] = '\0';
            StaticJsonDocument<256> jd;
            if (deserializeJson(jd, info.materialType) == DeserializationError::Ok && jd.containsKey("protocol")) {
              const char* proto = jd["protocol"] | "";
              const char* jtype = jd["type"] | "";
              if (jtype[0]) strncpy(info.materialType, jtype, sizeof(info.materialType) - 1);
              info.totalGrams = info.remainingGrams = jd["weight"] | 0;
              info.nozzleTempMin = jd["min_temp"] | 0;
              info.nozzleTempMax = jd["max_temp"] | 0;
              const char* ch = jd["color_hex"] | "";
              if (ch[0]) snprintf(info.colorHex, sizeof(info.colorHex), "%sFF", ch);
              const char* br = jd["brand"] | "";
              if (br[0]) strncpy(info.manufacturer, br, sizeof(info.manufacturer) - 1);
              snprintf(info.detailedType, sizeof(info.detailedType), "%s",
                       strcmp(proto, "openspool") == 0 ? "OpenSpool" :
                       strcmp(proto, "opentag3d") == 0 ? "OpenTag3D" : proto);
            }
            info.tagReadSuccess = true;
            return true;
          }
        }

        if (typeLen == 1 && pos + typeLen <= length && data[pos] == 'U') {
          pos += typeLen;
          if (payloadLen >= 1) {
            uint8_t uriCode = data[pos]; pos++;
            int uriLen = payloadLen - 1; if (uriLen < 0) uriLen = 0;
            int remain = length - pos; if (uriLen > remain) uriLen = remain;
            static const char* PREF[] = {"","http://www.","https://www.","http://","https://"};
            const char* prefix = (uriCode < 5) ? PREF[uriCode] : "";
            int outPos = strlen(prefix);
            if (outPos > 0 && outPos < (int)(sizeof(info.detailedType) - 1))
              memcpy(info.detailedType, prefix, outPos);
            for (int i = 0; i < uriLen && pos + i < ndefEnd && outPos < (int)(sizeof(info.detailedType) - 1); i++)
              info.detailedType[outPos++] = data[pos + i];
            info.detailedType[outPos] = '\0';

            const char* tagLabel = "SpoolTag";
            bool isSE = (strstr(info.detailedType, "tag.spoolease.io") || strstr(info.detailedType, "openspooltag"));
            if (isSE) tagLabel = "SpoolEase";
            else if (strstr(info.detailedType, "tigertag")) tagLabel = "TigerTag";

            if (isSE) {
              char seType[16] = ""; int seWE = 0, seWF = 0;
              for (const char* p = info.detailedType; *p; p++) {
                if (*p == '&' || *p == '?' || p == info.detailedType) {
                  if (p != info.detailedType) p++;
                  if (strncmp(p, "M=", 2) == 0) { p += 2; int n = 0; while (p[n] && p[n] != '&') n++;
                    if (n > 0 && n < (int)sizeof(seType)) { memcpy(seType, p, n); seType[n] = '\0'; } p += n - 1; }
                  else if (strncmp(p, "CC=", 3) == 0) { p += 3; int n = 0; while (p[n] && p[n] != '&') n++;
                    if (n > 0 && n <= (int)(sizeof(info.colorHex) - 1)) { memcpy(info.colorHex, p, n); info.colorHex[n] = '\0'; } p += n - 1; }
                  else if (strncmp(p, "SC=", 3) == 0) { p += 3; int n = 0; while (p[n] && p[n] != '&') n++;
                    if (n > 0 && n < (int)(sizeof(info.materialType) - 1)) { memcpy(info.materialType, p, n); info.materialType[n] = '\0'; } p += n - 1; }
                  else if (strncmp(p, "B=", 2) == 0) { p += 2; int n = 0; while (p[n] && p[n] != '&') n++;
                    if (n > 0 && n < (int)(sizeof(info.manufacturer) - 1)) { memcpy(info.manufacturer, p, n); info.manufacturer[n] = '\0'; } p += n - 1; }
                  else if (strncmp(p, "WE=", 3) == 0) { p += 3; seWE = atoi(p); while (*p && *p != '&') p++; p--; }
                  else if (strncmp(p, "WL=", 3) == 0) { p += 3; info.remainingGrams = atoi(p); while (*p && *p != '&') p++; p--; }
                  else if (strncmp(p, "WF=", 3) == 0) { p += 3; seWF = atoi(p); while (*p && *p != '&') p++; p--; }
                  else if (strncmp(p, "NN=", 3) == 0) { p += 3; info.nozzleTempMin = atoi(p); while (*p && *p != '&') p++; p--; }
                  else if (strncmp(p, "NX=", 3) == 0) { p += 3; info.nozzleTempMax = atoi(p); while (*p && *p != '&') p++; p--; }
                }
              }
              info.totalGrams = seWF - seWE; if (info.totalGrams < 0) info.totalGrams = info.remainingGrams;
              strncpy(info.detailedType, "SpoolEase", sizeof(info.detailedType) - 1);
              if (seType[0]) strncpy(info.materialType, seType, sizeof(info.materialType) - 1);
            } else {
              strcpy(info.materialType, tagLabel);
              snprintf(info.detailedType, sizeof(info.detailedType), "%s", tagLabel);
            }
            info.tagReadSuccess = true;
            return true;
          }
        }

        if (typeLen == 21 && pos + typeLen <= length && strncmp((const char*)&data[pos], "application/opentag3d", 21) == 0) {
          int ps = pos + typeLen;
          if (payloadLen >= 0x66 && ps + payloadLen <= length) {
            const uint8_t* p = &data[ps];
            char baseMat[6] = {0}; memcpy(baseMat, p + 0x02, 5);
            char mods[6] = {0};   memcpy(mods,   p + 0x07, 5);
            char brand[17] = {0}; memcpy(brand,  p + 0x1B, 16);
            uint8_t r = p[0x4B], g = p[0x4C], b = p[0x4D];
            uint16_t wg = ((uint16_t)p[0x5E] << 8) | p[0x5F];
            uint16_t pt = (uint16_t)p[0x60] * 5;
            for (int j = 4; j >= 0; j--) { if (baseMat[j] == ' ' || baseMat[j] == 0) baseMat[j] = 0; else break; }
            for (int j = 4; j >= 0; j--) { if (mods[j] == ' ' || mods[j] == 0) mods[j] = 0; else break; }
            for (int j = 15; j >= 0; j--) { if (brand[j] == ' ' || brand[j] == 0) brand[j] = 0; else break; }
            snprintf(info.materialType, sizeof(info.materialType), "%s%s%s", baseMat, mods[0] ? "-" : "", mods[0] ? mods : "");
            snprintf(info.colorHex, sizeof(info.colorHex), "%02X%02X%02XFF", r, g, b);
            info.totalGrams = info.remainingGrams = wg;
            info.nozzleTempMin = pt; info.nozzleTempMax = pt + 10;
            if (brand[0]) strncpy(info.manufacturer, brand, sizeof(info.manufacturer) - 1);
            strncpy(info.detailedType, "OpenTag3D", sizeof(info.detailedType) - 1);
            info.tagReadSuccess = true;
            return true;
          }
        }

        int ps = pos + typeLen;
        if (payloadLen > 0 && ps + payloadLen <= length) {
          if (data[ps] == 0x03) {
            if (parseRawNTAG(&data[ps], length - ps, uid, info)) return true;
          }
          for (int i = 0; i < payloadLen && ps + i < length; i++) {
            if (data[ps + i] == '{') {
              int cl = (payloadLen - i) < 255 ? (payloadLen - i) : 254;
              char tmp[256]; memcpy(tmp, &data[ps + i], cl); tmp[cl] = '\0';
              StaticJsonDocument<256> jd;
              if (deserializeJson(jd, tmp) == DeserializationError::Ok && jd.containsKey("protocol")) {
                const char* proto = jd["protocol"] | "";
                const char* jtype = jd["type"] | "";
                if (jtype[0]) strncpy(info.materialType, jtype, sizeof(info.materialType) - 1);
                info.totalGrams = info.remainingGrams = jd["weight"] | 0;
                info.nozzleTempMin = jd["min_temp"] | 0; info.nozzleTempMax = jd["max_temp"] | 0;
                const char* ch = jd["color_hex"] | "";
                if (ch[0]) snprintf(info.colorHex, sizeof(info.colorHex), "%sFF", ch);
                const char* br = jd["brand"] | "";
                if (br[0]) strncpy(info.manufacturer, br, sizeof(info.manufacturer) - 1);
                snprintf(info.detailedType, sizeof(info.detailedType), "%s",
                         strcmp(proto, "openspool") == 0 ? "OpenSpool" :
                         strcmp(proto, "opentag3d") == 0 ? "OpenTag3D" : proto);
                info.tagReadSuccess = true;
                return true;
              }
              break;
            }
          }
        }
      }

      char buf[64]; int n = length < 63 ? length : 63;
      memcpy(buf, data, n); buf[n] = '\0';
      if (strstr(buf, "openspool")) strcpy(info.materialType, "OpenSpool");
      else if (strstr(buf, "opentag3d") || strstr(buf, "OpenTag3D")) strcpy(info.materialType, "OpenTag3D");
      else if (strstr(buf, "tigertag")) strcpy(info.materialType, "TigerTag");
      else if (strstr(buf, "tag.spoolease.io")) strcpy(info.materialType, "SpoolEase");
      else strcpy(info.materialType, "SpoolTag");
      snprintf(info.detailedType, sizeof(info.detailedType), "%s", info.materialType);
      info.tagReadSuccess = true;
      return true;
    }
    if (tlvType == 0x01 || tlvType == 0x02) { if (pos >= length) break; pos += data[pos] + 1; }
    else if (tlvType == 0xFD) break;
    else { if (pos >= length) break; pos += data[pos] + 1; break; }
  }
  if (!info.tagReadSuccess) {
    strcpy(info.materialType, "Unknown format");
    uint8_t copyLen = length < 8 ? length : 8;
    bytesToHex(data, copyLen, info.colorHex);
  }
  return info.tagReadSuccess;
}

const char* TagParser::materialName(uint8_t id) {
  for (size_t i = 0; i < sizeof(MATERIAL_TABLE) / sizeof(MATERIAL_TABLE[0]); i++) {
    if (MATERIAL_TABLE[i].id == id) return MATERIAL_TABLE[i].name;
  }
  return "Unknown Material";
}

void TagParser::bytesToHex(uint8_t* bytes, uint8_t len, char* out) {
  for (uint8_t i = 0; i < len && i < 7; i++) {
    snprintf(out + (i * 2), 3, "%02X", bytes[i]);
  }
}

void TagParser::dumpHex(uint8_t* data, uint16_t length, char* out, uint16_t outLen) {
  uint16_t pos = 0;
  for (uint16_t i = 0; i < length && pos < outLen - 4; i++) {
    pos += snprintf(out + pos, outLen - pos, "%02X ", data[i]);
    if ((i + 1) % 16 == 0 && pos < outLen - 2) { out[pos++] = '\n'; }
  }
  out[pos] = '\0';
}
