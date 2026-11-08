// aquanary receiver: listens for distance readings over LoRa and shows them
// on the serial monitor and the onboard OLED.
// Board: Heltec WiFi LoRa 32(V3) (ESP32 core for Arduino)
// Libraries: RadioLib 8.0 or newer, "ESP8266 and ESP32 OLED driver for SSD1306 displays" (ThingPulse)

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
const uint32_t FREQUENCY_HZ = RADIOLIB_UNIT_MEGA(917);  // US ISM band, clear of Meshtastic defaults; use 868 in the EU
const uint32_t BANDWIDTH_HZ = RADIOLIB_UNIT_KILO(125);
const uint8_t SPREADING_FACTOR = 10;
const uint8_t CODING_RATE = 7;  // 4/7
const uint8_t SYNC_WORD = RADIOLIB_LORA_SYNC_WORD_PRIVATE;
const int8_t TX_POWER_DBM = 20;
const uint16_t PREAMBLE_LENGTH = 8;
const RadioLibTCXOVoltage_t TCXO_VOLTAGE = RadioLibTCXOVoltage_t::Voltage1V8;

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
  radio.tcxoVoltage = TCXO_VOLTAGE;

  ConfigLoRa_t config;
  config.frequency = FREQUENCY_HZ;
  config.bandwidth = BANDWIDTH_HZ;
  config.spreadingFactor = SPREADING_FACTOR;
  config.codingRate = CODING_RATE;
  config.syncWord = SYNC_WORD;
  config.power = TX_POWER_DBM;
  config.preambleLength = PREAMBLE_LENGTH;

  int state = radio.begin(config);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("LoRa init failed, code %d\n", state);
    showStatus("LoRa init failed", "code " + String(state), "");
    while (true) delay(1000);
  }

  radio.setIrqAction(onPacket);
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
    // Expected payload: "aquanary,<seq>,<distance_cm>,<battery_v>"
    int first = msg.indexOf(',');
    int second = msg.indexOf(',', first + 1);
    int third = msg.indexOf(',', second + 1);
    if (msg.startsWith("aquanary,") && second > 0 && third > 0) {
      String seq = msg.substring(first + 1, second);
      float cm = msg.substring(second + 1, third).toFloat();
      float battery = msg.substring(third + 1).toFloat();
      String signal = "RSSI " + String(rssi, 0) + " dBm  SNR " + String(snr, 1);

      Serial.printf("#%s  distance %.1f cm  battery %.2f V  (%s)\n", seq.c_str(), cm, battery, signal.c_str());
      showStatus("Packet #" + seq + "   Batt " + String(battery, 2) + " V", cm < 0 ? String("no echo") : String(cm, 1) + " cm", signal);
    } else {
      Serial.printf("Ignored unknown packet: %s\n", msg.c_str());
    }
  } else {
    Serial.printf("Receive failed, code %d\n", state);
  }

  radio.startReceive();
}
