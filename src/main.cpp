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

  if (WiFi.status() == WL_CONNECTED && (int32_t)(now - next_fetch_ms) >= 0) fetch();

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
