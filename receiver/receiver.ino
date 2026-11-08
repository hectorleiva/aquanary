// aquanary receiver: listens for distance readings over LoRa and shows them
// on the serial monitor and the onboard OLED.
// Board: Heltec WiFi LoRa 32(V3) (ESP32 core for Arduino)
// Libraries: RadioLib, "ESP8266 and ESP32 OLED driver for SSD1306 displays" (ThingPulse)

#include <RadioLib.h>
#include <Wire.h>
#include <SSD1306Wire.h>

// --- Onboard SX1262 (fixed by the Heltec V3 PCB) ---
const int LORA_NSS = 8;
const int LORA_SCK = 9;
const int LORA_MOSI = 10;
const int LORA_MISO = 11;
const int LORA_RST = 12;
const int LORA_BUSY = 13;
const int LORA_DIO1 = 14;
const int VEXT_PIN = 36;  // active LOW: powers the OLED and the LoRa antenna boost

// --- Onboard OLED ---
const int OLED_SDA = 17;
const int OLED_SCL = 18;
const int OLED_RST = 21;

// --- Radio settings: must match sender.ino ---
const float FREQ_MHZ = 915.0;  // US ISM band; use 868.0 in the EU
const float BANDWIDTH_KHZ = 125.0;
const uint8_t SPREADING_FACTOR = 9;
const uint8_t CODING_RATE = 7;  // 4/7
const uint8_t SYNC_WORD = RADIOLIB_SX126X_SYNC_WORD_PRIVATE;
const int8_t TX_POWER_DBM = 14;
const uint16_t PREAMBLE_LENGTH = 8;
const float TCXO_VOLTAGE = 1.8;

SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);
SSD1306Wire display(0x3c, OLED_SDA, OLED_SCL);

volatile bool packetReceived = false;

// Called from an interrupt when the radio has a packet; keep it tiny.
void IRAM_ATTR onPacket() {
  packetReceived = true;
}

void showStatus(const String& line1, const String& line2, const String& line3) {
  display.clear();
  display.setFont(ArialMT_Plain_10);
  display.drawString(0, 0, line1);
  display.setFont(ArialMT_Plain_24);
  display.drawString(0, 16, line2);
  display.setFont(ArialMT_Plain_10);
  display.drawString(0, 50, line3);
  display.display();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("aquanary receiver");

  pinMode(VEXT_PIN, OUTPUT);
  digitalWrite(VEXT_PIN, LOW);
  delay(50);

  pinMode(OLED_RST, OUTPUT);
  digitalWrite(OLED_RST, LOW);
  delay(20);
  digitalWrite(OLED_RST, HIGH);
  display.init();
  showStatus("aquanary receiver", "waiting", "");

  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);
  int state = radio.begin(FREQ_MHZ, BANDWIDTH_KHZ, SPREADING_FACTOR, CODING_RATE,
                          SYNC_WORD, TX_POWER_DBM, PREAMBLE_LENGTH, TCXO_VOLTAGE);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("LoRa init failed, code %d\n", state);
    showStatus("LoRa init failed", "code " + String(state), "");
    while (true) delay(1000);
  }
  radio.setDio2AsRfSwitch(true);

  radio.setPacketReceivedAction(onPacket);
  radio.startReceive();
  Serial.println("Listening");
}

void loop() {
  if (!packetReceived) {
    return;
  }
  packetReceived = false;

  String msg;
  int state = radio.readData(msg);
  float rssi = radio.getRSSI();
  float snr = radio.getSNR();

  if (state == RADIOLIB_ERR_NONE) {
    // Expected payload: "aquanary,<seq>,<distance_cm>"
    int first = msg.indexOf(',');
    int second = msg.indexOf(',', first + 1);
    if (msg.startsWith("aquanary,") && second > 0) {
      String seq = msg.substring(first + 1, second);
      float cm = msg.substring(second + 1).toFloat();
      String signal = "RSSI " + String(rssi, 0) + " dBm  SNR " + String(snr, 1);

      Serial.printf("#%s  distance %.1f cm  (%s)\n", seq.c_str(), cm, signal.c_str());
      showStatus("Packet #" + seq, cm < 0 ? String("no echo") : String(cm, 1) + " cm", signal);
    } else {
      Serial.printf("Ignored unknown packet: %s\n", msg.c_str());
    }
  } else if (state == RADIOLIB_ERR_CRC_MISMATCH) {
    Serial.println("Packet with bad CRC");
  } else {
    Serial.printf("Receive failed, code %d\n", state);
  }

  radio.startReceive();
}
