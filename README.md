# Duke 200 gen 1 cluster driver (ESP32)

Reads rpm, speed, gear, coolant, throttle and fault codes (such as P0118) from the diagnostic plug. It only sends read requests.

**Not yet tried on a Duke 200.** The requests come from [OBDuke](https://github.com/lab-vex/OBDuke), whose
author tested on a 2015 390 Duke (same generation).

![The cluster in the PC simulator: a made-up ride, then all warnings at once](preview/cluster.gif)

## See the cluster on a PC

No hardware needed, only PlatformIO and SDL2. This runs the real driver and screen code against a fake ECU:

```bash
pio run -e sim -t exec
```

Click the window, then press 1 ride, 2 neutral, 3 shift, 4 overheating, 5 no signal, 6 all warnings, or T to reset the trip. The ride is made up.

`screen.cpp` draws the cluster at 800x480, in the quiet-ui style. Warnings only show when something is wrong, and the
odometer takes the place of the trip in neutral. The earlier designs are in `preview/old-designs`.

**The ESP32 sketch does not draw the cluster yet**, it only prints values: LovyanGFX needs the exact display model. A full 800x480 frame takes 768 KB, so choose an ESP32-S3 board with PSRAM for that screen size.
A plain ESP32 is enough for the first run below.

## Wiring

An ESP32 (original, S3 or C3), a 3.3 V CAN transceiver (SN65HVD230) and a 12 V to 5 V automotive buck converter.

| Bike 6-pin plug | Goes to |
|---|---|
| 1 (+12 V) | 1 A fuse, then buck converter, then ESP32 5V |
| 2 (CAN high) | transceiver CANH |
| 3 (CAN low) | transceiver CANL |
| 4 (K-line) | nothing |
| 6 (ground) | buck, ESP32 and transceiver ground |

ESP32 GPIO5 goes to transceiver TX (D), GPIO4 to RX (R), 3V3 to its supply.

- Check pins 1 and 6 with a multimeter before connecting. Go by pin number: published wire colours contradict each other.
- Remove the 120 ohm resistor from the transceiver board while the stock cluster is still connected.
- Unplug the bike's 12 V feed before connecting USB, unless your board isolates the two.

## First run

Keep the stock cluster connected and the bike on a stand.

1. Flash as is (`SNIFF = true`) with `pio run -e esp32dev -t upload`, serial monitor at 921600, ignition on. Lines like `1234 120 06 79 ...` mean the bus is
   500k CAN. Nothing at all: swap CANH and CANL, then check the wiring. Still nothing: do step 2 anyway, as the ECU may
   only talk when asked. If that also stays at `--`, the bike may use the K-line pin, which this driver does not support.
2. Set `SNIFF = false` and flash again. Values should replace the `--`. Compare each with the stock cluster.

## Not available this way

Fuel level, turn signals, high beam, oil light and battery voltage have no known request. The screen shows them from
the `Dash` struct in `dash.h`, which only the simulator fills so far. On the bike they need GPIOs (through dividers or
optocouplers, since they are 12 V) before the stock cluster can come off.

Trip and odometer are calculated from speed and saved to the ESP32's flash every 100 m, so a power cut loses at most
100 m. Set `START_KM` in `duke200-cluster.ino` to the stock odometer before the first ride. Erasing the whole flash
(`pio run -t erase`) also erases the distance; a normal upload keeps it.

## License

MIT, except the glyphs in the `fonts.h` files: they come from Adwaita Sans and Liberation Sans, under the SIL Open Font License.
