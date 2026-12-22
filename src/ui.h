/**
 * @file ui.h
 * @brief The LumaStrip screens (LVGL 8, 640x172 landscape).
 *
 * Five pages in a loop; swipe left for the next, right for the previous, and
 * the last page leads back to the first (both ways):
 *  - **Now**: weather picture, temperature, feels-like, high/low, rain today,
 *    sunrise/sunset, humidity, pressure trend, top gust and a wind compass.
 *  - **Forecast**: the Weather Station's top message, the next 12 hours
 *    (temperature line over rain bars) and the next 4 days.
 *  - **Pressure**: a barometer dial and the last 24 h / next 48 h of pressure.
 *  - **Car**: which car is on the charger, what it is doing, Charge now.
 *  - **Heating**: indoor temperature, thermostat, and a boost with chosen
 *    temperature and time (or cancel).
 *
 * Buttons don't make network calls themselves (they run in the LVGL task):
 * they queue a UiAction that main.cpp picks up with ui_take_action().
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
  bool hasPressure;              ///< false when the station sent no pressure.
  float pNow;                    ///< Pressure now, hPa.
  float pChange3h;               ///< Change over the last 3 hours, hPa.
  float pPast[24];               ///< Hourly readings, oldest first, newest last.
  int nPast;                     ///< How many of pPast[] are filled.
  float pNext[48];               ///< Hourly forecast after now.
  int nNext;                     ///< How many of pNext[] are filled.
};

/** @brief The car charger, from LumaBoard's GET /api/car. */
struct CarData {
  bool known;        ///< A reply has arrived.
  bool configured;   ///< Car charging is set up in LumaBoard.
  char error[96];    ///< Problem reaching the charger app, or "".
  char status[20];   ///< unplugged, plugged_in, charging, paused, finished, pending_approval.
  char words[48];    ///< Status in words, e.g. "Charging at 7.2 kW".
  char car[40];      ///< Ohme profile name, e.g. "Skoda Elroq (2024-2026)".
  char mode[20];     ///< smart_charge, max_charge, ...
  bool maxCharge;    ///< Charging at full speed now.
  bool canStart;     ///< "Charge now" would do something.
  bool canSwitch;    ///< Switching between smart and full speed is possible.
  bool charging;     ///< Power is flowing.
  float kw;          ///< Charging power.
};

/** @brief The heating, from LumaBoard's GET /api/heating (Home Assistant). */
struct HeatData {
  bool known;        ///< A reply has arrived.
  bool configured;   ///< Heating is set up in LumaBoard.
  char error[96];    ///< Problem reaching Home Assistant, or "".
  char mode[8];      ///< heat or off.
  bool heating;      ///< The boiler is firing now.
  bool eco;          ///< Thermostat in eco mode (boost refused).
  bool boost;        ///< A boost is running.
  char ends[6];      ///< When the boost ends, local "HH:MM".
  bool canBoost;     ///< A boost can be started.
  bool canCancel;    ///< A running boost can be cancelled.
  bool canChoose;    ///< Temperature and time can be chosen.
  float current;     ///< Indoor temperature.
  float target;      ///< Thermostat set point.
  float previous;    ///< Set point to go back to after the boost (NAN if none).
  float minT, maxT;  ///< Allowed boost temperatures.
};

/// @name Isobar map limits (see GET /api/strip/map and /api/strip/anim)
/// @{
#define MAP_PX_W 392            ///< Map width in pixels.
#define MAP_PX_H 172            ///< Map height in pixels.
#define MAP_MAX_SPANS 1200      ///< Land runs (y, x0, x1).
#define MAP_MAX_COAST 80        ///< Coast lines.
#define MAP_MAX_COAST_PTS 4000  ///< Points in all coast lines.
#define MAP_MAX_RAIN 3000       ///< Radar runs (y, x0, x1, strength).
#define MAP_MAX_ISOBARS 40      ///< Isobars in one frame.
#define MAP_MAX_ISO_PTS 1500    ///< Points in one frame's isobars.
#define MAP_MAX_FRONTS 12       ///< Fronts in one frame.
#define MAP_MAX_FRONT_PTS 400   ///< Points in one frame's fronts.
#define ANIM_MAX_FRAMES 97      ///< Now to +48 h every half hour.
/// @}

/** @brief Kind of an estimated front. */
enum FrontKind : uint8_t { FRONT_COLD, FRONT_WARM, FRONT_STATIONARY };

/** @brief What moves on the map: isobars, highs/lows and estimated fronts for one time. */
struct MapOverlay {
  char label[24];                           ///< "Now" or e.g. "Wed 03:30".
  int16_t minutes;                          ///< Minutes ahead of now (0 for now).
  int nIso;                                 ///< Isobars.
  int16_t isoStart[MAP_MAX_ISOBARS + 1];    ///< Index of each isobar's first point in @c isoPts.
  int16_t level[MAP_MAX_ISOBARS];           ///< hPa of each isobar.
  int16_t isoPts[MAP_MAX_ISO_PTS][2];       ///< x, y.
  int nCentres;                             ///< High/low centres.
  struct {
    char kind;                              ///< 'H' or 'L'.
    int16_t x, y, hpa;
  } centres[6];
  int nFronts;                              ///< Fronts.
  FrontKind fKind[MAP_MAX_FRONTS];          ///< Cold, warm or stationary.
  int8_t fSide[MAP_MAX_FRONTS];             ///< Which side of the line the symbols go (+1/-1).
  int16_t fStart[MAP_MAX_FRONTS + 1];       ///< Index of each front's first point in @c fPts.
  int16_t fPts[MAP_MAX_FRONT_PTS][2];       ///< x, y.
};

/** @brief The map's fixed layers plus the overlay for now (from GET /api/strip/map). */
struct MapData {
  bool ok;                                  ///< A map has arrived.
  char error[96];                           ///< Problem getting the forecast ("" if none).
  int16_t homeX, homeY;                     ///< Home marker (-1 if none).
  int nSpans;                               ///< Land runs in @c spans.
  int16_t spans[MAP_MAX_SPANS][3];          ///< y, x0, x1.
  int nCoast;                               ///< Coast lines.
  int16_t coastStart[MAP_MAX_COAST + 1];    ///< Index of each line's first point in @c coastPts.
  int16_t coastPts[MAP_MAX_COAST_PTS][2];   ///< x, y.
  int nRain;                                ///< Radar runs in @c rain.
  int16_t rain[MAP_MAX_RAIN][4];            ///< y, x0, x1, strength 1 (drizzle) .. 5 (very heavy).
  char radar[24];                           ///< e.g. "Radar 17:30" ("" if none).
  MapOverlay now;                           ///< Isobars, highs/lows and fronts now.
};

/** @brief The forecast to play on the map (from GET /api/strip/anim). */
struct MapAnim {
  int n;                                    ///< Frames (frame 0 is now).
  MapOverlay f[ANIM_MAX_FRAMES];
};

/** @brief The Lights page (from GET /api/lights). */
struct LightsData {
  bool known;           ///< A reply has arrived.
  bool configured;      ///< Lights are set up in LumaBoard.
  char error[96];       ///< Problem ("" if none).
  int n;                ///< Lights in the list (at most 6).
  char id[6][48];       ///< Home Assistant entity, sent back to switch it.
  char name[6][28];     ///< What to call it.
  bool on[6];           ///< On now.
  bool ok[6];           ///< Home Assistant could read it.
};

/** @brief What a button asked for. */
enum UiActionKind { ACT_NONE, ACT_CAR_FULL, ACT_CAR_SMART, ACT_BOOST, ACT_BOOST_CANCEL, ACT_LIGHT };

/** @brief A queued button press for main.cpp to carry out. */
struct UiAction {
  UiActionKind kind;  ///< What to do.
  float temp;         ///< ACT_BOOST: chosen temperature (NAN = Home Assistant's own boost script).
                      ///< ACT_LIGHT: 1 to turn on, 0 to turn off.
  int minutes;        ///< ACT_BOOST: chosen length. ACT_LIGHT: which light.
};

/** @brief Show the map's fixed layers and now (main.cpp keeps @p m valid). */
void ui_map(const MapData *m);

/** @brief true while the map is playing its first loop on screen (the page timer waits for it). */
bool ui_map_playing();

/** @brief Give the map the forecast to play (main.cpp keeps @p a valid; NULL stops it). */
void ui_map_anim(const MapAnim *a);

/** @brief Show the lights. */
void ui_lights(const LightsData &l);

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

/** @brief Slide to the next page (wraps round). */
void ui_next_page();

/** @brief Show the car charger's state on the Car page. */
void ui_car(const CarData &c);

/** @brief Show the heating's state on the Heating page. */
void ui_heat(const HeatData &h);

/**
 * @brief Take the button press waiting to be carried out, if any.
 * @param[out] a Filled in when there is one.
 * @return true if there was one (it is then cleared).
 */
bool ui_take_action(UiAction &a);

/** @brief Show a short message over the page for 4 seconds (button results). */
void ui_toast(const char *msg);

/** @brief Show "Working..." on a page's button while an action runs. */
void ui_busy(UiActionKind kind);
