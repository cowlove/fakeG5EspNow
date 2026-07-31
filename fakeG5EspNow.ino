#include <Arduino.h>
#include <Arduino_CRC32.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

static constexpr uint32_t REPORT_PERIOD_MS = 200;
static constexpr size_t G5_REPORT_MAX_BYTES = 181;
static constexpr size_t ESPNOW_PACKET_MAX_BYTES = 200;
static constexpr uint8_t ESPNOW_CHANNEL = 1;
static constexpr float FEET_PER_METER = 3.280839895f;

// Production route/channel are intentional: TEST=1 makes synthetic logical
// reports unambiguously rejectable by winglevlr while exercising the complete
// transport used by the phone logger.
static uint32_t sequence = 0;
static uint32_t nextReportMs = 0;
static uint32_t sendAttempts = 0;
static volatile uint32_t sendCallbacks = 0;
static volatile uint32_t sendFailures = 0;
static volatile uint32_t lastSendCallbackMs = 0;
static uint32_t recoveries = 0;
static bool espNowInitialized = false;
static uint8_t broadcastAddress[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

static void onEspNowSend(const uint8_t *, esp_now_send_status_t status) {
  sendCallbacks++;
  if (status != ESP_NOW_SEND_SUCCESS) sendFailures++;
  lastSendCallbackMs = millis();
}

static bool startEspNow() {
  WiFi.mode(WIFI_STA);
  esp_wifi_set_ps(WIFI_PS_NONE);
  if (esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE) != ESP_OK)
    return false;
  if (esp_now_init() != ESP_OK) return false;
  espNowInitialized = true;
  if (esp_now_register_send_cb(onEspNowSend) != ESP_OK) return false;
  esp_wifi_set_promiscuous(true);
  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, broadcastAddress, sizeof(broadcastAddress));
  peer.channel = ESPNOW_CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  return esp_now_add_peer(&peer) == ESP_OK;
}

static void recoverEspNow(const char *reason) {
  recoveries++;
  Serial.printf("ESP-NOW recovery %lu: %s\n", (unsigned long)recoveries, reason);
  if (espNowInitialized) {
    esp_now_deinit();
    espNowInitialized = false;
  }
  startEspNow();
  lastSendCallbackMs = millis();
}

static void sendReport(uint32_t nowMs) {
  const float phase = (nowMs % 60000U) / 60000.0f;
  const bool climbing = phase < 0.5f;
  const float legPhase = climbing ? phase * 2.0f : (phase - 0.5f) * 2.0f;
  const float altitudeFeet = climbing ? 1000.0f + 2500.0f * legPhase
                                      : 3500.0f - 2500.0f * legPhase;
  const float altitudeMeters = altitudeFeet / FEET_PER_METER;
  const float pitch = climbing ? 7.0f : -4.0f;
  const float ias = climbing ? 72.0f : 90.0f;

  char report[256];
  const int length = snprintf(
      report, sizeof(report),
      "TEST=1 Q=%08lX T=%08lX P=%.2f R=0.50 HDG=270.00 TRK=271.00 "
      "IAS=%.1f TAS=%.1f PALT=%.1f MODE=0 K=0,0,0,0,0,0\n",
      (unsigned long)sequence, (unsigned long)nowMs, pitch, ias, ias + 3.0f,
      altitudeMeters);

  if (length <= 0 || (size_t)length >= sizeof(report) ||
      (size_t)length > G5_REPORT_MAX_BYTES) {
    Serial.printf("ERROR: fake G5 report length %d exceeds one-packet limit %u\n",
                  length, (unsigned)G5_REPORT_MAX_BYTES);
    return;
  }

  Arduino_CRC32 crc32;
  const uint32_t checksum = crc32.calc((const uint8_t *)report, length);
  char framed[ESPNOW_PACKET_MAX_BYTES - 2];
  const int framedLength = snprintf(framed, sizeof(framed), "%lx %s\nXOXEND\n",
                                    (unsigned long)checksum, report);
  if (framedLength <= 0 || (size_t)framedLength >= sizeof(framed)) {
    Serial.printf("ERROR: framed fake G5 report length %d exceeds packet\n",
                  framedLength);
    return;
  }
  uint8_t packet[ESPNOW_PACKET_MAX_BYTES];
  packet[0] = 'G';
  packet[1] = '5';
  memcpy(packet + 2, framed, framedLength);
  sendAttempts++;
  if (esp_now_send(broadcastAddress, packet, framedLength + 2) != ESP_OK) {
    sendFailures++;
    recoverEspNow("esp_now_send failed");
  }
  sequence++;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  if (!startEspNow()) Serial.println("ERROR: initial ESP-NOW setup failed");
  lastSendCallbackMs = millis();
  nextReportMs = millis();
  Serial.println("fakeG5EspNow ready: TEST=1, channel 1, 5 Hz");
}

void loop() {
  const uint32_t nowMs = millis();
  static uint32_t lastStatsMs = 0;
  if (sendAttempts > sendCallbacks && nowMs - lastSendCallbackMs > 1500)
    recoverEspNow("send callback stalled");
  if (nowMs - lastStatsMs >= 1000) {
    lastStatsMs = nowMs;
    Serial.printf("stats attempts=%lu callbacks=%lu failures=%lu recoveries=%lu\n",
                  (unsigned long)sendAttempts, (unsigned long)sendCallbacks,
                  (unsigned long)sendFailures, (unsigned long)recoveries);
  }
  if ((int32_t)(nowMs - nextReportMs) >= 0) {
    nextReportMs += REPORT_PERIOD_MS;
    sendReport(nowMs);
  }
  delay(1);
}
