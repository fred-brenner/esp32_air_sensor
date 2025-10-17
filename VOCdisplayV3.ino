#include <SPI.h>
#include <TFT_eSPI.h>
#include "SparkFunCCS811.h"
#include <Wire.h>
#include <Bonezegei_DHT11.h>

#define CCS811_ADDR 0x5A

TFT_eSPI tft = TFT_eSPI();
CCS811 mySensor(CCS811_ADDR);

#define DARKER_GREY 0x18E3

uint8_t uiBrightness = 64;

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

void setup(void) {
  Serial.begin(115200);
  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);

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
  int voc = 0;
  int co2 = 0;

  if (mySensor.dataAvailable()) {
    mySensor.readAlgorithmResults();
    voc = mySensor.getTVOC();
    co2 = mySensor.getCO2();
    Serial.printf("CO2: %d ppm, VOC: %d ppb\n", co2, voc);
  }

  float tempDeg = 0;
  int hum = 0;
  if (dht.getData()) {
    tempDeg = dht.getTemperature();
    hum     = dht.getHumidity();
    Serial.printf("Temperature: %.1f°C  Humidity: %d%%\n", tempDeg, hum);
  }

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
