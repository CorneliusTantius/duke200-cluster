#include "screen.h"
#include "duke200.h"
#include "fonts.h"

// Placeholders: check these limits against the owner's manual.
static const int MAX_RPM = 11000, SHIFT_RPM = 9500, HOT_C = 110, LOW_FUEL = 15, LOW_BATTERY_MV = 11800, HIGH_BATTERY_MV = 15000;
static const uint32_t BLACK = 0x0B0B0Bu, WHITE = 0xFFFFFFu, ORANGE = 0xF26A00u, RED = 0xD90000u, DARK_RED = 0x8F0000u,
                      GREEN = 0x2BE35Au, BLUE = 0x55AAFFu, AMBER = 0xFFB000u, LAMP_RED = 0xFF4A3Du;
static const int W = 800, H = 480;

static const char *const NUMBERS[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11"};

using Gfx = lgfx::LGFXBase;
using lgfx::baseline_left;
using lgfx::baseline_center;
using lgfx::baseline_right;

// Current values, ready to print.
struct View {
  int rpm, coolant, fuel;
  bool shift, hot;
  char speed[8], gear[4], temp[12], odometer[16], trip[20];
};

static void text(Gfx &g, const char *s, int x, int y, float size, uint32_t color, lgfx::textdatum_t align) {
  g.setTextSize(size);
  g.setTextColor(color);
  g.setTextDatum(align);
  g.drawString(s, x, y);
}

static void bar(Gfx &g, int x, int y, int w, int value, int max, uint32_t color, uint32_t track) {
  if (value < 0) value = 0;
  if (value > max) value = max;
  g.fillRect(x, y, w, 20, track);
  g.fillRect(x, y, w * value / max, 20, color);
}

// Lamps: a black tile only while lit, always in the same place. (x, y) is the centre.
static void lamp(Gfx &g, int x, int y) { g.fillRoundRect(x - 32, y - 22, 64, 44, 6, BLACK); }

static void turnLamp(Gfx &g, int x, int y, int dir) {
  lamp(g, x, y);
  g.fillTriangle(x + dir * 24, y, x, y - 18, x, y + 18, GREEN);
  g.fillRect(dir > 0 ? x - 22 : x, y - 7, 23, 15, GREEN);
}

static void beamLamp(Gfx &g, int x, int y) {
  lamp(g, x, y);
  g.fillEllipse(x + 2, y, 20, 15, BLUE);
  g.fillRect(x - 20, y - 16, 22, 33, BLACK);
  for (int i = 0; i < 4; i++) g.fillRect(x - 22, y - 14 + i * 8, 19, 4, BLUE);
}

static void oilLamp(Gfx &g, int x, int y) {
  lamp(g, x, y);
  g.fillRect(x - 14, y - 4, 24, 15, LAMP_RED);
  g.fillTriangle(x + 10, y + 10, x + 10, y + 1, x + 25, y - 8, LAMP_RED);  // spout
  g.fillRect(x - 24, y - 4, 10, 3, LAMP_RED);                       // handle
  g.fillRect(x - 24, y - 4, 3, 9, LAMP_RED);
  g.fillRect(x - 3, y - 11, 3, 7, LAMP_RED);
  g.fillRect(x - 7, y - 13, 11, 3, LAMP_RED);
  g.fillCircle(x + 24, y + 6, 3, LAMP_RED);                         // drop
}

static void engineLamp(Gfx &g, int x, int y) {
  lamp(g, x, y);
  g.fillRect(x - 13, y - 7, 26, 20, AMBER);
  g.fillRect(x - 2, y - 13, 4, 6, AMBER);
  g.fillRect(x - 9, y - 15, 18, 4, AMBER);
  g.fillRect(x - 19, y, 6, 4, AMBER);
  g.fillRect(x - 23, y - 6, 4, 16, AMBER);
  g.fillRect(x + 13, y - 1, 5, 10, AMBER);
  g.fillRect(x + 18, y - 5, 5, 18, AMBER);
}

static void batteryLamp(Gfx &g, int x, int y) {
  lamp(g, x, y);
  g.fillRect(x - 20, y - 10, 40, 25, LAMP_RED);
  g.fillRect(x - 15, y - 15, 8, 5, LAMP_RED);
  g.fillRect(x + 7, y - 15, 8, 5, LAMP_RED);
  g.fillRect(x - 16, y + 1, 11, 3, BLACK);
  g.fillRect(x + 5, y + 1, 11, 3, BLACK);
  g.fillRect(x + 9, y - 3, 3, 11, BLACK);
}

static void fuelLamp(Gfx &g, int x, int y) {
  lamp(g, x, y);
  g.fillRect(x - 15, y - 15, 20, 30, AMBER);
  g.fillRect(x - 11, y - 11, 12, 9, BLACK);
  g.fillRect(x + 5, y + 3, 6, 3, AMBER);  // hose
  g.fillRect(x + 8, y + 3, 3, 10, AMBER);
  g.fillRect(x + 8, y + 11, 9, 3, AMBER);
  g.fillRect(x + 14, y - 8, 3, 20, AMBER);
  g.fillTriangle(x + 8, y - 14, x + 17, y - 7, x + 14, y - 4, AMBER);
}

// The five warning lamps, 76 px apart, centred on (x, y).
static void warnings(Gfx &g, const Dash &d, int x, int y) {
  int faults, codes;
  bool engine = (dukeGet(FAULTS, faults) && faults) || (dukeGet(CODES, codes) && codes);
  if (d.highBeam) beamLamp(g, x - 152, y);
  if (d.oil) oilLamp(g, x - 76, y);
  if (engine) engineLamp(g, x, y);
  if (d.batteryMv >= 0 && (d.batteryMv < LOW_BATTERY_MV || d.batteryMv > HIGH_BATTERY_MV)) batteryLamp(g, x + 76, y);
  if (d.fuel >= 0 && d.fuel < LOW_FUEL) fuelLamp(g, x + 152, y);
}

// Fault codes under each other, (x, y) is the top left corner. Needs FONT_SMALL.
static void faultCodes(Gfx &g, int x, int y) {
  int codes, faults;
  if (!dukeGet(CODES, codes) || !codes) return;
  uint16_t second = codes & 0xFFFF;
  if (!dukeGet(FAULTS, faults)) faults = 0;
  int rows = 1 + (second != 0) + (faults > 2);
  char s[6], more[8];
  g.fillRoundRect(x, y, 106, rows * 32 + 8, 6, BLACK);
  codeText(uint32_t(codes) >> 16, s);
  text(g, s, x + 53, y + 31, 0.7f, AMBER, baseline_center);
  codeText(second, s);
  if (second) text(g, s, x + 53, y + 63, 0.7f, AMBER, baseline_center);
  snprintf(more, sizeof more, "+%d", faults - 2);
  if (faults > 2) text(g, more, x + 53, y + 95, 0.7f, AMBER, baseline_center);
}

static void turnSignals(Gfx &g, const Dash &d, int y) {
  if (d.left) turnLamp(g, 62, y, -1);
  if (d.right) turnLamp(g, 738, y, 1);
}

// A: orange rpm sweep behind the whole screen.
static void drawSweep(Gfx &g, const View &v, const Dash &d) {
  uint32_t bg = v.shift ? RED : 0xAAA7A1u, ink = v.shift ? WHITE : BLACK;
  g.fillScreen(bg);
  if (!v.shift) {
    int top = W * v.rpm / MAX_RPM, bottom = top > 60 ? top - 60 : 0;  // slanted right edge
    g.fillRect(0, 0, bottom, 388, ORANGE);
    if (top > 0) g.fillTriangle(bottom, 0, top, 0, bottom, 388, ORANGE);
    g.fillRect(W * SHIFT_RPM / MAX_RPM, 0, W, 12, RED);
  }
  g.loadFont(FONT_SMALL);
  for (int i = 1; i < MAX_RPM / 1000; i++) {
    int x = W * i * 1000 / MAX_RPM;
    g.fillRect(x - 1, 0, 3, 22, ink);
    text(g, NUMBERS[i], x, 54, 0.75f, ink, baseline_center);
  }
  text(g, "km/h", 482, 336, 0.85f, ink, baseline_left);
  faultCodes(g, 476, 130);
  uint32_t foot = v.hot ? WHITE : ink, track = v.hot || v.shift ? DARK_RED : 0x827F79u;
  if (v.hot) g.fillRect(0, 388, W, H - 388, RED);
  g.fillRect(0, 386, W, 4, ink);
  text(g, v.temp, 30, 449, 1, foot, baseline_left);
  text(g, "Fuel", 208, 446, 0.77f, foot, baseline_left);
  bar(g, 290, 424, 200, v.fuel, 100, foot, track);
  text(g, v.odometer, 770, 429, 0.77f, foot, baseline_right);
  text(g, v.trip, 770, 465, 0.77f, foot, baseline_right);
  g.loadFont(FONT_BIG);
  text(g, v.speed, 468, 336, 1, ink, baseline_right);
  g.fillRoundRect(590, 118, 180, 224, 10, ink);
  text(g, v.gear, 680, 305, 0.78f, bg, baseline_center);
  warnings(g, d, 376, 89);
  turnSignals(g, d, 89);
}

// B: round rev counter on black.
static void drawDial(Gfx &g, const View &v, const Dash &d) {
  uint32_t bg = v.shift ? RED : BLACK, track = v.shift ? DARK_RED : 0x3A3835u, sweep = v.shift ? WHITE : ORANGE;
  const int cx = 400, cy = 240;
  auto angle = [](int rpm) { return 135 + 270.0f * rpm / MAX_RPM; };
  g.fillScreen(bg);
  g.fillArc(cx, cy, 200, 228, angle(0), angle(MAX_RPM), track);
  g.fillArc(cx, cy, 200, 206, angle(SHIFT_RPM), angle(MAX_RPM), v.shift ? WHITE : LAMP_RED);
  if (v.rpm > 0) g.fillArc(cx, cy, 200, 228, angle(0), angle(v.rpm), sweep);
  g.loadFont(FONT_SMALL);
  for (int i = 0; i <= MAX_RPM / 1000; i++) {
    float a = angle(i * 1000) * 3.14159f / 180;
    text(g, NUMBERS[i], cx + 177 * cosf(a), cy + 177 * sinf(a) + 11, 0.7f, WHITE, baseline_center);
  }
  text(g, "km/h", cx, 340, 0.77f, WHITE, baseline_center);
  faultCodes(g, 32, 316);
  text(g, v.temp, 785, 170, 0.85f, v.hot && !v.shift ? LAMP_RED : WHITE, baseline_right);
  bar(g, 655, 184, 130, v.coolant - 40, 80, v.hot && !v.shift ? LAMP_RED : WHITE, track);
  text(g, v.fuel < 0 ? "Fuel --" : "Fuel", 785, 280, 0.85f, WHITE, baseline_right);
  bar(g, 655, 294, 130, v.fuel, 100, WHITE, track);
  text(g, v.odometer, 15, 452, 0.6f, WHITE, baseline_left);
  text(g, v.trip, 785, 452, 0.6f, WHITE, baseline_right);
  g.loadFont(FONT_BIG);
  text(g, v.speed, cx, 292, 0.6f, WHITE, baseline_center);
  text(g, v.gear, 85, 300, 0.7f, sweep, baseline_center);
  warnings(g, d, cx, 440);
  turnSignals(g, d, 50);
}

// C: race dash, rising rpm blocks and the gear in the middle.
static void drawRace(Gfx &g, const View &v, const Dash &d) {
  uint32_t bg = v.shift ? RED : 0x0E2338u, track = v.shift ? DARK_RED : 0x2A4865u;
  g.fillScreen(bg);
  g.loadFont(FONT_SMALL);
  for (int i = 0; i < MAX_RPM / 500; i++) {
    int x = 12 + i * 777 / 22, h = 36 + i * 4, start = i * 500;
    uint32_t lit = v.shift ? WHITE : start >= SHIFT_RPM ? LAMP_RED : ORANGE;
    g.fillRect(x, 130 - h, 30, h, v.rpm > start ? lit : track);
    if (i && i % 2 == 0) text(g, NUMBERS[i / 2], x, 158, 0.6f, WHITE, baseline_center);
  }
  text(g, "km/h", 335, 376, 0.77f, WHITE, baseline_right);
  faultCodes(g, 102, 345);
  text(g, v.temp, 785, 215, 0.85f, v.hot && !v.shift ? LAMP_RED : WHITE, baseline_right);
  bar(g, 605, 226, 180, v.coolant - 40, 80, v.hot && !v.shift ? LAMP_RED : WHITE, track);
  text(g, v.fuel < 0 ? "Fuel --" : "Fuel", 785, 293, 0.85f, WHITE, baseline_right);
  bar(g, 605, 304, 180, v.fuel, 100, WHITE, track);
  text(g, v.odometer, 785, 360, 0.6f, WHITE, baseline_right);
  text(g, v.trip, 785, 392, 0.6f, WHITE, baseline_right);
  g.loadFont(FONT_BIG);
  text(g, v.speed, 335, 336, 0.65f, WHITE, baseline_right);
  text(g, v.gear, 470, 376, 1, v.shift ? WHITE : ORANGE, baseline_center);
  warnings(g, d, 400, 443);
  turnSignals(g, d, 443);
}

// D: as little as possible, dark on light.
static void drawMinimal(Gfx &g, const View &v, const Dash &d) {
  uint32_t bg = v.shift ? RED : 0xE4E1DBu, ink = v.shift ? WHITE : BLACK;
  g.fillScreen(bg);
  g.fillRect(0, 0, W, 34, v.shift ? DARK_RED : 0xC3BFB7u);
  g.fillRect(0, 0, W * v.rpm / MAX_RPM, 34, v.shift ? WHITE : ORANGE);
  g.fillRect(W * SHIFT_RPM / MAX_RPM, 0, 4, 34, v.shift ? RED : BLACK);
  g.loadFont(FONT_SMALL);
  text(g, "km/h", 400, 384, 0.77f, ink, baseline_center);
  faultCodes(g, 30, 200);
  if (v.hot) g.fillRect(0, 410, W, 70, RED);
  uint32_t foot = v.hot ? WHITE : ink;
  text(g, v.temp, 30, 460, 1, foot, baseline_left);
  char fuel[16];
  if (v.fuel >= 0) snprintf(fuel, sizeof fuel, "Fuel %d %%", v.fuel);
  text(g, v.fuel >= 0 ? fuel : "Fuel --", 345, 460, 1, foot, baseline_center);
  text(g, v.trip, 770, 460, 1, foot, baseline_right);
  g.loadFont(FONT_BIG);
  text(g, v.speed, 400, 335, 1, ink, baseline_center);
  text(g, v.gear, 710, 335, 0.5f, ink, baseline_center);
  warnings(g, d, 400, 80);
  turnSignals(g, d, 80);
}

void drawScreen(Gfx &g, const Dash &d, int design) {
  View v = {};
  int speed, gear;
  if (!dukeGet(RPM, v.rpm)) v.rpm = 0;
  if (v.rpm > MAX_RPM) v.rpm = MAX_RPM;
  if (dukeGet(COOLANT, v.coolant)) snprintf(v.temp, sizeof v.temp, "%d °C", v.coolant);
  else { v.coolant = 0; strcpy(v.temp, "-- °C"); }
  if (dukeGet(SPEED, speed)) snprintf(v.speed, sizeof v.speed, "%d", speed);
  else strcpy(v.speed, "--");
  if (!dukeGet(GEAR, gear)) strcpy(v.gear, "-");
  else { v.gear[0] = gear ? '0' + gear : 'N'; }
  v.shift = v.rpm >= SHIFT_RPM;
  v.hot = v.coolant >= HOT_C;
  v.fuel = d.fuel;
  snprintf(v.odometer, sizeof v.odometer, "%lu km", (unsigned long)(d.odometerM / 1000));
  snprintf(v.trip, sizeof v.trip, "Trip %lu.%lu km", (unsigned long)(d.tripM / 1000), (unsigned long)(d.tripM / 100 % 10));

  if (design == 1) drawDial(g, v, d);
  else if (design == 2) drawRace(g, v, d);
  else if (design == 3) drawMinimal(g, v, d);
  else drawSweep(g, v, d);
  g.unloadFont();
}
