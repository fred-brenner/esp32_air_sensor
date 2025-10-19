#include <SPI.h>
#include <TFT_eSPI.h>
#include "SparkFunCCS811.h"
#include <Wire.h>
#include <Bonezegei_DHT11.h>
#include <WiFi.h>
#include <fauxmoESP.h>

#define CCS811_ADDR 0x5A

TFT_eSPI tft = TFT_eSPI();
CCS811 mySensor(CCS811_ADDR);

#define DARKER_GREY 0x18E3

const uint8_t DISPLAY_BRIGHTNESS = 64;
uint8_t uiBrightness = DISPLAY_BRIGHTNESS;

const char *WIFI_SSID = "YOUR_WIFI_SSID";
const char *WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char *ALEXA_DEVICE_NAME = "Air Sensor Display";

fauxmoESP fauxmo;

bool displayEnabled = true;
int currentVOC = 0;
int currentCO2 = 0;
float currentTempDeg = 0.0f;
int currentHumidity = 0;
unsigned long lastWiFiAttempt = 0;
unsigned char alexaDeviceId = 0;
bool alexaDeviceRegistered = false;

void connectToWiFi();
void setupAlexa();
void setDisplayEnabled(bool enabled);

static inline uint16_t scale565(uint16_t c, uint8_t factor) {
  uint8_t r = (c >> 11) & 0x1F;
  uint8_t g = (c >> 5)  & 0x3F;
  uint8_t b =  c        & 0x1F;
  r = (uint16_t(r) * factor + 127) >> 8;
  g = (uint16_t(g) * factor + 127) >> 8;
  b = (uint16_t(b) * factor + 127) >> 8;
  return (uint16_t(r) << 11) | (uint16_t(g) << 5) | uint16_t(b);
}
static inline uint16_t C(uint16_t color) { return scale565(color, uiBrightness); }

uint32_t runTime = 0;
bool initMeter = true;

#define SDA 37
#define SCL 39
#define TEMP 35

Bonezegei_DHT11 dht(TEMP);

// ---------- Modified ring function ----------
// drawRing(x,y,outerRadius,value,maxValue,label,color)
void drawRing(int x, int y, int r, int val, int maxVal, const char *label, uint16_t ringColor) {
  static uint16_t last_angle_voc = 30;
  static uint16_t last_angle_co2 = 30;

  // Choose which static angle to remember based on label
  uint16_t *last_angle = (strcmp(label,"VOC")==0 ? &last_angle_voc : &last_angle_co2);

  if (initMeter) {
    // draw full grey disc once
    tft.fillCircle(x, y, r, C(DARKER_GREY));
    tft.drawSmoothCircle(x, y, r, C(TFT_SILVER), C(DARKER_GREY));
    uint16_t tmp = r - 3;
    tft.drawArc(x, y, tmp, tmp - tmp / 5, 30, 330, C(TFT_BLACK), C(DARKER_GREY));
  }

  int val_angle = map(val, 0, maxVal, 30, 330);
  uint8_t thickness = r / 8;
  if (r < 25) thickness = r / 3;

  tft.drawArc(x, y, r, r - thickness, 30, val_angle, C(ringColor), C(TFT_BLACK));
  if (val_angle < *last_angle) {
    tft.drawArc(x, y, r, r - thickness, val_angle, *last_angle, C(TFT_BLACK), C(DARKER_GREY));
  }
  *last_angle = val_angle;

  // label
  tft.setTextColor(C(ringColor));
  tft.setTextSize(1);
  tft.drawCentreString(label, x, y - r - 10, 2);
}

void setDisplayEnabled(bool enabled) {
  if (displayEnabled == enabled) {
    return;
  }

  displayEnabled = enabled;
  if (displayEnabled) {
    uiBrightness = DISPLAY_BRIGHTNESS;
    initMeter = true;
    tft.fillScreen(TFT_BLACK);
    Serial.println("Display enabled");
  } else {
    uiBrightness = 0;
    tft.fillScreen(TFT_BLACK);
    Serial.println("Display disabled");
  }

  if (alexaDeviceRegistered && WiFi.status() == WL_CONNECTED) {
    fauxmo.setState(alexaDeviceId, displayEnabled, displayEnabled ? 255 : 0);
  }
}

void connectToWiFi() {
  static bool warned = false;
  if (WIFI_SSID == nullptr || *WIFI_SSID == '\0') {
    if (!warned) {
      Serial.println("WiFi SSID is not set. Update WIFI_SSID and WIFI_PASSWORD to enable network features.");
      warned = true;
    }
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Connecting to %s", WIFI_SSID);

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 30000UL) {
    delay(500);
    Serial.print('.');
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nWiFi connected. IP address: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\nWiFi connection timed out. Will retry in the background.");
  }

  lastWiFiAttempt = millis();
}

void setupAlexa() {
  fauxmo.createServer(true);
  fauxmo.setPort(80);
  fauxmo.enable(true);

  alexaDeviceId = fauxmo.addDevice(ALEXA_DEVICE_NAME);
  alexaDeviceRegistered = true;
  fauxmo.onSetState([](unsigned char device_id, const char *device_name, bool state, unsigned char value) {
    Serial.printf("Alexa requested %s to turn %s\n", device_name, state ? "ON" : "OFF");
    setDisplayEnabled(state);
  });

  if (WiFi.status() == WL_CONNECTED) {
    fauxmo.setState(alexaDeviceId, displayEnabled, displayEnabled ? 255 : 0);
  }
}

void setup(void) {
  Serial.begin(115200);
  connectToWiFi();

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);

  setupAlexa();

  Wire.begin(SDA, SCL, 100000);
  dht.begin();

  while (!mySensor.begin()) {
    Serial.println("CCS811 error. Check wiring. Retrying...");
    tft.setTextColor(C(TFT_WHITE));
    tft.drawCentreString("CCS811 failed", 120, 120, 4);
    delay(1000);
  }
  Serial.println("CCS811 initialized successfully.");
}

void loop() {
  if (WiFi.status() == WL_CONNECTED) {
    fauxmo.handle();
  } else {
    unsigned long now = millis();
    if (now - lastWiFiAttempt > 10000UL) {
      lastWiFiAttempt = now;
      connectToWiFi();
    }
  }

  if (mySensor.dataAvailable()) {
    mySensor.readAlgorithmResults();
    currentVOC = mySensor.getTVOC();
    currentCO2 = mySensor.getCO2();
    Serial.printf("CO2: %d ppm, VOC: %d ppb\n", currentCO2, currentVOC);
  }

  if (dht.getData()) {
    currentTempDeg = dht.getTemperature();
    currentHumidity = dht.getHumidity();
    Serial.printf("Temperature: %.1f°C  Humidity: %d%%\n", currentTempDeg, currentHumidity);
  }

  if (!displayEnabled) {
    delay(500);
    return;
  }

  int voc = currentVOC;
  int co2 = currentCO2;
  float tempDeg = currentTempDeg;
  int hum = currentHumidity;

  // clear center area
  tft.fillCircle(120, 120, 85, C(DARKER_GREY));

  // central temperature & humidity
  tft.setTextColor(C(TFT_WHITE));
  tft.setTextSize(2);
  String tempStr = String(tempDeg,1) + " C";
  int16_t x = 120 + (tft.textWidth(tempStr, 2) / 2);
  int16_t y = 100;
  tft.drawCentreString(tempStr, 120, y, 4);
  // draw a small circle for the degree sign
  tft.fillCircle(x - 8, y + 2, 3, C(TFT_WHITE));

  tft.setTextSize(1);
  tft.drawCentreString(String(hum) + "% rH", 120, 70, 4);

  // numeric VOC & CO2
  tft.setTextSize(1);
  tft.setTextColor(C(TFT_CYAN));
  // tft.drawCentreString(String(voc) + " ppb", 120, 180, 4);
  tft.drawCentreString(String(voc), 120, 160, 4);
  tft.setTextColor(C(TFT_YELLOW));
  // tft.drawCentreString(String(co2) + " ppm", 120, 200, 4);
  tft.drawCentreString(String(co2), 120, 180, 4);

  // outer ring for CO2 (max ~2000 ppm)
  drawRing(120, 120, 110, co2, 2500, "CO2", TFT_YELLOW);

  // inner ring for VOC (max ~1200 ppb)
  drawRing(120, 120, 90, voc, 1500, "VOC", TFT_CYAN);

  initMeter = false;
  delay(1000);
}
