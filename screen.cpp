#include "screen.h"
#include "duke200.h"
#include "fonts.h"

// Placeholders: check these limits against the owner's manual.
static const int MAX_RPM = 11000, SHIFT_RPM = 9500, HOT_C = 110, LOW_FUEL = 15, LOW_BATTERY_MV = 11800, HIGH_BATTERY_MV = 15000;

// quiet-ui colours. Green, yellow and red only say how something is.
static const uint32_t BG = 0x0D0D0Eu, RAISED = 0x202022u, LINE = 0x3D3D3Eu, FG = 0xEEEEEFu, DIM = 0x9B9B9Eu, SILVER = 0xCFCFD1u,
                      GOOD = 0xA5C4AEu, BUSY = 0xD3C394u, DANGER = 0xE08F89u;
static const uint32_t BEAM = 0x8FAEDCu;  // the one exception: riders know high beam as blue
static const int LEFT = 40, RIGHT = 760, MIDDLE = 400;

using Gfx = lgfx::LGFXBase;
using lgfx::baseline_left;
using lgfx::baseline_center;
using lgfx::baseline_right;

struct Note { uint32_t light; char text[24]; };  // light 0: nothing wrong, no dot

static void text(Gfx &g, const char *s, int x, int y, uint32_t color, lgfx::textdatum_t align) {
  g.setTextColor(color);
  g.setTextDatum(align);
  g.drawString(s, x, y);
}

static int noteWidth(Gfx &g, const Note &n) { return g.textWidth(n.text) + (n.light ? 26 : 0); }

// (x, y) is the left end of the baseline.
static void note(Gfx &g, const Note &n, int x, int y) {
  if (n.light) g.fillSmoothCircle(x + 7, y - 13, 7, n.light);
  text(g, n.text, x + (n.light ? 26 : 0), y, n.light ? FG : DIM, baseline_left);
}

static void arrow(Gfx &g, int x, int y, int dir) {
  g.drawWideLine(x - dir * 24, y, x + dir * 24, y, 4, GOOD);
  g.drawWideLine(x + dir * 24, y, x + dir * 4, y - 20, 4, GOOD);
  g.drawWideLine(x + dir * 24, y, x + dir * 4, y + 20, 4, GOOD);
}

static void highBeam(Gfx &g, int x, int y) {
  for (int i = -1; i <= 1; i++) g.drawWideLine(x - 26, y + i * 11, x - 8, y + i * 11, 2, BEAM);
  g.fillEllipse(x, y, 24, 18, BEAM);
  g.fillEllipse(x, y, 19, 13, BG);
  g.fillRect(x - 24, y - 18, 24, 37, BG);
  for (int i = -1; i <= 1; i++) g.drawWideLine(x - 26, y + i * 11, x - 9, y + i * 11, 2, BEAM);
  g.fillRect(x, y - 18, 5, 37, BEAM);
}

// What is wrong right now, side by side in the middle. Nothing wrong: nothing there.
static void warnings(Gfx &g, const Dash &d, bool connected) {
  Note notes[3];
  int n = 0, faults = 0, codes = 0;
  auto add = [&](uint32_t light, const char *s) {
    notes[n].light = light;
    snprintf(notes[n++].text, sizeof notes->text, "%s", s);
  };
  char s[24], first[6], second[6];

  if (d.oil) add(DANGER, "Oil");
  if (d.batteryMv >= 0 && (d.batteryMv < LOW_BATTERY_MV || d.batteryMv > HIGH_BATTERY_MV)) {
    snprintf(s, sizeof s, "%d.%d V", d.batteryMv / 1000, d.batteryMv / 100 % 10);
    add(DANGER, s);
  }
  if (!dukeGet(FAULTS, faults)) faults = 0;
  if (!dukeGet(CODES, codes)) codes = 0;
  if (!connected) add(DANGER, "No signal");
  else if (codes) {
    codeText(uint32_t(codes) >> 16, first);
    codeText(codes & 0xFFFF, second);
    int used = snprintf(s, sizeof s, "%s%s%s", first, codes & 0xFFFF ? " " : "", codes & 0xFFFF ? second : "");
    if (faults > 2) snprintf(s + used, sizeof s - used, " +%d", faults - 2);
    add(BUSY, s);
  } else if (faults) add(BUSY, "Engine");

  int width = (n - 1) * 40;
  for (int i = 0; i < n; i++) width += noteWidth(g, notes[i]);
  for (int i = 0, x = MIDDLE - width / 2; i < n; x += noteWidth(g, notes[i++]) + 40) note(g, notes[i], x, 393);
}

void drawScreen(Gfx &g, const Dash &d) {
  int rpm, speed, gear, coolant;
  bool hasRpm = dukeGet(RPM, rpm), hasSpeed = dukeGet(SPEED, speed), hasGear = dukeGet(GEAR, gear),
       hasCoolant = dukeGet(COOLANT, coolant);
  char s[8];
  g.fillScreen(BG);

  // Rpm: silver, all red from the shift point on. The gap marks that point.
  g.fillSmoothRoundRect(LEFT, 36, RIGHT - LEFT, 28, 14, RAISED);
  if (hasRpm && rpm > 0) {
    int w = (RIGHT - LEFT) * (rpm < MAX_RPM ? rpm : MAX_RPM) / MAX_RPM;
    g.fillSmoothRoundRect(LEFT, 36, w > 28 ? w : 28, 28, 14, rpm >= SHIFT_RPM ? DANGER : SILVER);
  }
  g.fillRect(LEFT + (RIGHT - LEFT) * SHIFT_RPM / MAX_RPM, 36, 4, 28, BG);

  g.loadFont(FONT_SPEED);
  snprintf(s, sizeof s, "%d", speed);
  text(g, hasSpeed ? s : "-", MIDDLE, 290, hasSpeed ? FG : DIM, baseline_center);

  g.loadFont(FONT_GEAR);
  snprintf(s, sizeof s, "%d", gear);
  text(g, !hasGear ? "-" : gear ? s : "N", RIGHT, 290, hasGear ? SILVER : DIM, baseline_right);

  g.loadFont(FONT_TEXT);
  text(g, "km/h", MIDDLE, 336, DIM, baseline_center);
  if (d.left) arrow(g, LEFT + 28, 120, -1);
  if (d.right) arrow(g, RIGHT - 28, 120, 1);
  if (d.highBeam) highBeam(g, LEFT + 28, 272);
  warnings(g, d, hasRpm || hasSpeed || hasGear || hasCoolant);

  g.fillRect(LEFT, 414, RIGHT - LEFT, 1, LINE);
  Note temp = {}, fuel = {}, distance = {};
  bool hot = hasCoolant && coolant >= HOT_C, low = d.fuel >= 0 && d.fuel < LOW_FUEL;
  if (hot) temp.light = DANGER;
  if (low) fuel.light = BUSY;
  if (hasCoolant) snprintf(temp.text, sizeof temp.text, "%s%d °C", hot ? "Hot " : "", coolant);
  else strcpy(temp.text, "- °C");
  if (d.fuel >= 0) snprintf(fuel.text, sizeof fuel.text, "%s %d %%", low ? "Low fuel" : "Fuel", d.fuel);
  else strcpy(fuel.text, "Fuel -");
  // The odometer is only worth a look while standing in neutral.
  if (hasGear && gear == 0) snprintf(distance.text, sizeof distance.text, "%lu km", (unsigned long)(d.odometerM / 1000));
  else snprintf(distance.text, sizeof distance.text, "Trip %lu.%lu", (unsigned long)(d.tripM / 1000), (unsigned long)(d.tripM / 100 % 10));
  note(g, temp, LEFT, 458);
  note(g, fuel, MIDDLE - noteWidth(g, fuel) / 2, 458);
  note(g, distance, RIGHT - noteWidth(g, distance), 458);
  g.unloadFont();
}
