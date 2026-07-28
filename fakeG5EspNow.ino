#include <Arduino.h>
#include <Arduino_CRC32.h>
#include <espNowMux.h>

static constexpr uint32_t REPORT_PERIOD_MS = 200;
static constexpr size_t G5_REPORT_MAX_BYTES = 181;

// Production route/channel are intentional: TEST=1 makes synthetic logical
// reports unambiguously rejectable by winglevlr while exercising the complete
// transport used by the phone logger.
static uint32_t sequence = 0;
static uint32_t nextReportMs = 0;

static void sendReport(uint32_t nowMs) {
  const float phase = (nowMs % 60000U) / 60000.0f;
  const bool climbing = phase < 0.5f;
  const float legPhase = climbing ? phase * 2.0f : (phase - 0.5f) * 2.0f;
  const float altitude = climbing ? 1000.0f + 2500.0f * legPhase
                                  : 3500.0f - 2500.0f * legPhase;
  const float pitch = climbing ? 7.0f : -4.0f;
  const float ias = climbing ? 72.0f : 90.0f;

  char report[256];
  const int length = snprintf(
      report, sizeof(report),
      "TEST=1 Q=%08lX T=%08lX P=%.2f R=0.50 HDG=270.00 TRK=271.00 "
      "IAS=%.1f TAS=%.1f PALT=%.1f MODE=0 K=0,0,0,0,0,0\n",
      (unsigned long)sequence, (unsigned long)nowMs, pitch, ias, ias + 3.0f,
      altitude);

  if (length <= 0 || (size_t)length >= sizeof(report) ||
      (size_t)length > G5_REPORT_MAX_BYTES) {
    Serial.printf("ERROR: fake G5 report length %d exceeds one-packet limit %u\n",
                  length, (unsigned)G5_REPORT_MAX_BYTES);
    return;
  }

  Arduino_CRC32 crc32;
  const uint32_t checksum = crc32.calc((const uint8_t *)report, length);
  char framed[ESPNowMux::physicalPacketBytes - 2];
  const int framedLength = snprintf(framed, sizeof(framed), "%lx %s\nXOXEND\n",
                                    (unsigned long)checksum, report);
  if (framedLength <= 0 || (size_t)framedLength >= sizeof(framed)) {
    Serial.printf("ERROR: framed fake G5 report length %d exceeds packet\n",
                  framedLength);
    return;
  }
  defaultEspNowMux.send("G5", (const uint8_t *)framed, framedLength);
  Serial.printf("TX Q=%08lX T=%08lX bytes=%d %s",
                (unsigned long)sequence, (unsigned long)nowMs, length, report);
  sequence++;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  defaultEspNowMux.defaultChannel = 1;
  nextReportMs = millis();
  Serial.println("fakeG5EspNow ready: TEST=1, channel 1, 5 Hz");
}

void loop() {
  const uint32_t nowMs = millis();
  if ((int32_t)(nowMs - nextReportMs) >= 0) {
    nextReportMs += REPORT_PERIOD_MS;
    sendReport(nowMs);
  }
  delay(1);
}
