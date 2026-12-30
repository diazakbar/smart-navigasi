#pragma once

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#if !defined(CONFIG_BT_NIMBLE_ENABLED)
  #include <BLE2902.h>
#endif
#include "config.h"
#include "types.h"

static BLECharacteristic* pDataCharGlobal = nullptr;

static void extractField(const char* src, int fieldIndex, char* dst, size_t dstSize) {
  int curField = 0;
  size_t outIdx = 0;
  for (size_t i = 0; src[i] != '\0'; i++) {
    if (src[i] == '|') {
      curField++;
      if (curField > fieldIndex) break;
      continue;
    }
    if (curField == fieldIndex && outIdx + 1 < dstSize) {
      dst[outIdx++] = src[i];
    }
  }
  dst[outIdx] = '\0';
}

class SmartNavServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    bleConnected = true;
    connDirty = true;
    Serial.println("[BLE] APK SmartNav terhubung!");
  }

  void onDisconnect(BLEServer* pServer) {
    bleConnected = false;
    restartAdv = true;
    connDirty = true;

    portENTER_CRITICAL(&dataMux);
    sharedNav.active = false;
    sharedNav.hasIcon = false;
    sharedMedia.playing = false;
    sharedMedia.title[0] = '\0';
    sharedMedia.artist[0] = '\0';
    sharedLyrics.status = LYRIC_NONE;
    sharedLyrics.progressPct = 0;
    sharedLyrics.currentLine[0] = '\0';
    sharedLyrics.nextLine[0] = '\0';
    sharedTel.speedKmh = 0;
    sharedTel.gpsFix = false;
    sharedTel.battery = -1;
    navDirty = true;
    telDirty = true;
    mediaDirty = true;
    lyricsDirty = true;
    portEXIT_CRITICAL(&dataMux);

    Serial.println("[BLE] APK terputus. Memulai ulang advertising...");
  }
};

class DataCharCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) {
    size_t len = pCharacteristic->getLength();
    uint8_t* raw = pCharacteristic->getData();
    if (raw == nullptr || len < 2) return;

    char buf[240];
    size_t copyLen = (len < sizeof(buf) - 1) ? len : (sizeof(buf) - 1);
    memcpy(buf, raw, copyLen);
    buf[copyLen] = '\0';

    if (buf[0] == 'T' && buf[1] == '|') {
      // T|HH:MM|Day, DD Mon|battery|speedKmh|gpsFix
      char fTime[10], fDate[20], fBat[8], fSpd[8], fGps[4];
      extractField(buf, 1, fTime, sizeof(fTime));
      extractField(buf, 2, fDate, sizeof(fDate));
      extractField(buf, 3, fBat, sizeof(fBat));
      extractField(buf, 4, fSpd, sizeof(fSpd));
      extractField(buf, 5, fGps, sizeof(fGps));

      portENTER_CRITICAL(&dataMux);
      strncpy(sharedTel.timeStr, fTime, sizeof(sharedTel.timeStr) - 1);
      sharedTel.timeStr[sizeof(sharedTel.timeStr) - 1] = '\0';
      strncpy(sharedTel.dateStr, fDate, sizeof(sharedTel.dateStr) - 1);
      sharedTel.dateStr[sizeof(sharedTel.dateStr) - 1] = '\0';
      sharedTel.battery = atoi(fBat);
      sharedTel.speedKmh = atoi(fSpd);
      sharedTel.gpsFix = (atoi(fGps) == 1);
      telDirty = true;
      portEXIT_CRITICAL(&dataMux);

    } else if (buf[0] == 'N' && buf[1] == '|') {
      // N|active|turnDistance|street|eta|tripInfo
      char fAct[4], fDist[28], fStreet[96], fEta[20], fTrip[36];
      extractField(buf, 1, fAct, sizeof(fAct));
      extractField(buf, 2, fDist, sizeof(fDist));
      extractField(buf, 3, fStreet, sizeof(fStreet));
      extractField(buf, 4, fEta, sizeof(fEta));
      extractField(buf, 5, fTrip, sizeof(fTrip));

      bool activeNow = (atoi(fAct) == 1);
      portENTER_CRITICAL(&dataMux);
      sharedNav.active = activeNow;
      if (!activeNow) {
        sharedNav.hasIcon = false;
      }
      strncpy(sharedNav.turnDistance, fDist, sizeof(sharedNav.turnDistance) - 1);
      sharedNav.turnDistance[sizeof(sharedNav.turnDistance) - 1] = '\0';
      strncpy(sharedNav.street, fStreet, sizeof(sharedNav.street) - 1);
      sharedNav.street[sizeof(sharedNav.street) - 1] = '\0';
      strncpy(sharedNav.eta, fEta, sizeof(sharedNav.eta) - 1);
      sharedNav.eta[sizeof(sharedNav.eta) - 1] = '\0';
      strncpy(sharedNav.tripInfo, fTrip, sizeof(sharedNav.tripInfo) - 1);
      sharedNav.tripInfo[sizeof(sharedNav.tripInfo) - 1] = '\0';
      navDirty = true;
      portEXIT_CRITICAL(&dataMux);

    } else if (buf[0] == 'B' && buf[1] == '|') {
      // B|percent (10..100)
      int pct = constrain(atoi(&buf[2]), 10, 100);
      portENTER_CRITICAL(&dataMux);
      sharedBrightness = pct;
      brightnessDirty = true;
      portEXIT_CRITICAL(&dataMux);

    } else if (buf[0] == 'M' && buf[1] == '|') {
      // M|mode (0=Speed, 1=Mochi, 2=Jam, 3=Lirik)
      int m = constrain(atoi(&buf[2]), 0, MODE_COUNT - 1);
      portENTER_CRITICAL(&dataMux);
      sharedStandbyMode = m;
      modeDirty = true;
      portEXIT_CRITICAL(&dataMux);
      Serial.printf("[MODE] Mode Standby -> %d\n", m);

    } else if (buf[0] == 'L' && buf[1] == '|') {
      // L|status|progressPct|currentLine|nextLine
      char fStat[4], fPct[6], fCur[108], fNxt[84];
      extractField(buf, 1, fStat, sizeof(fStat));
      extractField(buf, 2, fPct, sizeof(fPct));
      extractField(buf, 3, fCur, sizeof(fCur));
      extractField(buf, 4, fNxt, sizeof(fNxt));

      portENTER_CRITICAL(&dataMux);
      sharedLyrics.status = (uint8_t)constrain(atoi(fStat), 0, 4);
      sharedLyrics.progressPct = (uint8_t)constrain(atoi(fPct), 0, 100);
      strncpy(sharedLyrics.currentLine, fCur, sizeof(sharedLyrics.currentLine) - 1);
      sharedLyrics.currentLine[sizeof(sharedLyrics.currentLine) - 1] = '\0';
      strncpy(sharedLyrics.nextLine, fNxt, sizeof(sharedLyrics.nextLine) - 1);
      sharedLyrics.nextLine[sizeof(sharedLyrics.nextLine) - 1] = '\0';
      lyricsDirty = true;
      portEXIT_CRITICAL(&dataMux);

    } else if (buf[0] == 'P' && buf[1] == '|') {
      // P|playing|title|artist
      char fPlay[4], fTitle[48], fArtist[36];
      extractField(buf, 1, fPlay, sizeof(fPlay));
      extractField(buf, 2, fTitle, sizeof(fTitle));
      extractField(buf, 3, fArtist, sizeof(fArtist));

      bool playingNow = (atoi(fPlay) == 1);
      portENTER_CRITICAL(&dataMux);
      sharedMedia.playing = playingNow;
      strncpy(sharedMedia.title, fTitle, sizeof(sharedMedia.title) - 1);
      sharedMedia.title[sizeof(sharedMedia.title) - 1] = '\0';
      strncpy(sharedMedia.artist, fArtist, sizeof(sharedMedia.artist) - 1);
      sharedMedia.artist[sizeof(sharedMedia.artist) - 1] = '\0';
      mediaDirty = true;
      portEXIT_CRITICAL(&dataMux);

    } else if (buf[0] == 'A' && buf[1] == '|') {
      // A|kind(C/W)|sender|message
      char fKind[4], fSender[36], fMsg[140];
      extractField(buf, 1, fKind, sizeof(fKind));
      extractField(buf, 2, fSender, sizeof(fSender));
      extractField(buf, 3, fMsg, sizeof(fMsg));

      portENTER_CRITICAL(&dataMux);
      sharedAlert.kind = (fKind[0] == 'C') ? 'C' : 'W';
      strncpy(sharedAlert.sender, fSender, sizeof(sharedAlert.sender) - 1);
      sharedAlert.sender[sizeof(sharedAlert.sender) - 1] = '\0';
      strncpy(sharedAlert.message, fMsg, sizeof(sharedAlert.message) - 1);
      sharedAlert.message[sizeof(sharedAlert.message) - 1] = '\0';
      alertDirty = true;
      portEXIT_CRITICAL(&dataMux);
      Serial.printf("[ALERT] (%c) %s: %s\n", fKind[0], fSender, fMsg);

    } else if (buf[0] == 'S' && buf[1] == '|') {
      // S|T = Tes Buzzer, atau S|master|maps|notif|bat|sys
      if (buf[2] == 'T') {
        portENTER_CRITICAL(&dataMux);
        buzzerTestDirty = true;
        portEXIT_CRITICAL(&dataMux);
      } else {
        // S|master|maps|notif|bat|sys[|volume]
        char fM[4], fNav[4], fNotif[4], fBat[4], fSys[4], fVol[8];
        extractField(buf, 1, fM, sizeof(fM));
        extractField(buf, 2, fNav, sizeof(fNav));
        extractField(buf, 3, fNotif, sizeof(fNotif));
        extractField(buf, 4, fBat, sizeof(fBat));
        extractField(buf, 5, fSys, sizeof(fSys));
        extractField(buf, 6, fVol, sizeof(fVol));

        portENTER_CRITICAL(&dataMux);
        sharedBuzzer.master  = (atoi(fM) == 1);
        sharedBuzzer.maps    = (atoi(fNav) == 1);
        sharedBuzzer.notif   = (atoi(fNotif) == 1);
        sharedBuzzer.battery = (atoi(fBat) == 1);
        sharedBuzzer.system  = (atoi(fSys) == 1);
        if (fVol[0] != '\0') {
          sharedBuzzer.volume = constrain(atoi(fVol), 10, 100);
        }
        buzzerCfgDirty = true;
        portEXIT_CRITICAL(&dataMux);
        Serial.printf("[BUZZER] Config -> M:%d Nav:%d Notif:%d Bat:%d Sys:%d Vol:%d%%\n",
                      atoi(fM), atoi(fNav), atoi(fNotif), atoi(fBat), atoi(fSys), sharedBuzzer.volume);
      }
    }
  }
};

class IconCharCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) {
    size_t len = pCharacteristic->getLength();
    uint8_t* raw = pCharacteristic->getData();
    if (raw == nullptr || len < 4) return;

    uint16_t offset = (uint16_t)raw[0] | ((uint16_t)raw[1] << 8);
    uint8_t flags = raw[2];
    size_t payloadLen = len - 3;

    if (offset >= ICON_BYTES) return;
    if (offset + payloadLen > ICON_BYTES) {
      payloadLen = ICON_BYTES - offset;
    }

    memcpy(&stagingIconBuf[offset], &raw[3], payloadLen);

    if (flags & 0x01) {
      portENTER_CRITICAL(&dataMux);
      memcpy(sharedIconBuf, stagingIconBuf, ICON_BYTES);
      sharedNav.hasIcon = true;
      iconDirty = true;
      portEXIT_CRITICAL(&dataMux);
    }
  }
};

static void initBleServer() {
  BLEDevice::init(BLE_DEVICE_NAME);
  BLEDevice::setMTU(517);

  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(new SmartNavServerCallbacks());

  BLEService* pService = pServer->createService(SERVICE_UUID);

  BLECharacteristic* pDataChar = pService->createCharacteristic(
    CHAR_DATA_UUID,
    BLECharacteristic::PROPERTY_WRITE |
    BLECharacteristic::PROPERTY_WRITE_NR |
    BLECharacteristic::PROPERTY_NOTIFY
  );
#if !defined(CONFIG_BT_NIMBLE_ENABLED)
  pDataChar->addDescriptor(new BLE2902());
#endif
  pDataChar->setCallbacks(new DataCharCallbacks());
  pDataCharGlobal = pDataChar;

  BLECharacteristic* pIconChar = pService->createCharacteristic(
    CHAR_ICON_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  pIconChar->setCallbacks(new IconCharCallbacks());

  pService->start();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();
}

// Kirim notifikasi perubahan mode ke APK (misalnya saat diganti lewat double-tap touch)
static void notifyBleStandbyMode(int mode) {
  if (!bleConnected || pDataCharGlobal == nullptr) return;
  char msg[8];
  snprintf(msg, sizeof(msg), "M|%d", constrain(mode, 0, MODE_COUNT - 1));
  pDataCharGlobal->setValue((uint8_t*)msg, strlen(msg));
  pDataCharGlobal->notify();
}
