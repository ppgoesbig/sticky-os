// Fork (v1.16): the battery while the board is awake.
//
// Measured against v1.15, what an awake board spent its power on: the CPU
// at 240 MHz all the time, mostly waiting; WiFi in its lightest power save;
// and the panel's high voltage left on after every quick (partial) refresh,
// until the next full one. None of that is needed when nobody is using it:
//
// - CPU: 240 MHz while in use (a touch or a button in the last 20 s, a note
//   or a question on its way to the AI, an update installing, Files over
//   WiFi open), 80 MHz
//   otherwise. WiFi, the panel's SPI and the sensors run off an 80 MHz bus
//   either way, so nothing slows down but the CPU's own work; the first
//   touch brings it back up before the tap is handled.
// - WiFi: the deeper power save (it listens for every third beacon instead
//   of every one) after a minute idle; the light one while in use and
//   while anything downloads (a TLS session open: weather, calendar,
//   subway feeds), so downloads run at full speed.
// - Panel: its high voltage off 10 s after the last refresh (the next quick
//   refresh turns it back on, in a few tens of ms).
//
// Serial "power" prints what it's doing.

static const uint32_t POWER_BUSY_MS = 20000;      // a touch or a button keeps the CPU fast this long
static const uint32_t POWER_WIFI_IDLE_MS = 60000; // and WiFi out of its deeper sleep this long
static const uint32_t PANEL_OFF_MS = 10000;       // the panel's high voltage, after its last refresh

static uint32_t lastShowAt;  // show(): the last refresh
static bool panelPowered;    // a partial refresh left the high voltage on
static int cpuMhz = 240;
static int wifiPs = -1;      // the power save asked for last: WIFI_PS_MIN_MODEM or WIFI_PS_MAX_MODEM

static bool powerInUse() {
  return millis() - lastActivity < POWER_BUSY_MS || netFastHeld() > 0 || aiOnNetwork() || updState() == UPD_INSTALLING || setupMode || filesServer;
}

// show() calls this after each refresh.
static void powerShown(bool full) {
  lastShowAt = millis();
  panelPowered = !full;  // a full refresh turns it off by itself
}

// The loop, each pass (cheap: it only acts on a change).
static void powerTick() {
  int want = powerInUse() ? 240 : 80;
  cpuMhz = getCpuFrequencyMhz();  // v1.17.1: the network task may have raised it (NetFast)
  if (want != cpuMhz && netCpuMhz(want)) {
    cpuMhz = want;
    Serial.printf("power: CPU %d MHz\n", want);
  }
  if (panelPowered && panel && millis() - lastShowAt > PANEL_OFF_MS) {
    panelPowered = false;
    esp_err_t err = seeed_epaper_panel_power_off(panel);
    Serial.printf("power: panel high voltage off: %s\n", esp_err_to_name(err));
  }
  if (netUp()) {
    // Files over WiFi waits for a phone: it keeps the light one (the deep one would slow every packet).
    int ps = millis() - lastActivity < POWER_WIFI_IDLE_MS || aiOnNetwork() || filesServer || netTlsOpen() > 0 ? WIFI_PS_MIN_MODEM : WIFI_PS_MAX_MODEM;
    if (ps != wifiPs && esp_wifi_set_ps((wifi_ps_type_t)ps) == ESP_OK) {
      wifiPs = ps;
      Serial.printf("power: WiFi %s power save\n", ps == WIFI_PS_MAX_MODEM ? "deep" : "light");
    }
  } else {
    wifiPs = -1;  // set again on the next join
  }
}
