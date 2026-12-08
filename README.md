# esp32-bbchrono

An airsoft chronograph built on an ESP32-C3. A BB passes two infrared beams
60 mm apart, and the gap between the two shadows gives its speed and the
direction it travelled. Results show on an optional OLED and on a web page the
device serves itself, over its own Wi-Fi or over the USB cable.

![Wiring diagram](docs/wiring.png)

## How it reads the beam

The receivers are phototransistors wired straight to two ADC pins. There is no
comparator and there are no other parts.

The firmware runs the ADC in continuous mode over DMA, alternating between the
two gates, and finds the shadows in software. Each gate gets a sample every
24 µs. A shadow starts when the signal rises more than
`max(15% of the light range, 5 × noise)` above a baseline that tracks ambient
light, and the crossing time is interpolated between the two samples either
side of 50% shadow depth. Both gates are processed identically, so a BB that
only clips the edge of a beam still gets timed correctly.

Measured sample rate is 83,333 sample/s across both gates, 24.000 µs per gate,
with no DMA overflows. The 24 µs interval is the time base, with the shadow
edges interpolated between samples.

Comparator mode is also supported, built with `-DRX_MODE_COMPARATOR`. It
moves the receivers to a comparator output on GPIO3/4 and times off the 62.5 ns
systimer, with the receiver voltage read on GPIO0/1 for diagnostics.

## Accuracy

Measured with `irshot` at a known shadow length, through the optics, the
receiver, the ADC and the shadow detector.

| Condition | Result |
|---|---|
| 500 µs commanded, 120 m/s | 119.43 to 120.47 m/s over 9 shots (±0.5%) |
| 50 µs shadow at 120 m/s | 119.99 m/s (0.008% error) |
| 3000 µs commanded, 20 m/s | 20.00 and 19.99 m/s |
| B→A against A→B | 0.27% apart |
| 40 shots/s for 10 s | all 400 recorded, SD 0.005 m/s |
| a 15 mm finger swept at 0.5 m/s | rejected as `object (not BB)` |
| a BB dropped through at 0.5 m/s | 0.50 m/s |

## Parts

| Part | Qty | Notes |
|---|---|---|
| ESP32-C3 SuperMini | 1 | 4 MB flash; the build uses the `huge_app` partition table |
| 3 mm 940 nm IR LED | 2 | emitters, not receivers; 5 mm works the same if your enclosure takes it |
| 3 mm phototransistor for 940 nm | 2 | two legs, not a module with a digital output |
| 100 Ω resistor | 2 | in series with each LED |
| 10 kΩ resistor | 2 | receiver pull-up; both gates must use the same value |
| 0.96" I2C OLED, SSD1306 or SH1106 | 0 or 1 | optional; the firmware probes for it and carries on without it |
| USB-C cable and a power bank | 1 | the device runs from USB |
| An enclosure that blocks ambient light | 1 | a printable one is linked below; sunlight on a receiver stops it working |

The LED and phototransistor do not have to be particular parts, as long as they
are a matched pair at the same wavelength. 940 nm is the usual choice. The
`ircal` command then finds the LED power that suits whatever receiver you used.

Use the same pull-up value on both gates. The pull-up sets how many volts the
receiver gives per unit of light, so 10 kΩ on one gate and 4.7 kΩ on the other
leaves one gate reading about twice the signal of the other, and `ircal` runs out
of range on the weaker side.

## Enclosure

A printed one is published on MakerWorld, with the tripod threads, the IR
pockets and the OLED window already in it.

https://makerworld.com/en/models/3775937-airsoft-chronograph

That one takes 3 mm IR parts and four M3 x 16 screws, and the OLED is not
optional with its lid, because the window is cut through it. It has no light
hoods, so use it indoors or in shade.

Any enclosure works as long as it is opaque and holds each emitter facing its
receiver across the BB path. Build it in black. Light coloured or translucent
walls let sunlight through onto the receivers.

## Wiring

The diagram above is also at [`docs/wiring.svg`](docs/wiring.svg) if you want to
zoom in or print it.

| Signal | GPIO | Wiring |
|---|---|---|
| IR LED gate A | 5 | GPIO, 100 Ω, LED anode; cathode to GND |
| IR LED gate B | 6 | same |
| Receiver gate A | 3 | phototransistor collector, ADC1_CH3 |
| Receiver gate B | 4 | same, ADC1_CH4 |
| OLED SDA | 7 | optional |
| OLED SCL | 10 | optional |
| Status LED | 8 | onboard, nothing to wire |
| Page button | 9 | onboard BOOT button, nothing to wire |

GPIO2, GPIO8 and GPIO9 are strapping pins. Do not put an LED or a receiver on
any of them.

Each receiver takes two wires:

```
3V3 ── R_L ──┬── GPIO3 or GPIO4 (ADC)
             │
       phototransistor      collector at the top
             │
            GND             emitter to GND
```

Blocking the beam raises the voltage at the pin.

Gate spacing is the distance between the centres of the two slits. It defaults
to 60 mm and can be set anywhere from 20 to 150 mm. Speed is directly
proportional to it, so an error of 1% there is 1% in every reading.

### Dimming the LEDs

Run the LEDs at full brightness and the phototransistor saturates. It sits at
176 mV and stays there whatever the BB does, so most shots read nothing at all.

`ircal` sweeps LED brightness with PWM until the lit voltage is near 0.7 V on
each gate, then saves the result. Typical settings land around 48% and 65%.
Dimmed, the receiver takes 72 µs to go from lit (680 mV) to fully dark
(2919 mV) and 96 µs to recover. A BB shadow lasts 50 to 350 µs.

## Build

Install [PlatformIO](https://platformio.org/install), either the VS Code
extension or `pip install platformio`. Then:

```bash
cd firmware
pio run                 # build
pio run -t upload       # flash over USB-C
pio device monitor      # serial at 115200
```

`web/index.html` is gzipped into the firmware on every build by `firmware/tools/embed_web.py`, so editing the page needs no
separate step, and the generated `firmware/src/web_assets.h` is not in git.

For a one-way build, where the barrel fixes the direction as A→B:

```bash
pio run -e esp32c3_tracer -t upload
```

The platform is
[pioarduino](https://github.com/pioarduino/platform-espressif32), pinned to a
release URL in `platformio.ini`, because PlatformIO's own `espressif32`
platform is still on Arduino core 2.0.x and this needs 3.x. If that release
disappears, point it at the newest one.

The board needs 4 MB of flash. There is no OTA, so the build uses
`huge_app.csv`.

If an upload will not start, hold BOOT, tap RESET once, release BOOT, and try
again.

### Flashing from a browser

`web/flash.html` flashes a board from Chrome or Edge using Web Serial, with
nothing installed on the machine. The page has to be served over `https://` or
opened as a local file. It will not work over `http://`.

For the page to offer a firmware image of its own, build first and then run:

```bash
python tools/dev/pack_fw.py
```

That copies the `.bin` files into `web/fw/` and writes the `manifest.json` the
page reads. Skip it and the page still works, but whoever uses it has to pick a
`.bin` from their own machine. See [`web/fw/README.md`](web/fw/README.md).

## First run

Plug in USB-C. A slow blink on the status LED means it is ready. Boot prints:

```
=== Airsoft Chronograph 1.2.0 ===
AP SSID: Chrono-7A3F  PASS: ABCD23EFGH
gate A: lit=820mV dark=2380mV signal=1560mV
gate B: lit=835mV dark=2375mV signal=1540mV
```

A new board sweeps its own LED power on the first boot and saves it, so there
is nothing to do about calibration. Run `ircal` yourself if you move an LED,
swap a receiver, or knock the alignment.

One setting does need you: the gate spacing. Measure centre to centre with
calipers and send `dist 60.25`, or type it into the settings page.

### Over Wi-Fi

With no network configured the device runs an AP called `Chrono-XXXX`, always
WPA2. Its password is random, generated on the first boot, and kept in a
separate NVS namespace so a factory reset does not change it. That is the
password for the sticker.

Join the AP and a phone will usually pop the page up by itself through the
captive portal. If it does not, open `http://192.168.4.1`. Then go to Settings,
Network, scan, and enter your own Wi-Fi password. After that the device is at
`http://chrono.local`, or the IP it prints on serial.

With a network saved, boot tries it for 10 seconds before falling back to the
AP. While the AP is up the device retries the saved network every 60 seconds,
unless someone is connected to the AP.

### Over USB, with no network

Open `web/index.html` in Chrome or Edge on a computer. Double-clicking the file
is fine. Press Connect and pick the chrono's port.

Web Serial needs a secure context, meaning `file://` or `https://`, and only
exists in Chrome and Edge on a computer. Not Firefox, not Safari, not iOS. Open
the same page from `http://192.168.4.1` and the USB button is disabled; the
page uses Wi-Fi instead.

### If readings arrive late

Several seconds of delay is a Wi-Fi problem, not a measurement problem. The
shot was timed and stored the instant it happened. The device sends a heartbeat
every second and the page reconnects after 3.5 seconds of silence, replaying
the whole session, so nothing is lost.

At a field, keep the phone screen on and battery saver off, turn off Adaptive
Connectivity or Wi-Fi Assist (the chrono's AP has no internet and the phone
keeps trying to leave it), and stay within 2 to 3 m. The OLED is always the
most reliable display.

## Web app

One file, no build step, no npm.

| Tab | Contents |
|---|---|
| Measure | last shot in large type with the secondary unit, joules and Δt; a gate diagram that flips with the direction; session stats; a per-shot chart; live gate state; CSV export |
| History | every shot, newest first, with the suspect flag |
| Diagnostics | per-gate lit, dark and signal voltages; warnings; recent rejects; uptime; heap; a console |
| Settings | BB weight, gate spacing, gate offset, lowest accepted speed, signal polarity, LED calibration, Wi-Fi and mDNS name, AP password and QR, firmware flashing, factory reset |

Served over https it installs as a PWA and the service worker caches everything
for offline use.

### The console

The input box on Diagnostics takes the same commands as the serial port, over
either transport. Up and down recall history.

Over Wi-Fi, `ap`, `label` and `factory` are refused, since they print the AP
password and anyone on the network could read it. Use USB for those. Replies
over 6 kB are also truncated, which affects a full `trace` or `scope`.

Commands that take seconds, such as `ircal`, `watch` and `trace`, run in the
`loop()` task. That sits below the WebSocket heartbeat in priority, so the page
does not decide the link is dead while it waits.

### Hosting the page

Everything in `web/` uses relative paths and can live anywhere, as long as it is
https so Web Serial works. `web/vercel.json` sets cache headers so `sw.js` and
`index.html` are never cached. Without that, an installed PWA keeps serving the
old version.

To release a new version, bump `APP_VERSION` in `web/index.html` and
`CACHE_VERSION` in `web/sw.js`, then deploy. Installed apps show an update bar.

## Commands

Connect at 115200 and type `help`. These all work from the in-page console too.

| Command | Does |
|---|---|
| `status` | settings, statistics and the self-test result |
| `dist <mm>` / `bb <g>` | gate spacing / BB weight |
| `offset <us>` / `unit fps\|mps` / `level auto\|HIGH\|LOW` | gate compensation / unit / signal polarity |
| `vmin [m/s]` | lowest accepted speed, default 5; the second-gate wait derives from it |
| `bbcheck [on\|off]` | fake-shot filter, described below |
| `wifi <ssid> <pass>` / `wifi forget` / `ip` | set Wi-Fi / forget it / show the IP |
| `mode auto\|ap_only\|off` | Wi-Fi mode; `off` means USB only |
| `ap` / `ap pass <new>` / `ap qr` | show the AP password / change it / print a QR code |
| `label` | one line for the sticker: `Chrono-XXXX,password,MAC,version` |
| `clear` / `reset` / `reboot` | clear the session / factory reset / restart |
| `pins` | per gate: voltage, baseline, threshold, light range, noise, shadow stats |
| `ircal` | sweep for the LED power that keeps the receiver out of saturation |
| `irpow [%A] [%B]` | read or set LED power per gate, 2 to 100% |
| `disp [on\|off\|next]` / `disp rot\|sh1106 on\|off` | OLED power, page, rotation, chip |
| `trace [ms]` | LEDs off, print the raw waveform at 24 µs resolution |
| `scope` | print the last shadow of each gate as a bar chart |
| `irshot [dt] [sh] [n] [ab\|ba\|ga\|gb]` | fake a BB by blinking the LEDs |
| `pulse [dt] [n] [hz] [ab\|ba] [shadow] [rise]` | inject samples into the shadow detector |
| `mv [seconds]` | live receiver voltage on both gates |
| `ir on\|off` | hold the LEDs on or off; a phone camera can see them |

Every shot also prints a CSV line:

```
shot,idx,dir,dt_us,mps,fps,joule,shadow1_us,shadow2_us,suspect
```

### The fake-shot filter

A round 6 mm BB always casts a shadow of chord divided by speed. `bbcheck`
works backwards from the measured shadow to how wide the object must have been,
subtracting the 18 µs the receiver adds to every shadow, and rejects anything
outside 20 to 180% of 7 mm. A finger or a pencil swept through the beams comes
out as `object (not BB)`. This is also what makes a long second-gate wait safe,
since two shadows from different objects will not agree with the dt between
them.

### Generating test shots

```bash
irshot 500 150 3        # 3 shots, dt 500 us, shadow 150 us, should read 120 m/s
irshot 500 150 1 ga     # gate A only, must be rejected
irshot 3000 1000 2      # 20 m/s
vmin 0.3                # then drop a BB through the gates by hand
pulse 500 400 40 ab 60 50   # 400 shots at 40/s, expect all 400 and ROF 40
```

`rise` in `pulse` is the slope of the shadow edge. Keep it near 50 µs, which is
what the hardware does. Make it steeper than the 24 µs sample interval and the
interpolation has no intermediate samples to work with, so the error grows for
reasons that have nothing to do with the measurement.

## Protocol

One JSON object per line, the same set over WebSocket and serial.

In: `{"cmd":"set","dist_mm":60.25}`, with CLI commands wrapped as
`{"cmd":"cli","line":"ircal"}`.

Out: `{"type":"shot",...}`, `{"type":"status",...}`, `{"type":"config",...}`,
`{"type":"hb"}` once a second, `{"type":"ok","cmd":"..."}` and
`{"type":"err",...}`.

A line that does not start with `{` is human-readable text and goes straight
into the page's log.

`PROTO_VERSION` in `firmware/src/config.h` and `APP_PROTO` in `web/index.html`
have to match. When they do not, the page shows a banner naming the older side.

## Development

```
firmware/
├── platformio.ini       envs: esp32c3, esp32c3_tracer, native
├── src/
│   ├── main.cpp         starts the tasks, drains the CLI queue in loop()
│   ├── gates.cpp        gate ISR, comparator mode
│   ├── gates_adc.cpp    continuous ADC, DMA, shadow detector
│   ├── measure.cpp      gate pairing, speed maths, fake-shot filter
│   ├── net.cpp          Wi-Fi, AP, mDNS, captive portal
│   ├── web.cpp          HTTP, WebSocket, the embedded page
│   ├── proto.cpp        JSON in and out
│   ├── serial_cli.cpp   every command, shared with the in-page console
│   ├── display.cpp      the three OLED pages
│   ├── selftest.cpp     ircal, trace, irshot, pulse
│   └── storage.cpp      NVS
├── lib/                 runs on a computer too: shotmath, qr, oled
├── test/                native unit tests
├── test_host/           Arduino stubs and the simulator
└── tools/embed_web.py   gzips web/index.html at build time

web/
├── index.html           the app, over WebSocket or Web Serial
├── flash.html           firmware flashing from the browser
└── vendor/              esptool-js, Apache-2.0

tools/dev/               development scripts
docs/wiring.svg          the wiring diagram
```

### Host simulator

```bash
python tools/dev/run_host_sim.py
```

It compiles the real `gates.cpp`, `measure.cpp`, `storage.cpp` and `proto.cpp`
against Arduino stubs in `firmware/test_host/stub/`, including a clock you can
step, and feeds simulated edges into the ISR. Needs `g++`; MinGW works on
Windows.

It covers 500 µs at 120.00 m/s in both directions, the 240 and 3000 µs ends of
the range, one gate firing alone (which must not record a shot and must not jam
the next one), both gates firing at once as noise, the suspect flag, 40 shots/s
for 10 s with nothing dropped, a blocked beam, gate spacing and gate offset.

### Unit tests

```bash
cd firmware && pio test -e native
```

Covers `lib/shotmath` (speed, energy, statistics, rate of fire, reject rules),
`lib/qr` and `lib/oled`. No board needed.

### Web page checks

```bash
python tools/dev/check_page.py   # every id the JS reaches exists, message types covered
python tools/dev/check_js.py     # node --check on the inline scripts, plus the PWA file list
```

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| only some shots register | the LED saturates the receiver; run `ircal` and check `lit` falls to about 0.7 V |
| a stream of phantom shots | strong ambient light, or a light range under 300 counts in `pins` |
| status LED stuck on | a gate is blocked, or self-test is warning; see Diagnostics |
| the port opens but prints nothing | most serial programs assert RTS on open, which on the C3's USB-Serial/JTAG holds EN low and keeps the chip in reset. Set RTS and DTR to 0 before opening. |
| flashes fine but never runs | stuck in download mode with GPIO9 low at reset; unplug and replug USB |
| the USB port will not open | another program holds it, such as the Arduino Serial Monitor or `pio device monitor` |
| `chrono.local` does not resolve | no mDNS on some Windows machines; use the IP printed on serial |
| the image is shifted 2 px sideways | it is an SH1106; run `disp sh1106 on` and reboot |
| forgotten AP password | connect over USB and run `ap` |
| every reading off in the same direction | check the sample rate in `pins`; if it is not 24.000 µs, wait for a clean measurement window |

## License

[GPL-3.0](LICENSE). Use it, change it, pass it on, but anything you pass on has
to carry its source under the same license.

`web/vendor/esptool-js-*.bundle.js` is Espressif's, under Apache-2.0, as
recorded in [`web/vendor/README.md`](web/vendor/README.md).
