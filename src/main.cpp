/**
 * @file main.cpp
 * @brief LumaStrip: weather from LumaBoard's /api/strip on a Waveshare
 *        ESP32-S3-Touch-LCD-3.49 (V2).
 *
 * Start-up: screen on, Wi-Fi (setup page on first start), clock from NTP,
 * first fetch. Then loop(): fetch every 60 s (15 s after a failure), clock
 * every second, swap pages every 15 s, check which way up the board is, and
 * switch the backlight by LumaBoard's night schedule or a recent touch.
 *
 * Nothing secret is in this file: the Wi-Fi password is typed on the setup
 * page and kept in the ESP32's own flash by WiFiManager.
 */
#include <Arduino.h>
#include <ArduinoJson.h>
#include "esp_heap_caps.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <time.h>

#include "display.h"
#include "ui.h"

#define SETUP_AP "LumaStrip-setup"            ///< Wi-Fi name of the setup page.
// Your own defaults go in include/local_config.h (gitignored; copy local_config.example.h).
#if __has_include("local_config.h")
#include "local_config.h"
#endif
#ifndef DEFAULT_SERVER
#define DEFAULT_SERVER "http://lumaboard.local:8101"  ///< LumaBoard address; changeable on the setup page.
#endif
#define BOOT_PIN 0  ///< BOOT button: hold 5 s to forget Wi-Fi.

static Preferences prefs;
static String server;
static uint8_t brightness = 200;

static StripData data;
static bool have_data = false;
static bool screen_on_by_server = true;
static uint32_t wake_ms = 5 * 60000;
static uint32_t last_ok_ms = 0, next_fetch_ms = 0, last_page_ms = 0, boot_ms = 0;

/** @brief Show a full-screen message (takes the LVGL lock). */
static void status(const char *msg) {
  if (display_lock(-1)) {
    ui_status(msg);
    display_unlock();
  }
}

/** @brief Copy a JSON string into a fixed buffer; missing or null gives "". */
static void copy(char *dst, size_t n, JsonVariantConst v) {
  const char *s = v.is<const char *>() ? v.as<const char *>() : "";
  strlcpy(dst, s, n);
}

/** @brief A JSON number as float, NAN when missing or null (shown as "--"). */
static float num(JsonVariantConst v) { return v.is<float>() ? v.as<float>() : NAN; }

/**
 * @brief Turn an /api/strip reply into StripData.
 *
 * Also picks up the screen schedule ("screen.on", "screen.wakeMinutes").
 * @param body JSON text from LumaBoard.
 * @param[out] d Filled in; cleared first.
 * @return false if the JSON did not parse (d is then untouched).
 */
static bool parse(const String &body, StripData &d) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  memset(&d, 0, sizeof d);
  copy(d.tu, sizeof d.tu, doc["units"]["temp"]);
  copy(d.wu, sizeof d.wu, doc["units"]["wind"]);
  screen_on_by_server = doc["screen"]["on"] | true;
  wake_ms = (uint32_t)(doc["screen"]["wakeMinutes"] | 5) * 60000;

  JsonObjectConst n = doc["now"];
  d.hasNow = !n.isNull();
  if (d.hasNow) {
    d.temp = num(n["temp"]);
    d.feels = num(n["feels"]);
    d.hi = num(n["hi"]);
    d.lo = num(n["lo"]);
    d.wind = num(n["wind"]);
    d.gust = num(n["gust"]);
    d.gustToday = num(n["gustToday"]);
    d.rain = n["rain"] | 0.0f;
    d.uv = n["uv"] | 0.0f;
    d.rh = n["rh"] | 0;
    d.pres = n["pres"] | 0;
    d.dir = n["dir"] | 0;
    d.strikes = n["strikes"] | 0;
    d.age = n["age"] | 0;
    d.raining = n["raining"] | false;
    copy(d.tend, sizeof d.tend, n["tend"]);
    copy(d.from, sizeof d.from, n["from"]);
    copy(d.rise, sizeof d.rise, n["rise"]);
    copy(d.set, sizeof d.set, n["set"]);
    copy(d.icon, sizeof d.icon, n["icon"]);
    copy(d.text, sizeof d.text, n["text"]);
  }
  for (JsonObjectConst h : doc["hours"].as<JsonArrayConst>()) {
    if (d.nh >= 12) break;
    Hour &o = d.hours[d.nh++];
    copy(o.h, sizeof o.h, h["h"]);
    o.t = num(h["t"]);
    o.r = h["r"] | 0.0f;
    o.p = h["p"] | 0;
    o.day = (h["day"] | 1) != 0;
    copy(o.i, sizeof o.i, h["i"]);
  }
  for (JsonObjectConst y : doc["days"].as<JsonArrayConst>()) {
    if (d.nd >= 4) break;
    Day &o = d.days[d.nd++];
    copy(o.d, sizeof o.d, y["d"]);
    o.hi = num(y["hi"]);
    o.lo = num(y["lo"]);
    o.r = y["r"] | 0.0f;
    o.g = num(y["g"]);
    o.p = y["p"] | 0;
    copy(o.i, sizeof o.i, y["i"]);
  }
  copy(d.note, sizeof d.note, doc["note"]);
  JsonObjectConst pr = doc["pressure"];
  d.hasPressure = !pr.isNull();
  if (d.hasPressure) {
    d.pNow = num(pr["now"]);
    d.pChange3h = pr["change3h"] | 0.0f;
    for (JsonVariantConst v : pr["past"].as<JsonArrayConst>())
      if (d.nPast < 24) d.pPast[d.nPast++] = v.as<float>();
    for (JsonVariantConst v : pr["next"].as<JsonArrayConst>())
      if (d.nNext < 48) d.pNext[d.nNext++] = v.as<float>();
  }
  return true;
}

/** @brief Between today's sunset and sunrise (by the station's times)? */
static bool is_night() {
  if (!data.hasNow || !data.rise[0] || !data.set[0]) return false;
  struct tm t;
  if (!getLocalTime(&t, 0)) return false;
  char now[6];
  strftime(now, sizeof now, "%H:%M", &t);
  return strcmp(now, data.rise) < 0 || strcmp(now, data.set) >= 0;
}

/** @brief Get /api/strip and redraw; schedules the next fetch either way. */
static void fetch() {
  HTTPClient http;
  http.setTimeout(8000);
  http.begin(server + "/api/strip");
  int code = http.GET();
  if (code == 200 && parse(http.getString(), data)) {
    have_data = true;
    last_ok_ms = millis();
    if (display_lock(-1)) {
      ui_update(data, is_night());
      ui_status(nullptr);
      display_unlock();
    }
    next_fetch_ms = millis() + 60000;
  } else {
    Serial.printf("fetch %s/api/strip failed: %d\n", server.c_str(), code);
    if (!have_data) {
      char msg[160];
      snprintf(msg, sizeof msg, "Can't reach LumaBoard at\n%s (%d)", server.c_str(), code);
      status(msg);
    }
    next_fetch_ms = millis() + 15000;
  }
  http.end();
}

/**
 * @brief Join the saved Wi-Fi, or open the setup page.
 *
 * With no saved network, the ESP32 becomes the Wi-Fi "LumaStrip-setup"; a
 * phone that joins it gets a page to pick the home network, type its password
 * and set the LumaBoard address. Blocks until connected.
 */
/**
 * @brief GET a LumaBoard JSON endpoint.
 * @param path e.g. "/api/car".
 * @param[out] doc The parsed reply.
 * @return true on HTTP 200 with valid JSON.
 */
static bool get_json(const char *path, JsonDocument &doc) {
  HTTPClient http;
  http.setTimeout(20000);  // the car and heating calls go on to other services
  http.begin(server + path);
  int code = http.GET();
  bool ok = code == 200 && !deserializeJson(doc, http.getString());
  http.end();
  if (!ok) Serial.printf("GET %s: %d\n", path, code);
  return ok;
}

/**
 * @brief POST JSON to LumaBoard and return its "message" (or a fallback).
 * @param path e.g. "/api/heating/boost".
 * @param body JSON text.
 * @param[out] msg What to tell the user.
 * @return true if LumaBoard said ok.
 */
static bool post_json(const char *path, const String &body, String &msg) {
  HTTPClient http;
  http.setTimeout(45000);
  http.begin(server + path);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  JsonDocument doc;
  bool parsed = !deserializeJson(doc, http.getString());
  http.end();
  bool ok = parsed && (doc["ok"] | false);
  msg = parsed ? String((const char *)(doc["message"] | doc["error"] | "")) : String();
  if (!msg.length()) msg = ok ? "Done" : (code == 403 ? "LumaBoard didn't allow it from here" : "That didn't work (" + String(code) + ")");
  return ok;
}

/** @brief "2026-12-22T17:49:31+00:00" to local "HH:MM" (Europe/London via the TZ set at start). */
static void iso_to_local_hhmm(const char *iso, char *out, size_t n) {
  out[0] = 0;
  int Y, M, D, h, m, s, oh = 0, om = 0;
  char sign = '+';
  if (!iso || sscanf(iso, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &s) < 5) return;
  const char *tz = strpbrk(iso + 19, "+-Z");
  if (tz && *tz != 'Z') sscanf(tz, "%c%d:%d", &sign, &oh, &om);
  // Days since 1970 for a civil date (Howard Hinnant's algorithm).
  int y = Y - (M <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097L + (long)doe - 719468L;
  time_t t = days * 86400L + h * 3600L + m * 60L + s - (sign == '-' ? -1 : 1) * (oh * 3600L + om * 60L);
  struct tm lt;
  localtime_r(&t, &lt);
  strftime(out, n, "%H:%M", &lt);
}

static CarData car;
static HeatData heat;

/** @brief Fetch /api/car and show it. */
static void fetch_car() {
  JsonDocument doc;
  CarData c = {};
  c.known = true;
  if (!get_json("/api/car", doc)) {
    c.configured = true;
    strlcpy(c.error, "Couldn't reach LumaBoard", sizeof c.error);
  } else {
    c.configured = doc["configured"] | false;
    copy(c.error, sizeof c.error, doc["error"]);
    copy(c.status, sizeof c.status, doc["status"]);
    copy(c.words, sizeof c.words, doc["words"]);
    copy(c.car, sizeof c.car, doc["car"]);
    copy(c.mode, sizeof c.mode, doc["mode"]);
    c.maxCharge = doc["maxCharge"] | false;
    c.canStart = doc["canStart"] | false;
    c.canSwitch = doc["canSwitch"] | false;
    c.charging = doc["charging"] | false;
    c.kw = doc["powerKw"] | 0.0f;
  }
  car = c;
  if (display_lock(-1)) {
    ui_car(car);
    display_unlock();
  }
}

/** @brief Fetch /api/heating and show it. */
static void fetch_heat() {
  JsonDocument doc;
  HeatData h = {};
  h.known = true;
  h.previous = h.current = h.target = NAN;
  h.minT = 12;
  h.maxT = 25;
  if (!get_json("/api/heating", doc)) {
    h.configured = true;
    strlcpy(h.error, "Couldn't reach LumaBoard", sizeof h.error);
  } else {
    h.configured = doc["configured"] | false;
    copy(h.error, sizeof h.error, doc["error"]);
    copy(h.mode, sizeof h.mode, doc["mode"]);
    h.heating = doc["heating"] | false;
    h.eco = doc["eco"] | false;
    h.boost = doc["boost"] | false;
    h.canBoost = doc["canBoost"] | false;
    h.canCancel = doc["canCancel"] | false;
    h.canChoose = doc["canChoose"] | false;
    h.current = num(doc["current"]);
    h.target = num(doc["target"]);
    h.previous = num(doc["previous"]);
    h.minT = doc["minTemp"] | 12.0f;
    h.maxT = doc["maxTemp"] | 25.0f;
    iso_to_local_hhmm(doc["boostEnds"] | "", h.ends, sizeof h.ends);
  }
  heat = h;
  if (display_lock(-1)) {
    ui_heat(heat);
    display_unlock();
  }
}

static MapData *map_data;     ///< Isobar map frame (in PSRAM, ~40 KB).
static LightsData lights;

/** @brief Fetch isobar map frame @p frame and show it. */
static void fetch_map(int frame) {
  if (!map_data) map_data = (MapData *)heap_caps_calloc(1, sizeof(MapData), MALLOC_CAP_SPIRAM);
  if (!map_data) return;
  char path[32];
  snprintf(path, sizeof path, "/api/strip/map?f=%d", frame);
  JsonDocument doc;
  if (!get_json(path, doc)) return;
  if (display_lock(-1)) {  // the UI reads map_data while drawing
    MapData &m = *map_data;
    m.frame = doc["f"] | 0;
    m.nFrames = doc["frames"].as<JsonArrayConst>().size();
    copy(m.label, sizeof m.label, doc["label"]);
    copy(m.error, sizeof m.error, doc["error"]);
    JsonArrayConst home = doc["home"];
    m.homeX = home.isNull() ? -1 : (int16_t)home[0];
    m.homeY = home.isNull() ? -1 : (int16_t)home[1];
    m.nSpans = 0;
    for (JsonArrayConst row : doc["land"].as<JsonArrayConst>()) {
      int y = row[0];
      for (size_t i = 1; i + 1 < row.size() && m.nSpans < MAP_MAX_SPANS; i += 2) {
        m.spans[m.nSpans][0] = y;
        m.spans[m.nSpans][1] = row[i];
        m.spans[m.nSpans][2] = row[i + 1];
        m.nSpans++;
      }
    }
    m.nLines = m.nPts = 0;
    auto add_line = [&](JsonArrayConst flat) {
      if (m.nLines >= MAP_MAX_LINES || m.nPts + (int)flat.size() / 2 > MAP_MAX_POINTS) return false;
      m.lineStart[m.nLines++] = m.nPts;
      for (size_t i = 0; i + 1 < flat.size(); i += 2) {
        m.pts[m.nPts][0] = flat[i];
        m.pts[m.nPts][1] = flat[i + 1];
        m.nPts++;
      }
      m.lineStart[m.nLines] = m.nPts;
      return true;
    };
    for (JsonArrayConst c : doc["coast"].as<JsonArrayConst>()) add_line(c);
    m.nCoast = m.nLines;
    for (JsonObjectConst iso : doc["isobars"].as<JsonArrayConst>()) {
      if (m.nLines - m.nCoast >= MAP_MAX_ISOBARS) break;
      int k = m.nLines - m.nCoast;
      if (add_line(iso["pts"])) m.level[k] = iso["p"] | 0;
    }
    m.nRain = 0;
    for (JsonArrayConst row : doc["rain"].as<JsonArrayConst>()) {
      int y = row[0];
      for (size_t i = 1; i + 2 < row.size() && m.nRain < MAP_MAX_RAIN; i += 3) {
        m.rain[m.nRain][0] = y;
        m.rain[m.nRain][1] = row[i];
        m.rain[m.nRain][2] = row[i + 1];
        m.rain[m.nRain][3] = row[i + 2];
        m.nRain++;
      }
    }
    copy(m.radar, sizeof m.radar, doc["radarLabel"]);
    m.nCentres = 0;
    for (JsonArrayConst c : doc["centres"].as<JsonArrayConst>()) {
      if (m.nCentres >= 6) break;
      const char *kind = c[0] | "L";
      m.centres[m.nCentres++] = {kind[0], (int16_t)(c[1] | 0), (int16_t)(c[2] | 0), (int16_t)(c[3] | 0)};
    }
    m.ok = true;
    ui_map(map_data);
    display_unlock();
  }
}

/** @brief Fetch /api/lights and show them. */
static void fetch_lights() {
  JsonDocument doc;
  LightsData l = {};
  l.known = true;
  if (!get_json("/api/lights", doc)) {
    l.configured = true;
    strlcpy(l.error, "Couldn't reach LumaBoard", sizeof l.error);
  } else {
    l.configured = doc["configured"] | false;
    copy(l.error, sizeof l.error, doc["error"]);
    for (JsonObjectConst x : doc["lights"].as<JsonArrayConst>()) {
      if (l.n >= 6) break;
      copy(l.id[l.n], sizeof l.id[0], x["id"]);
      copy(l.name[l.n], sizeof l.name[0], x["name"]);
      l.on[l.n] = x["on"] | false;
      l.ok[l.n] = x["ok"] | false;
      l.n++;
    }
  }
  lights = l;
  if (display_lock(-1)) {
    ui_lights(lights);
    display_unlock();
  }
}

/** @brief Carry out a button press from the Car or Heating page. */
static void run_action(const UiAction &a) {
  if (a.kind == ACT_MAP_FRAME) {
    fetch_map(a.minutes);
    return;
  }
  if (a.kind == ACT_LIGHT) {
    String msg;
    if (a.minutes >= 0 && a.minutes < lights.n) {
      char body[96];
      snprintf(body, sizeof body, "{\"entity\":\"%s\",\"on\":%s}", lights.id[a.minutes], a.temp > 0.5f ? "true" : "false");
      if (!post_json("/api/lights/set", body, msg) && display_lock(-1)) {
        ui_toast(msg.c_str());
        display_unlock();
      }
    }
    fetch_lights();
    return;
  }
  if (display_lock(-1)) {
    ui_busy(a.kind);
    display_unlock();
  }
  String msg;
  char body[80];
  switch (a.kind) {
    case ACT_CAR_FULL:
    case ACT_CAR_SMART:
      snprintf(body, sizeof body, "{\"enabled\":%s}", a.kind == ACT_CAR_FULL ? "true" : "false");
      post_json("/api/car/max-charge", body, msg);
      break;
    case ACT_BOOST:
      if (isnan(a.temp)) snprintf(body, sizeof body, "{\"on\":true}");
      else snprintf(body, sizeof body, "{\"on\":true,\"temp\":%.1f,\"minutes\":%d}", a.temp, a.minutes);
      post_json("/api/heating/boost", body, msg);
      break;
    case ACT_BOOST_CANCEL:
      post_json("/api/heating/boost", "{\"on\":false}", msg);
      break;
    default:
      return;
  }
  if (display_lock(-1)) {
    ui_toast(msg.c_str());
    display_unlock();
  }
  if (a.kind == ACT_CAR_FULL || a.kind == ACT_CAR_SMART) fetch_car();
  else fetch_heat();
}

static void setup_wifi() {
  WiFiManager wm;
  WiFiManagerParameter p_server("server", "LumaBoard address", server.c_str(), 80);
  wm.addParameter(&p_server);
  wm.setAPCallback([](WiFiManager *) {
    status("Wi-Fi setup: on your phone join the Wi-Fi\n\"" SETUP_AP "\" and choose your network.");
  });
  wm.setSaveParamsCallback([&]() {
    server = p_server.getValue();
    server.trim();
    while (server.endsWith("/")) server.remove(server.length() - 1);
    prefs.putString("server", server);
  });
  // After the phone saves new Wi-Fi details, restart rather than carry on
  // from inside the setup page: the portal doesn't always hand control back
  // cleanly, which left "Wi-Fi setup" on screen until a manual reset.
  static bool saved = false;
  wm.setSaveConfigCallback([]() { saved = true; });
  wm.setBreakAfterConfig(true);
  wm.setConnectTimeout(30);
  status("Connecting to Wi-Fi...");
  bool ok = wm.autoConnect(SETUP_AP);
  if (saved || !ok) {
    status(saved ? "Saved. Restarting..." : "Wi-Fi failed. Restarting...");
    delay(1500);
    ESP.restart();
  }
  server = prefs.getString("server", DEFAULT_SERVER);
}

/**
 * @brief Auto-rotate: flip the picture when the board stands upside down.
 *
 * Uses whichever accelerometer axis feels gravity along the screen's height.
 * Ignores readings while the board lies flat or is being turned, and waits
 * for one steady second so a knock doesn't flip it.
 */
static void check_rotation() {
  static uint32_t since = 0;
  static int8_t want = -1;
  int16_t x, y, z;
  if (!imu_accel(&x, &y, &z)) return;
  int16_t g = abs(x) > abs(y) ? x : y;  // the axis along the screen's height
  if (abs(z) > 6000 || abs(g) < 4000) {  // lying flat or mid-turn: leave it
    want = -1;
    return;
  }
  int8_t flip = g > 0 ? 1 : 0;
  if (flip != want) {
    want = flip;
    since = millis();
  } else if (millis() - since > 1000 && (bool)flip != display_flipped()) {
    Serial.printf("rotate: accel %d %d %d -> flipped=%d\n", x, y, z, flip);
    display_set_flipped(flip);
  }
}

/**
 * @brief Backlight on during LumaBoard's "screen on" hours, for a few minutes
 *        after a touch, and for the first minute after start; off otherwise.
 */
static void update_backlight() {
  static int last = -1;
  bool touched_recently = millis() - display_last_touch_ms() < wake_ms;
  bool booting = millis() - boot_ms < 60000;
  int want = (screen_on_by_server || touched_recently || booting) ? brightness : 0;
  if (want != last) {
    display_backlight(want);
    last = want;
  }
}

/** @brief Arduino start-up: settings, screen, Wi-Fi, clock, first fetch. */
void setup() {
  Serial.begin(115200);
  boot_ms = millis();
  pinMode(BOOT_PIN, INPUT_PULLUP);
  prefs.begin("lumastrip", false);
  server = prefs.getString("server", DEFAULT_SERVER);
  brightness = prefs.getUChar("bright", 200);

  display_init();
  if (display_lock(-1)) {
    ui_init();
    display_unlock();
  }
  delay(100);
  display_backlight(brightness);
  if (!imu_init()) Serial.println("IMU not found: no auto-rotate");

  setup_wifi();
  configTzTime("GMT0BST,M3.5.0/1,M10.5.0", "pool.ntp.org", "time.google.com");
  status("Fetching the weather...");
  fetch();
}

/** @brief Arduino main loop; see the file comment for what runs when. */
void loop() {
  uint32_t now = millis();

  if (WiFi.status() == WL_CONNECTED && (int32_t)(now - next_fetch_ms) >= 0) {
    fetch();
    // Car and heating every other weather fetch (about every 2 minutes).
    static bool odd;
    if ((odd = !odd)) {
      fetch_car();
      fetch_heat();
      fetch_lights();
    }
    // The map: at start, then every 10 minutes (back to "Now", with fresh radar).
    static uint32_t map_ms;
    if (!map_ms || now - map_ms > 10 * 60 * 1000UL) {
      map_ms = now ? now : 1;
      fetch_map(0);
    }
  }

  UiAction act;
  if (ui_take_action(act)) {
    last_page_ms = now;
    run_action(act);
  }

  static uint32_t last_clock = 0;
  if (now - last_clock >= 1000) {
    last_clock = now;
    struct tm t;
    if (getLocalTime(&t, 0) && display_lock(100)) {
      char hhmm[6];
      strftime(hhmm, sizeof hhmm, "%H:%M", &t);
      ui_clock(hhmm);
      display_unlock();
    }
    if (have_data && now - last_ok_ms > 10 * 60000) {
      if (display_lock(100)) {
        ui_update(data, is_night());
        display_unlock();
      }
    }
  }

  // Swap between the two screens every 15 s, unless someone touched it in the last minute.
  if (display_take_touch()) last_page_ms = now;
  if (have_data && now - last_page_ms > 15000 && now - display_last_touch_ms() > 60000) {
    last_page_ms = now;
    if (display_lock(100)) {
      ui_next_page();
      display_unlock();
    }
  }

  static uint32_t last_rot = 0;
  if (now - last_rot > 200) {
    last_rot = now;
    check_rotation();
  }
  update_backlight();

  // Hold BOOT for 5 s to forget Wi-Fi and the server address.
  static uint32_t boot_down = 0;
  if (digitalRead(BOOT_PIN) == LOW) {
    if (!boot_down) boot_down = now;
    if (now - boot_down > 5000) {
      status("Forgetting Wi-Fi...");
      WiFiManager wm;
      wm.resetSettings();
      prefs.remove("server");
      delay(500);
      ESP.restart();
    }
  } else {
    boot_down = 0;
  }
  delay(20);
}
