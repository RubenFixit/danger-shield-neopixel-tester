# Danger Shield NeoPixel Tester

A repurposed [SparkFun Danger Shield](https://github.com/sparkfun/DangerShield) (v1.7 hardware mapping) sketch that turns the board into a flexible user interface for driving and evaluating WS2812 / NeoPixel LED strips (up to 300 pixels by default on an Arduino Uno / ATmega328P).

## Features
- 10 interactive patterns (solid, wipes, theater chase, rainbow variants, scanner, sparkle, gradient breathe, comet, white ramp)
- Slider-controlled: hue / length (context dependent), brightness target, animation speed
- Capacitive touch pad enters strip length adjustment mode with live preview
- Auto pattern cycling toggle + speed scaling
- Ambient light auto-dimming ceiling (protects eyes / power in dark rooms)
- Optional temperature-based hue shift placeholder (logic scaffolded)
- 7‑segment display shows pattern index or strip length/10 (with decimal point indicating 100+ pixels)
- Efficient memory usage for up to 300 pixels (900 bytes for color buffer via library)

## Hardware
- [SparkFun Danger Shield](https://github.com/sparkfun/DangerShield) v1.7 on Arduino Uno (ATmega328P)
- NeoPixel (WS2812 / WS2812B) strip: data pin uses A5 by default (free on v1.7)
- Capacitive sensor pad wired between D9 (send) and D2 (receive) per CapSense lib

You can adapt pin assignments or `MAX_PIXELS` inside the sketch if using a different board.

## Controls Summary
| Control | Normal Mode | Length-Set Mode (Cap pad held) |
|---------|-------------|--------------------------------|
| Slider1 | Hue | Strip length (non-linear curve) |
| Slider2 | Target brightness (5–255) | Same |
| Slider3 | Animation speed | Same |
| Button1 | Next pattern | Next pattern |
| Button2 | Previous pattern | Previous pattern |
| Button3 | Toggle auto-cycle | Toggle auto-cycle |
| Cap Pad | Hold to enter length mode | Release to exit |

LEDs: `LED1` lit in length-set mode. `LED2` mirrors pattern index parity.

Display:
- Normal: pattern index 0–9
- Length-set: `stripLength/10` (truncated). Decimal point lit if `stripLength >= 100`. DP blinks while adjusting.

## Patterns
Index -> Description:
0. Solid color
1. Color wipe forward
2. Theater chase
3. Rainbow cycle (spatial wheel)
4. Rainbow fade (global hue sweep)
5. Larson scanner (with faint trail)
6. Sparkle over a base color
7. Gradient breathe (sine brightness curve)
8. Comet (head + tail length adaptive)
9. White ramp (uniformity / power test)

## Build (PlatformIO)
The project is organized for PlatformIO. Source lives in `danger_shield_neopixel_tester/` and the main file is `danger_shield_neopixel_tester.ino`.

### Quick Start (PIO CLI)
```
pio run
pio run -t upload
pio device monitor --baud 9600
```

### Library Dependencies
Defined in `platformio.ini` under `lib_deps`:

PlatformIO auto-fetches these. Links are provided for Arduino IDE users to manually install the needed libraries.

## Using with Arduino IDE
1. Open `danger_shield_neopixel_tester.ino` in Arduino IDE.
2. Install libraries via Library Manager or from sources. 
3. Select board: Arduino Uno (or compatible) and correct port.
4. Compile & upload.

If you change the folder/sketch name in Arduino IDE, ensure the `.ino` filename matches the folder name.

## Configuration Knobs
Inside `danger_shield_neopixel_tester.ino`:
- `NEOPIXEL_PIN` (default A5)
- `MAX_PIXELS` (default 300; lower if RAM constrained)
- `DEFAULT_PIXELS` (initial active length)
- `COLOR_ORDER` if using different pixel ordering
- `CAP_THRESHOLD` for touch sensitivity
- `autoCycleInterval` baseline (ms)

## Serial Status Output
Emitted once per second at 9600 baud:
```
P:<pattern> Len:<len> Hue:<h> BrT:<target> BrE:<effective> Spd:<speed> Light:<adc> Cap:<raw> Mode:<LEN|NORM> Auto:<0|1>
```

## Memory & Performance Notes
- Each pixel consumes 3 bytes in the Adafruit NeoPixel library buffer.
- 300 pixels -> 900 bytes plus overhead; safe on ATmega328P (2KB SRAM) with current globals.
- Reduce `MAX_PIXELS` if adding more RAM-intensive features.

## Extending Patterns
Add a new function `patternXYZ()` and extend the `runPattern()` switch and pattern count (update button wrap logic if >10). Update README pattern table accordingly.

## License & Attribution
Based on original [SparkFun Danger Shield](https://github.com/sparkfun/DangerShield) examples (Beerware / CC-SA spirit). Improvements released freely—share credit, keep it fun.

## Future Ideas
- Persist user settings to EEPROM
- Add temperature-based hue shift blending
- Add more diagnostic patterns (voltage / current visualization)
- Optional smoothing on sliders

Happy hacking!
