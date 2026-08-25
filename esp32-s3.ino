#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <Adafruit_MLX90640.h>

// RGB565 color constants (not provided by Arduino_GFX_Library)
#define BLACK   0x0000
#define WHITE   0xFFFF
#define RED     0xF800

// --------------------------------------------------
// DISPLAY PINS
// --------------------------------------------------
#define EXAMPLE_PIN_NUM_LCD_SCLK 39
#define EXAMPLE_PIN_NUM_LCD_MOSI 38
#define EXAMPLE_PIN_NUM_LCD_MISO 40
#define EXAMPLE_PIN_NUM_LCD_DC   42
#define EXAMPLE_PIN_NUM_LCD_RST  -1
#define EXAMPLE_PIN_NUM_LCD_CS   45
#define EXAMPLE_PIN_NUM_LCD_BL   1

#define EXAMPLE_LCD_ROTATION 1
#define EXAMPLE_LCD_H_RES 240
#define EXAMPLE_LCD_V_RES 320

float prev_tMin = -999;
float prev_tMax = -999;
float prev_vbatt = -999;
unsigned long lastFrameTime = 0;

// --------------------------------------------------
// BATTERY ADC PIN
// --------------------------------------------------
#define BATTERY_ADC_PIN 5

// --------------------------------------------------
// MLX90640 SENSOR
// --------------------------------------------------
Adafruit_MLX90640 mlx;
float frame[32 * 24];

// --------------------------------------------------
// Display + Bus Setup
// --------------------------------------------------
Arduino_DataBus *bus = new Arduino_ESP32SPI(
    EXAMPLE_PIN_NUM_LCD_DC, EXAMPLE_PIN_NUM_LCD_CS,
    EXAMPLE_PIN_NUM_LCD_SCLK, EXAMPLE_PIN_NUM_LCD_MOSI,
    EXAMPLE_PIN_NUM_LCD_MISO
);

Arduino_GFX *gfx = new Arduino_ST7789(
    bus, EXAMPLE_PIN_NUM_LCD_RST, EXAMPLE_LCD_ROTATION, true,
    EXAMPLE_LCD_H_RES, EXAMPLE_LCD_V_RES
);

// --------------------------------------------------
// Framebuffer (Flicker-free)
// --------------------------------------------------
uint16_t screenBuf[240 * 320];

// --------------------------------------------------
// IRONBOW COLOR PALETTE — 256-entry PROGMEM LUT
// Same colors as the original ironbow function, but
// precomputed for speed (1 memory read vs float math).
// --------------------------------------------------
static const uint16_t ironbow_lut[256] PROGMEM = {
  0x000A,0x000A,0x000A,0x000B,0x000B,0x000B,0x002C,0x002C,
  0x002C,0x002D,0x002D,0x004D,0x004E,0x004E,0x004E,0x004F,
  0x006F,0x006F,0x0070,0x0070,0x0070,0x0091,0x0091,0x0091,
  0x0092,0x0092,0x00B2,0x00B3,0x00B3,0x00B3,0x00B4,0x00D4,
  0x00D4,0x00D5,0x00D5,0x00D6,0x00F6,0x00F6,0x00F7,0x00F7,
  0x00F7,0x0118,0x0118,0x0118,0x0119,0x0119,0x0139,0x013A,
  0x013A,0x013A,0x013B,0x015B,0x015B,0x015C,0x015C,0x015C,
  0x015D,0x017D,0x017D,0x017E,0x017E,0x017E,0x019F,0x019F,
  0x019F,0x019F,0x099E,0x097E,0x117D,0x117D,0x197C,0x197C,
  0x215B,0x215B,0x295A,0x295A,0x3159,0x3139,0x3938,0x3938,
  0x4137,0x4137,0x4916,0x4916,0x5115,0x5115,0x5914,0x58F4,
  0x60F3,0x60F3,0x68F2,0x68F2,0x70D1,0x70D1,0x78D0,0x78D0,
  0x80CF,0x80AF,0x88AE,0x88AE,0x90AD,0x90AD,0x988C,0x988C,
  0xA08B,0xA08B,0xA88A,0xA88A,0xB069,0xB069,0xB868,0xB868,
  0xC067,0xC047,0xC846,0xC846,0xD045,0xD045,0xD824,0xD824,
  0xE023,0xE023,0xE822,0xE802,0xF001,0xF001,0xF800,0xF800,
  0xF800,0xF820,0xF840,0xF860,0xF880,0xF8A0,0xF8C0,0xF8E0,
  0xF900,0xF920,0xF940,0xF960,0xF980,0xF9A0,0xF9C0,0xF9E0,
  0xFA00,0xFA20,0xFA40,0xFA60,0xFA80,0xFAA0,0xFAC0,0xFAE0,
  0xFB00,0xFB20,0xFB40,0xFB60,0xFB80,0xFBA0,0xFBC0,0xFBE0,
  0xFC00,0xFC20,0xFC40,0xFC60,0xFC80,0xFCA0,0xFCC0,0xFCE0,
  0xFD00,0xFD20,0xFD40,0xFD60,0xFD80,0xFDA0,0xFDC0,0xFDE0,
  0xFE00,0xFE20,0xFE40,0xFE60,0xFE80,0xFEA0,0xFEC0,0xFEE0,
  0xFF00,0xFF20,0xFF40,0xFF60,0xFF80,0xFFA0,0xFFC0,0xFFE0,
  0xFFE0,0xFFE0,0xFFE1,0xFFE1,0xFFE2,0xFFE2,0xFFE3,0xFFE3,
  0xFFE4,0xFFE4,0xFFE5,0xFFE5,0xFFE6,0xFFE6,0xFFE7,0xFFE7,
  0xFFE8,0xFFE8,0xFFE9,0xFFE9,0xFFEA,0xFFEA,0xFFEB,0xFFEB,
  0xFFEC,0xFFEC,0xFFED,0xFFED,0xFFEE,0xFFEE,0xFFEF,0xFFEF,
  0xFFF0,0xFFF0,0xFFF1,0xFFF1,0xFFF2,0xFFF2,0xFFF3,0xFFF3,
  0xFFF4,0xFFF4,0xFFF5,0xFFF5,0xFFF6,0xFFF6,0xFFF7,0xFFF7,
  0xFFF8,0xFFF8,0xFFF9,0xFFF9,0xFFFA,0xFFFA,0xFFFB,0xFFFB,
  0xFFFC,0xFFFC,0xFFFD,0xFFFD,0xFFFE,0xFFFE,0xFFFF,0xFFFF
};

uint16_t ironbow(float v) {
    uint8_t idx = (uint8_t)(constrain(v, 0.0f, 1.0f) * 255.0f);
    return pgm_read_word(&ironbow_lut[idx]);
}

// --------------------------------------------------
// Bilinear Interpolation with VERTICAL FLIP FIX
// --------------------------------------------------
float getBilinear(float *arr, float x, float y) {
    // Fix inverted hand image (vertical flip)
    y = 23.0f - y;

    int x0 = floor(x);
    int y0 = floor(y);
    int x1 = min(x0 + 1, 31);
    int y1 = min(y0 + 1, 23);

    float dx = x - x0;
    float dy = y - y0;

    float v00 = arr[y0 * 32 + x0];
    float v10 = arr[y0 * 32 + x1];
    float v01 = arr[y1 * 32 + x0];
    float v11 = arr[y1 * 32 + x1];

    float v0 = v00 * (1 - dx) + v10 * dx;
    float v1 = v01 * (1 - dx) + v11 * dx;
    return v0 * (1 - dy) + v1 * dy;
}

// --------------------------------------------------
// Read Battery Voltage (ADC PIN 5)
// --------------------------------------------------
float readBatteryVoltage() {
    float adc = analogRead(BATTERY_ADC_PIN);
    float adcVoltage = adc * (3.3 / 4095.0);
    float batteryVoltage = adcVoltage * 3.0;   // Your ×3 divider

    return batteryVoltage;
}


// --------------------------------------------------
// SETUP
// --------------------------------------------------
void setup() {
    Serial.begin(115200);

    gfx->begin(80000000);  // 80 MHz SPI for faster display push

#ifdef EXAMPLE_PIN_NUM_LCD_BL
    pinMode(EXAMPLE_PIN_NUM_LCD_BL, OUTPUT);
    digitalWrite(EXAMPLE_PIN_NUM_LCD_BL, HIGH);
#endif

    gfx->fillScreen(BLACK);

    analogReadResolution(12);
    analogSetAttenuation(ADC_11db); // Full 3.3V

    Wire.begin(48, 47);
    Wire.setClock(1000000);

    if (!mlx.begin(MLX90640_I2CADDR_DEFAULT, &Wire)) {
        gfx->setCursor(10, 10);
        gfx->setTextColor(RED);
        gfx->println("MLX90640 ERR!");
        while (1);
    }

    mlx.setMode(MLX90640_CHESS);
    mlx.setResolution(MLX90640_ADC_18BIT);
    mlx.setRefreshRate(MLX90640_8_HZ);  // Change to _16_HZ, _32_HZ etc. for more FPS

    delay(1000);
}

// --------------------------------------------------
// MAIN LOOP
// --------------------------------------------------
void loop() {
    if (mlx.getFrame(frame) != 0) return;

    float tMin = 999, tMax = -999;
    for (int i = 0; i < 768; i++) {
        if (frame[i] < tMin) tMin = frame[i];
        if (frame[i] > tMax) tMax = frame[i];
    }
    float invRange = 1.0f / (tMax - tMin);
    float xScale = 31.0f / 319.0f;
    float yScale = 23.0f / 239.0f;

    for (int y = 0; y < 240; y++) {
        // Precompute Y values once per row
        float flippedY = 23.0f - (float)y * yScale;
        int iy0 = (int)flippedY;
        if (iy0 < 0) iy0 = 0;
        if (iy0 > 23) iy0 = 23;
        int iy1 = (iy0 < 23) ? iy0 + 1 : 23;
        float dy = flippedY - iy0;
        float idy = 1.0f - dy;
        const float *row0 = &frame[iy0 * 32];
        const float *row1 = &frame[iy1 * 32];

        for (int x = 0; x < 320; x++) {
            float srcX = (float)x * xScale;
            int ix0 = (int)srcX;
            int ix1 = (ix0 < 31) ? ix0 + 1 : 31;
            float dx = srcX - ix0;
            float idx = 1.0f - dx;

            float t = (row0[ix0] * idx + row0[ix1] * dx) * idy
                    + (row1[ix0] * idx + row1[ix1] * dx) * dy;

            float norm = (t - tMin) * invRange;
            norm = constrain(norm, 0.0f, 1.0f);

            screenBuf[y * 320 + x] = ironbow(norm);
        }
    }

    gfx->draw16bitRGBBitmap(0, 15, screenBuf, 320, 240);

    unsigned long now = millis();
    if (lastFrameTime > 0 && Serial) {
        float fps = 1000.0f / (now - lastFrameTime);
        Serial.printf("new FPS: %.1f\n", fps);
    }
    lastFrameTime = now;

    float vbatt = readBatteryVoltage();
  
    updateText(tMin, tMax, vbatt);
}

void updateText(float tMin, float tMax, float vbatt) {
    // ----- Update Min/Max Temperature Text -----
    if (tMin != prev_tMin || tMax != prev_tMax) {
        // Clear only the text region (x, y, width, height)
        gfx->fillRect(0, 0, 320, 10, BLACK);

        gfx->setCursor(10, 5);
        gfx->setTextSize(1);
        gfx->setTextColor(WHITE);
        gfx->printf("Min %.1fC    Max %.1fC", tMin, tMax);

        prev_tMin = tMin;
        prev_tMax = tMax;
    }

    if (vbatt != prev_vbatt) {
        gfx->fillRect(0, 250, 320, 10, BLACK);

        gfx->setCursor(255, 5);
        gfx->setTextSize(1);
        gfx->setTextColor(WHITE);
        gfx->printf("Bat: %.2fV", vbatt);

        prev_vbatt = vbatt;
    }
}
