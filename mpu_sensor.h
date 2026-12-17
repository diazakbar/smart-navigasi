#pragma once

#include <Wire.h>
#include <math.h>
#include "config.h"
#include "types.h"

// ===================== STATE SENSOR MPU6050 =====================
bool mpuAvailable = false;
uint8_t mpuAddr = 0x68;
int mpuActiveLeanAxis = MPU_LEAN_AXIS;  // 0 = X, 1 = Y (auto-detect saat dipasang berdiri/miring)
int mpuActiveFwdAxis = 1;               // 0 = X, 1 = Y, 2 = Z (sumbu maju/rem)
float mpuBaseLean = 0.0f;
float mpuBaseFwdG = 0.0f;
float mpuLeanDeg = 0.0f;                // Negatif = miring kiri, Positif = miring kanan
float mpuSmoothLean = 0.0f;
int lastDisplayedLean = 0;
unsigned long mpuLastPollMs = 0;
unsigned long mpuReactUntilMs = 0;
unsigned long mpuShockCooldownMs = 0;
MochiMood mpuReactMood = MOCHI_NONE;

static bool mpuWriteReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(mpuAddr);
  Wire.write(reg);
  Wire.write(val);
  return (Wire.endTransmission() == 0);
}

static bool mpuReadRaw(int16_t& ax, int16_t& ay, int16_t& az,
                       int16_t& gx, int16_t& gy, int16_t& gz) {
  Wire.beginTransmission(mpuAddr);
  Wire.write(0x3B);  // ACCEL_XOUT_H
  if (Wire.endTransmission(false) != 0) return false;

  uint8_t count = Wire.requestFrom((int)mpuAddr, 14, (int)true);
  if (count < 14) return false;

  ax = (Wire.read() << 8) | Wire.read();
  ay = (Wire.read() << 8) | Wire.read();
  az = (Wire.read() << 8) | Wire.read();
  Wire.read(); Wire.read();  // Skip suhu internal
  gx = (Wire.read() << 8) | Wire.read();
  gy = (Wire.read() << 8) | Wire.read();
  gz = (Wire.read() << 8) | Wire.read();
  return true;
}

static inline float mpuCalcLeanAngle(float axG, float ayG, float azG) {
  float lean = (mpuActiveLeanAxis == 0)
                   ? atan2f(axG, sqrtf(ayG * ayG + azG * azG)) * 57.2958f
                   : atan2f(ayG, sqrtf(axG * axG + azG * azG)) * 57.2958f;
  return lean * MPU_LEAN_INVERT;
}

static inline float mpuGetFwdG(float axG, float ayG, float azG) {
  if (mpuActiveFwdAxis == 0) return axG;
  if (mpuActiveFwdAxis == 1) return ayG;
  return azG;
}

static void initMpu6050() {
  Wire.begin(MPU_SDA, MPU_SCL);
  Wire.setClock(400000);

  // Cek alamat I2C 0x68 lalu 0x69
  mpuAddr = 0x68;
  Wire.beginTransmission(mpuAddr);
  if (Wire.endTransmission() != 0) {
    mpuAddr = 0x69;
    Wire.beginTransmission(mpuAddr);
    if (Wire.endTransmission() != 0) {
      mpuAvailable = false;
      Serial.println("[MPU] MPU6050 tidak terdeteksi (animasi Mochi tetap jalan normal).");
      return;
    }
  }

  // Bangunkan MPU6050 + Hardware Low-Pass Filter 44Hz (redam getaran mesin)
  mpuWriteReg(0x6B, 0x00);  // PWR_MGMT_1: wake up
  delay(40);
  mpuWriteReg(0x1A, 0x03);  // CONFIG: DLPF ~44Hz
  mpuWriteReg(0x1B, 0x08);  // GYRO_CONFIG: +-500 deg/s
  mpuWriteReg(0x1C, 0x08);  // ACCEL_CONFIG: +-4g (8192 LSB/g)

  // Kalibrasi posisi netral (20 sampel cepat ~200ms) + auto-deteksi orientasi pemasangan
  float sumAx = 0.0f, sumAy = 0.0f, sumAz = 0.0f;
  int validSamples = 0;
  for (int i = 0; i < 20; i++) {
    int16_t ax, ay, az, gx, gy, gz;
    if (mpuReadRaw(ax, ay, az, gx, gy, gz)) {
      sumAx += ax / 8192.0f;
      sumAy += ay / 8192.0f;
      sumAz += az / 8192.0f;
      validSamples++;
    }
    delay(10);
  }

  if (validSamples > 0) {
    float avgAx = sumAx / validSamples;
    float avgAy = sumAy / validSamples;
    float avgAz = sumAz / validSamples;

    // Jika sumbu lean pilihan ternyata menghadap gravitasi (dipasang berdiri/menyamping),
    // otomatis pindah ke sumbu horizontal agar kiri & kanan tetap bertanda - dan +
    mpuActiveLeanAxis = MPU_LEAN_AXIS;
    if (mpuActiveLeanAxis == 0 && fabsf(avgAx) > 0.60f && fabsf(avgAy) < 0.50f) {
      mpuActiveLeanAxis = 1;
    } else if (mpuActiveLeanAxis == 1 && fabsf(avgAy) > 0.60f && fabsf(avgAx) < 0.50f) {
      mpuActiveLeanAxis = 0;
    }

    // Pilih sumbu maju/rem (sumbu lain yang paling mendekati 0g saat tegak)
    if (mpuActiveLeanAxis == 0) {
      mpuActiveFwdAxis = (fabsf(avgAy) <= fabsf(avgAz)) ? 1 : 2;
    } else {
      mpuActiveFwdAxis = (fabsf(avgAx) <= fabsf(avgAz)) ? 0 : 2;
    }

    mpuBaseLean = mpuCalcLeanAngle(avgAx, avgAy, avgAz);
    mpuBaseFwdG = mpuGetFwdG(avgAx, avgAy, avgAz);
    mpuAvailable = true;
    mpuLastPollMs = millis();
    Serial.printf("[MPU] AKTIF di 0x%02X | Axis Lean=%c Fwd=%c | BaseG=(%.2f,%.2f,%.2f)\n",
                  mpuAddr,
                  mpuActiveLeanAxis == 0 ? 'X' : 'Y',
                  mpuActiveFwdAxis == 0 ? 'X' : (mpuActiveFwdAxis == 1 ? 'Y' : 'Z'),
                  avgAx, avgAy, avgAz);
  }
}

static void pollMpu6050() {
  if (!mpuAvailable) return;
  unsigned long now = millis();
  if (now - mpuLastPollMs < 25) return;  // ~40 Hz

  float dt = (now - mpuLastPollMs) / 1000.0f;
  if (dt > 0.2f) dt = 0.025f;
  mpuLastPollMs = now;

  int16_t ax, ay, az, gx, gy, gz;
  if (!mpuReadRaw(ax, ay, az, gx, gy, gz)) return;

  float axG = ax / 8192.0f;
  float ayG = ay / 8192.0f;
  float azG = az / 8192.0f;

  // Sudut miring + complementary filter agar halus
  float accelLean = mpuCalcLeanAngle(axG, ayG, azG) - mpuBaseLean;

  // Pilih gyro rate pada sumbu maju (roll kiri/kanan)
  int16_t rawGyro = (mpuActiveFwdAxis == 0) ? gx : ((mpuActiveFwdAxis == 1) ? gy : gz);
  float gyroRate = (rawGyro / 65.5f) * MPU_LEAN_INVERT;

  mpuLeanDeg = 0.85f * (mpuLeanDeg + gyroRate * dt) + 0.15f * accelLean;
  mpuLeanDeg = constrain(mpuLeanDeg, -55.0f, 55.0f);
  mpuSmoothLean = 0.75f * mpuSmoothLean + 0.25f * mpuLeanDeg;

  // Deteksi guncangan / polisi tidur
  float gMag = sqrtf(axG * axG + ayG * ayG + azG * azG);
  float shock = fabsf(gMag - 1.0f);
  if (shock > 0.85f && now > mpuShockCooldownMs) {
    mpuReactMood = MOCHI_SHOCK;
    mpuReactUntilMs = now + 1100;
    mpuShockCooldownMs = now + 1600;
    return;
  }

  // Deteksi ngerem mendadak / akselerasi keras
  if (now > mpuReactUntilMs) {
    float fwdDelta = mpuGetFwdG(axG, ayG, azG) - mpuBaseFwdG;
    if (fwdDelta < -0.40f) {
      mpuReactMood = MOCHI_BRAKE;
      mpuReactUntilMs = now + 850;
    } else if (fwdDelta > 0.40f) {
      mpuReactMood = MOCHI_SPEED;
      mpuReactUntilMs = now + 900;
    }
  }
}
