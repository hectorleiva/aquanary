// aquanary sender: reads the JSN-SR04T and transmits the distance over LoRa.
// Board: Heltec WiFi LoRa 32(V3) (ESP32 core for Arduino)
// Libraries: RadioLib 8.0 or newer

#include <RadioLib.h>

// --- JSN-SR04T ---
const uint8_t TRIG_PIN = 48;
const uint8_t ECHO_PIN = 47;  // via voltage divider!

// ~450 cm max range round trip ≈ 26 ms; give it some headroom.
const unsigned long ECHO_TIMEOUT_US = 30000;

// Speed of sound ≈ 343 m/s at 20 °C → 0.0343 cm/µs
const float SOUND_CM_PER_US = 0.0343;

// Readings per measurement; the median of these is sent.
const int SAMPLES = 5;

// --- Battery sense (fixed by the Heltec V3 PCB) ---
const uint8_t VBAT_ADC_PIN = 1;
const uint8_t VBAT_CTRL_PIN = 37;  // enables the battery voltage divider
const float VBAT_MULTIPLIER = 4.9 * 1.045;  // divider ratio and calibration, as used by Meshtastic
const int VBAT_SAMPLES = 15;

// --- Onboard SX1262 (fixed by the Heltec V3 PCB) ---
const int LORA_NSS = 8;
const int LORA_SCK = 9;
const int LORA_MOSI = 10;
const int LORA_MISO = 11;
const int LORA_RST = 12;
const int LORA_BUSY = 13;
const int LORA_DIO1 = 14;
const int VEXT_PIN = 36;  // active LOW: powers the OLED and the LoRa antenna boost

// --- Radio settings: must match receiver.ino ---
const uint32_t FREQUENCY_HZ = RADIOLIB_UNIT_MEGA(917);  // US ISM band, clear of Meshtastic defaults; use 868 in the EU
const uint32_t BANDWIDTH_HZ = RADIOLIB_UNIT_KILO(125);
const uint8_t SPREADING_FACTOR = 10;
const uint8_t CODING_RATE = 7;  // 4/7
const uint8_t SYNC_WORD = RADIOLIB_LORA_SYNC_WORD_PRIVATE;
const int8_t TX_POWER_DBM = 20;
const uint16_t PREAMBLE_LENGTH = 8;
const RadioLibTCXOVoltage_t TCXO_VOLTAGE = RadioLibTCXOVoltage_t::Voltage1V8;

// 10 s for field testing; raise to 300000 (5 min) once deployed.
const unsigned long SEND_INTERVAL_MS = 10000;

SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);
uint32_t seq = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("aquanary sender");

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  analogSetPinAttenuation(VBAT_ADC_PIN, ADC_2_5db);  // divided battery voltage is under 1 V

  pinMode(VEXT_PIN, OUTPUT);
  digitalWrite(VEXT_PIN, LOW);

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
    while (true) delay(1000);
  }
  Serial.println("LoRa ready");
}

float readDistanceCm() {
  // Clean trigger pulse. The JSN-SR04T is happier with a longer pulse
  // than the HC-SR04's 10 µs; 20 µs works across board revisions.
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(5);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(20);
  digitalWrite(TRIG_PIN, LOW);

  // Echo pin stays HIGH for the round-trip time of the ping.
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  if (duration == 0) {
    return -1;  // timeout: no echo (out of range, or wiring issue)
  }

  return duration * SOUND_CM_PER_US / 2.0;  // /2 for there-and-back
}

// Median of several pings, ignoring ones that got no echo.
float readMedianDistanceCm() {
  float readings[SAMPLES];
  int n = 0;
  for (int i = 0; i < SAMPLES; i++) {
    float cm = readDistanceCm();
    if (cm > 0) {
      readings[n++] = cm;
    }
    delay(60);  // let echoes die down between pings
  }
  if (n == 0) {
    return -1;
  }

  // Insertion sort; n is tiny.
  for (int i = 1; i < n; i++) {
    float v = readings[i];
    int j = i - 1;
    while (j >= 0 && readings[j] > v) {
      readings[j + 1] = readings[j];
      j--;
    }
    readings[j + 1] = v;
  }
  return readings[n / 2];
}

float readBatteryVolts() {
  // The control pin idles at the "off" level, and the level that enables the
  // divider varies, so read the idle level and drive the opposite.
  pinMode(VBAT_CTRL_PIN, INPUT);
  uint8_t enableLevel = !digitalRead(VBAT_CTRL_PIN);
  pinMode(VBAT_CTRL_PIN, OUTPUT);
  digitalWrite(VBAT_CTRL_PIN, enableLevel);
  delay(10);  // let the divider settle

  uint32_t totalMilliVolts = 0;
  for (int i = 0; i < VBAT_SAMPLES; i++) {
    totalMilliVolts += analogReadMilliVolts(VBAT_ADC_PIN);
  }

  pinMode(VBAT_CTRL_PIN, ANALOG);  // stop drawing current through the divider
  return (float)totalMilliVolts / VBAT_SAMPLES / 1000.0 * VBAT_MULTIPLIER;
}

void loop() {
  float cm = readMedianDistanceCm();
  float battery = readBatteryVolts();

  // Payload: "aquanary,<seq>,<distance_cm>,<battery_v>" (distance -1 means no echo)
  String msg = "aquanary," + String(seq++) + "," + String(cm, 1) + "," + String(battery, 2);
  int state = radio.transmit(msg);
  if (state == RADIOLIB_ERR_NONE) {
    Serial.printf("Sent: %s\n", msg.c_str());
  } else {
    Serial.printf("Send failed, code %d\n", state);
  }

  delay(SEND_INTERVAL_MS);
}
