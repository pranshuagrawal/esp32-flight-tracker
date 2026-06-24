#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <math.h>

// ---------------------------------------------------------------------------
// Flight radar (display only).
// Shows aircraft within RANGE_KM of your home location on a 128x64 OLED:
//   - left half : mini radar (you at center, ring edge = RANGE_KM)
//   - right half: closest flight's callsign, airline code, route, distance
// Live positions from adsb.fi, route/airline from adsbdb.com. No keys needed.
// ---------------------------------------------------------------------------

// ---- CONFIGURE THESE ------------------------------------------------------
const char* ssid     = "YOUR_WIFI_NAME";     // your 2.4 GHz WiFi name
const char* password = "YOUR_WIFI_PASSWORD";  // your WiFi password

const double HOME_LAT = 28.6139;          // your latitude  (see README)
const double HOME_LON = 77.2090;          // your longitude
const double RANGE_KM = 5.0;              // detection radius in km
// ---------------------------------------------------------------------------

// OLED display
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C               // try 0x3D if the screen stays blank
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// Radar geometry (left half of the screen)
const int RADAR_CX = 31;
const int RADAR_CY = 32;
const int RADAR_R  = 30;

const unsigned long POLL_INTERVAL = 5000;   // 5 s between position polls

// ---- Flight storage -------------------------------------------------------
#define MAX_FLIGHTS 8

struct Flight {
  char callsign[10];
  double lat;
  double lon;
  long   alt;        // ft
  double distKm;
  bool   routeFetched;
  char   airline[16];
  char   from[5];
  char   to[5];
};

Flight flights[MAX_FLIGHTS];
int flightCount = 0;   // flights[0] is always the closest (sorted)

void lookupRoute(Flight& f);   // forward declaration

// ---------------------------------------------------------------------------
double haversineKm(double lat1, double lon1, double lat2, double lon2) {
  const double R = 6371.0;
  double dLat = radians(lat2 - lat1);
  double dLon = radians(lon2 - lon1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(radians(lat1)) * cos(radians(lat2)) *
             sin(dLon / 2) * sin(dLon / 2);
  return R * 2 * atan2(sqrt(a), sqrt(1 - a));
}

void connectWiFi() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  WiFi.persistent(false);
  WiFi.disconnect(true, true);
  delay(200);
  WiFi.mode(WIFI_STA);

  while (WiFi.status() != WL_CONNECTED) {
    Serial.printf("Connecting to '%s' ...\n", ssid);
    display.clearDisplay();
    display.setCursor(0, 0);
    display.println("Connecting WiFi:");
    display.println(ssid);
    display.display();

    WiFi.begin(ssid, password);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
      delay(500);
      Serial.printf("  status=%d\n", WiFi.status());
    }

    if (WiFi.status() != WL_CONNECTED) {
      int st = WiFi.status();
      Serial.printf("Failed (status=%d). Retrying...\n", st);
      display.clearDisplay();
      display.setCursor(0, 0);
      display.println("WiFi failed");
      display.print("status=");
      display.println(st);
      display.display();
      delay(2000);
    }
  }
  Serial.println("WiFi connected. IP: " + WiFi.localIP().toString());
}

// ---------------------------------------------------------------------------
// Live aircraft positions within range from adsb.fi.
void fetchFlights() {
  if (WiFi.status() != WL_CONNECTED) return;

  int distNm = (int)ceil(RANGE_KM / 1.852) + 1;   // request a little wider
  char url[128];
  snprintf(url, sizeof(url),
           "https://opendata.adsb.fi/api/v2/lat/%.5f/lon/%.5f/dist/%d",
           HOME_LAT, HOME_LON, distNm);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, url)) return;

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("adsb.fi HTTP %d\n", code);
    http.end();
    return;
  }

  JsonDocument filter;
  JsonObject ac = filter["aircraft"].add<JsonObject>();
  ac["flight"] = true;
  ac["lat"] = true;
  ac["lon"] = true;
  ac["alt_baro"] = true;

  String body = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, body, DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("JSON err: %s (body %d bytes)\n", err.c_str(), body.length());
    return;
  }

  // Preserve previously fetched route info across polls (keyed by callsign).
  Flight prev[MAX_FLIGHTS];
  int prevCount = flightCount;
  for (int i = 0; i < prevCount; i++) prev[i] = flights[i];

  flightCount = 0;
  for (JsonObject a : doc["aircraft"].as<JsonArray>()) {
    if (a["lat"].isNull() || a["lon"].isNull()) continue;

    double lat = a["lat"].as<double>();
    double lon = a["lon"].as<double>();
    double d = haversineKm(HOME_LAT, HOME_LON, lat, lon);
    if (flightCount >= MAX_FLIGHTS) continue;
    if (d > RANGE_KM) continue;

    Flight& f = flights[flightCount];
    const char* cs = a["flight"] | "";
    int j = 0;
    for (int k = 0; cs[k] && j < (int)sizeof(f.callsign) - 1; k++) {
      if (cs[k] != ' ') f.callsign[j++] = cs[k];
    }
    f.callsign[j] = '\0';
    if (f.callsign[0] == '\0') strcpy(f.callsign, "----");

    f.lat = lat;
    f.lon = lon;
    f.alt = a["alt_baro"].is<long>() ? a["alt_baro"].as<long>() : 0;
    f.distKm = d;

    f.routeFetched = false;
    f.airline[0] = f.from[0] = f.to[0] = '\0';
    for (int p = 0; p < prevCount; p++) {
      if (strcmp(prev[p].callsign, f.callsign) == 0 && prev[p].routeFetched) {
        f.routeFetched = true;
        strncpy(f.airline, prev[p].airline, sizeof(f.airline));
        strncpy(f.from, prev[p].from, sizeof(f.from));
        strncpy(f.to, prev[p].to, sizeof(f.to));
        break;
      }
    }
    flightCount++;
  }

  // sort ascending by distance so flights[0] is the closest
  for (int i = 0; i < flightCount - 1; i++) {
    for (int k = 0; k < flightCount - 1 - i; k++) {
      if (flights[k].distKm > flights[k + 1].distKm) {
        Flight tmp = flights[k];
        flights[k] = flights[k + 1];
        flights[k + 1] = tmp;
      }
    }
  }

  Serial.printf("Within %.0fkm: %d\n", RANGE_KM, flightCount);
}

// ---------------------------------------------------------------------------
// Airline code + origin/destination IATA for one callsign (cached per flight).
void lookupRoute(Flight& f) {
  if (f.routeFetched || WiFi.status() != WL_CONNECTED) return;
  if (f.callsign[0] == '-') { f.routeFetched = true; return; }

  char url[96];
  snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/callsign/%s", f.callsign);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, url)) return;

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    f.routeFetched = true;
    return;
  }

  JsonDocument filter;
  JsonObject fr = filter["response"]["flightroute"].to<JsonObject>();
  fr["airline"]["icao"] = true;
  fr["airline"]["iata"] = true;
  fr["origin"]["iata_code"] = true;
  fr["destination"]["iata_code"] = true;

  String body = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, body, DeserializationOption::Filter(filter));
  f.routeFetched = true;
  if (err) return;

  JsonObject route = doc["response"]["flightroute"];
  if (route.isNull()) return;

  const char* icao = route["airline"]["icao"] | "";
  const char* iata = route["airline"]["iata"] | "";
  const char* org = route["origin"]["iata_code"] | "";
  const char* dst = route["destination"]["iata_code"] | "";

  // "ICAO - IATA" (e.g. "IGO - 6E")
  if (icao[0] && iata[0])      snprintf(f.airline, sizeof(f.airline), "%s - %s", icao, iata);
  else if (icao[0])            snprintf(f.airline, sizeof(f.airline), "%s", icao);
  else                         snprintf(f.airline, sizeof(f.airline), "%s", iata);
  strncpy(f.from, org, sizeof(f.from) - 1);
  f.from[sizeof(f.from) - 1] = '\0';
  strncpy(f.to, dst, sizeof(f.to) - 1);
  f.to[sizeof(f.to) - 1] = '\0';
}

// ---------------------------------------------------------------------------
void drawRadar() {
  display.drawCircle(RADAR_CX, RADAR_CY, RADAR_R, SSD1306_WHITE);
  display.drawCircle(RADAR_CX, RADAR_CY, RADAR_R / 2, SSD1306_WHITE);
  display.drawPixel(RADAR_CX, RADAR_CY, SSD1306_WHITE);
  display.drawFastVLine(RADAR_CX, RADAR_CY - RADAR_R, 2 * RADAR_R, SSD1306_WHITE);
  display.drawFastHLine(RADAR_CX - RADAR_R, RADAR_CY, 2 * RADAR_R, SSD1306_WHITE);

  for (int i = 0; i < flightCount; i++) {
    double dLat = flights[i].lat - HOME_LAT;
    double dLon = flights[i].lon - HOME_LON;
    double northKm = dLat * 111.0;
    double eastKm = dLon * 111.320 * cos(radians(HOME_LAT));
    int x = RADAR_CX + (int)round(eastKm / RANGE_KM * RADAR_R);
    int y = RADAR_CY - (int)round(northKm / RANGE_KM * RADAR_R);

    if (i == 0) {  // closest flight = the one whose details are shown
      display.fillTriangle(x, y - 2, x - 2, y + 2, x + 2, y + 2, SSD1306_WHITE);
    } else {
      display.fillCircle(x, y, 1, SSD1306_WHITE);
    }
  }
}

void drawDetails() {
  const int X = 66;
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  Flight& f = flights[0];

  display.setCursor(X, 0);
  display.print(f.callsign);

  display.setCursor(X, 14);
  if (f.airline[0]) display.print(f.airline);
  else              display.print("...");

  display.setCursor(X, 28);
  if (f.from[0] || f.to[0]) {
    display.print(f.from[0] ? f.from : "?");
    display.print(">");
    display.print(f.to[0] ? f.to : "?");
  } else {
    display.print("route ?");
  }

  display.setCursor(X, 42);
  display.print(f.distKm, 1);
  display.print("km");

  display.setCursor(X, 54);
  display.print(flightCount);
  display.print(" in range");
}

void render() {
  display.clearDisplay();

  if (flightCount == 0) {
    display.setTextSize(2);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 12);
    display.println("Hello");
    display.setCursor(0, 38);
    display.print("Maverick!");
    display.display();
    return;
  }

  drawRadar();
  drawDetails();
  display.display();
}

// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);

  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("SSD1306 allocation failed - check wiring / I2C address"));
    while (true);
  }
  display.setTextWrap(false);   // don't wrap overflow text onto the radar
  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 20);
  display.print("Radar");
  display.display();

  connectWiFi();
}

void loop() {
  static unsigned long lastPoll = 0;

  if (lastPoll == 0 || (millis() - lastPoll) >= POLL_INTERVAL) {
    fetchFlights();
    if (flightCount > 0) lookupRoute(flights[0]);   // route for closest flight
    render();
    lastPoll = millis();
  }
}
