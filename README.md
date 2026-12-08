# ChunithmIO Air Towers (IO4 / keyboard)

Use real arcade CHUNITHM air towers (Air Strings) on a PC that runs CHUNITHM through segatools.

This is a fork of [maryushi3/ChunithmIO-Lightning-Model](https://github.com/maryushi3/ChunithmIO-Lightning-Model) (itself a fork of [CrazyRedMachine/ChunithmIO](https://github.com/CrazyRedMachine/ChunithmIO)). The wiring is unchanged; three optional buttons were added (test, service, coin).

Firmware for an ATmega32u4 Pro Micro (5V, 16 MHz):

- **3 input modes**: SEGA IO4 emulation, keyboard F13-F18, keyboard a-f.
- **Test / service / coin buttons**, sent in the active input mode.
- **Tower LEDs** from the built-in presets (maryushi3's 8 color presets and 3 background modes with the hand effect) or from the game (segatools LED data over the USB serial port). The source is chosen automatically.
- Input mode and LED source are independent.
- Everything is set with the existing config button and the beams. The tower LEDs show the feedback.

## Input modes

| Mode | USB device | Beams 0-5 (bottom to top) | Test / Service / Coin | Use for |
|---|---|---|---|---|
| IO4 | SEGA `VID_0CA3&PID_0021` + serial port | IO4 input report bits | IO4 test / service bits, coin counter | CHUNITHM NEW!! and later (segatools `chusanhook`) |
| F13-F18 (default) | Pro Micro VID/PID (keyboard + serial port) | F13, F14, F15, F16, F17, F18 | F1 / F2 / F3 | Older versions, UMIGURI, everything else |
| a-f | Pro Micro VID/PID (keyboard + serial port) | a, b, c, d, e, f | F1 / F2 / F3 | Same as F13-F18. On AZERTY layouts `a` reads as `q` |

Beam index, pins and keys:

| Beam index | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| Pin | 8 | 14 | 9 | 15 | 10 | 16 |
| Tower | left | right | left | right | left | right |
| a-f key | a | b | c | d | e | f |
| F-key | F13 | F14 | F15 | F16 | F17 | F18 |

If the towers are plugged into the wrong sides, the order becomes b, a, d, c, f, e. Set `TOWERS_SWAPPED` to 1 in `ChunithmIO/config.h` instead of rewiring.

The keyboard is an NKRO keyboard: all 6 beams and the 3 buttons work at the same time.

IO4 mode works only for CHUNITHM NEW!! and later. Versions up to PARADISE LOST read the air towers over JVS: use a keyboard mode for those.

## Buttons

All buttons connect a pin to GND (internal pull-ups).

| Button | Pin |
|---|---|
| Config (already in maryushi3's build) | 3 |
| Test | 2 |
| Service | 4 |
| Coin | 7 |

## Menus

### Input mode (at power-on)

The input mode changes the USB device, so it is chosen at power-on.

1. Hold the config button while you plug in the board. Keep holding it after the red, green, blue start-up test.
2. The towers blink the **current** mode: IO4 = magenta, 1 blink. F13-F18 = cyan, 2 blinks. a-f = yellow, 3 blinks.
3. Move your hand up into the beams and out again (the hand comes from below). The **highest** beam you reach selects:
   - beams 0-1 (pins 8/14, bottom) = IO4
   - beams 2-3 (pins 9/15, middle) = F13-F18
   - beams 4-5 (pins 10/16, top) = a-f

   The last movement wins. The towers show the new choice at once.
4. Release the config button. If the mode changed, it is saved, the towers flash green and the board restarts as the new USB device. If nothing changed, the board just continues.

**Factory reset**: in this menu, block all 6 beams for 3 s (the towers fade up to white). The board saves the defaults (input F13-F18, preset 0, background 1), flashes white and restarts.

### LED preset (any time)

1. Hold the config button for 0.5 s. The towers pulse the current preset once. Shorter presses do nothing.
2. While the button is held, the game sees no beams (keys released, IO4 reports keep going with all beams clear).
3. Choose with your fingers in the beams (live preview):
   - Color preset = binary code from beams 0, 1, 2 (pin 8 = bit 0, pin 14 = bit 1, pin 9 = bit 2). The preset stays unchanged until you block one of these beams for the first time; after that the live bits count (so for `000` = white: touch a color beam, then take all fingers out).
   - Background: only pin 10 = black, only pin 16 = preset color at 15 %, pins 10 + 16 = full color, neither = no change. Pin 15 is not used.
4. Release the button to save. The pattern that was stable for 150 ms before the release counts, so a finger that leaves at the same moment does not change the result. If you blocked no beam at all, nothing is saved.

| Code | Preset (left / right) |
|---|---|
| 0 | white / white |
| 1 | red / blue |
| 2 | aqua / dark magenta |
| 3 | yellow / red |
| 4 | medium violet red |
| 5 | lime |
| 6 | deep sky blue |
| 7 | off |

Settings are stored in EEPROM (address 1 = background, 2 = preset, as in maryushi3's firmware, so your preset survives the update; 3 = input mode). The firmware writes only on menu release and only bytes that changed.

## Tower LEDs: built-in or game

While segatools sends LED data to the board's USB serial port, the towers show the game colors (raw values, the game drives them dim). Otherwise they show the built-in preset with the hand effect. The game source stays active while the port is open and a valid frame arrived, or for 2 s after the last frame if the port does not signal "open" (`GAME_LED_TIMEOUT_MS`).

If the game colors appear upside down on the towers, set `GAME_LED_REVERSED` to 1 in `ChunithmIO/config.h`.

Optional hand effect on top of the game colors: the level with your hand fades to a brighter version of the game's own color and back (black stays black). It is off by default (pure game LEDs). For now, turn it on at build time with `GAME_HAND_OVERLAY_DEFAULT` 1 (in `ChunithmIO/config.h`, or `-DGAME_HAND_OVERLAY_DEFAULT=1` in `build_flags`); a serial command to switch it at runtime is planned. `GAME_HAND_BOOST_PEAK` sets how bright it gets.

## segatools settings

For the TeamTofuShop fork; no code changes needed. Do not use a custom `[chuniio] path=` DLL: it replaces the stock chuniio and the LED output stops.

Common to all modes:

```ini
[slider]
enable=0            ; real slider on COM1
[led15093]
enable=1            ; emulated LED boards (no board error, the LED output works)
[led]
cabLedOutputPipe=1      ; keep if you use other tools on the pipe
cabLedOutputSerial=1    ; game colors on the towers (0 = built-in presets only)
serialPort=COMx         ; this board's USB serial port
controllerLedOutputSerial=0
```

IO4 mode (CHUNITHM NEW!! and later):

```ini
[io4]
enable=0            ; amdaemon uses this board as the real IO4
```

Keyboard F13-F18 mode:

```ini
[io3]
ir=0                ; else Space is "hand emulation" and the per-beam keys do not work
[ir]
ir1=0x7C
ir2=0x7D
ir3=0x7E
ir4=0x7F
ir5=0x80
ir6=0x81
```

For a-f: `ir1=0x41` to `ir6=0x46`. Test / service / coin use the segatools defaults (F1 / F2 / F3).

The IO4 mode and the keyboard modes are different USB devices, so Windows can give the serial port a different COM number in each mode. In IO4 mode the board has no USB serial number (like the real IO4), so the COM number can also change when you plug it into a different USB port. Check `serialPort` after a mode change or a port change, or set the same number for both in Device Manager (port properties, Advanced, COM Port Number).

## Building and uploading

With [PlatformIO](https://platformio.org/) (versions pinned in `platformio.ini`):

```sh
pio run                  # build
pio run -t upload        # build and upload
pio run -e leonardo -t upload   # for clones with the Leonardo bootloader
```

With the Arduino IDE: open `ChunithmIO/ChunithmIO.ino`, select "SparkFun Pro Micro" (5V/16MHz) or "Arduino Leonardo", install FastLED 3.9.4 or newer. The Keyboard library is not needed (the firmware has its own USB code; VID/PID and strings are set at runtime).

The upload uses the USB serial port (1200-baud reset) in every input mode.

The firmware version is shown as the USB device revision in the keyboard modes (Device Manager, Details, Hardware Ids, `REV_0200` = 2.0.0) and in the product name.

## Overview

The Chunithm panel is made of air towers and a ground slider.

### Air towers

The air towers are made of 6 photo interrupters and 2 LED strips which can be interfaced with an Arduino. See `ChunithmIO` for the firmware.

### Ground Slider

The Ground Slider is an RS232 device and can be connected directly to the PC for native use. This repo contains a python script to help verify correct wiring. See `slidertest` folder readme for more info.
It's the best to keep the slider connected to the `COM1` port.

## Pinout

If you are this deep, you will surely be fine without diagrams. Especially since everything is pretty self-explanatory and all pin holes in JST plugs are clearly **numbered**.

### Ground Slider

#### YLP-03V (connects into an YLR-03V)

This is the power input connector. Goes to a 12V source. You will most likely use a dedicated 12V wall adapter, but you can get creative here (e.g. get a Molex plug or a PD charger and trigger).

- yellow - +12V
- black - GND
- green - earth (can be left disconnected)

#### SMR-04V (connects into an SMP-04V)

This is the serial input/output connector. Goes to your RS232 adapter.

- white (RX) - DB9 pin 2
- red (TX) - DB9 pin 3
- black (GND) - DB9 pin 5

### Air towers

#### YLP-15V (connects into an YLR-15V)

This is the air strings (sensors) connector. 

- 1 (red) - to Arduino +5V (may be marked `RAW` on the PCB),
- 2 to 7 (stripped grey) - to the other tower pins 2 to 7,
- 8 to 10 (stripped white) - to the Arduino GPIO 8, 9, and 10 (left tower) or 14, 15, and 16 (right tower),
- 11 and 12 (black) - to Arduino GND,
- 15 (green) - earth (can be left disconnected)

#### Buttons

Test = pin 2, service = pin 4, coin = pin 7, config = pin 3. Each button connects its pin to GND.

#### YLP-06V (connects into an YLR-06V)

This is the LED strip connector. Needs a 12V source. Yes, **another 12V** line. But it can be connected in parallel with slider's 12V supply (keeping in mind the wire gauge and the rated power of your 12V source).

- yellow - +12V
- striped white - LED data - goes to Arduino GPIO 5 (blue - left tower) or 6 (orange - right tower).
- black GND - goes to power supply GND and Arduino GND (but they are probably common ground anyway)

The LEDs are WS2811 in RGB order, with 9 LEDs per strip. They are, however, wired such that each WS2811 ID controls a group of 3 actual LEDs, so it's not possible to control each one separately. It comes out to 2 sensors per group of 3 LEDs.

## Power considerations

According to rough calculations done on the Cons&Stuff Discord server, all LEDs in the whole panel assembly (slider + towers) could draw as much as 18W. However, such situation is highly unlikely, with 15W being suggested to have a reasonable margin already. And on top of that, people's experiences show that a 12W PSUs are fine.