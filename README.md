# ✈️ Flight Display — Nearby Aircraft Radar on an ESP32 OLED

A tiny live flight tracker. An ESP32 fetches aircraft positions near your
location and shows them on a small OLED screen: a mini radar on the left and the
closest flight's details (callsign, airline, route, distance) on the right.

It uses **free, no-key** data sources:
- **[adsb.fi](https://adsb.fi)** — live aircraft positions (ADS-B)
- **[adsbdb.com](https://www.adsbdb.com)** — airline + origin/destination lookup

```
 _____________________________________
|        .                |           |
|     .--'--.             | IGO2243   |   <- closest flight callsign
|    /   |   \            | IGO - 6E  |   <- airline (ICAO - IATA)
|   |----+----|  ▲(you)   | LKO>DEL   |   <- from > to (IATA)
|    \   |   /            | 2.3km     |   <- distance
|     '--.--'             | 2 in range|   <- count within range
|________________________|___________|
   radar (left)            details (right)
```

When no aircraft are in range it simply shows **"Hello Maverick!"**.

---

## 1. Hardware you need

| Item | Notes |
|------|-------|
| **ESP32 dev board** | Any common one (e.g. "ESP32 DevKit V1", "WROOM-32"). Must have WiFi. |
| **0.96" OLED display, 128×64, I²C, SSD1306** | The cheap blue/white I²C OLED. **Must be the I²C (4-pin) version**, not SPI. |
| **4 jumper wires** | Female–female if both have header pins. |
| **USB cable** | The data cable that fits your ESP32 (micro-USB or USB-C). Must be a **data** cable, not charge-only. |
| **A computer** | Windows / macOS / Linux, to run the Arduino IDE. |
| **A 2.4 GHz WiFi network** | ESP32 has **no 5 GHz** radio. |

---

## 2. Wiring (OLED → ESP32)

The OLED has 4 pins: **GND, VCC, SCL, SDA**. Connect them like this:

| OLED pin | ESP32 pin | Wire |
|----------|-----------|------|
| **GND**  | **GND**   | black |
| **VCC**  | **3V3** (3.3 V) | red |
| **SDA**  | **GPIO 21** | any |
| **SCL**  | **GPIO 22** | any |

> GPIO 21 (SDA) and GPIO 22 (SCL) are the ESP32's **default I²C pins**.
> Power the OLED from **3V3**, not 5V.

```
   ESP32                         OLED
  +--------+                   +--------+
  |   3V3  |-------- red ------| VCC     |
  |   GND  |-------- black ----| GND     |
  | GPIO21 |-------- wire -----| SDA     |
  | GPIO22 |-------- wire -----| SCL     |
  +--------+                   +--------+
```

---

## 3. Install the Arduino IDE + ESP32 support

1. **Download the Arduino IDE 2.x**: https://www.arduino.cc/en/software — install and open it.
2. **Add ESP32 board support:**
   - Open **Settings** (Windows/Linux: `File → Preferences`, macOS: `Arduino IDE → Settings`).
   - In **"Additional boards manager URLs"** paste:
     ```
     https://espressif.github.io/arduino-esp32/package_esp32_index.json
     ```
   - Click **OK**.
   - Open **Tools → Board → Boards Manager…**, search **`esp32`**, install **"esp32 by Espressif Systems"**.

---

## 4. Install the required libraries

Open **Tools → Manage Libraries…** (or `Sketch → Include Library → Manage Libraries`) and install each of these (search by name, click Install):

| Library | Author |
|---------|--------|
| **Adafruit GFX Library** | Adafruit |
| **Adafruit SSD1306** | Adafruit |
| **ArduinoJson** | Benoit Blanchon (use **v7**) |

> When installing Adafruit libraries the IDE may ask to install dependencies —
> click **"Install all"**.

`WiFi`, `HTTPClient`, and `Wire` come bundled with the ESP32 board package —
nothing to install for those.

---

## 5. Open and configure the sketch

1. Open `FlightDisplay.ino` in the Arduino IDE
   (`File → Open…` → select the file in the `FlightDisplay` folder).
2. Edit the **CONFIGURE THESE** block near the top:

   ```cpp
   const char* ssid     = "YOUR_WIFI_NAME";     // 2.4 GHz network
   const char* password = "YOUR_WIFI_PASSWORD";

   const double HOME_LAT = 28.6139;   // your latitude
   const double HOME_LON = 77.2090;   // your longitude
   const double RANGE_KM = 5.0;         // detection radius
   ```

   **How to get your latitude/longitude:** open
   [Google Maps](https://maps.google.com), right-click your location, and click
   the coordinates at the top of the menu to copy them (e.g. `28.6139, 77.2090`).

   > **Tip:** A 5 km circle is small — most planes that look "overhead" are
   > actually 6–15 km away. If you rarely see flights, raise `RANGE_KM` to
   > `15` or `25`. The radar auto-scales to whatever you set.

---

## 6. Upload to the ESP32

1. Plug the ESP32 into your computer with the USB **data** cable.
2. **Tools → Board** → select your ESP32 (e.g. **"ESP32 Dev Module"**).
3. **Tools → Port** → select the port that appears (e.g. `/dev/cu.usbserial-…`
   on macOS, `COM3` on Windows). If unsure, unplug/replug and see which one
   appears/disappears.
4. Click the **Upload** button (→ arrow, top-left).
5. If upload hangs at *"Connecting…"*, **hold the `BOOT` button** on the ESP32
   while it connects, then release. (Some boards need this.)

---

## 7. What you should see

1. The screen shows **"Radar"**, then **"Connecting WiFi: <name>"**.
2. Once connected, it polls every 5 seconds and shows either:
   - **"Hello Maverick!"** — no aircraft within range right now, or
   - the **radar + closest flight details**.

You're the **▲ triangle** at the center; the ring edge is your `RANGE_KM`.
The **closest** flight is the triangle marker and its details fill the right
panel; any other planes in range are dots.

**To watch what's happening**, open **Tools → Serial Monitor**, set baud to
**115200** (bottom-right). You'll see connection status and a line per poll like
`Within 5km: 1`.

---

## 8. Reading the details panel

| Line | Example | Meaning |
|------|---------|---------|
| 1 | `IGO2243` | Callsign (often airline ICAO code + flight number) |
| 2 | `IGO - 6E` | Airline **ICAO - IATA** code |
| 3 | `LKO>DEL`  | Route: origin **>** destination (IATA airport codes) |
| 4 | `2.3km`    | Ground distance from you |
| 5 | `2 in range` | How many aircraft are within `RANGE_KM` |

If a route can't be looked up (private flights, some callsigns) you'll see
`...` for the airline and `route ?` — the position and callsign still show.

---

## 9. Troubleshooting

| Symptom | Likely cause / fix |
|---------|--------------------|
| **Stuck on "Connecting WiFi…"** | Network is **5 GHz** (ESP32 only does 2.4 GHz), or wrong SSID/password. The screen/Serial Monitor shows a `status=` code: `1` = network not found (5 GHz/out of range), `4` = auth failed (wrong password), `6` = disconnected. |
| **Screen stays blank** | Wrong I²C address — change `SCREEN_ADDRESS` from `0x3C` to `0x3D`. Also re-check SDA→21, SCL→22, and that VCC is on **3V3**. |
| **"SSD1306 allocation failed" in Serial** | OLED not detected — check the 4 wires and power. |
| **Always "Hello Maverick!"** | Normal if no planes are within `RANGE_KM`. Increase `RANGE_KM`, or watch the Serial Monitor `Within Xkm:` count. |
| **Airline shows `...` / route `route ?`** | adsbdb has no route for that callsign (common for private/GA aircraft). |
| **Upload fails / no port** | Use a **data** USB cable, install your board's USB driver (CP210x or CH340), and hold **BOOT** during "Connecting…". |

---

## 10. How it works (brief)

Every 5 seconds the ESP32:
1. Calls **adsb.fi** for aircraft within ~`RANGE_KM`, filters them precisely by
   great-circle (haversine) distance, and sorts by nearest.
2. Looks up the **closest** flight's airline/route on **adsbdb.com** (cached per
   callsign so it's only fetched once).
3. Redraws the radar and the details panel.

That's the whole program — no buttons, LEDs, or extra hardware. Just the display.
