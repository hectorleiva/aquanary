// JSN-SR04T "hello world" for ESP8266
// Board: Adafruit Feather HUZZAH ESP8266 (ESP8266 core for Arduino)

const uint8_t TRIG_PIN = 14;  // GPIO14, labeled "14" on the board
const uint8_t ECHO_PIN = 12;  // GPIO12, labeled "12" (via voltage divider!)

// ~450 cm max range round trip ≈ 26 ms; give it some headroom.
const unsigned long ECHO_TIMEOUT_US = 30000;

// Speed of sound ≈ 343 m/s at 20 °C → 0.0343 cm/µs
const float SOUND_CM_PER_US = 0.0343;

void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);
  delay(500);
  Serial.println();
  Serial.println("JSN-SR04T hello world");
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

void loop() {
  float cm = readDistanceCm();

  if (cm < 0) {
    Serial.println("No echo (out of range or check wiring)");
  } else {
    Serial.printf("Distance: %.1f cm\n", cm);
  }

  // The sensor needs time for echoes to die down between pings.
  // Don't go much below ~60 ms; 250–500 ms is comfortable.
  delay(500);
}
