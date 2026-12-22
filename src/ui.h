/**
 * @file ui.h
 * @brief The LumaStrip screens (LVGL 8, 640x172 landscape).
 *
 * Two pages in a tile view that the user can swipe between:
 *  - **Now**: weather picture, temperature, feels-like, high/low, rain today,
 *    sunrise/sunset, humidity, pressure trend, top gust and a wind compass.
 *  - **Forecast**: the Weather Station's top message, the next 12 hours
 *    (temperature line over rain bars) and the next 4 days.
 *
 * All functions here change LVGL objects: call them with display_lock() held.
 */
#pragma once
#include <stdint.h>

/** @brief One forecast hour, as sent in /api/strip "hours". */
struct Hour {
  char h[3];   ///< Hour of day, "00"-"23".
  float t;     ///< Temperature in the board's unit (NAN if unknown).
  float r;     ///< Rain in mm.
  int p;       ///< Chance of rain, %.
  char i[10];  ///< Picture: clear, partly, cloud, drizzle, rain, snow, storm.
  bool day;    ///< false between sunset and sunrise.
};

/** @brief One forecast day, as sent in /api/strip "days". */
struct Day {
  char d[6];   ///< "Today", "Mon", "Tue" ...
  float hi;    ///< Highest temperature (NAN if unknown).
  float lo;    ///< Lowest temperature (NAN if unknown).
  float r;     ///< Rain in mm.
  float g;     ///< Strongest gust in the board's wind unit (NAN if unknown).
  int p;       ///< Chance of rain, %.
  char i[10];  ///< Picture name, as Hour::i.
};

/** @brief Everything one /api/strip reply carries, already in display units. */
struct StripData {
  char tu[4];  ///< Temperature unit label, "°C" or "°F".
  char wu[6];  ///< Wind unit label, "mph", "m/s", "km/h" or "kn".
  bool hasNow; ///< false when the station has not reported for 15 minutes.
  float temp, feels, hi, lo;     ///< Temperatures now, and today's range.
  float wind, gust, gustToday;   ///< 10-minute average, its gust, top gust today.
  float rain;                    ///< Rain so far today, mm.
  float uv;                      ///< UV index now.
  int rh;                        ///< Relative humidity, %.
  int pres;                      ///< Pressure, hPa.
  int dir;                       ///< Wind direction it comes FROM, degrees.
  int strikes;                   ///< Lightning strikes in the last 3 hours.
  int age;                       ///< Seconds since the station's last reading.
  char tend[10];                 ///< Pressure trend: rising, falling, steady.
  char from[5];                  ///< Wind direction as letters, e.g. "WSW".
  char rise[6], set[6];          ///< Sunrise and sunset, "HH:MM".
  char icon[10];                 ///< Picture for now (see Hour::i).
  char text[24];                 ///< Words for now, e.g. "Cloudy".
  bool raining;                  ///< Rain falling on the gauge right now.
  Hour hours[12];                ///< This hour and the next 11.
  int nh;                        ///< How many of hours[] are filled.
  Day days[4];                   ///< Today and the next 3 days.
  int nd;                        ///< How many of days[] are filled.
  char note[140];                ///< Most important Weather Station message.
};

/** @brief Build both pages and the full-screen status box (shown at start). */
void ui_init();

/**
 * @brief Show new data on both pages.
 * @param d The parsed /api/strip reply (copied; the caller may reuse it).
 * @param night true between sunset and sunrise: "clear" then shows a moon.
 */
void ui_update(const StripData &d, bool night);

/** @brief Show the time, "HH:MM", on both pages (redraws only on change). */
void ui_clock(const char *hhmm);

/**
 * @brief Cover the screen with a message (setup steps, errors).
 * @param msg Text to show, or nullptr to hide the box and show the pages.
 */
void ui_status(const char *msg);

/** @brief Slide to the other page. */
void ui_next_page();
