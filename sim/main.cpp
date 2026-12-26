// The cluster in a PC window: real driver and screen code, fake ECU.
//   pio run -e sim -t exec            keys 1-6 pick a scene, T resets the trip
//   .pio/build/sim/program --check D  no window: checks and saves D/<scene>.ppm
//   .pio/build/sim/program --video | ffmpeg -f rawvideo -pix_fmt rgb24 -s 800x480 -r 12.5 -i - -vf "scale=640:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse=dither=none" preview/cluster.gif
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <algorithm>
#include <queue>
#include <string>
#include <Arduino.h>
#include <Preferences.h>
#include <driver/twai.h>
#include <LGFX_AUTODETECT.hpp>
#include "../duke200.h"
#include "../screen.h"

uint32_t now = 1;

struct Bike { float rpm, speed; int gear; float coolant, throttle; int faults; };
static const char *const NAMES[] = {"ride", "neutral", "shift", "hot", "nosignal", "warnings"};
static const Bike FIXED[] = {
  {}, {1600, 0, 0, 78, 0, 0}, {9800, 74, 3, 88, 100, 0}, {3100, 17, 2, 114, 12, 0}, {}, {4200, 104, 6, 91, 20, 3}};
static Bike ride = {1600, 0, 0, 72, 0, 0};
static Dash dash;
static int scene;

static enum { IDLE, ACCELERATE, CRUISE, BRAKE } mode;

// Made-up ride: rpm per km/h and km/h per second for each gear, not measured on a bike.
static void stepRide(float dt) {
  static const float RATIO[] = {0, 270, 180, 132, 104, 86, 74}, PULL[] = {0, 20, 14, 10, 7, 5, 3};
  static float t, shiftWait;
  auto go = [&](auto m) { mode = m; t = 0; };
  t += dt;
  shiftWait -= dt;
  Bike &b = ride;
  switch (mode) {
    case IDLE:
      b.gear = 0; b.throttle = 0;
      if (t > 2) { b.gear = 1; go(ACCELERATE); }
      break;
    case ACCELERATE:
      b.throttle = shiftWait > 0 ? 0 : 90;
      if (shiftWait <= 0) b.speed += PULL[b.gear] * dt;
      if (b.speed * RATIO[b.gear] > 9900 && b.gear < 6) { b.gear++; shiftWait = .25f; }
      if (b.speed > 104) go(CRUISE);
      break;
    case CRUISE:
      b.throttle = 35 + 6 * sinf(t * 2);
      b.speed += sinf(t) * dt;
      if (t > 1.5f) b.gear = 6;
      if (t > 6) go(BRAKE);
      break;
    case BRAKE:
      b.throttle = 0;
      b.speed = std::max(0.f, b.speed - 16 * dt);
      if (b.gear > 1 && b.speed * RATIO[b.gear] < 3800) b.gear--;
      if (b.speed == 0) go(IDLE);
  }
  float target = std::max(mode == ACCELERATE ? 3500.f : 1600.f, b.speed * RATIO[b.gear]);
  b.rpm += (target - b.rpm) * std::min(1.f, dt * 14);
  b.coolant += (88 - b.coolant) * dt * .03f;
}

// Fake switches and senders on the bike's own wiring.
static void stepDash() {
  bool blink = now % 700 < 350, all = scene == 5;
  dash.left = blink && (all || (scene == 0 && mode == BRAKE));
  dash.right = blink && all;
  dash.highBeam = all || (scene == 0 && mode == CRUISE);
  dash.oil = all;
  dash.fuel = all ? 8 : 62;
  dash.batteryMv = all ? 11400 : 14100;
  trackDistance(dash);
}

// Fake ECU: answers the driver's requests like the gen 1 390 is reported to.
static std::queue<twai_message_t> replies;

int twai_transmit(const twai_message_t *m, int) {
  if (scene == 4) return ESP_OK;
  const Bike &b = scene ? FIXED[scene] : ride;
  const uint8_t *q = m->data;
  int rpm4 = b.rpm * 4;
  auto reply = [](std::initializer_list<int> bytes) {
    twai_message_t r = {};
    r.identifier = 0x7E8;
    r.data_length_code = 8;
    std::copy(bytes.begin(), bytes.end(), r.data);
    replies.push(r);
  };
  if (q[1] == 0x21) reply({4, 0x61, 0x21, rpm4 >> 8, rpm4 & 0xFF});
  else if (q[1] == 0x22) reply({4, 0x62, 0xF0, 0x10, b.gear});
  else if (q[2] == 0x0D) reply({3, 0x41, 0x0D, int(b.speed)});
  else if (q[2] == 0x05) reply({3, 0x41, 0x05, int(b.coolant) + 40});
  else if (q[2] == 0x11) reply({3, 0x41, 0x11, int(ceilf(b.throttle * 2.55f))});
  else if (q[1] == 0x03 && b.faults) reply({0x10, 8, 0x43, b.faults, 0x01, 0x18, 0x01, 0x22});  // made-up: P0118, P0122
  else if (q[1] == 0x03) reply({2, 0x43, 0});
  else if (q[2] == 0x01) reply({6, 0x41, 0x01, b.faults ? 0x80 | b.faults : 0, 0, 0, 0});
  return ESP_OK;
}

int twai_receive(twai_message_t *m, int) {
  if (replies.empty()) return ESP_FAIL;
  *m = replies.front();
  replies.pop();
  return ESP_OK;
}

static void runMs(uint32_t ms) {
  while (ms--) { now++; stepRide(.001f); dukePoll(); stepDash(); }
}

static void writePixels(LGFX_Sprite &canvas, FILE *f) {
  for (int y = 0; y < 480; y++)
    for (int x = 0; x < 800; x++) {
      auto c = canvas.readPixelRGB(x, y);
      uint8_t rgb[] = {c.r, c.g, c.b};
      fwrite(rgb, 1, 3, f);
    }
}

// One whole ride, then three seconds of warnings, as raw 800x480 rgb24 at 12.5 frames a second.
static int video() {
  static LGFX_Sprite canvas;
  canvas.setColorDepth(24);
  assert(canvas.createSprite(800, 480));
  dash.odometerM = 24318000;
  dash.tripM = 86400;
  dukeBegin(5, 4, false);
  runMs(500);
  auto frame = [] { drawScreen(canvas, dash); writePixels(canvas, stdout); runMs(80); };
  while (mode != BRAKE) frame();
  while (mode == BRAKE) frame();
  scene = 5;
  runMs(1500);
  for (int i = 0; i < 38; i++) frame();
  return 0;
}

static int check(const std::string &dir) {
  static LGFX_Sprite canvas;
  canvas.setColorDepth(24);
  assert(canvas.createSprite(800, 480));
  dash.odometerM = 24318000;
  dash.tripM = 86400;
  dukeBegin(5, 4, false);
  auto is = [](int x, int y, uint32_t rgb) {
    auto c = canvas.readPixelRGB(x, y);
    return abs(c.r - int(rgb >> 16)) < 9 && abs(c.g - int(rgb >> 8 & 255)) < 9 && abs(c.b - int(rgb & 255)) < 9;
  };
  for (scene = 0; scene < 6; scene++) {
    runMs(scene ? 2000 : 7000);
    while (now % 700 != 100) runMs(1);  // turn signals in their lit half
    drawScreen(canvas, dash);
    FILE *f = fopen((dir + "/" + NAMES[scene] + ".ppm").c_str(), "wb");
    assert(f);
    fprintf(f, "P6 800 480 255\n");
    writePixels(canvas, f);
    fclose(f);
    if (!scene) continue;
    assert(is(60, 50, scene == 2 ? 0xE08F89 : scene == 4 ? 0x202022 : 0xCFCFD1));  // rpm: silver, red to shift, empty
    assert(is(68, 120, 0xA5C4AE) == (scene == 5));                                 // turn signals
    assert(is(732, 120, 0xA5C4AE) == (scene == 5));
    assert(is(47, 445, 0xE08F89) == (scene == 3));                                 // too hot
    if (scene == 5)                                                                // 104 km/h in 6th must not read 1046
      for (int x = 625; x < 675; x++) assert(is(x, 250, 0x0D0D0E));
    bool anyWarning = false;
    for (int x = 40; x < 760; x++) anyWarning |= !is(x, 380, 0x0D0D0E);
    assert(anyWarning == (scene == 4 || scene == 5));
  }
  puts("ok");
  return 0;
}

static LGFX lcd(800, 480);

static int window(bool *running) {
  lcd.init();
  LGFX_Sprite canvas(&lcd);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(800, 480)) return 1;
  loadDistance(dash, 24318);
  dukeBegin(5, 4, false);
  puts("Scenes: 1 ride, 2 neutral, 3 shift, 4 hot, 5 no signal, 6 all warnings, T reset trip");
  uint32_t last = SDL_GetTicks();
  while (*running) {
    const uint8_t *keys = SDL_GetKeyboardState(nullptr);
    for (int i = 0; i < 6; i++) if (keys[SDL_SCANCODE_1 + i]) scene = i;
    if (keys[SDL_SCANCODE_T] && dash.tripM) resetTrip(dash);
    uint32_t t = SDL_GetTicks();
    runMs(std::min(t - last, 100u));
    last = t;
    drawScreen(canvas, dash);
    canvas.pushSprite(0, 0);
    SDL_Delay(16);
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 3 && std::string(argv[1]) == "--check") return check(argv[2]);
  if (argc == 2 && std::string(argv[1]) == "--video") return video();
  fakeFlashFile = std::string(argv[0]) + ".flash";  // delete this file for a brand-new ESP32
  return lgfx::Panel_sdl::main(window);
}
