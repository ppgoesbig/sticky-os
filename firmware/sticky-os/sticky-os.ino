// reTerminal Sticky: a small app device. A home screen with a widget and an
// icon for every app; clock, weather (with each day's hours), calendar, notes
// and to-dos, timer, photos, quote of the day, recipes, a folder of games,
// Claude Code usage, settings and about.
//
// A status bar tops every screen: time, SD card, Bluetooth, WiFi, USB power
// and battery.
//
// Nothing personal is compiled in: WiFi networks, keys, the broker, the
// time zone and the rest are settings kept on the board (config.h), set
// from the setup app (SETUP_URL in settings.h) over the USB cable
// (provserial.h) or Bluetooth (bleprov.h), or on the board itself
// (Settings -> WiFi). An app whose service isn't set up shows how to set it
// up, with a QR code of the setup app's address.
//
//   Home                 tap an icon to open it; swipe up / down to scroll;
//                        UP / DOWN move the ring, OK opens it
//   in an app            UP / DOWN previous / next app (also: swipe left / right)
//   OK                   the app's action: next photo, next page, or fetch again
//                        (also: tap the screen, or swipe up)
//   Photos               the board's photos (sent from the setup app), then the
//                        microSD card's; swipe down for the previous one
//   go home              tap the status bar, swipe up from the bottom edge,
//                        or press UP and DOWN together
//   quick settings       swipe down from the status bar
//   hold OK and speak    a voice note: it becomes tasks and notes (release to send)
//   Notes: tap the mic   the same, hands free: tap it again to stop
//   Notes: tap the keys  type a note on the on-screen keyboard (Done sends it)
//   tap a task           tick or untick it
//   Weather: tap a day   its hours: a chart (landscape), a list (portrait); sideways the next day
//   Quote                today's from ZenQuotes (or the board's list); OK or New quote: another
//   Photos, Quote        double-tap the picture / the words: full screen (no status bar, no
//                        buttons); double-tap again to come back. Kept per app
//   Recipes              say or type a dish, the AI writes it; tick ingredients, swipe the pages
//   Games                a folder: 2048, Memory, Maths Quest, Daily (maths, Sudoku, Nonogram), Quiz, Adventure,
//                        X and O (games.ino); UP / DOWN move a ring, OK presses it
//   Calendar             read only: now / next, the week, then the agenda;
//                        swipe up / down for its pages, tap an event to read it all,
//                        tap a day in the week strip to jump to it, OK: back to today
//   keyboard             shift (tap twice: caps lock), ?123, the mic dictates,
//                        Done (or OK) finishes, Cancel leaves it
//   hold UP + DOWN 2 s   deep sleep; OK wakes it
//   Settings -> WiFi     saved networks (connect now, forget), add one from a scan
//   Settings -> Connect to the setup app
//                        restarts into Bluetooth setup mode: the screen shows the
//                        board's name and a pairing code; OK (or Leave) restarts normally,
//                        and so does saving from the app, or 10 minutes without a request
//   no WiFi saved        the first start shows a welcome screen with the setup app's address
//
// Every event is also logged on the serial port at 115200. The same port
// takes the setup app's "@cfg" lines and the dev commands (devCommands()).

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Preferences.h>
#ifdef STICKY_FREESANS  // fork: the screens are in Inter (src/fonts/fonts.h) unless this is set
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#else
#include "src/fonts/fonts.h"
#endif
#include <Fonts/FreeSerifItalic9pt7b.h>
#include <Fonts/FreeSerifItalic12pt7b.h>
#include <Fonts/FreeSerifItalic18pt7b.h>
#include <Fonts/FreeSerifItalic24pt7b.h>
#include "src/fonts/FreeSerifItalic32pt7b.h"  // the Quote app's full screen
#include "src/fonts/FreeSerifItalic40pt7b.h"
#include "src/fonts/ClockDigits.h"  // fork: the Clock's and the Timer's digits
#include "fork_draw.h"  // fork (v1.16): drawings a computer can render too (firmware/test/mock)
#include "src/fonts/CodeLetters.h"  // fork: the Today app's code
#include "today_draw.h"
// The letters beyond ASCII for each of them (glyphs.h).
#ifdef STICKY_FREESANS  // fork: Inter's are in its own headers
#include "src/fonts/FreeSans9ptExt.h"
#include "src/fonts/FreeSans12ptExt.h"
#include "src/fonts/FreeSans18ptExt.h"
#include "src/fonts/FreeSansBold9ptExt.h"
#include "src/fonts/FreeSansBold12ptExt.h"
#include "src/fonts/FreeSansBold18ptExt.h"
#include "src/fonts/FreeSansBold24ptExt.h"
#endif
#include "src/fonts/FreeSerifItalic9ptExt.h"
#include "src/fonts/FreeSerifItalic12ptExt.h"
#include "src/fonts/FreeSerifItalic18ptExt.h"
#include "src/fonts/FreeSerifItalic24ptExt.h"
#include "src/fonts/FreeSerifItalic32ptExt.h"
#include "src/fonts/FreeSerifItalic40ptExt.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_sleep.h"
#include "esp_wifi.h"  // fork (v1.16): its power save (fork_power.ino)
#include "mbedtls/base64.h"

#include <LittleFS.h>
#include <sys/stat.h>

#include <algorithm>

#include "bleprov.h"
#include "bookfonts.h"
#include "booklib.h"
#include "bookpage.h"
#include "card.h"
#include "config.h"
#include "games.h"
#include "habits.h"  // fork: the Habits app (habits.ino)
#include "hass.h"    // fork: Home Assistant (homeapp.ino)
#include "today.h"   // fork: Today Timer (todayapp.ino)
#include "tutor7_core.h"
#include "tutor7_lessons.h"
#include "tutor7_ui.h"
// The games from CrossPlay (github.com/ma-r-s/crossplay, MIT): their rules, as CrossPlay wrote
// them; games_solitaire.ino, games_mines.ino, games_four.ino and games_chess.ino draw them. See src/crossplay/README.md.
#include "src/crossplay/solitaire/SolitaireCore.h"
#include "src/crossplay/minesweeper/MinesweeperCore.h"
#include "src/crossplay/minesweeper/MinesweeperFlow.h"
#include "src/crossplay/connectfour/ConnectFourCore.h"
#include "src/crossplay/connectfour/ConnectFourBrain.h"
#include "src/crossplay/connectfour/ConnectFourFlow.h"
#include "src/crossplay/chess/ChessCore.h"
#include "src/crossplay/chess/ChessEngine.h"
#include "src/crossplay/chess/ChessPieces.h"
#include "glyphs.h"
#include "i18n.h"
#include "calendar.h"
#include "influx.h"
#include "json.h"
#include "net.h"
#include "notes.h"
#include "photos.h"
#include "photostore.h"
#include "pins.h"
#include "provcore.h"
#include "provserial.h"
#include "qrcode.h"
#include "quotes.h"
#include "recipes.h"
#include "settings.h"
#include "ota.h"
#include "voicecmd.h"  // fork: spoken commands in AI Notes (fork_voicecmd.ino)
#include "voicerow.h"  // fork: stored voice notes' rows in Notes (fork_voiceq.ino)
#include "note_icons.h"  // fork: the marks of notes (a03_notes.ino)
#include "measure.h"   // fork: measurement notes' sizes, for their diagrams (a03_notes.ino)
#include "src/sticky_drivers/epaper_panel.h"
#include "src/sticky_drivers/gt911.h"
#include "kbpredict.h"   // fork: which key a tap is for (a01_keyboard.ino)
#include "tapcatch.h"    // fork: keys tapped during a refresh (fork_taps.ino)
#include "homescroll.h"
#include "src/brand/brand.h"

#ifndef STICKY_COMMIT  // upload.sh passes the git commit
#define STICKY_COMMIT unknown
#endif
#ifndef STICKY_VERSION  // and the version: the tag in CI's release builds, dev-<commit> otherwise
#define STICKY_VERSION dev-unknown
#endif
#define STICKY_STR2(x) #x
#define STICKY_STR(x) STICKY_STR2(x)

static const int NW = 800, NH = 480;       // the panel as it is wired
static int W = NW, H = NH;                 // the picture as it is drawn: these swap in portrait
static const int BAR_H = 44;               // the status bar
static const int BODY_Y = BAR_H;
#define BODY_H (H - BAR_H)
#define TALL (H > W)
static const uint16_t INK = 0, PAPER = 1;  // the panel's 1 bpp format: 1 is white

// The canvas prints UTF-8: ASCII from the font itself, the other letters
// from its extra table (glyphs.h), anything else as an ASCII stand-in.
static const struct { const GFXfont *base; const ExtFont *ext; } FONT_EXT[] = {
    {&FreeSans9pt7b, &FreeSans9ptExt},         {&FreeSans12pt7b, &FreeSans12ptExt},
    {&FreeSans18pt7b, &FreeSans18ptExt},       {&FreeSansBold9pt7b, &FreeSansBold9ptExt},
    {&FreeSansBold12pt7b, &FreeSansBold12ptExt}, {&FreeSansBold18pt7b, &FreeSansBold18ptExt},
    {&FreeSansBold24pt7b, &FreeSansBold24ptExt}, {&FreeSerifItalic9pt7b, &FreeSerifItalic9ptExt},
    {&FreeSerifItalic12pt7b, &FreeSerifItalic12ptExt}, {&FreeSerifItalic18pt7b, &FreeSerifItalic18ptExt},
    {&FreeSerifItalic24pt7b, &FreeSerifItalic24ptExt}, {&FreeSerifItalic32pt7b, &FreeSerifItalic32ptExt},
    {&FreeSerifItalic40pt7b, &FreeSerifItalic40ptExt},
};

class TextCanvas : public GFXcanvas1 {
 public:
  TextCanvas(uint16_t w, uint16_t h) : GFXcanvas1(w, h) {}
  static const ExtFont *extFor(const GFXfont *f) {
    for (auto &e : FONT_EXT)
      if (e.base == f) return e.ext;
    return bookExtFor(f);  // the Books app's reading fonts (bookfonts.h)
  }
  const GFXfont *font() const { return gfxFont; }
  size_t write(uint8_t c) override {
    if (pending == 0 && c < 0x80) return GFXcanvas1::write(c);
    if (c >= 0xC0) {  // a new character: 2, 3 or 4 bytes
      pending = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
      cp = c & (c >= 0xF0 ? 0x07 : c >= 0xE0 ? 0x0F : 0x1F);
      return 1;
    }
    if (c < 0x80 || !pending) {  // a broken sequence: drop it, keep the byte if it's ASCII
      pending = 0;
      return c < 0x80 ? GFXcanvas1::write(c) : 1;
    }
    cp = cp << 6 | (c & 0x3F);
    if (--pending == 0) drawCodePoint(cp);
    return 1;
  }

 private:
  uint32_t cp = 0;
  uint8_t pending = 0;
  void drawCodePoint(uint32_t code) {
    const ExtFont *ext = gfxFont ? extFor(gfxFont) : nullptr;
    int at = ext ? extIndex(code) : -1;
    if (at < 0) {  // not in the font: a look-alike, or nothing
      char two[2];
      const char *f = foldCodePoint(code, two);
      for (; f && *f; f++) GFXcanvas1::write(*f);
      return;
    }
    const ExtGlyph &g = ext->glyph[at];
    int xo = g.xOffset;
    if (wrap && g.width && cursor_x + textsize_x * (xo + g.width) > _width) {
      cursor_x = 0;
      cursor_y += (int16_t)textsize_y * gfxFont->yAdvance;
    }
    const uint8_t *bits = ext->bitmap + g.bitmapOffset;
    uint8_t byte = 0, bit = 0;
    startWrite();
    for (int yy = 0; yy < g.height; yy++)
      for (int xx = 0; xx < g.width; xx++) {
        if (!(bit++ & 7)) byte = *bits++;
        if (byte & 0x80) {
          if (textsize_x == 1 && textsize_y == 1) writePixel(cursor_x + xo + xx, cursor_y + g.yOffset + yy, textcolor);
          else writeFillRect(cursor_x + (xo + xx) * textsize_x, cursor_y + (g.yOffset + yy) * textsize_y, textsize_x, textsize_y, textcolor);
        }
        byte <<= 1;
      }
    endWrite();
    cursor_x += g.xAdvance * (int16_t)textsize_x;
  }
};
static TextCanvas *canvas;
static uint8_t *rotated;   // what goes to the panel: the canvas turned 180 degrees
static uint8_t *grey;      // a four-grey frame, 2 bits a pixel, for photos
static uint8_t *greyOut;   // the same, turned 180 degrees
static bool greyShown;     // the panel holds greys: the next black-and-white draw must be a full one
static int partials;       // ghosting since the last full refresh, in fifths of a partial (see show())
static bool showTick;      // fork: the next show() is a timed tick (the Timer's seconds): it costs 1, as an idle one
static seeed_epaper_panel_handle_t panel;
static const char *panelName = "none";
static bool panelSsd2677;  // newer boards: it takes its waveform temperature from the SHT40
static const seeed_epaper_area_t FULL = {0, 0, NW, NH};

static i2c_master_bus_handle_t sensorBus, touchBus;
static i2c_master_dev_handle_t sht40, gauge, motion;
static GT911 touch;
static bool touchOk;

struct Readings {
  bool climate, battery;
  float tempC, humidity;
  int millivolts, percent, milliamps;
  // More from the battery gauge, for telemetry: what's left and how fast it goes.
  int remainingMah, fullMah, averageMa, averageMw, minutesLeft, cycles, health;
  bool usb;
};
static Readings now;

// The installed apps, in their order on the home screen. Each has a name,
// an icon (appIcon) and a screen (render); Settings can hide any but itself.
// The numbers are kept (Settings' hidden apps are a bit each, and the serial
// "app <n>" uses them): a new app takes the next number, and APP_ORDER says
// where it goes on the home screen.
enum App { APP_CLOCK, APP_WEATHER, APP_CALENDAR, APP_NOTES, APP_TIMER, APP_PHOTOS, APP_CLAUDE, APP_SETTINGS, APP_ABOUT,
           APP_QUOTE, APP_RECIPES, APP_GAMES, APP_BOOKS, APP_SUBWAY, APP_HABITS, APP_HASS, APP_ASK, APP_TODAY, APP_COUNT };  // fork: Habits (habits.ino), Smart home (homeapp.ino), Ask (ask.ino), Today (todayapp.ino); v1.16: Subway in Bus's place (subwayapp.ino)
// English, for the log; the screens use appName().
static const char *const APP_NAMES[] = {"Clock", "Weather", "Calendar", "Notes", "Timer", "Photos", "Claude", "Settings", "About",
                                        "Quote", "Recipes", "Games", "Books", "Subway", "Habits", "Smart home", "Ask", "Today"};
static const StrId APP_LABELS[] = {S_APP_CLOCK, S_APP_WEATHER, S_APP_CALENDAR, S_APP_NOTES, S_APP_TIMER, S_APP_PHOTOS,
                                   S_APP_CLAUDE, S_APP_SETTINGS, S_APP_ABOUT, S_APP_QUOTE, S_APP_RECIPES, S_APP_GAMES, S_APP_BOOKS,
                                   S_APP_SUBWAY, S_APP_HABITS, S_APP_HASS, S_APP_ASK, S_APP_TODAY};
#define appName(a) T(APP_LABELS[a])  // a macro: Arduino puts its prototypes above the first function
static const int APP_ORDER[APP_COUNT] = {APP_CLOCK, APP_WEATHER, APP_CALENDAR, APP_TODAY, APP_NOTES, APP_ASK, APP_HABITS, APP_TIMER, APP_PHOTOS,
                                         APP_BOOKS, APP_SUBWAY, APP_HASS, APP_QUOTE, APP_RECIPES, APP_GAMES, APP_CLAUDE, APP_SETTINGS, APP_ABOUT};

// What fills the screen: the home screen, an app, the quick settings over
// either, or the welcome screen of a board with no WiFi saved.
enum Screen { SCREEN_HOME, SCREEN_APP, SCREEN_QUICK, SCREEN_WELCOME };

// Settings, like Android's: a main list and a page for each choice. WiFi
// has three: the saved networks, a scan to add one, and one saved network.
enum SettingsPage { SP_MAIN, SP_ROTATION, SP_TEMPERATURE, SP_SLEEP, SP_APPS, SP_WIFI, SP_WIFI_SCAN, SP_WIFI_NET, SP_UPDATE, SP_LANGUAGE, SP_CLEAN, SP_KEY_UP, SP_KEY_DOWN, SP_SLEEP_FACE, SP_AMBIENT, SP_OK_MODE, SP_BATTERY, SP_FILES,
                   SP_DISPLAY, SP_POWER, SP_BUTTONS, SP_AI, SP_OK_HOLD, SP_SCROLL, SP_TIMEZONE };  // fork: from SP_BATTERY on

// One row of a list screen (Settings, About). Long lists turn a page at a time.
// ROW_BRAND: About's first page, a page of its own (drawAboutHome()).
enum RowKind { ROW_HEADER, ROW_LINK, ROW_SWITCH, ROW_RADIO, ROW_INFO, ROW_BACK, ROW_BRAND, ROW_GRAPH };  // fork: ROW_GRAPH, the battery's (fork_battery.ino)
struct ListRow {
  int kind, id, icon;  // icon: -1 none, 0.. a settings picture, 100 + n app n's icon
  String title, summary;
  bool on;
};

// The home screen's grid, worked out for the way the board is held.
struct HomeLayout {
  int widgetH, cols, cellW, cellH, gridTop, rowsVisible;
  int tile, tileY, icon, labelY, ring;  // in a cell: the tile's side and top, its icon, the name's baseline, the gap to the ring
};
// Fork: where the home widget's parts go (homeWidget()). Baselines, but weatherY: the middle of the sky.
struct HomeWidget { int timeX, timeTop, dateX, dateY, colX, weatherY, eventY, height; };

// Settings, kept in the board's flash.
enum Turn { TURN_AUTO, TURN_LANDSCAPE, TURN_LANDSCAPE_FLIPPED, TURN_PORTRAIT, TURN_PORTRAIT_FLIPPED, TURN_COUNT };
static const char *const TURN_NAMES[] = {"Automatic", "Landscape", "Landscape, flipped", "Portrait", "Portrait, flipped"};  // the log's
static const StrId TURN_LABELS[] = {S_TURN_AUTO, S_TURN_LANDSCAPE, S_TURN_LANDSCAPE_FLIPPED, S_TURN_PORTRAIT, S_TURN_PORTRAIT_FLIPPED};
// Fork: more choices than upstream's never / 5 / 30. Stored as an index under
// "sleep2"; the old "sleep" key (0, 1 = 5 min, 2 = 30 min) is read once.
static const int SLEEP_MINUTES[] = {0, 2, 5, 10, 15, 30, 60};  // no 1: "After %d minutes" is plural in every language
static const int SLEEP_CHOICES = sizeof SLEEP_MINUTES / sizeof SLEEP_MINUTES[0];
static const int AMBIENT_MIN[] = {0, 1, 15, 30, 60};  // fork: Refresh while asleep, minutes (fork_sleep.ino); v1.16 added 1
static const int AMBIENT_CHOICES = sizeof AMBIENT_MIN / sizeof AMBIENT_MIN[0];
struct Settings {
  int turn = TURN_AUTO;
  bool sound = false;       // as the board came: buzzer off
  bool fahrenheit = false;
  int sleepChoice = 0;      // index into SLEEP_MINUTES; on battery only
  uint32_t hidden = 0;      // apps left off the home screen, one bit each
  uint32_t gamesHidden = 0; // games left out of the Games folder, one bit each (GameId)
  uint32_t fullScreen = 0;  // apps shown full screen (a double tap in Photos or Quote), one bit each
  bool fullTried = false;   // full screen has been used once: Quote's hint stops showing
  int cleanChoice = 1;      // fork: index into CLEAN_BUDGET, how often a full refresh clears ghosts
  int scrollChoice = 1;     // fork: index into homescroll::SENSITIVITY, how far home scrolls for a finger's movement
  int upApp = APP_TIMER;    // fork: the app UP held for a second opens (-1: none)
  int downApp = APP_NOTES;  // fork: the same for DOWN
  int sleepFace = 1;        // fork: the sleep screen, 0 as it was (upstream), 1 the clock
  int ambientChoice = 1;    // fork: index into AMBIENT_MIN (fork_sleep.ino), how often the clock redraws asleep: every minute
  bool batteryPct = true;   // fork: the battery's percentage in the status bar
  bool clock12 = true;      // fork: 12-hour time ("2:30 PM") everywhere a time is shown
  int okPressDo = 90;       // fork: what a press of OK does: a KeyAction, or an app (Settings > Buttons)
  int okHoldDo = 93;        // fork: what holding OK does, the same way
};
enum { OK_SLEEP_ASK, OK_UPSTREAM };  // fork: before v1.16.1, the OK button's two set ups ("okmode")
// Fork: what a button does (Settings > Buttons), besides opening an app (0..APP_COUNT-1).
enum KeyAction { KA_SLEEP = 90, KA_ACTION, KA_HOME, KA_ASK, KA_NOTE };
static const int TOUCH_HOLD_MS = 600;  // fork: how long a finger rests on a note to open its menu
static const int KEY_HOLD_MS = 900;  // fork: how long UP or DOWN alone is held to open its app
static const int KEY_NONE = 99;      // fork: the "Nothing" row on the shortcut pages (in okPressDo / okHoldDo too)
// Fork: the ghosting budget show() allows before a full refresh (upstream: 60).
static const int CLEAN_BUDGET[] = {30, 60, 120};
static const StrId CLEAN_LABELS[] = {S_CLEAN_OFTEN, S_CLEAN_NORMAL, S_CLEAN_RARELY};
static const StrId SCROLL_LABELS[] = {S_SCROLL_GENTLE, S_SCROLL_NORMAL, S_SCROLL_FAST};
static Settings settings;
static Preferences prefs;
static int rotation;        // 0..3, quarter turns of the picture
static int motionMg[3];     // the last accelerometer reading
static uint32_t lastActivity;
RTC_DATA_ATTR static int app = APP_CLOCK;   // kept across deep sleep
RTC_DATA_ATTR static int screen = SCREEN_HOME;
RTC_DATA_ATTR static int photoIndex = 0;
RTC_DATA_ATTR static int sleepSwapApp = -1;  // fork: the app the Clock sleep screen stood in for (fork_sleep.ino)
RTC_DATA_ATTR static int sleepSwapScreen;

// Declared up here: Arduino writes its function prototypes above the first function.
enum Sky { SKY_CLEAR, SKY_PARTLY, SKY_CLOUD, SKY_FOG, SKY_RAIN, SKY_SNOW, SKY_THUNDER };
struct RecipeBlock {  // one piece of a recipe's pages
  uint8_t kind;       // 0 title, 1 heading, 2 ingredient, 3 step, 4 tip
  int16_t index, h;
};

// The on-screen keyboard (a new event's title, a typed note): its text and state.
enum KbResult { KB_NONE, KB_CHANGED, KB_DONE, KB_CANCEL };
struct Keyboard {
  String text;            // what has been typed
  String label, hint;     // the line above the field, and what an empty field says
  String note;            // a line from the microphone: listening, or why it failed
  int layer = 0;          // 0 letters, 1 digits and symbols, 2 more symbols, 3 the language's accented letters
  bool alt = false;       // Russian: the Latin letters instead of the Cyrillic ones (the globe key)
  int shift = 0;          // 0 off, 1 the next letter, 2 caps lock
  uint32_t shiftAt = 0;   // the last tap on shift, for a double tap
  bool erased = false;    // fork: the last key was backspace: the next one is the nearest, with no guessing
  int maxLen = 120;
  bool listening = false;
  bool masked = false;    // a password: dots, no capitals by itself, no microphone
  bool reveal = false;    // masked, but shown for now (the Show key)
  int keysTop = 0, labelTop = -1;  // where it was last drawn, for taps; -1: no label row
  int cancelX = 0, showX = 0;      // where Cancel and Show / Hide start (they're as wide as their words)
};
struct KeyBox { int16_t x, y, w, h; uint16_t code; };  // code: a KeyCode, or the character (a code point)
struct KbLetters { const char *rows[3]; const char *accents; };  // a language's letters (keyboardKeys)
static Keyboard noteKb;

// Calendar: what fills the screen (the agenda or one event), and what a tap can land on.
enum CalMode { CM_VIEW, CM_DETAIL };
struct CalHit { int16_t x, y, w, h; CalEvent e; };

static Weather weather;
static ClaudeUsage claude;
static bool photosReady;  // the card is mounted and has JPEGs
// Photos: the board's own (photostore.h) first, then the card's.
static int photoTotal() { return photoStoreCount() + (photosReady ? photosCount() : 0); }
static CalList events;  // PSRAM: up to CAL_MAX_EVENTS, from InfluxDB and the calendar links (calendar.h)
static bool calendarOk;
static String calendarError;
// What the network task last heard from each service, under dataLock: a
// reason in plain words when the last try failed ("The broker refused the
// login."), "" when it worked. The screens show it with the data's age.
static String weatherError, claudeError;
static char telemetryStatus[96];  // About's line: a char array, so it's read without the lock (never freed under a reader)
static bool revertNotice;  // the settings went back by themselves (cfg::reverted()): say so once
static bool serialVoice;   // the serial "voice" command waits for its note
static bool recipeJob;     // the notes task is writing a recipe, not changing the list (Recipes)
// A job for the list (a note, typed or spoken, or dictation): not a recipe's, not a game's.
static bool noteJobPending() { return notesPending() && !recipeJob && notesKind() != JOB_GAME && !notesJobIsAsk(notesKind()); }
enum RecipeMode { RM_LIST, RM_OPEN, RM_TYPING };
static int recipeMode = RM_LIST;  // Recipes: the saved list, one open, or the keyboard
static long hourlyDate;           // Weather: the day whose hours are open (20261114); 0: the app's own screen
static struct { int16_t x, y, w, h; long date; } weatherDayHit[6];  // where Weather drew each day, for taps
static int weatherDayHits;
enum SubwayMode { SUB_VIEW, SUB_TYPING, SUB_RESULTS, SUB_NEARBY };  // v1.17: Near you
static int subwayMode = SUB_VIEW;  // fork (v1.16), Subway: the trains, the keyboard to find a station, or what it found
static bool habitsTyping;         // fork, Habits: the keyboard is up for a new habit's name (habits.ino)
static int habitDeleteArmed = -1; // fork, Habits: the habit whose name was tapped once
static bool askTyping;            // fork, Ask (ask.ino): the keyboard is up for a question
enum AskMode { ASK_CHAT, ASK_MODELS, ASK_CHATS };
static int batteryRange = 24;     // fork, Settings > Battery: the hours its graph shows, 24 or 168 (fork_battery.ino)
static int askMode;               // fork, Ask: the chat, or one of its lists (the model, the saved chats)
static String restartLine;        // fork, About: "power dip (brownout) at 10:23, Dec 8", the last start not from sleep (fork_crash.ino)
static String crashLine;          // fork, About: "net @ 0x4201abcd < 0x42...", the last crash (fork_crash.ino); "" with none
static void askVoice(bool byTouch);  // fork, Ask: listen (OK held, or the microphone tapped), then ask
static void action();                          // fork (v1.16.1): declared here, as Arduino makes no prototype for a function declared anywhere
static void keyDo(int what, const char *why);  // fork (v1.16.1): a button's set up done (a11_main.ino)
static void voiceCmdRun(const VoiceCmd &cmd, const String &say);  // fork: a spoken command (fork_voicecmd.ino)
static void voiceCmdLate(VoiceCmd cmd, const String &say, const String &heard);  // fork: one that waited for WiFi
static void askArrived(const String &say, const String &heard, const String &answer);
static HassBoard *hassBoard;         // fork, Smart home (homeapp.ino): the states, in PSRAM, under dataLock
static String hassError;             // fork, Smart home: why the last read failed, "" when it worked; under dataLock
static volatile int hassToggleAsk = -1;  // fork, Smart home: loop -> network task, the tile to toggle
static void quoteReset();         // the Quote app shows the day's quote again
static int calendarPage, notesPage;
static String notesSay;  // the AI's last line; empty: the hint (S_NOTES_HINT)
static uint32_t timerRingsAt;           // millis() when the running timer rings
static bool timerRunning;
static int barTimerMin = -1, barTimerX = -1;  // fork: the minutes left the status bar shows, and from where; -1: it shows none
static int timerMinutes = 5;        // the length last chosen
static String timerSay;             // "Time's up at 14:32", or empty
static int quickFrom = SCREEN_HOME;
static bool demoMode;               // screenshots: made-up events, notes, town and network (serial "demo on")  // where the quick settings go back to
static int settingsPage;             // Settings' main list, or one of its option pages
static int listPage;                 // the page of a long list (Settings, About) on screen
// Photos and Quote: a double tap turns full screen on and off (contentTap()).
static const uint32_t DTAP_MS = 350;
static const int DTAP_PX = 40;
static struct { bool on; int x, y; uint32_t at; } tapWait;  // a tap held back: it may be the first of two
static uint32_t touchDownAt;  // millis() when the finger last went down (a serial tap: when it came)

// Bluetooth setup mode (Settings -> Connect to the setup app): the board
// restarted into it, and only the setup screen runs -- no WiFi, no network
// task, so Bluetooth has the RAM it needs.
static bool setupMode;
static uint32_t setupPasskey;        // what the screen shows, from bleprov's show hook
static int setupState = PROV_ADVERTISING;
static uint32_t setupSecondsLeft;
static const char *setupEnding;      // set: the session is over, the screen says why

// Settings -> WiFi. The network task scans and joins (netScan, netJoin);
// the loop draws the pages and the keyboard for a password.
static std::vector<NetSeen> wifiSeen;     // the last scan, under dataLock
static volatile bool wifiScanAsk, wifiJoinAsk, wifiBusy, wifiJoinDone;
static bool wifiJoining;                  // a join is on: Settings shows "Connecting to..."
static bool wifiScanned;                  // a scan finished since the scan page opened
static String wifiJoinSsid, wifiJoinPass; // what to join; wifiJoinSaved: with the saved password
static bool wifiJoinSaved, wifiJoinFailed;
static String wifiStatus;                 // the last join's outcome, at the top of the WiFi page
static int wifiNetOpen = -1;              // the saved network on SP_WIFI_NET
static bool wifiForgetArmed;              // Forget tapped once: the second tap forgets
static bool wifiTyping;                   // the password keyboard is up
static bool wifiTypingSecure;
static Keyboard wifiKb;

// Settings -> Software update (ota.h). The network task checks and
// installs; the loop draws the page and, during an install, the progress.
static volatile bool updCheckAsk, updInstallAsk;
static volatile bool voiceBusy;           // a voice or typed note is on the network: no update check now
static bool updAutoTried;                 // an automatic install was tried since the last check
static bool updScreen;                    // the install's progress fills the screen
static int updDrawnTenth;                 // the progress on screen, in tens of percent
static String updNote;                    // why Install didn't start ("charge first"), on the page

// The log, for the modules (config.cpp, provcore.cpp, bleprov.cpp): one
// write per line, so it never lands inside a setup app "@cfg" line.
void logf(const char *fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  Serial.print(buf);
}

// The network runs on its own task, so a slow server never holds up the screen
// or the buttons. It hands results over under dataLock and raises fetchDone.
static SemaphoreHandle_t dataLock;
static volatile bool fetchAsk[APP_COUNT], fetchDone[APP_COUNT], reconnectAsk;
static TaskHandle_t loopTask, netTaskHandle;
static uint32_t fullRefreshes, partialRefreshes, greyRefreshes, publishFailures, voiceNotes, loopStallMs;

// Presses are counted by interrupts, so one made while the panel refreshes isn't lost.
static volatile int upPresses, downPresses, okPresses;
static volatile uint32_t upAt, downAt, okAt;   // the last edge on each button
static volatile bool upDown, downDown, okDown; // as the interrupts last saw them
static uint32_t touchReads, touchFails, touchDowns;

// One press is one count, however much the switch bounces: an edge within
// 40 ms of the last one is bounce, and a press only counts after a release.
static void IRAM_ATTR buttonEdge(int pin, volatile bool &isDown, volatile uint32_t &at, volatile int &presses) {
  uint32_t t = millis();
  bool low = digitalRead(pin) == LOW;
  if (t - at > 40 && low != isDown) {
    isDown = low;
    if (low) presses = presses + 1;
  }
  at = t;
}

// ---------------------------------------------------------------- power

static void powerLatch() {
  // After a deep sleep the pins are held; load the levels before letting go.
  for (int pin : {PIN_POWER_HOLD, PIN_POWER_LOCK}) {
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)pin, 1);
  }
  gpio_deep_sleep_hold_dis();
  for (int pin : {PIN_POWER_HOLD, PIN_POWER_LOCK, PIN_BTN_OK, PIN_EPD_EN, PIN_EPD_RST, PIN_EPD_DC,
                  PIN_EPD_CS, PIN_TOUCH_EN, PIN_TOUCH_RST, PIN_SD_EN, PIN_MIC_EN, PIN_BUZZER, PIN_BAT_CHG_EN})
    gpio_hold_dis((gpio_num_t)pin);
}

// The BQ25616 charger's enable pin is active low. Seeed's own firmware drives it low at boot; if
// nothing does, the board sees USB power (PIN_EXTERNAL_POWER high) but never charges: the gauge
// reads 0 mA. Input and output both, so the level can be read back and logged.
static void chargerEnable() {
  gpio_hold_dis((gpio_num_t)PIN_BAT_CHG_EN);
  gpio_set_direction((gpio_num_t)PIN_BAT_CHG_EN, GPIO_MODE_INPUT_OUTPUT);
  gpio_set_level((gpio_num_t)PIN_BAT_CHG_EN, 0);
}

static void holdAt(int pin, int level) {
  gpio_hold_dis((gpio_num_t)pin);
  gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
  gpio_set_level((gpio_num_t)pin, level);
  gpio_hold_en((gpio_num_t)pin);
}

static void beep(int hz, int ms) {
  if (!settings.sound) return;
  tone(PIN_BUZZER, hz, ms);
  delay(ms + 10);
  noTone(PIN_BUZZER);
}

// ---------------------------------------------------------------- screen

static uint8_t reverseBits(uint8_t b) {
  b = (b & 0xF0) >> 4 | (b & 0x0F) << 4;
  b = (b & 0xCC) >> 2 | (b & 0x33) << 2;
  return (b & 0xAA) >> 1 | (b & 0x55) << 1;
}

static void rotateCanvas() {
  const uint8_t *src = canvas->getBuffer();
  const size_t n = NW / 8 * NH;
  for (size_t i = 0; i < n; i++) rotated[n - 1 - i] = reverseBits(src[i]);
}

// The Listening / Thinking banner over the screen (drawn last, by show()).
static const char *listenHint;  // set while the microphone records: the card's small line
static int voiceCardDemo;       // serial "listen show|think|off": the card on its own, for screenshots
static void drawVoiceCard();
// Fork: the countdown on that banner while the microphone records (fork_voicerec.ino).
static const int REC_DOTS = 10, REC_DOT_MS = NOTES_MAX_SECONDS * 1000 / REC_DOTS;
static volatile int recDots = REC_DOTS;  // the dots left
static volatile bool recTick;            // this refresh only moves the countdown
// Fork: a note or a question said from another screen leaves that screen up.
static bool voiceAway;           // one is on its way now
static String voiceSaid;         // what came of the last note, in the banner...
enum VoiceSaidKind { VS_PLAIN, VS_NOTE, VS_TIMER, VS_APP };
static int voiceSaidKind;        // what the assistant did, for the banner's picture; VS_PLAIN: nothing (an answer, or why not)
static uint32_t voiceSaidUntil;  // ...until then (millis(); 0: nothing to say)
static size_t voiceRecord(bool (*keepGoing)(), int16_t **pcm);
static bool sleepingNow;  // deepSleep(): the screen stays, with a moon (fullScreenOn(), drawBar())
static bool fullScreenOn();
static void moonIcon(int x, int y, uint16_t ink, uint16_t paper);

// A full refresh flashes and leaves no ghosts; a partial one is quick.
// Ghosting budget, in fifths of a partial refresh: one the user caused
// (touch, buttons, in the last minute) costs 5, a timed one with nobody
// around (the clock's minute, the status bar) costs 1. A full refresh, which
// flashes, comes at 60: after 12 partials while in use, as before, but only
// about once an hour on a board left on USB updating its clock, instead of
// every 12 minutes.
static void powerShown(bool full);  // fork (v1.16): fork_power.ino
// Fork: keys tapped while the keyboard is redrawn are caught, and typed after (fork_taps.ino).
static uint32_t pictures;       // render()s so far
static bool typingOn;           // the picture before this one had the keyboard too
static bool catchTaps;          // the keyboard has just been drawn over itself: catch taps during this refresh
static tapcatch::Catcher tapCatch;
static bool tapCatchStart();
static void tapCatchStop();
static bool showMoving;       // fork: home is scrolling: a picture on the way, not where it stops
static uint32_t showMs = 400; // fork: how long the last quick refresh took (home's scrolling aims ahead by it)

static void show(bool full) {
  if (!panel) return;
  bool idle = (int32_t)(millis() - lastActivity) > 60000 || showTick || recTick;  // fork: a timer tick changes a few digits, the countdown a dot
  showTick = false;
  // Fork: a picture on the way costs less (the next one drives most of it again), and never
  // flashes: a full refresh that falls due waits for the one where the scroll stops. Nor does the countdown.
  int cost = idle ? 1 : showMoving ? 2 : 5;
  bool due = !showMoving && !recTick && partials + cost > CLEAN_BUDGET[settings.cleanChoice];  // partial refreshes leave ghosts that add up
  showMoving = false;
  if (greyShown || due) full = true;
  greyShown = false;
  partials = full ? 0 : partials + cost;
  (full ? fullRefreshes : partialRefreshes)++;
  drawVoiceCard();
  if (sleepingNow && fullScreenOn()) {  // no status bar: the moon in a small badge, top right
    canvas->fillRoundRect(W - 52, 8, 44, 36, 10, PAPER);
    canvas->drawRoundRect(W - 52, 8, 44, 36, 10, INK);
    moonIcon(W - 40, 17, INK, PAPER);
  }
  bool catching = catchTaps && !listenHint && tapCatchStart();  // fork: not while the microphone listens: a tap stops that
  catchTaps = false;
  uint32_t t = millis();
  rotateCanvas();
  esp_err_t err;
  if (full) {
    err = seeed_epaper_panel_refresh_area(panel, &FULL, rotated, NW / 8,
                                          SEEED_EPAPER_PIXEL_FORMAT_MONO1_MSB,
                                          SEEED_EPAPER_REFRESH_FULL);
  } else {
    err = seeed_epaper_panel_write_bitmap(panel, &FULL, rotated, NW / 8,
                                          SEEED_EPAPER_PIXEL_FORMAT_MONO1_MSB,
                                          SEEED_EPAPER_REFRESH_PARTIAL);
    if (err == ESP_OK) err = seeed_epaper_panel_commit(panel, &FULL, SEEED_EPAPER_REFRESH_PARTIAL);
  }
  if (!full && err == ESP_OK) showMs = millis() - t;
  Serial.printf("screen: %s refresh in %lu ms: %s\n", full ? "full" : "partial",
                (unsigned long)(millis() - t), esp_err_to_name(err));
  if (catching) tapCatchStop();
  powerShown(full);
}

// Shows the canvas with `photo` (H - top rows of four-grey pixels) from row
// `top` down: under the status bar (BODY_Y), or the whole screen (0, full
// screen). The panel's slower four-grey refresh.
static void showGrey(const uint8_t *photo, int top) {
  if (!panel) return;
  uint32_t t = millis();
  const uint8_t *mono = canvas->getBuffer();
  const size_t n = NW / 4 * NH;
  for (int y = 0; y < NH; y++)
    for (int x = 0; x < NW / 4; x++) {
      uint8_t bits = mono[y * (NW / 8) + x / 2] >> (x & 1 ? 0 : 4), out = 0;
      for (int i = 0; i < 4; i++) out |= (bits >> (3 - i) & 1 ? 3 : 0) << ((3 - i) * 2);
      grey[y * (NW / 4) + x] = out;
    }
  for (int ly = 0; ly < H - top; ly++)  // each photo pixel goes where the turned picture puts it
    for (int lx = 0; lx < W; lx++) {
      int level = photo[ly * (W / 4) + lx / 4] >> ((3 - (lx & 3)) * 2) & 3, sy = ly + top, nx, ny;
      switch (rotation) {
        case 1: nx = NW - 1 - sy, ny = lx; break;
        case 2: nx = NW - 1 - lx, ny = NH - 1 - sy; break;
        case 3: nx = sy, ny = NH - 1 - lx; break;
        default: nx = lx, ny = sy;
      }
      uint8_t &b = grey[ny * (NW / 4) + nx / 4];
      int shift = (3 - (nx & 3)) * 2;
      b = (b & ~(3 << shift)) | (level << shift);
    }
  for (size_t i = 0; i < n; i++) {  // turn it 180 degrees: reverse bytes, and pixels within each
    uint8_t b = grey[i];
    greyOut[n - 1 - i] = (b & 0x03) << 6 | (b & 0x0C) << 2 | (b & 0x30) >> 2 | (b & 0xC0) >> 6;
  }
  esp_err_t err = seeed_epaper_panel_write_bitmap_gray4(panel, &FULL, greyOut, NW / 4);
  if (err == ESP_OK) err = seeed_epaper_panel_commit(panel, &FULL, SEEED_EPAPER_REFRESH_GRAY4);
  greyShown = true;
  greyRefreshes++;
  Serial.printf("screen: four-grey refresh in %lu ms: %s\n", (unsigned long)(millis() - t),
                esp_err_to_name(err));
}

static bool screenBegin() {
  canvas = new TextCanvas(NW, NH);
  rotated = (uint8_t *)heap_caps_malloc(NW / 8 * NH, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  grey = (uint8_t *)heap_caps_malloc(NW / 4 * NH, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  greyOut = (uint8_t *)heap_caps_malloc(NW / 4 * NH, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!canvas || !canvas->getBuffer() || !rotated || !grey || !greyOut) return false;

  // The SD card shares the bus: keep it deselected.
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_SD_EN, OUTPUT);
  digitalWrite(PIN_SD_EN, HIGH);
  gpio_install_isr_service(0);  // the panel driver hooks BUSY; "already installed" is fine

  pinMode(PIN_EPD_EN, OUTPUT);
  digitalWrite(PIN_EPD_EN, HIGH);
  delay(100);

  spi_bus_config_t bus = {};
  bus.mosi_io_num = PIN_EPD_MOSI;
  bus.miso_io_num = PIN_EPD_MISO;
  bus.sclk_io_num = PIN_EPD_CLK;
  // Unused data pins must be -1: zero would hand GPIO0 (sensor SCL) to SPI.
  bus.quadwp_io_num = bus.quadhd_io_num = -1;
  bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
  bus.max_transfer_sz = NW * NH / 8;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;

  spi_device_interface_config_t dev = {};
  dev.clock_speed_hz = 2 * 1000 * 1000;  // the SSD2677 reads at 2.5 MHz at most
  dev.mode = 0;
  dev.spics_io_num = PIN_EPD_CS;
  dev.queue_size = 1;
  dev.flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_3WIRE | SPI_DEVICE_NO_DUMMY;
  spi_device_handle_t spi;
  if (spi_bus_add_device(SPI2_HOST, &dev, &spi) != ESP_OK) return false;

  seeed_epaper_panel_config_t cfg = {};
  cfg.spi_handle = spi;
  cfg.pin_dc = (gpio_num_t)PIN_EPD_DC;
  cfg.pin_rst = (gpio_num_t)PIN_EPD_RST;
  cfg.pin_busy = (gpio_num_t)PIN_EPD_BUSY;
  cfg.pin_enable = GPIO_NUM_NC;
  cfg.busy_timeout_ms = 10000;
  cfg.reset_low_ms = 10;
  cfg.reset_high_ms = 10;
  cfg.busy_level = 1;
  cfg.enable_level = 1;
  cfg.mirror_x = true;
  // Sticky boards ship with one of two panels; the driver asks which.
  if (seeed_epaper_new_panel(SEEED_EPAPER_PANEL_STICKY_AUTO, &cfg, &panel) != ESP_OK) {
    panel = nullptr;
    return false;
  }
  seeed_epaper_panel_model_t model;
  seeed_epaper_panel_get_model(panel, &model);
  panelSsd2677 = model == SEEED_EPAPER_PANEL_SSD2677;
  panelName = panelSsd2677 ? "SSD2677" : "SSD1677";
  if (model == SEEED_EPAPER_PANEL_SSD1677 && PANEL_WRITE_HZ > dev.clock_speed_hz) {
    // Known now, and never read again: open it again on a faster clock.
    // Sending a frame is about half of a refresh at 2 MHz.
    seeed_epaper_panel_del(panel);
    spi_bus_remove_device(spi);
    dev.clock_speed_hz = PANEL_WRITE_HZ;
    if (spi_bus_add_device(SPI2_HOST, &dev, &spi) != ESP_OK) return panel = nullptr, false;
    cfg.spi_handle = spi;
    if (seeed_epaper_new_panel(SEEED_EPAPER_PANEL_SSD1677, &cfg, &panel) != ESP_OK) return panel = nullptr, false;
  }
  return true;
}

// ---------------------------------------------------------------- sensors

static i2c_master_dev_handle_t i2cDevice(i2c_master_bus_handle_t bus, uint8_t address) {
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = address;
  cfg.scl_speed_hz = 100000;
  i2c_master_dev_handle_t dev = nullptr;
  i2c_master_bus_add_device(bus, &cfg, &dev);
  return dev;
}

static i2c_master_bus_handle_t i2cBus(i2c_port_num_t port, int sda, int scl) {
  i2c_master_bus_config_t cfg = {};
  cfg.i2c_port = port;
  cfg.sda_io_num = (gpio_num_t)sda;
  cfg.scl_io_num = (gpio_num_t)scl;
  cfg.clk_source = I2C_CLK_SRC_DEFAULT;
  cfg.glitch_ignore_cnt = 7;
  cfg.flags.enable_internal_pullup = 1;
  i2c_master_bus_handle_t bus = nullptr;
  i2c_new_master_bus(&cfg, &bus);
  return bus;
}

static bool gaugeWord(uint8_t reg, int16_t &value) {
  uint8_t raw[2];
  if (!gauge || i2c_master_transmit_receive(gauge, &reg, 1, raw, 2, 100) != ESP_OK) return false;
  value = (int16_t)(raw[0] | raw[1] << 8);
  return true;
}

// The gauge counts in units set by its sense resistor, which is part of the
// board: the reTerminal Sticky's 100 mOhm (R46) makes current, capacity and
// power come in tenths of a mA, mAh and mW (Seeed: the 750 mAh cell is set up
// as DesignCapacity 7500). So they are always divided by 10. DesignCapacity is
// read only to say so in the log: a gauge that lost its setup (a flat battery,
// one taken out) reads its default there, and that mustn't turn the scaling off.
// Voltage, percentages and cycles never scale.
static int gaugeDesign = -1;  // DesignCapacity 0x3C as read, -1 until it answers
static const int gaugeScale = 10;  // what current, capacity and power are divided by

static void gaugeCheckScale() {
  int16_t v;
  if (gaugeDesign >= 0 || !gaugeWord(0x3C, v)) return;
  gaugeDesign = (uint16_t)v;
  Serial.printf("battery: design capacity %d%s; current, capacity and power divided by %d\n", gaugeDesign,
                gaugeDesign == 7500 ? "" : " (not the stock 7500: the gauge may have lost its setup)", gaugeScale);
}

// A raw count in real units, rounded to the nearest.
static int gaugeScaled(int16_t raw) {
  return gaugeScale == 1 ? raw : (raw + (raw < 0 ? -gaugeScale / 2 : gaugeScale / 2)) / gaugeScale;
}

// The `gauge` serial command: the registers as read, and the scale chosen.
static void gaugeDump() {
  static const struct { uint8_t reg; const char *name; } REGS[] = {
    {0x08, "Voltage"}, {0x0C, "Current"}, {0x10, "RemainingCapacity"}, {0x12, "FullChargeCapacity"},
    {0x14, "AverageCurrent"}, {0x16, "TimeToEmpty"}, {0x24, "AveragePower"}, {0x2A, "CycleCount"},
    {0x2C, "StateOfCharge"}, {0x2E, "StateOfHealth"}, {0x3C, "DesignCapacity"}};
  gaugeCheckScale();
  for (const auto &r : REGS) {
    int16_t v;
    if (gaugeWord(r.reg, v)) Serial.printf("gauge: 0x%02X %s %d (0x%04X)\n", r.reg, r.name, v, (uint16_t)v);
    else Serial.printf("gauge: 0x%02X %s no answer\n", r.reg, r.name);
  }
  Serial.printf("gauge: design capacity %d, scale %d (current, capacity and power divided by it)\n", gaugeDesign, gaugeScale);
}

static void readSensors() {
  now = {};
  now.usb = digitalRead(PIN_EXTERNAL_POWER);

  uint8_t measure = 0xFD, raw[6];  // SHT40: high-precision single shot
  if (sht40 && i2c_master_transmit(sht40, &measure, 1, 100) == ESP_OK) {
    delay(10);
    if (i2c_master_receive(sht40, raw, 6, 100) == ESP_OK) {
      now.climate = true;
      now.tempC = -45 + 175.0f * (raw[0] << 8 | raw[1]) / 65535;
      now.humidity = constrain(-6 + 125.0f * (raw[3] << 8 | raw[4]) / 65535, 0.0f, 100.0f);
    }
  }

  int16_t mv, soc, ma;  // BQ27220: Voltage 0x08, Current 0x0C, StateOfCharge 0x2C
  gaugeCheckScale();
  if (gaugeWord(0x08, mv) && gaugeWord(0x2C, soc) && gaugeWord(0x0C, ma)) {
    now.battery = true;
    now.millivolts = mv;
    now.percent = soc;
    now.milliamps = gaugeScaled(ma);
    // BQ27220: RemainingCapacity 0x10, FullChargeCapacity 0x12, AverageCurrent 0x14, TimeToEmpty 0x16,
    // AveragePower 0x24, CycleCount 0x2A, StateOfHealth 0x2E. Only current, capacity and power scale.
    int16_t v;
    now.remainingMah = gaugeWord(0x10, v) ? gaugeScaled(v) : -1;
    now.fullMah = gaugeWord(0x12, v) ? gaugeScaled(v) : -1;
    now.averageMa = gaugeWord(0x14, v) ? gaugeScaled(v) : 0;
    now.minutesLeft = gaugeWord(0x16, v) ? (uint16_t)v : 65535;  // 65535: not discharging
    now.averageMw = gaugeWord(0x24, v) ? gaugeScaled(v) : 0;
    now.cycles = gaugeWord(0x2A, v) ? v : -1;
    now.health = gaugeWord(0x2E, v) ? v : -1;
  }
  // An SSD2677 picks its waveforms for a temperature. Give it the SHT40's
  // (as Seeed's driver does), and again whenever the room has changed by a
  // degree, so a board that started warm doesn't keep warm waveforms in a cold
  // room. Untested: our board has an SSD1677, which ignores this.
  static float panelTempC = -100;
  if (panel && panelSsd2677 && now.climate && fabsf(now.tempC - panelTempC) >= 1.0f) {
    if (seeed_epaper_panel_set_external_temperature(panel, now.tempC) == ESP_OK) {
      panelTempC = now.tempC;
      Serial.printf("screen: SSD2677 waveforms for %.1f C from the SHT40\n", now.tempC);
    }
  }
  Serial.printf("sensors: climate %s %.1f C %.0f %%, battery %s %d mV %d %% %d mA, usb power %d, charger enable %d (0 = on)\n",
                now.climate ? "ok" : "MISSING", now.tempC, now.humidity,
                now.battery ? "ok" : "MISSING", now.millivolts, now.percent, now.milliamps, now.usb,
                gpio_get_level((gpio_num_t)PIN_BAT_CHG_EN));
  // Say when charging starts or stops, and when USB power is there but no current flows.
  static int chargeState = -1;  // -1 unknown, 0 not charging, 1 charging
  if (now.battery) {
    int state = now.usb && now.milliamps > 0;
    if (state != chargeState) {
      Serial.printf("power: %s (%d mA, %d mV, %d %%, usb power %d)\n", state ? "charging" : "not charging",
                    now.milliamps, now.millivolts, now.percent, now.usb);
      chargeState = state;
    }
  }
}

// ---------------------------------------------------------------- touch

static bool touchBegin() {
  pinMode(PIN_TOUCH_EN, OUTPUT);
  digitalWrite(PIN_TOUCH_EN, HIGH);
  delay(250);
  touchBus = i2cBus(I2C_NUM_0, PIN_TOUCH_SDA, PIN_TOUCH_SCL);
  if (!touchBus || !touch.begin(PIN_TOUCH_INT, PIN_TOUCH_RST, NW, NH, touchBus)) return false;
  uint16_t w = 0, h = 0;
  touch.readResolution(w, h);  // the driver falls back to the Sticky's 480 x 800 when the chip reports none
  Serial.printf("touch: GT911 at 0x%02X, sensor %u x %u\n", touch.address(), w, h);
  return true;
}

// The sensor's axes are the portrait ones. This is the conversion Seeed's
// example uses for the landscape picture this sketch draws.
static void touchToScreen(const GTPoint &p, int &x, int &y) {
  int cx = min<int>(p.x, NW), cy = min<int>(p.y, NH);
  int nx = (NH - cy) * (NW - 1) / NH, ny = (NH - 1) - cx * (NH - 1) / NW;
  switch (rotation) {  // the reverse of how the canvas turns its drawing
    case 1: x = ny, y = NW - 1 - nx; break;
    case 2: x = NW - 1 - nx, y = NH - 1 - ny; break;
    case 3: x = NH - 1 - ny, y = nx; break;
    default: x = nx, y = ny;
  }
}

// ---------------------------------------------------------------- settings and rotation

static void settingsLoad() {
  prefs.begin("sticky", false);
  settings.turn = constrain(prefs.getInt("turn", TURN_AUTO), 0, TURN_COUNT - 1);
  settings.sound = prefs.getBool("sound", false);
  settings.fahrenheit = prefs.getBool("fahrenheit", false);
  if (prefs.isKey("sleep2")) settings.sleepChoice = constrain(prefs.getInt("sleep2", 0), 0, SLEEP_CHOICES - 1);
  else {
    static const int FROM_UPSTREAM[] = {0, 2, 5};  // upstream's never / 5 / 30, as indexes here
    settings.sleepChoice = FROM_UPSTREAM[constrain(prefs.getInt("sleep", 0), 0, 2)];
  }
  settings.cleanChoice = constrain(prefs.getInt("clean", 1), 0, 2);
  settings.scrollChoice = constrain(prefs.getInt("scroll", 1), 0, homescroll::SENSITIVITIES - 1);
  settings.upApp = prefs.getInt("kup", APP_TIMER);
  settings.downApp = prefs.getInt("kdown", APP_NOTES);
  settings.sleepFace = constrain(prefs.getInt("sface", 1), 0, 1);
  settings.ambientChoice = constrain(prefs.getInt("amb2", 1), 0, AMBIENT_CHOICES - 1);  // v1.16: a new key, every minute to start
  settings.batteryPct = prefs.getBool("batpct", true);
  settings.clock12 = prefs.getBool("clk12", true);
  // Fork (v1.16.1): OK's press and hold set apart; before, one choice of two set both ("okmode").
  bool upstreamOk = prefs.getInt("okmode", OK_SLEEP_ASK) == OK_UPSTREAM;
  settings.okPressDo = prefs.getInt("okpress", upstreamOk ? KA_ACTION : KA_SLEEP);
  settings.okHoldDo = prefs.getInt("okhold", upstreamOk ? KA_NOTE : KA_ASK);
  auto known = [](int v) { return v == KEY_NONE || (v >= 0 && v < APP_COUNT) || (v >= KA_SLEEP && v <= KA_NOTE); };
  if (!known(settings.okPressDo)) settings.okPressDo = KA_SLEEP;
  if (!known(settings.okHoldDo)) settings.okHoldDo = KA_ASK;
  i18nClock12(settings.clock12);
  if (settings.upApp >= APP_COUNT && settings.upApp != KA_SLEEP && settings.upApp != KA_HOME) settings.upApp = -1;
  if (settings.downApp >= APP_COUNT && settings.downApp != KA_SLEEP && settings.downApp != KA_HOME) settings.downApp = -1;
  settings.hidden = prefs.getUInt("hidden", 0) & ~(1u << APP_SETTINGS);
  // Fork (v1.16): Subway takes Bus's place (and number). Bus started hidden
  // (it was for the UK): shown once now, for a station to be picked.
  if (!prefs.getBool("sub_shown", false)) {
    settings.hidden &= ~(1u << APP_SUBWAY);
    prefs.putUInt("hidden", settings.hidden);
    prefs.putBool("sub_shown", true);
  }
  settings.gamesHidden = prefs.getUInt("ghidden", 0);
  // Fork: Tutor (Romanian 7th-grade geometry lessons) starts hidden, once;
  // Settings > Home screen > Games brings it back.
  if (!prefs.getBool("fork_hid", false)) {
    settings.gamesHidden |= 1u << GAME_TUTOR7;
    prefs.putBool("fork_hid", true);
    prefs.putUInt("ghidden", settings.gamesHidden);
  }
  // Fork: Recipes starts hidden too, once; Settings > Home screen brings it back.
  if (!prefs.getBool("fork_hid2", false)) {
    settings.hidden |= 1u << APP_RECIPES;
    prefs.putBool("fork_hid2", true);
    prefs.putUInt("hidden", settings.hidden);
  }
  settings.fullScreen = prefs.getUInt("full", 0) & (1u << APP_PHOTOS | 1u << APP_QUOTE);
  settings.fullTried = prefs.getBool("fulltried", false);
}

static void settingsSave() {
  prefs.putInt("turn", settings.turn);
  prefs.putBool("sound", settings.sound);
  prefs.putBool("fahrenheit", settings.fahrenheit);
  prefs.putInt("sleep2", settings.sleepChoice);
  prefs.putInt("clean", settings.cleanChoice);
  prefs.putInt("scroll", settings.scrollChoice);
  prefs.putInt("kup", settings.upApp);
  prefs.putInt("kdown", settings.downApp);
  prefs.putInt("sface", settings.sleepFace);
  prefs.putInt("amb2", settings.ambientChoice);
  prefs.putBool("batpct", settings.batteryPct);
  prefs.putBool("clk12", settings.clock12);
  prefs.putInt("okpress", settings.okPressDo);
  prefs.putInt("okhold", settings.okHoldDo);
  i18nClock12(settings.clock12);
  prefs.putUInt("hidden", settings.hidden);
  prefs.putUInt("ghidden", settings.gamesHidden);
  prefs.putUInt("full", settings.fullScreen);
  prefs.putBool("fulltried", settings.fullTried);
}

static float shownTemp(float celsius) { return settings.fahrenheit ? celsius * 9 / 5 + 32 : celsius; }
static const char *tempUnit() { return settings.fahrenheit ? "F" : "C"; }

static void setRotation(int quarterTurns) {
  rotation = quarterTurns & 3;
  canvas->setRotation(rotation);
  W = canvas->width();
  H = canvas->height();
}

// LSM6DS3 accelerometer, in thousandths of g. False if it didn't answer.
static bool readMotion() {
  uint8_t reg = 0x28, raw[6];
  if (!motion || i2c_master_transmit_receive(motion, &reg, 1, raw, 6, 100) != ESP_OK) return false;
  for (int i = 0; i < 3; i++) motionMg[i] = (int16_t)(raw[i * 2] | raw[i * 2 + 1] << 8) * 61 / 1000;
  return true;
}

static void motionBegin() {
  motion = i2cDevice(sensorBus, ADDR_LSM6DS3);
  uint8_t on[] = {0x10, 0x40};  // CTRL1_XL: 104 Hz, 2 g
  if (motion && i2c_master_transmit(motion, on, 2, 100) != ESP_OK) motion = nullptr;
  delay(30);
  Serial.printf("motion: %s\n", readMotion() ? "ok" : "MISSING");
}

// Which way up the board is held, as quarter turns; -1 when it lies flat or
// is between two sides. Which axis means which side was found by trying.
static int heldRotation() {
  if (!readMotion()) return -1;
  int x = motionMg[0], y = motionMg[1];
  if (abs(x) < 550 && abs(y) < 550) return -1;
  if (abs(abs(x) - abs(y)) < 250) return -1;
  if (abs(y) > abs(x)) return y > 0 ? MOTION_Y_PLUS : (MOTION_Y_PLUS + 2) & 3;
  return x > 0 ? MOTION_X_PLUS : (MOTION_X_PLUS + 2) & 3;
}

// The rotation the settings ask for now. Automatic keeps the last one while the board lies flat.
static int wantedRotation() {
  switch (settings.turn) {
    case TURN_LANDSCAPE: return 0;
    case TURN_LANDSCAPE_FLIPPED: return 2;
    case TURN_PORTRAIT: return 1;
    case TURN_PORTRAIT_FLIPPED: return 3;
  }
  int held = heldRotation();
  return held < 0 ? rotation : held;
}

// ---------------------------------------------------------------- text and icons

// Where the ink of `s` ends, from x = 0 (as Adafruit's getTextBounds: x + w),
// UTF-8 aware: the extra letters measured from their own table.
static int textW(const GFXfont *font, const char *s) {
  const ExtFont *ext = TextCanvas::extFor(font);
  int x = 0, minX = INT16_MAX, maxX = INT16_MIN;
  auto glyph = [&](int w, int h, int xo, int adv) {
    if (w > 0 && h > 0) minX = min(minX, x + xo), maxX = max(maxX, x + xo + w - 1);
    x += adv;
  };
  char two[2];
  for (int i = 0; s[i];) {
    uint32_t cp = utf8Next(s, i);
    int at = ext && cp >= 0x80 ? extIndex(cp) : -1;
    if (at >= 0) {
      const ExtGlyph &g = ext->glyph[at];
      glyph(g.width, g.height, g.xOffset, g.xAdvance);
      continue;
    }
    const char *f = cp < 0x80 ? nullptr : foldCodePoint(cp, two);
    char one[2] = {(char)cp, 0};
    for (const char *p = cp < 0x80 ? one : f; p && *p; p++) {
      uint8_t c = *p;
      if (c < font->first || c > font->last) continue;
      const GFXglyph &g = font->glyph[c - font->first];
      glyph(g.width, g.height, g.xOffset, g.xAdvance);
    }
  }
  return maxX < minX ? 0 : maxX + 1;
}

static void text(int x, int y, const GFXfont *font, const char *s) {
  canvas->setFont(font);
  canvas->setCursor(x, y);
  canvas->print(s);
}

static void textCentre(int cx, int y, const GFXfont *font, const char *s) { text(cx - textW(font, s) / 2, y, font, s); }
static void textRight(int right, int y, const GFXfont *font, const char *s) { text(right - textW(font, s), y, font, s); }

// One of the brand's bitmaps (src/brand/brand.h, from firmware/tools/gen_brand.py), top-left at x, y.
static void brandDraw(const BrandBitmap &b, int x, int y) { canvas->drawBitmap(x, y, b.bits, b.w, b.h, INK); }

// A temperature as a whole number, never "-0" (a low of -0.3 rounds to 0).
static int wholeTemp(float t) {
  long v = lroundf(t);
  return v == 0 ? 0 : (int)v;
}

// The fonts have no degree sign: a small ring stands in. Returns where the text ended.
static int tempText(int x, int y, const GFXfont *font, float value, int decimals, const char *unit, int ring = 4) {
  char number[12];
  snprintf(number, sizeof number, "%.*f", decimals, value);
  if (number[0] == '-' && strspn(number + 1, "0.") == strlen(number + 1)) memmove(number, number + 1, strlen(number));  // "-0" -> "0"
  decimalFix(number);
  text(x, y, font, number);
  int at = canvas->getCursorX() + ring + 2;
  int top = y - font->yAdvance * (ring > 4 ? 2 : 1) * 6 / 10;  // about the top of the digits
  canvas->drawCircle(at, top + ring, ring, INK);
  if (ring > 4) canvas->drawCircle(at, top + ring, ring - 1, INK);
  canvas->setCursor(at + ring + 3, y);
  canvas->print(unit);
  return canvas->getCursorX();
}

static void batteryIcon(int x, int y) {  // 40 x 18, top-left at x, y; fork: charging, the bolt inside it
  fdraw::battery(*canvas, x, y, now.battery ? now.percent : -1, now.usb);
}

static void wifiIcon(int x, int y, int bars) {  // 30 x 20; fork: a WiFi fan, not a phone's bars
  fdraw::wifiFan(*canvas, x, y - 1, bars);
}

static void bluetoothIcon(int x, int y, bool on) {  // 14 x 22, x is the left edge
  int cx = x + 7, cy = y + 11;
  for (int i = 0; i < 2; i++) {
    canvas->drawLine(cx + i, cy - 11, cx + i, cy + 11, INK);
    canvas->drawLine(cx + i, cy - 11, cx + 6 + i, cy - 5, INK);
    canvas->drawLine(cx + 6 + i, cy - 5, cx - 6 + i, cy + 5, INK);
    canvas->drawLine(cx - 6 + i, cy - 5, cx + 6 + i, cy + 5, INK);
    canvas->drawLine(cx + 6 + i, cy + 5, cx + i, cy + 11, INK);
    if (!on) canvas->drawLine(x - 3 + i, y + 22, x + 17 + i, y, INK);
  }
}

static void cardIcon(int x, int y) {  // 16 x 20, a card with a cut corner
  canvas->drawLine(x, y, x + 10, y, INK);
  canvas->drawLine(x + 10, y, x + 15, y + 5, INK);
  canvas->drawLine(x + 15, y + 5, x + 15, y + 19, INK);
  canvas->drawLine(x + 15, y + 19, x, y + 19, INK);
  canvas->drawLine(x, y + 19, x, y, INK);
  for (int i = 0; i < 3; i++) canvas->drawFastVLine(x + 3 + i * 3, y + 3, 5, INK);
}

static void houseIcon(int x, int y) {  // 22 x 20: the way home
  canvas->fillTriangle(x, y + 9, x + 11, y, x + 22, y + 9, INK);
  canvas->fillRect(x + 3, y + 9, 16, 11, INK);
  canvas->fillRect(x + 9, y + 13, 5, 7, PAPER);
}

static void hourglassIcon(int x, int y) {  // 14 x 20
  canvas->fillRect(x, y, 14, 2, INK);
  canvas->fillRect(x, y + 18, 14, 2, INK);
  canvas->drawLine(x + 1, y + 2, x + 12, y + 17, INK);
  canvas->drawLine(x + 12, y + 2, x + 1, y + 17, INK);
  canvas->fillTriangle(x + 3, y + 17, x + 7, y + 12, x + 11, y + 17, INK);
}

static String fitted(const GFXfont *font, String s, int width);
static int timerSecondsLeft() { return timerRunning ? max(0L, ((long)(timerRingsAt - millis()) + 999) / 1000) : 0; }

// Full screen: Photos and Quote, after a double tap on the picture or the
// words, leave out the status bar and their buttons; another double tap
// brings them back. Kept per app (settings.fullScreen). Home is still a
// swipe up from the bottom edge, or UP and DOWN together.
static bool fullScreenApp(int a) { return a == APP_PHOTOS || a == APP_QUOTE; }
// Going to sleep: the screen stays as it was, with a small moon to say the
// board is asleep (see deepSleep()). A full-screen photo gets its status bar
// back for that: the four-grey picture would cover a badge.
static bool fullScreenOn() {
  if (screen == SCREEN_APP && app == APP_BOOKS && booksFullScreen() && !setupMode && !updScreen && !revertNotice) return true;  // a book's pages
  if (screen == SCREEN_APP && app == APP_GAMES && chessFullScreen() && !setupMode && !updScreen && !revertNotice) return true;  // a chess board (games_chess.ino)
  return screen == SCREEN_APP && fullScreenApp(app) && (settings.fullScreen >> app & 1) && !setupMode && !updScreen && !revertNotice &&
         !(sleepingNow && app == APP_PHOTOS);
}

// A crescent moon, about 18 px: the board is asleep and the screen is frozen.
static void moonIcon(int x, int y, uint16_t ink, uint16_t paper) {
  canvas->fillCircle(x + 9, y + 9, 9, ink);
  canvas->fillCircle(x + 14, y + 5, 8, paper);
}

// Inside an app: the house (tap the bar to go home), the time and the app's
// name. Card, Bluetooth, WiFi, USB power and battery on the right. A running
// timer shows its minutes left when there's room.
// Fork: the running timer, left of the bar's icons, on every screen but its own (home's
// corner too): "12 min", or the number alone where that's all there is room for. `edge`:
// the left edge of the icons, moved to the timer's; `from`: how far left it may reach.
static HomeWidget homeWidget();
static void barTimer(int &edge, int from) {
  barTimerMin = barTimerX = -1;
  if (!timerRunning || sleepingNow || setupMode || updScreen || (screen == SCREEN_APP && app == APP_TIMER)) return;
  char line[24];
  int left = (timerSecondsLeft() + 59) / 60;
  snprintf(line, sizeof line, T(S_MIN_SHORT), left);
  if (edge - 14 - textW(&FreeSansBold12pt7b, line) - 20 < from) snprintf(line, sizeof line, "%d", left);
  int x = edge - 14 - textW(&FreeSansBold12pt7b, line);
  if (x - 20 < from) return;
  text(x, 29, &FreeSansBold12pt7b, line);
  hourglassIcon(x - 20, 11);
  barTimerMin = left, barTimerX = edge = x - 20;
}

// Fork: no bar over home, only its icons in the top right corner (homeWidget()).
static void drawBar() {
  char line[40];
  bool bare = screen == SCREEN_HOME && !setupMode && !updScreen;
  if (!bare) {
    canvas->fillRect(0, 0, W, BAR_H, PAPER);
    canvas->drawFastHLine(0, BAR_H - 2, W, INK);
    canvas->drawFastHLine(0, BAR_H - 1, W, INK);
  }

  int right = W - 16;
  batteryIcon(right - 40, 12);
  right -= 48;
  if (settings.batteryPct) {  // fork: Settings > Battery percentage
    if (now.battery) snprintf(line, sizeof line, "%d%%", now.percent);
    else strlcpy(line, "--", sizeof line);
    textRight(right, 29, &FreeSansBold12pt7b, line);
    right -= textW(&FreeSansBold12pt7b, line) + 12;
  }
  // Fork: USB power is the bolt inside the battery (batteryIcon), not one beside it.
  // `edge`: the left edge of the leftmost icon drawn, where the title must stop. The icons sit
  // 10-12 px apart, so a game's name ("Solitaire") fits upright beside them.
  int edge = right - 30;
  wifiIcon(right - 30, 11, netBars());
  right -= 42;
  // Fork (v1.17): Bluetooth only while something is connected to it (setup mode), not crossed out the rest of the time.
  if (setupMode && setupState != PROV_ADVERTISING) {
    edge = right - 14;
    bluetoothIcon(right - 14, 10, true);
    right -= 26;
  }
  // Fork: no card icon (upstream shows one while a microSD card is in).
  if (sleepingNow) {
    edge = right - 20;
    moonIcon(right - 20, 10, INK, PAPER);
    right -= 32;
  }
  if (bare) {
    HomeWidget w = homeWidget();
    return barTimer(edge, TALL && w.timeTop >= BAR_H ? 16 : w.colX);  // clear of the time
  }
  barTimer(edge, 16 + 80 + 90);  // the clock, and some of the title

  // Fork: no house (upstream draws one in an app); a tap on the bar still goes home.
  int x = 16;
  bool inApp = screen == SCREEN_APP || (screen == SCREEN_QUICK && quickFrom == SCREEN_APP);
  // Fork: no clock in the bar over a big one (home, the Clock app): one clock on screen.
  bool bigClock = screen == SCREEN_HOME || (screen == SCREEN_APP && app == APP_CLOCK);
  if (!(inApp && app == APP_PHOTOS) && !bigClock && timeKnown()) {  // photos stay up for minutes: a clock there would be wrong
    time_t t = time(nullptr);
    tStrftime(line, sizeof line, "%H:%M", localtime(&t));
    text(x, 29, &FreeSansBold12pt7b, line);
    x = canvas->getCursorX() + 14;
  }
  if (setupMode) utf8Copy(line, T(S_BAR_SETUP_MODE), sizeof line);
  else if (updScreen) utf8Copy(line, T(S_BAR_UPDATING), sizeof line);
  else if (screen == SCREEN_QUICK) utf8Copy(line, T(TALL ? S_BAR_QUICK_SHORT : S_BAR_QUICK), sizeof line);
  else if (screen == SCREEN_WELCOME) utf8Copy(line, T(S_BAR_WELCOME), sizeof line);
  else if (screen == SCREEN_HOME) utf8Copy(line, T(S_BAR_HOME), sizeof line);
  else if (app == APP_PHOTOS && photoTotal()) {  // which album, and where in it
    bool board = photoIndex < photoStoreCount();
    int n = board ? photoStoreCount() : photoTotal() - photoStoreCount(), at = board ? photoIndex : photoIndex - photoStoreCount();
    utf8Copy(line, TF(TALL ? S_BAR_PHOTOS_SHORT : S_BAR_PHOTOS, T(board ? S_BAR_BOARD : S_BAR_CARD), at + 1, n).c_str(), sizeof line);
  }
  else if (app == APP_GAMES) utf8Copy(line, gamesBarTitle(), sizeof line);
  else utf8Copy(line, appName(app), sizeof line);
  String name = fitted(&FreeSans12pt7b, line, edge - 10 - x);  // the room up to the icons, measured
  text(x, 29, &FreeSans12pt7b, name.c_str());
}

// ---------------------------------------------------------------- clock

// Fork: how wide bigTime() draws `s`, to line the time up on the left (home).
static int bigTimeW(const GFXfont *f, const char *s) {
  int cell = 0, total = 0;
  for (char c = '0'; c <= '9'; c++) cell = max<int>(cell, f->glyph[c - f->first].xAdvance);
  for (const char *p = s; *p; p++) total += *p == ':' ? f->glyph[':' - f->first].xAdvance * 115 / 100 : cell;
  return total;
}

// Fork: the Clock's and the Timer's digits in Inter Display Bold (ClockDigits.h), in
// place of upstream's seven segments. Each digit sits in a cell as wide as the widest,
// so the time doesn't shift as it changes. `s`: digits, ':' and '-'. The digits'
// tops at `top`; returns their height. (Their offsets are from half way up the
// digits, and their line height is the digits' height: digits.py.)
static int bigTime(const GFXfont *f, const char *s, int cx, int top) {
  auto g = [f](char c) -> const GFXglyph & { return f->glyph[c - f->first]; };
  int cell = 0;
  for (char c = '0'; c <= '9'; c++) cell = max<int>(cell, g(c).xAdvance);
  int colon = g(':').xAdvance * 115 / 100, total = bigTimeW(f, s);
  int height = f->yAdvance, base = top + height - height / 2, x = cx - total / 2;
  canvas->setFont(f);
  canvas->setTextColor(INK);
  for (const char *p = s; *p; p++) {
    int w = *p == ':' ? colon : cell;
    if (*p >= f->first && *p <= f->last) {
      canvas->setCursor(x + (w - g(*p).xAdvance) / 2, base);
      canvas->write(*p);
    }
    x += w;
  }
  canvas->setFont(nullptr);
  return height;
}

// The time as the big digits show it: 12-hour (Settings) without a leading zero
// and without AM/PM, as phones do. The Clock and, fork, the home screen.
static void clockDigitsText(char *out, size_t size, const struct tm &tm) {
  int hour = tm.tm_hour;
  if (settings.clock12) hour = hour % 12 ? hour % 12 : 12;
  snprintf(out, size, settings.clock12 ? "%d:%02d" : "%02d:%02d", hour, tm.tm_min);
}

static void drawClock() {
  // Fork: real digits (bigTime), the big ones across, the smaller ones upright;
  // 12-hour time (Settings) without a leading zero and without AM/PM, as phones do.
  bool known = timeKnown();
  time_t t = time(nullptr);
  struct tm tm = *localtime(&t);
  char line[64];
  if (!known) strlcpy(line, "--:--", sizeof line);
  else clockDigitsText(line, sizeof line, tm);
  int y = BODY_Y + (TALL ? 150 : 46);
  int below = y + bigTime(TALL ? &ClockDigits120 : &ClockDigits178, line, W / 2, y);
  if (!known) {
    // No network saved: say where WiFi is set (landscape has room for one line only).
    bool noNets = !netUp() && cfg::wifiNetworks().empty();
    textCentre(W / 2, below + 64, TALL ? &FreeSansBold12pt7b : &FreeSansBold18pt7b,
               T(netUp() ? S_CLOCK_SETTING_TIME : noNets && !TALL ? S_CLOCK_NO_WIFI_SETUP : S_CLOCK_NO_WIFI));
    if (noNets && TALL) textCentre(W / 2, below + 104, &FreeSans12pt7b, T(S_SET_UP_WIFI));
  } else if (TALL) {
    tStrftime(line, sizeof line, T(S_FMT_WEEKDAY), &tm);
    textCentre(W / 2, below + 70, &FreeSansBold18pt7b, line);
    tStrftime(line, sizeof line, T(S_FMT_DATE), &tm);
    textCentre(W / 2, below + 114, &FreeSansBold18pt7b, line);
  } else {
    tStrftime(line, sizeof line, T(S_FMT_DATE_FULL), &tm);
    textCentre(W / 2, below + 70, &FreeSansBold18pt7b, line);
  }

  if (now.climate) {
    const GFXfont *font = TALL ? &FreeSans12pt7b : &FreeSans18pt7b;
    snprintf(line, sizeof line, T(S_CLOCK_INDOORS), tempUnit(), now.humidity);
    char number[12];
    snprintf(number, sizeof number, "%.1f", shownTemp(now.tempC));
    decimalFix(number);
    int width = textW(font, number) + 16 + textW(font, line);
    tempText((W - width) / 2, below + (TALL ? 190 : 130), font, shownTemp(now.tempC), 1, line);
  }
}

// ---------------------------------------------------------------- weather

static Sky skyOf(int code) {  // WMO weather codes
  if (code == 0) return SKY_CLEAR;
  if (code <= 2) return SKY_PARTLY;
  if (code == 3) return SKY_CLOUD;
  if (code == 45 || code == 48) return SKY_FOG;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return SKY_SNOW;
  if (code >= 95) return SKY_THUNDER;
  return SKY_RAIN;  // drizzle, rain, showers
}

static const char *skyText(int code) {
  switch (code) {
    case 0: return T(S_SKY_CLEAR);
    case 1: return T(S_SKY_MOSTLY_CLEAR);
    case 2: return T(S_SKY_PARTLY);
    case 3: return T(S_SKY_OVERCAST);
    case 45: case 48: return T(S_SKY_FOG);
    case 51: case 53: case 55: return T(S_SKY_DRIZZLE);
    case 56: case 57: return T(S_SKY_FREEZING_DRIZZLE);
    case 61: return T(S_SKY_LIGHT_RAIN);
    case 63: return T(S_SKY_RAIN);
    case 65: return T(S_SKY_HEAVY_RAIN);
    case 66: case 67: return T(S_SKY_FREEZING_RAIN);
    case 71: return T(S_SKY_LIGHT_SNOW);
    case 73: return T(S_SKY_SNOW);
    case 75: return T(S_SKY_HEAVY_SNOW);
    case 77: return T(S_SKY_SNOW_GRAINS);
    case 80: case 81: return T(S_SKY_SHOWERS);
    case 82: return T(S_SKY_HEAVY_SHOWERS);
    case 85: case 86: return T(S_SKY_SNOW_SHOWERS);
    case 95: return T(S_SKY_THUNDER);
    case 96: case 99: return T(S_SKY_THUNDER_HAIL);
  }
  return T(S_SKY_WEATHER);
}

static void cloudShape(int cx, int cy, int s, int inset, uint16_t colour) {
  canvas->fillCircle(cx - s * 26 / 100, cy + s * 4 / 100, s * 20 / 100 - inset, colour);
  canvas->fillCircle(cx + s * 2 / 100, cy - s * 10 / 100, s * 27 / 100 - inset, colour);
  canvas->fillCircle(cx + s * 28 / 100, cy + s * 6 / 100, s * 18 / 100 - inset, colour);
  canvas->fillRect(cx - s * 26 / 100, cy + s * 6 / 100, s * 54 / 100, s * 18 / 100 - inset, colour);
}

// The sky's line: s / 28, and at least 3 px in an icon of 40 px or more (the
// app icons' stroke), 2 in the small ones. skyIcon() sets the least for its parts.
static int skyLineMin = 2;
static int skyLine(int s) { return max(skyLineMin, s / 28); }

static void cloud(int cx, int cy, int s) {
  int line = skyLine(s);
  cloudShape(cx, cy, s, 0, INK);
  cloudShape(cx, cy, s, line, PAPER);
}

static void sun(int cx, int cy, int s) {
  int r = s * 24 / 100, line = skyLine(s);
  canvas->fillCircle(cx, cy, r, INK);
  canvas->fillCircle(cx, cy, r - line, PAPER);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    for (int k = -line / 2; k <= line / 2; k++)
      canvas->drawLine(cx + cos(a) * (r + line * 2) + k, cy + sin(a) * (r + line * 2),
                       cx + cos(a) * (s * 46 / 100) + k, cy + sin(a) * (s * 46 / 100), INK);
  }
}

static void skyIcon(int cx, int cy, int s, int code) {  // fits a square of side s around cx, cy
  skyLineMin = s >= 40 ? 3 : 2;
  int line = skyLine(s);
  switch (skyOf(code)) {
    case SKY_CLEAR: sun(cx, cy, s); break;
    case SKY_PARTLY:
      sun(cx - s * 18 / 100, cy - s * 16 / 100, s * 70 / 100);
      cloud(cx + s * 8 / 100, cy + s * 12 / 100, s * 80 / 100);
      break;
    case SKY_CLOUD: cloud(cx, cy, s); break;
    case SKY_FOG:
      cloud(cx, cy - s * 14 / 100, s * 90 / 100);
      for (int i = 0; i < 3; i++)
        canvas->fillRect(cx - s * 34 / 100 + i * s * 4 / 100, cy + s * (18 + i * 10) / 100, s * 60 / 100, line, INK);
      break;
    case SKY_RAIN:
      cloud(cx, cy - s * 14 / 100, s * 90 / 100);
      for (int i = 0; i < 3; i++)
        for (int k = 0; k < line; k++)
          canvas->drawLine(cx - s * 18 / 100 + i * s * 20 / 100 + k, cy + s * 16 / 100,
                           cx - s * 26 / 100 + i * s * 20 / 100 + k, cy + s * 40 / 100, INK);
      break;
    case SKY_SNOW:
      cloud(cx, cy - s * 14 / 100, s * 90 / 100);
      for (int i = 0; i < 3; i++) {
        canvas->fillCircle(cx - s * 22 / 100 + i * s * 22 / 100, cy + s * 22 / 100, line + 1, INK);
        canvas->fillCircle(cx - s * 11 / 100 + i * s * 22 / 100, cy + s * 38 / 100, line + 1, INK);
      }
      break;
    case SKY_THUNDER:
      cloud(cx, cy - s * 14 / 100, s * 90 / 100);
      canvas->fillTriangle(cx + s * 6 / 100, cy + s * 12 / 100, cx - s * 10 / 100, cy + s * 30 / 100, cx + s * 2 / 100, cy + s * 30 / 100, INK);
      canvas->fillTriangle(cx - s * 4 / 100, cy + s * 46 / 100, cx + s * 12 / 100, cy + s * 26 / 100, cx, cy + s * 26 / 100, INK);
      break;
  }
}

// ---------------------------------------------------------------- the setup app, on screen

// What the board calls itself: device.name, or "Sticky-" and the end of its
// id. Over Bluetooth it always starts with "Sticky", which the setup app
// looks for.
static String deviceName() {
  String n = cfg::str("device.name");
  if (n.length()) return n;
  String id = deviceId().substring(4);
  id.toUpperCase();
  return "Sticky-" + id;
}

static String bluetoothName() {
  String n = deviceName();
  return n.startsWith("Sticky") ? n : "Sticky " + n;
}

// A QR code of `text` in a white square of `px` (quiet zone included), top-left at x, y.
static int qrX, qrY, qrPx;
static void qrDraw(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q), m = max(1, qrPx / (n + 6));  // three modules of quiet zone a side
  int ox = qrX + (qrPx - n * m) / 2, oy = qrY + (qrPx - n * m) / 2;
  canvas->fillRect(qrX, qrY, qrPx, qrPx, PAPER);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (esp_qrcode_get_module(q, x, y)) canvas->fillRect(ox + x * m, oy + y * m, m, m, INK);
}

static void drawQr(int x, int y, int px, const char *text) {
  qrX = x, qrY = y, qrPx = px;
  esp_qrcode_config_t c;
  c.display_func = qrDraw;  // called with the code before esp_qrcode_generate returns
  c.max_qrcode_version = 6;
  c.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
  if (esp_qrcode_generate(&c, text) != ESP_OK) Serial.println("qr: couldn't make the code");
}

static std::vector<String> wrapped(const GFXfont *font, const String &s, int width);

// The setup app's address, as text and as a QR code, with lines above it.
// Under the status bar; in landscape the code goes on the right.
static void drawSetupCard(const char *title, const std::vector<String> &lines, int reserve = 0) {
  const GFXfont *big = &FreeSansBold18pt7b, *body = &FreeSans12pt7b;
  int textW_ = TALL ? W - 56 : W - 360, y = BODY_Y + 56;
  for (const String &t : wrapped(big, title, textW_)) {
    text(28, y, big, t.c_str());
    y += 42;
  }
  y += 6;
  for (const String &l : lines) {
    if (!l.length()) { y += 14; continue; }
    for (const String &t : wrapped(body, l, textW_)) {
      text(28, y, body, t.c_str());
      y += 30;
    }
  }
  int qr = TALL ? min(300, H - y - 70 - reserve) : min(300, H - BODY_Y - 80);
  int qx = TALL ? (W - qr) / 2 : W - qr - 30, qy = TALL ? y + 6 : BODY_Y + 24;
  drawQr(qx, qy, qr, SETUP_URL);
  textCentre(qx + qr / 2, qy + qr + 32, &FreeSansBold12pt7b, SETUP_URL_SHORT);
}

// An app whose service isn't set up: what it needs, and where to set it.
static void drawSetupHint(const char *title, const char *needs) {
  drawSetupCard(title, {needs, "", T(S_SETUP_HINT_WHERE)});
}

// "updated 14:32", or, once the data is older than twice its interval,
// "Not updated since 14:32" (with the day when it isn't today).
static String updatedText(time_t at, int everyMin, bool *staleOut = nullptr) {
  char out[64];
  time_t t = time(nullptr);
  struct tm tm = *localtime(&at);
  bool stale = timeKnown() && t - at > 2L * everyMin * 60;
  if (staleOut) *staleOut = stale;
  if (!stale) tStrftime(out, sizeof out, T(S_UPDATED), &tm);
  else if (localDate(at) == localDate(t)) tStrftime(out, sizeof out, T(S_NOT_UPDATED_SINCE), &tm);
  else tStrftime(out, sizeof out, T(S_NOT_UPDATED_SINCE_DAY), &tm);
  return out;
}

// A service's last failure, under its screen: why, and that OK tries again.
static void failureLine(int y, const String &why) {
  if (why.length()) textCentre(W / 2, y, &FreeSans12pt7b, fitted(&FreeSans12pt7b, why, W - 40).c_str());
}

static void drawWeather() {
  char line[64];
  if (!weatherConfigured()) return drawSetupHint(T(S_WEATHER_SETUP_TITLE), T(S_WEATHER_SETUP));
  if (!weather.ok) {
    textCentre(W / 2, H / 2 - 10, &FreeSansBold18pt7b, T(netUp() ? S_WEATHER_NONE : S_WEATHER_NONE_NO_WIFI));
    failureLine(H / 2 + 34, netUp() ? weatherError : String());
    // No network saved at all: OK can't help, so say where WiFi is set.
    textCentre(W / 2, H / 2 + 70, &FreeSans12pt7b, T(okHint(cfg::wifiNetworks().empty() ? S_SET_UP_WIFI : S_PRESS_OK_RETRY)));
    return;
  }
  // Now: the sky, the temperature, and the details under it. A tap on a day
  // (or on now, for today) opens its hours.
  weatherDayHits = 0;
  int iconSize = TALL ? 130 : 170, textX = TALL ? 170 : 240;
  textRight(W - 30, BODY_Y + (TALL ? 26 : 98), &FreeSans9pt7b, T(S_WEATHER_TAP_DAY));
  skyIcon(TALL ? 88 : 120, BODY_Y + 112, iconSize, weather.code);
  canvas->setTextSize(2);
  tempText(textX, BODY_Y + 120, &FreeSansBold24pt7b, round(shownTemp(weather.temp)), 0, tempUnit(), 8);
  canvas->setTextSize(1);
  text(textX, BODY_Y + 168, TALL ? &FreeSansBold12pt7b : &FreeSansBold18pt7b, skyText(weather.code));
  int y = BODY_Y + 206;
  snprintf(line, sizeof line, T(S_WEATHER_LINE), weather.humidity, weather.wind);
  text(TALL ? 30 : textX, TALL ? (y += 24) : y, &FreeSans12pt7b, line);
  char indoors[64] = "";
  if (now.climate) {
    char number[12];
    snprintf(number, sizeof number, "%.1f", shownTemp(now.tempC));
    decimalFix(number);
    snprintf(indoors, sizeof indoors, T(S_WEATHER_INDOORS), number, tempUnit(), now.humidity);
  }
  bool stale;
  String upd = updatedText(weather.at, WEATHER_EVERY_MIN, &stale);
  const char *updated = upd.c_str();
  if (TALL) {
    text(30, y += 34, &FreeSans12pt7b, indoors);
    snprintf(line, sizeof line, T(S_WEATHER_PLACE_UPDATED), weatherPlace(), updated);
    text(30, y += 34, &FreeSans12pt7b, line);
    y += 22;
  } else {
    if (textX + textW(&FreeSans12pt7b, line) + 24 + textW(&FreeSans12pt7b, indoors) < W - 30) textRight(W - 30, y, &FreeSans12pt7b, indoors);
    textRight(W - 30, BODY_Y + 40, &FreeSansBold12pt7b, weatherPlace());
    textRight(W - 30, BODY_Y + 70, stale ? &FreeSansBold12pt7b : &FreeSans12pt7b, updated);
    y += 26;
  }
  canvas->drawFastHLine(30, y, W - 60, INK);
  if (weather.days && weather.dayDate[0] <= localDate(time(nullptr)) && weatherDayHits < 6) {  // now: today's hours
    long today = localDate(time(nullptr));
    weatherDayHit[weatherDayHits++] = {0, (int16_t)BODY_Y, (int16_t)W, (int16_t)(y - BODY_Y), today};
  }

  // The days: columns when wide, rows when tall; from today, by the forecast's
  // own dates (after midnight yesterday's column is gone, not called "Today").
  time_t nowT = time(nullptr);
  long today = localDate(nowT);
  int first = 0;
  if (timeKnown())
    while (first < weather.days && weather.dayDate[first] < today) first++;
  if (first >= weather.days) {
    failureLine(y + 90, weatherError.length() ? weatherError : String(T(S_WEATHER_OUT_OF_DATE)));
    return;
  }
  for (int k = 0; first + k < weather.days; k++) {
    int i = first + k;
    char dayName[24];
    long dd = weather.dayDate[i];
    struct tm dt = {};
    dt.tm_year = dd / 10000 - 1900, dt.tm_mon = dd / 100 % 100 - 1, dt.tm_mday = dd % 100, dt.tm_hour = 12;
    time_t dayT = mktime(&dt);
    tStrftime(dayName, sizeof dayName, "%a", localtime(&dayT));
    const char *day = dd == today ? T(S_TODAY) : dayName;
    snprintf(line, sizeof line, "%d / %d", wholeTemp(shownTemp(weather.dayMax[i])), wholeTemp(shownTemp(weather.dayMin[i])));
    if (TALL) {
      int rowH = (H - y - 10) / 5, rowY = y + rowH * k;
      text(30, rowY + rowH / 2 + 8, &FreeSansBold12pt7b, day);
      skyIcon(W / 2, rowY + rowH / 2, min(rowH - 10, 76), weather.dayCode[i]);
      textRight(W - 30, rowY + rowH / 2 + 8, &FreeSans12pt7b, line);
      if (k) canvas->drawFastHLine(30, rowY, W - 60, INK);
      if (weatherDayHits < 6) weatherDayHit[weatherDayHits++] = {0, (int16_t)rowY, (int16_t)W, (int16_t)rowH, dd};
    } else {
      int column = (W - 60) / 5, cx = 30 + column * k + column / 2;
      textCentre(cx, y + 36, &FreeSansBold12pt7b, day);
      skyIcon(cx, y + 93, 84, weather.dayCode[i]);
      textCentre(cx, y + 178, &FreeSans12pt7b, line);
      if (k) canvas->drawFastVLine(30 + column * k, y + 18, 160, INK);
      if (weatherDayHits < 6) weatherDayHit[weatherDayHits++] = {(int16_t)(30 + column * k), (int16_t)(y + 4), (int16_t)column, (int16_t)(H - y - 4), dd};
    }
  }
}

// ---------------------------------------------------------------- Claude usage

static void usageRow(int y, const char *label, int percent, long resetsAt, const char *resetFormat) {
  char line[80];
  text(40, y, TALL ? &FreeSansBold12pt7b : &FreeSansBold18pt7b, label);
  if (percent >= 0) snprintf(line, sizeof line, "%d%%", percent);
  else strlcpy(line, "--", sizeof line);
  textRight(W - 40, y, &FreeSansBold24pt7b, line);
  int barY = y + 18, barW = W - 80, barH = 38;
  canvas->drawRoundRect(40, barY, barW, barH, 8, INK);
  canvas->drawRoundRect(41, barY + 1, barW - 2, barH - 2, 7, INK);
  int fill = constrain(percent, 0, 100) * (barW - 12) / 100;
  if (fill > 0) canvas->fillRoundRect(46, barY + 6, max(fill, 10), barH - 12, 4, INK);
  if (resetsAt > 0) {
    time_t t = resetsAt;
    tStrftime(line, sizeof line, resetFormat, localtime(&t));
    text(40, barY + barH + 30, &FreeSans12pt7b, line);
  }
}

static void drawClaude() {
  char line[48];
  if (!claudeConfigured())
    return drawSetupHint(T(S_CLAUDE_SETUP_TITLE), T(S_CLAUDE_SETUP));
  text(40, BODY_Y + 58, &FreeSansBold24pt7b, "Claude Code");
  if (!claude.ok) {
    textCentre(W / 2, H / 2, &FreeSansBold18pt7b, T(netUp() ? S_CLAUDE_NONE : S_CLAUDE_NONE_NO_WIFI));
    failureLine(H / 2 + 44, netUp() ? claudeError : String());
    textCentre(W / 2, H / 2 + 80, &FreeSans12pt7b, T(okHint(S_PRESS_OK_RETRY)));
    return;
  }
  bool stale;
  String upd = updatedText(claude.at, CLAUDE_EVERY_MIN, &stale);
  const GFXfont *updFont = stale ? &FreeSansBold12pt7b : &FreeSans12pt7b;
  if (TALL) text(40, BODY_Y + 92, updFont, upd.c_str());
  else textRight(W - 40, BODY_Y + 54, updFont, upd.c_str());
  // The plan's limits are weekly: everything together, and Fable on its own.
  int first = BODY_Y + (TALL ? 180 : 132), gap = TALL ? 200 : 160;
  usageRow(first, T(S_CLAUDE_WEEK_ALL), claude.weekPct, claude.weekReset, T(S_CLAUDE_RESETS));
  usageRow(first + gap, T(S_CLAUDE_WEEK_FABLE), claude.fablePct, claude.fableReset, T(S_CLAUDE_RESETS));
  if (stale && claudeError.length()) {  // why it isn't updating
    textCentre(W / 2, H - 14, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, claudeError, W - 40).c_str());
  } else if (claude.ageSeconds > 1800) {  // the publisher has stopped getting fresh numbers
    snprintf(line, sizeof line, T(S_CLAUDE_HOURS_OLD), claude.ageSeconds / 3600 + 1);
    textCentre(W / 2, H - 14, &FreeSansBold12pt7b, line);
  }
}

// ---------------------------------------------------------------- calendar

// Cuts `s` with "..." so it fits `width` pixels in `font`.
static String fitted(const GFXfont *font, String s, int width) {
  if (textW(font, s.c_str()) <= width) return s;
  while (s.length() > 1 && textW(font, (s + "...").c_str()) > width) s.remove(utf8Back(s.c_str(), s.length()));  // a whole character
  return s + "...";
}

static void render(bool full);
static void fetchFor(int which, bool force);
static std::vector<String> wrapped(const GFXfont *font, const String &s, int width);

// The rest of the sketch is in a01_keyboard.ino ... a11_main.ino (fork: split for readability).
