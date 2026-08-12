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
// IRONBOW COLOR PALETTE
// --------------------------------------------------
uint16_t ironbow(float v) {
    uint8_t r, g, b;

    if (v < 0.25f) {
        r = 0;
        g = v * 4 * 50;
        b = 80 + v * 4 * 175;
    } else if (v < 0.5f) {
        r = (v - 0.25f) * 4 * 255;
        g = 50 - (v - 0.25f) * 4 * 50;
        b = 255 - (v - 0.25f) * 4 * 255;
    } else if (v < 0.75f) {
        r = 255;
        g = (v - 0.5f) * 4 * 255;
        b = 0;
    } else {
        r = 255;
        g = 255;
        b = (v - 0.75f) * 4 * 255;
    }

    return gfx->color565(r, g, b);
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
    float adc = 0;

    for (int i = 0; i < 10; i++) {
        adc += analogRead(BATTERY_ADC_PIN);
        delay(2);
    }

    adc /= 10.0;

    float adcVoltage = adc * (3.3 / 4095.0);
    float batteryVoltage = adcVoltage * 3.0;   // Your ×3 divider

    return batteryVoltage;
}


// --------------------------------------------------
// SETUP
// --------------------------------------------------
void setup() {
    Serial.begin(115200);

    gfx->begin();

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
    mlx.setRefreshRate(MLX90640_8_HZ);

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
    
    for (int y = 0; y < 240; y++) {
        float srcY = (float)y / 239.0f * 23.0f;

        for (int x = 0; x < 320; x++) {
            float srcX = (float)x / 319.0f * 31.0f;

            float t = getBilinear(frame, srcX, srcY);
            float norm = (t - tMin) / (tMax - tMin);
            norm = constrain(norm, 0.0f, 1.0f);

            screenBuf[y * 320 + x] = ironbow(norm);
        }
    }

    gfx->draw16bitRGBBitmap(0, 15, screenBuf, 320, 240);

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
