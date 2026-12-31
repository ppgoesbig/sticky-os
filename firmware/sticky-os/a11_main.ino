// Part of sticky-os.ino, split out by the fork to keep files readable: setup() and loop().
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- main

static uint32_t photoAt;  // millis() when the photo on screen went up

// Asks the network task to fetch for an app now. It also fetches on its own schedule.
static void fetchFor(int which, bool force) {
  bool have = which == APP_WEATHER ? weather.ok : which == APP_CLAUDE ? claude.ok : which == APP_CALENDAR ? calendarOk
            : which == APP_SUBWAY ? subwayFresh() : which == APP_HASS ? hassBoard && hassBoard->ok : which == APP_TODAY ? todayFresh() : true;
  if (force || !have) fetchAsk[which] = true;
}

// What the board reports once a minute (TELEMETRY_EVERY_S), when telemetry
// is on: memory first, because that is what a dashboard watches for leaks.
// The numbers and the identity record live on the heap, not on the
// network task's stack: the broker's TLS handshake runs on top of this.
static bool sendTelemetry() {
  static bool infoSent;
  std::vector<Metric> m;
  m.reserve(48);
  auto add = [&](const char *name, const String &v) { m.push_back({name, v}); };
  add("free_heap", String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
  add("min_free_heap", String(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
  add("largest_free_block", String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
  add("free_psram", String(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
  add("min_free_psram", String(heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM)));
  add("largest_free_psram_block", String(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
  add("loop_stack_free", String(uxTaskGetStackHighWaterMark(loopTask)));
  add("net_stack_free", String(uxTaskGetStackHighWaterMark(netTaskHandle)));
  add("notes_stack_free", String(notesStackFree()));
  add("tls_peak", String(netTlsPeak()));                  // TLS sessions open at once, at most, since the last report
  add("tls_lowest_block", String(netTlsLowestBlock()));   // the largest free internal block as a session opened, at worst
  if (now.battery) {
    add("battery", String(now.millivolts / 1000.0f, 3));
    add("battery_pct", String(now.percent));
    add("battery_ma", String(now.milliamps));          // negative: discharging
    add("battery_avg_ma", String(now.averageMa));
    add("battery_avg_mw", String(now.averageMw));
    if (now.remainingMah >= 0) add("battery_mah", String(now.remainingMah));
    if (now.fullMah >= 0) add("battery_full_mah", String(now.fullMah));
    if (now.minutesLeft != 65535) add("battery_minutes_left", String(now.minutesLeft));
    if (now.cycles >= 0) add("battery_cycles", String(now.cycles));
    if (now.health >= 0) add("battery_health_pct", String(now.health));
  }
  add("usb_power", String(now.usb ? 1 : 0));
  if (now.climate) {
    add("temperature", String(now.tempC, 1));
    add("humidity", String(now.humidity, 0));
  }
  add("cpu_temp", String(temperatureRead(), 1));
  add("rssi_dbm", String(netSignal()));
  add("awake", "1");
  add("awake_ms", String(millis()));
  add("uptime_h", String(millis() / 3600000.0f, 2));
  add("reset_reason", String((int)esp_reset_reason()));
  add("publish_failures", String(publishFailures));
  add("full_refreshes", String(fullRefreshes));
  add("partial_refreshes", String(partialRefreshes));
  add("grey_refreshes", String(greyRefreshes));
  add("voice_notes", String(voiceNotes));
  add("loop_stall_ms", String(loopStallMs));  // the longest the main loop was held up since the last report
  loopStallMs = 0;
  add("notes_items", String(notesItems().size()));
  add("app", String(screen == SCREEN_APP ? app : -1));  // -1: the home screen or quick settings

  String info;
  char *buf = infoSent ? nullptr : (char *)heap_caps_malloc(1024, MALLOC_CAP_SPIRAM);
  if (buf) {
    char booted[24] = "null";
    if (timeKnown()) {
      time_t t = time(nullptr) - millis() / 1000;
      strftime(booted, sizeof booted, "\"%Y-%m-%d %H:%M:%S\"", gmtime(&t));
    }
    String id = deviceId(), mac = netMac();
    mac.toLowerCase();
    snprintf(buf, sizeof buf,
             "{\"sensor_id\":\"%s\",\"firmware\":\"reterminal-sticky\",\"firmware_version\":\"" STICKY_STR(STICKY_VERSION) "\","
             "\"built\":\"" __DATE__ " " __TIME__ "\",\"git_commit\":\"" STICKY_STR(STICKY_COMMIT) "\",\"arduino_esp32\":\"" ESP_ARDUINO_VERSION_STR "\","
             "\"board\":\"Seeed reTerminal Sticky\",\"chip\":\"%s rev %d\",\"flash_bytes\":%u,\"psram_bytes\":%u,"
             "\"mac\":\"%s\",\"ip\":\"%s\",\"ssid\":\"%s\",\"location\":\"desk\",\"interval_s\":%d,\"heartbeat_s\":3600,"
             "\"reset_cause\":%d,\"booted_utc\":%s,\"topics\":[\"sensor/%s/+\"],"
             "\"sensors\":[{\"model\":\"SHT40\",\"bus\":\"i2c\",\"address\":68,\"metrics\":[\"temperature\",\"humidity\"]},"
             "{\"model\":\"BQ27220\",\"bus\":\"i2c\",\"address\":85,\"metrics\":[\"battery\",\"battery_pct\",\"battery_ma\"]},"
             "{\"model\":\"LSM6DS3\",\"bus\":\"i2c\",\"address\":106},{\"model\":\"PCF8563 RTC\",\"bus\":\"i2c\",\"address\":81}]}",
             id.c_str(), ESP.getChipModel(), ESP.getChipRevision(), (unsigned)ESP.getFlashChipSize(), (unsigned)ESP.getPsramSize(),
             mac.c_str(), netAddress().c_str(), jsonEscape(netName()).c_str(), TELEMETRY_EVERY_S, (int)esp_reset_reason(), booted, id.c_str());
    info = buf;
    free(buf);
  }
  String why;
  bool ok = publishTelemetry(m.data(), m.size(), info, why);
  if (ok) infoSent = true;
  else publishFailures++;
  char status[sizeof telemetryStatus];
  if (ok && timeKnown()) {
    time_t t = time(nullptr);
    tStrftime(status, sizeof status, T(S_TELEMETRY_SENT_AT), localtime(&t));
  } else if (ok) utf8Copy(status, T(S_TELEMETRY_SENT), sizeof status);
  else utf8Copy(status, TF(S_TELEMETRY_NOT_SENT, why.c_str()).c_str(), sizeof status);
  utf8Copy(telemetryStatus, status, sizeof telemetryStatus);
  Serial.printf("telemetry: %d numbers %s%s%s, %u bytes free, largest block %u, net stack %u free\n", (int)m.size(), ok ? "sent" : "NOT sent",
                ok ? "" : ": ", why.c_str(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  return ok;
}

// An install that nobody asked for: only a release build, with the setting
// on, on USB or above half the battery, no timer, nothing typed or said,
// and nothing touched for 2 minutes. Otherwise the page just shows it.
static bool updAutoReady() {
  if (updAutoTried || updIsDev() || !cfg::flag("update.auto")) return false;
  bool power = now.usb || (now.battery && now.percent > 50);
  if (!power || timerRunning || voiceBusy || wifiBusy || wifiJoining || wifiTyping || notesTyping) return false;
  if ((int32_t)(millis() - lastActivity) < 120000) return false;  // signed: a touch the loop marks meanwhile is recent, not ancient
  UpdInfo u = updInfo();
  return u.state == UPD_IDLE && u.newer;
}

// Settings -> WiFi's scan, join and reconnect, between any two fetches,
// so a slow server never keeps the WiFi page waiting for long.
static volatile bool connectNow;  // try the saved networks now, not at the backoff's next turn

static void serviceWifiAsks() {
  if (wifiScanAsk) {  // Settings -> WiFi -> Add network
    wifiScanAsk = false;
    std::vector<NetSeen> seen;
    String why;
    bool ok = netScan(seen, why);
    xSemaphoreTake(dataLock, portMAX_DELAY);
    wifiSeen = seen;
    wifiStatus = ok ? String() : why;
    xSemaphoreGive(dataLock);
    wifiScanned = true;
    wifiBusy = false;
    fetchDone[APP_SETTINGS] = true;
  }
  if (wifiJoinAsk) {  // a network chosen in Settings: join it, and save it once it works
    wifiJoinAsk = false;
    String ssid = wifiJoinSsid, pass = wifiJoinPass, why;
    std::vector<WifiCred> nets = cfg::wifiNetworks();
    int at = -1;
    for (size_t k = 0; k < nets.size(); k++)
      if (nets[k].ssid == ssid) at = k;
    if (wifiJoinSaved && at >= 0) pass = nets[at].pass;
    bool ok = netJoin(ssid, pass, why);
    String status = why;
    if (ok && !wifiJoinSaved) {
      if (at >= 0) nets[at].pass = pass;  // a new password for a saved one
      else nets.push_back({ssid, pass});  // the end of the list, as the setup app adds
      String err;
      if (nets.size() > (size_t)cfg::MAX_WIFI) status = TF(S_JOIN_NOT_SAVED_FULL, ssid.c_str());
      else if (!cfg::setWifiInPlace(nets, err)) status = TF(S_JOIN_NOT_SAVED, ssid.c_str(), err.c_str());
      else status = TF(S_JOIN_SAVED, ssid.c_str());
    } else if (ok) {
      status = TF(S_JOIN_OK, ssid.c_str());
    }
    xSemaphoreTake(dataLock, portMAX_DELAY);
    wifiStatus = status;
    wifiJoinFailed = !ok;
    xSemaphoreGive(dataLock);
    wifiBusy = false;
    wifiJoinDone = true;
    connectNow = true;  // a failed join left the board off WiFi: back to the saved ones at once
    fetchDone[APP_SETTINGS] = fetchDone[APP_ABOUT] = true;
  }
  if (reconnectAsk) {
    netReconnect();
    reconnectAsk = false;
    connectNow = true;
    fetchDone[APP_SETTINGS] = true;
  }
  serviceHourly();  // Weather -> a day's hours
  serviceQuote();   // Quote of the Day
}

// A failing service is tried again later and later: 1, 2, 4 ... 30 minutes.
static uint32_t backoffMs(uint8_t fails) { return min<uint32_t>(1u << min<uint8_t>(fails ? fails - 1 : 0, 5), 30) * 60000UL; }

static void netTask(void *) {
  uint32_t telemetryAt = 0, telemetryGap = 0;
  uint8_t telemetryFails = 0;
  uint32_t updNextAt = 120000;  // millis(): the first check, about 2 minutes after the start
  static const int FETCHED[] = {APP_WEATHER, APP_CLAUDE, APP_CALENDAR};
  static const uint32_t EVERY_MIN[] = {WEATHER_EVERY_MIN, CLAUDE_EVERY_MIN, CALENDAR_EVERY_MIN};
  uint32_t nextAt[3] = {};
  uint8_t fails[3] = {};
  bool located = false, timeWasKnown = false, trialChecked = false;
  uint32_t locateAt = 0, connectAt = 0, connectGap = 0;
  uint8_t locateFails = 0;
  for (;;) {
    serviceWifiAsks();
    // Off WiFi: the saved networks, then again in 30 s, 1, 2, 4 and every 5 minutes.
    if (netUp()) connectGap = 0;
    else if (!wifiJoinAsk && !wifiScanAsk && (connectNow || !connectGap || (int32_t)(millis() - connectAt) >= 0)) {
      connectNow = false;
      bool inRange = false;
      if (netConnect(&inRange)) {
        connectGap = 0;
        fetchDone[APP_SETTINGS] = fetchDone[APP_ABOUT] = true;
      } else if (!cfg::wifiNetworks().empty()) {
        connectGap = connectGap ? min<uint32_t>(connectGap * 2, 300000) : 30000;
        connectAt = millis() + connectGap;
        Serial.printf("wifi: trying again in %u s\n", (unsigned)(connectGap / 1000));
        // New settings on trial: this boot counts against them only with a known network in range.
        if (cfg::onTrial() && !trialChecked) {
          trialChecked = true;
          if (inRange || netSeesAny(cfg::trialSsids())) cfg::trialBootFailed();
          else Serial.println("config: no known network in range, so this boot doesn't count against the new settings");
        }
      } else {
        connectGap = 300000, connectAt = millis() + connectGap;  // nothing saved: the setup app or Settings will say when
      }
    }
    if (timeKnown() && !timeWasKnown) timeWasKnown = fetchDone[APP_CLOCK] = true;
    if (netUp()) {
      if (!located && (!locateAt || (int32_t)(millis() - locateAt) >= 0)) {
        located = weatherLocate() || (!cfg::flag("weather.locate") && !cfg::str("weather.place").length());
        locateFails = located ? 0 : min<uint8_t>(locateFails + 1, 6);
        locateAt = millis() + backoffMs(locateFails);
        if (!locateAt) locateAt = 1;
        if (located) fetchAsk[APP_WEATHER] = true;
      }
      for (int i = 0; i < 3; i++) {
        serviceWifiAsks();
        if (!netUp()) break;
        int which = FETCHED[i];
        bool configured = which == APP_WEATHER ? weatherKnowsWhere() : which == APP_CLAUDE ? claudeConfigured() : calendarConfigured();
        if (!configured) continue;  // the app says how to set it up
        if (!fetchAsk[which] && nextAt[i] && (int32_t)(millis() - nextAt[i]) < 0) continue;
        // An AI job is on the network: one TLS session at a time. Scheduled
        // fetches skip; one asked for (OK in its app) goes ahead, except
        // Claude's: its broker connection (TLS) waits for the job.
        if (aiOnNetwork() && (!fetchAsk[which] || which == APP_CLAUDE)) continue;
        bool asked = fetchAsk[which];
        fetchAsk[which] = false;
        bool ok = false;
        String error;
        NetFast fast;  // fork (v1.17.1): full speed for this fetch, its handshake and a calendar's expansion (net.h)
        if (which == APP_WEATHER) {
          Weather fresh;
          ok = fetchWeather(fresh, error);
          xSemaphoreTake(dataLock, portMAX_DELAY);
          if (ok) weather = fresh;
          weatherError = error;
          xSemaphoreGive(dataLock);
        } else if (which == APP_CLAUDE) {
          ClaudeUsage fresh;
          ok = fetchClaude(fresh, error);
          xSemaphoreTake(dataLock, portMAX_DELAY);
          if (ok) claude = fresh;
          claudeError = error;
          xSemaphoreGive(dataLock);
        } else {
          CalList fresh;  // every source's latest, merged; a source that failed keeps its last events
          bool any = false;
          ok = calendarFetch(asked, fresh, error, any);
          int count = fresh.size();
          xSemaphoreTake(dataLock, portMAX_DELAY);
          if (any && !demoMode) events.swap(fresh), calendarOk = true;  // demo: keep the made-up events
          calendarError = error;
          xSemaphoreGive(dataLock);
          Serial.printf("calendar: %d events%s%s\n", count, error.length() ? ", error: " : "", error.c_str());
        }
        fails[i] = ok ? 0 : min<uint8_t>(fails[i] + 1, 6);
        nextAt[i] = millis() + (ok ? EVERY_MIN[i] * 60000UL : backoffMs(fails[i]));
        if (!ok) Serial.printf("net: %s failed %u times in a row, next try in %u min\n", APP_NAMES[which], fails[i], (unsigned)(backoffMs(fails[i]) / 60000));
        if (!nextAt[i]) nextAt[i] = 1;
        fetchDone[which] = true;
      }
      serviceWifiAsks();
      if (netUp()) zoneNetTick();  // fork: the time zone, after a trip (fork_timezone.ino)
      serviceWifiAsks();
      if (netUp()) subwayNetTick();  // fork (v1.16): only while Subway is on screen, or asked (subwayapp.ino)
      serviceWifiAsks();
      if (netUp()) hassNetTick();  // fork: Smart home, the same way (homeapp.ino)
      serviceWifiAsks();
      if (netUp()) todayNetTick();  // fork: Today, the same way (todayapp.ino)
    }
    serviceWifiAsks();
    if (netUp() && telemetryConfigured() && !voiceBusy && (!telemetryAt || millis() - telemetryAt > telemetryGap)) {
      telemetryAt = millis();
      bool ok = sendTelemetry();
      telemetryFails = ok ? 0 : min<uint8_t>(telemetryFails + 1, 6);
      telemetryGap = ok ? TELEMETRY_EVERY_S * 1000UL : backoffMs(telemetryFails);
      fetchDone[APP_ABOUT] = true;
    }
    // Software update: a check 2 minutes after the start, then once a day
    // (an hour after one that got no answer), or when Settings asks. Never
    // while a note or a WiFi join is using the network.
    bool quiet = !voiceBusy && !wifiBusy && !wifiJoining;
    if (quiet && (updCheckAsk || (netUp() && (int32_t)(millis() - updNextAt) >= 0))) {
      updCheckAsk = false;
      bool answered = updCheck();
      updNextAt = millis() + (answered ? 24 * 3600000UL : 3600000UL);
      updAutoTried = false;
      fetchDone[APP_SETTINGS] = true;
    }
    if (quiet && updInstallAsk) {
      updInstallAsk = false;
      updInstall();  // restarts when it works
      fetchDone[APP_SETTINGS] = true;
    } else if (netUp() && updAutoReady()) {
      updAutoTried = true;  // once per check: a failure waits for the next one
      Serial.printf("update: installing by itself (idle %lu s, %s, battery %d%%)\n", (unsigned long)((millis() - lastActivity) / 1000),
                    now.usb ? "USB power" : "on battery", now.percent);
      updInstall();
      fetchDone[APP_SETTINGS] = true;
    }
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}

// A typed note: the keyboard's words go to the AI, as a voice note's do.
static void typedNoteResult(int r) {
  if (r == KB_CHANGED) return redrawSoon();
  if (r == KB_CANCEL) {
    notesTyping = false;
    noteKbParent = -1, noteKbGroup = false, noteKbEdit = -1;  // fork: a subnote or a group's name, not wanted now
    if (noteJobPending()) notesCancel();  // dictation on its way: nobody wants it now
    return render(false);
  }
  if (r != KB_DONE) return;
  if (notesBusy()) {  // dictation still on its way (or the last note): keep what's typed
    noteKb.note = T(S_KB_STILL_SPEECH);
    return render(false);
  }
  notesTyping = false;
  String typed = noteKb.text;
  typed.trim();
  if (notesKbDone(typed)) return render(false);  // fork: a subnote or a group's name: straight in
  if (!typed.length()) return render(false);
  String why;  // the AI's answer comes in the loop (notesFinish); the screen says "Thinking..." meanwhile
  if (!notesStart(JOB_TYPED, nullptr, 0, typed, why)) notesSay = why;
  notesPage = 0;
  render(false);
}

static void typedNoteTap(int x, int y) { typedNoteResult(keyboardTap(noteKb, x, y)); }

static void typeNote() {
  keyboardBegin(noteKb, "", T(S_NOTE_TYPE), T(S_NOTE_TYPE_HINT), 300);
  notesTyping = true;
  noteKbParent = -1, noteKbGroup = false, noteKbEdit = -1;
  noteOpen = -1;
  render(false);
}

// A voice note: record, show what's happening, hand the words to the AI.
// byTouch: started from the microphone button, so a second tap stops it;
// otherwise OK is being held and letting go stops it.
static void voiceNote(bool byTouch = false) {
  noteMenu = -1;  // fork
  bool stay = !byTouch && voiceCanStay(APP_NOTES);  // fork: the page you're on stays, the banner over it
  if (notesBusy() && stay) return voiceAway ? (void)0 : voiceSay(T(notesPending() ? S_NOTE_STILL_WORKING : S_NOTE_STILL_FINISHING));
  if (notesBusy()) {  // the last one is still on the network
    app = APP_NOTES;
    screen = SCREEN_APP;
    notesSay = T(notesPending() ? S_NOTE_STILL_WORKING : S_NOTE_STILL_FINISHING);
    if (byTouch) waitForLift();
    render(false);
    return;
  }
  notesListening = true;
  voiceBusy = true;  // until the words are sorted: no update check meanwhile
  listenHint = T(byTouch ? S_LISTEN_HINT : S_LISTEN_HINT_OK);
  if (stay) voiceBannerShow();  // fork
  else {
    app = APP_NOTES;
    screen = SCREEN_APP;
    noteOpen = -1;
    notesTyping = false;
    canvas->fillScreen(PAPER);
    drawBar();
    drawNotes(T(byTouch ? S_NOTE_LISTEN_TAP : S_NOTE_LISTEN_HOLD));
    show(false);
  }
  int16_t *pcm = nullptr;
  micTapPhase = 0;
  size_t samples = byTouch ? voiceRecord(keepListeningTouch, &pcm)
                           : voiceRecord([] { return digitalRead(PIN_BTN_OK) == LOW; }, &pcm);
  notesListening = false;
  listenHint = nullptr;
  if (byTouch) waitForLift();
  voiceNotes++;
  beep(2000, 40);
  if (samples < 16000 / 2) {  // under half a second: a slip of the finger
    free(pcm);
    voiceBusy = false;
    notesSay = samples ? T(S_TOO_SHORT_SENT) : micError();
    if (stay) return voiceSay(notesSay);  // fork
    render(false);
    return;
  }
  String why;  // speech to text and the AI run on their own task; the loop finishes it (notesFinish)
  if (!netUp() || vqSending()) {  // fork: kept, and sent once the board is online (fork_voiceq.ino)
    notesSay = T(!voiceQueueSave(pcm, samples) ? S_VQ_FULL : netUp() ? S_VQ_QUEUED : S_VQ_SAVED);
    free(pcm);
  } else if (!notesStart(JOB_NOTE, pcm, samples, "", why)) notesSay = why;
  voiceBusy = notesBusy();
  notesPage = 0;
  if (stay && !vqSending() && notesPending()) voiceAway = true;  // fork: Thinking, over the same page
  else if (stay) return voiceSay(notesSay);                      // fork: kept for later, or why not
  render(false);
}

// The loop, every pass: a note's network part has finished, so apply it and show it.
static void notesPoll() {
  voiceBusy = notesListening || recipeListening || notesBusy();
  voiceSayTick();  // fork
  if (!notesPending()) voiceAway = false;  // fork: cancelled
  String say, heard, raw;
  NotesJob kind;
  if (!notesFinish(say, heard, kind, &raw)) return;
  noteMenu = -1;  // fork: the list may have moved under it
  bool queued = kind == JOB_NOTE && vqSending();  // fork: said earlier, with no WiFi
  bool away = voiceAway;  // fork: said from another screen
  voiceAway = false;
  if (kind == JOB_NOTE) {  // fork: a recording is kept until its words came (or there were none in it)
    voiceNoteKeep(vqSending(), say);
    voiceQueueResult(heard.length() > 0 || notesHeardNothing());
  }
  if (notesJobIsRecipe(kind)) return recipeArrived(say, heard, raw);
  if (kind == JOB_GAME) return gamesAiArrived(say, raw);
  if (notesJobIsAsk(kind)) {  // fork
    if (away) askTyping = false, askMode = ASK_CHAT, screen = SCREEN_APP, app = APP_ASK;  // the answer needs the page
    return askArrived(say, heard, raw);
  }
  if (notesJobIsDecide(kind)) return gamesDecideArrived(say, heard, raw);  // fork: the 8 Ball
  VoiceCmd cmd;
  if ((kind == JOB_NOTE || kind == JOB_TYPED) && notesTakeCommand(cmd)) {  // fork: "5 minute timer" and the like
    if (serialVoice) Serial.printf("voice: command \"%s\"\n", heard.c_str()), serialVoice = false;
    if (queued) return voiceCmdLate(cmd, say, heard);
    voiceCmdRun(cmd, say);
    return;
  }
  bool recipeTyping = screen == SCREEN_APP && app == APP_RECIPES && recipeMode == RM_TYPING;  // the same keyboard
  bool gameTyping = screen == SCREEN_APP && app == APP_GAMES && gamesTyping();
  if (kind == JOB_DICTATE) {
    bool habitTyping = screen == SCREEN_APP && app == APP_HABITS && habitsTyping;  // fork
    bool askKb = screen == SCREEN_APP && app == APP_ASK && askTyping;  // fork
    bool subwayKb = screen == SCREEN_APP && app == APP_SUBWAY && subwayMode == SUB_TYPING;  // fork (v1.16)
    if (!notesTyping && !recipeTyping && !gameTyping && !habitTyping && !askKb && !subwayKb) return;  // the keyboard has gone: the words aren't wanted
    if (say.length()) noteKb.note = say;
    else {
      if (noteKb.text.length() && !noteKb.text.endsWith(" ")) noteKb.text += " ";
      noteKb.text += heard;
      if ((int)noteKb.text.length() > noteKb.maxLen) noteKb.text.remove(noteKb.maxLen);
      noteKb.note = "";
      keyboardAutoShift(noteKb);
    }
  } else {
    notesSay = say;
    notesPage = 0;
    bool inNotes = screen == SCREEN_APP && app == APP_NOTES;
    // Fork: in the banner, over whatever page is up: what it did, with its picture.
    if (away || (inNotes && !notesTyping)) voiceDid(notesMarked() ? VS_NOTE : VS_PLAIN, say);
    if (away && !inNotes) return render(false);
  }
  if (serialVoice) Serial.printf("voice: %s\n", say.c_str()), serialVoice = false;
  if (screen == SCREEN_APP && (app == APP_NOTES || (app == APP_RECIPES && recipeTyping) || gameTyping || app == APP_HABITS || app == APP_ASK)) render(false);
}

// Cancel: a tap on the strip, or OK, while it's thinking.
static void notesStop() {
  notesCancel();
  notesSay = T(S_CANCELLED);
  render(false);
}

static void openApp(int next);
static void render(bool full);

// The next app shown on the home screen, `step` places on (hidden apps are skipped).
static int shownApp(int from, int step) {
  int at = 0;
  while (at < APP_COUNT && APP_ORDER[at] != from) at++;
  for (int i = 0; i < abs(step); i++) {
    do at = (at + (step > 0 ? 1 : -1) + APP_COUNT) % APP_COUNT;
    while (!appShown(APP_ORDER[at]));
  }
  return APP_ORDER[at];
}

// UP / DOWN: on the home screen they move the ring; in Notes with an item
// open, the next or previous item; else the next or previous app.
static void moveBy(int move) {
  if (setupMode) return;
  if (screen == SCREEN_WELCOME) return goHome();
  if (screen == SCREEN_QUICK) return closeQuick();
  if (screen == SCREEN_HOME) return homeMove(move);
  if (app == APP_GAMES) return gamesMove(move);  // as at home: the ring (2048: the tiles)
  if (app == APP_BOOKS) return booksMove(move);  // the pages, or the ring in the library
  if (app == APP_NOTES && noteMenu >= 0) return noteMenuClose();  // fork
  if (app == APP_NOTES && noteOpen >= 0 && !notesTyping) {
    noteStep(move);
    render(false);
    return;
  }
  openApp(shownApp(app, move));
}

static void openApp(int next) {
  tapWait.on = false;
  screen = SCREEN_APP;
  noteOpen = -1;
  notesTyping = false;
  wifiTyping = false;
  settingsPage = SP_MAIN, listPage = 0;
  app = (next + APP_COUNT) % APP_COUNT;
  if (app == APP_CALENDAR) calMode = CM_VIEW, calendarPage = 0;  // it opens on today
  hourlyDate = 0;
  if (recipeMode == RM_TYPING) recipeMode = RM_LIST;  // an open recipe stays open: you may be cooking
  if (app == APP_TIMER) timerEntry[0] = 0;  // fork: its keypad opens at 0:00
  if (app == APP_QUOTE) quoteReset();  // it opens on the day's quote
  if (app == APP_GAMES) gamesOpenApp();  // it opens on its launcher (a game left half-played waits there)
  if (app == APP_BOOKS) booksOpenApp();  // the book left open, else the library
  if (app == APP_SUBWAY) subwayMode = SUB_VIEW;  // fork: it opens on the trains
  habitsTyping = false, habitDeleteArmed = -1;
  Serial.printf("app: %s\n", APP_NAMES[app]);
  fetchFor(app, false);  // nothing to show yet: ask for it; the screen redraws when it arrives
  photoAt = millis();
  render(false);
}

// A finger moved across the screen, starting at x0, y0. Down from the status
// bar: quick settings. Up from the bottom edge: home. On the home screen up
// and down scroll; in an app sideways changes app and up is the app's action.
static void swipe(int x0, int y0, int dx, int dy) {
  Serial.printf("touch: swipe from %d, %d by %d, %d\n", x0, y0, dx, dy);
  tapWait.on = false;  // a tap and then a swipe: the swipe is what was meant
  if (setupMode || screen == SCREEN_WELCOME) return;
  bool vertical = abs(dy) > abs(dx);
  if (screen == SCREEN_QUICK) {
    if (vertical && dy < 0) closeQuick();
    return;
  }
  if (vertical && dy > 0 && y0 < BAR_H + 24) return openQuick();
  if (screen == SCREEN_HOME) return homeScroll((vertical ? dy < 0 : dx < 0) ? 1 : -1);
  if (app == APP_GAMES && gamesSwipe(x0, y0, dx, dy)) return;  // 2048's moves; the games keep sideways swipes
  if (app == APP_BOOKS && booksSwipe(x0, y0, dx, dy)) return;  // pages and lists
  if (vertical && dy < 0 && y0 > H - 70) return goHome();
  if (app == APP_CALENDAR && calendarSwipe(dx, dy)) return;  // up / down: the agenda's pages
  if (app == APP_SUBWAY && subwaySwipe(dx, dy)) return;      // fork: up / down, the other station
  if (app == APP_WEATHER && hourlyDate) return hourlySwipe(dx, dy);  // a day's hours: sideways the next day
  if (app == APP_RECIPES && recipesSwipe(dx, dy)) return;
  if (app == APP_NOTES && notesTyping) return;            // typing: a sloppy tap mustn't change app
  if (app == APP_SETTINGS && (wifiTyping || wifiJoining)) return;
  if (app == APP_NOTES && noteMenu >= 0) return noteMenuClose();  // fork
  if (app == APP_NOTES && noteOpen >= 0) return noteOpenSwipe(dx, dy, vertical);  // sideways steps through them, down closes it
  if (app == APP_ASK && askSwipe(dx, dy)) return;  // fork: its lists, and the chat's earlier questions
  if ((app == APP_SETTINGS || app == APP_ABOUT) && vertical) return listScroll(dy < 0 ? 1 : -1);
  if (app == APP_NOTES && vertical) {  // the list: up and down turn the page
    notesPage = max(0, notesPage + (dy < 0 ? 1 : -1));
    render(false);
    return;
  }
  if (app == APP_PHOTOS && vertical && dy > 0) {  // down: the photo before
    photoIndex--;
    photoAt = millis();
    render(false);
    return;
  }
  if (!vertical) openApp(shownApp(app, dx > 0 ? 1 : -1));  // to the right: the next app
  else if (dy < 0) action();
}

static void dismissRevertNotice() {
  revertNotice = false;
  prefs.remove("revnote");
  render(false);
}

// Fork: OK pressed. With Settings > OK button on "Press to sleep", the board
// sleeps, as a phone's side button locks it. Where OK answers something on
// the screen (a keyboard's Done, setup mode, a notice, a job to cancel) it
// does that; with a timer running it shows the timer (asleep, it couldn't ring).
static void okPress() {
  bool inApp = screen == SCREEN_APP;
  bool typing = inApp && ((app == APP_NOTES && notesTyping) || (app == APP_SETTINGS && (wifiTyping || wifiJoining)) ||
                          (app == APP_HABITS && habitsTyping) || (app == APP_ASK && askTyping) || (app == APP_SUBWAY && subwayMode != SUB_VIEW) ||
                          (app == APP_RECIPES && recipeMode == RM_TYPING) || (app == APP_GAMES && gamesTyping()));
  bool waiting = inApp && notesPending() && (app == APP_NOTES || app == APP_ASK || app == APP_RECIPES || app == APP_GAMES);
  if (settings.okPressDo == KA_ACTION || setupMode || revertNotice || screen == SCREEN_WELCOME || typing || waiting) return action();
  keyDo(settings.okPressDo, "OK pressed");
}

// Fork (v1.16.1): what a button was set to do (Settings > Buttons): an app, or a KeyAction.
// Sleep with a timer running shows the timer instead (asleep, it couldn't ring).
static void keyDo(int what, const char *why) {
  if (what == KEY_NONE || what < 0) return;
  if (what >= 0 && what < APP_COUNT) {
    Serial.printf("buttons: %s, %s\n", why, APP_NAMES[what]);
    return openApp(what);
  }
  switch (what) {
    case KA_SLEEP:
      if (timerRunning) {
        if (!(screen == SCREEN_APP && app == APP_TIMER)) openApp(APP_TIMER);
        return;
      }
      Serial.printf("buttons: %s: sleep\n", why);
      beep(1300, 80);
      return deepSleep();
    case KA_HOME: return goHome();
    case KA_ACTION: return action();
    case KA_ASK: return askVoice(false);
    case KA_NOTE: return voiceNote();
  }
}

static void action() {  // OK, or a tap in the middle of the screen
  if (setupMode) return bleProvStop();  // OK leaves setup mode
  if (revertNotice) return dismissRevertNotice();
  if (screen == SCREEN_WELCOME) return goHome();
  if (screen == SCREEN_QUICK) return closeQuick();
  if (screen == SCREEN_HOME) {
    auto apps = homeApps();
    if (homeFocus < (int)apps.size()) openApp(apps[homeFocus]);
    return;
  }
  Serial.printf("app: action in %s\n", APP_NAMES[app]);
  if (app == APP_SETTINGS) {  // typing: Done; an option page: back; the list: its next page
    if (wifiTyping) return wifiTypeResult(KB_DONE);
    if (wifiJoining) return;
    if (settingsPage != SP_MAIN) settingsBack();
    else listScroll(1, true);
    return;
  }
  if (app == APP_ABOUT) {  // the next page, with fresh readings, and all of it on the serial port
    readSensors();
    dumpAbout();
    listScroll(1, true);
    render(false);
    return;
  }
  if (app == APP_TIMER) {
    render(true);  // nothing to fetch: a clean redraw
    return;
  }
  if (app == APP_PHOTOS) {
    if (!photosReady) photosReady = photosMount();  // a card may have gone in since
    photoIndex++;
    photoAt = millis();
    render(false);
    return;
  }
  if (app == APP_NOTES && notesTyping) return typedNoteResult(KB_DONE);  // OK: Done
  if (app == APP_NOTES && noteMenu >= 0) return noteMenuClose();  // fork
  if (app == APP_NOTES && noteJobPending()) return notesStop();  // OK: Cancel while it's thinking
  if (app == APP_NOTES && noteOpen >= 0) {  // one item open: OK goes back to the list (fork: a subnote, to its note)
    noteBack();
    render(false);
    return;
  }
  if (app == APP_NOTES) {  // next page of the list
    notesPage++;
    render(false);
    return;
  }
  if (app == APP_CALENDAR) return calendarAction();
  if (app == APP_WEATHER && hourlyDate) {  // OK: back from a day's hours
    hourlyDate = 0;
    return render(false);
  }
  if (app == APP_QUOTE) return quoteNew();
  if (app == APP_RECIPES) return recipesAction();
  if (app == APP_GAMES) return gamesOk();
  if (app == APP_BOOKS) return booksOk();
  if (app == APP_HABITS) return habitsOk();
  if (app == APP_ASK) return askOk();  // fork
  if (app == APP_SUBWAY) return subwayOk();  // fork: fetch now, or the keyboard's Done
  readSensors();
  fetchFor(app, true);
  if (app == APP_ABOUT) dumpAbout();
  render(true);
}

// A double tap on the picture or the words in Photos and Quote: two taps
// within DTAP_MS (the first lifted, the second down) and DTAP_PX of each
// other. A single tap there waits that long for a second before it acts
// (Photos: the next photo); a tap on a button acts at once.

static void toggleFullScreen() {
  tapWait.on = false;
  settings.fullScreen ^= 1u << app;
  settings.fullTried = true;
  prefs.putUInt("full", settings.fullScreen);  // on the loop task, as every flash write
  prefs.putBool("fulltried", true);
  Serial.printf("app: %s full screen %s\n", APP_NAMES[app], settings.fullScreen >> app & 1 ? "on" : "off");
  render(true);  // one redraw, a clean one
}

// The single tap held back, now that no second came.
static void tapWaitFire() {
  tapWait.on = false;
  if (screen == SCREEN_APP && app == APP_PHOTOS) action();  // the next photo; Quote's words do nothing alone
}

// A tap on Photos' or Quote's content: the first of a double tap, or the second.
static void contentTap(int x, int y) {
  if (tapWait.on && touchDownAt - tapWait.at <= DTAP_MS && abs(x - tapWait.x) <= DTAP_PX && abs(y - tapWait.y) <= DTAP_PX)
    return toggleFullScreen();
  if (tapWait.on) tapWaitFire();  // too late or too far for a pair: the first is a tap of its own
  tapWait.on = true, tapWait.x = x, tapWait.y = y, tapWait.at = millis();
}

static void tap(int x, int y) {
  if (setupMode) return setupTap(x, y);
  if (revertNotice) return dismissRevertNotice();
  if (screen == SCREEN_WELCOME) return welcomeTap(x, y);
  if (voiceBannerTap(y)) return;  // fork
  if (screen == SCREEN_QUICK) return quickTap(x, y);
  if (screen == SCREEN_HOME && y < BAR_H && barTimerX >= 0 && x >= barTimerX - 12) return openApp(APP_TIMER);  // fork
  if (screen == SCREEN_HOME) return homeTap(x, y);
  bool full = fullScreenOn();
  if (y < BAR_H + 10 && barTimerX >= 0 && x >= barTimerX - 12 && !full) return openApp(APP_TIMER);  // fork: the running timer in the bar
  if (y < BAR_H + 10 && !full) return goHome();  // the status bar, with its house: home (full screen has none)
  if (fullScreenApp(app) && !(app == APP_QUOTE && !full && onQuoteButton(x, y))) return contentTap(x, y);
  if (app == APP_BOOKS) return booksTap(x, y);
  if (app == APP_TIMER) return timerTap(x, y);
  if (app == APP_SETTINGS && wifiTyping) return wifiTypeResult(keyboardTap(wifiKb, x, y));
  if (app == APP_SETTINGS && wifiJoining) return;
  if (app == APP_SETTINGS) return settingsTap(x, y);
  if (app == APP_ABOUT) return;  // nothing to tap: swipe or OK turns the pages
  if (app == APP_CALENDAR) return calendarTap(x, y);
  if (app == APP_WEATHER && hourlyDate) return hourlyTap(x, y);
  if (app == APP_WEATHER && weatherTap(x, y)) return;  // a day: its hours
  if (app == APP_QUOTE) return quoteTap(x, y);
  if (app == APP_SUBWAY) return subwayTap(x, y);
  if (app == APP_HABITS) return habitsTap(x, y);
  if (app == APP_HASS) return hassTap(x, y);
  if (app == APP_TODAY) return todayTap(x, y);
  if (app == APP_ASK) return askTap(x, y);  // fork
  if (app == APP_RECIPES) return recipesTap(x, y);
  if (app == APP_GAMES) return gamesTap(x, y);
  if (app == APP_NOTES && notesTyping) return typedNoteTap(x, y);
  if (app == APP_NOTES && noteMenu >= 0) return noteMenuTap(x, y);  // fork: a held note's menu
  if (app == APP_NOTES && noteOpen < 0 && noteJobPending()) return notesStop();  // the Thinking card says "tap to cancel"
  if (app == APP_NOTES && noteOpen < 0 && notesSelecting) return notesSelectTap(x, y);  // fork: Select mode
  if (app == APP_NOTES && noteOpen < 0 && notesChipTap(x, y)) return;  // fork: the filter chips
  if (app == APP_NOTES && noteOpen < 0 && onSelectButton(x, y)) {  // fork: into Select mode
    notesSelecting = true, notesSelDeleteArmed = false;
    notesClearPicks();
    return render(false);
  }
  if (app == APP_NOTES && noteOpen < 0 && onMicButton(x, y)) {
    voiceNote(true);
    return;
  }
  if (app == APP_NOTES && noteOpen < 0 && onTypeButton(x, y)) return typeNote();
  if (app == APP_NOTES && noteOpen >= 0) return noteOpenTap(x, y);
  if (app == APP_NOTES && y >= NOTE_TOP && y < NOTE_TOP + NOTE_ROWS * NOTE_ROW) {
    int item = noteRowItem[(y - NOTE_TOP) / NOTE_ROW];
    if (item <= VOICE_ITEM) return voiceQueueTap();  // fork: a stored recording
    if (item < 0) return;
    if (x < 70 && notesItems()[item].task) notesToggle(item);  // the tick box
    else noteOpen = item, noteDeleteArmed = false, noteSubPage = 0;  // the words: read it all
    render(false);
    return;
  }
  action();
}

// Demo mode, for screenshots that show nothing private: made-up events
// around now, made-up notes, a made-up town and network. Nothing is saved.
static void setDemo(bool on) {
  static CalList real;
  static bool active;
  if (on == active) return;
  active = demoMode = on;
  netDemo = on;
  notesDemo(on);
  recipesDemo(on);
  gamesDemo(on);
  subwayDemo(on);
  todayDemo(on);
  if (!on) crossplayDemoEnded();
  if (recipeMode == RM_OPEN) recipeMode = RM_LIST;
  quoteReset();
  xSemaphoreTake(dataLock, portMAX_DELAY);
  if (on) {
    real = events;
    events.clear();
    time_t t = time(nullptr);
    struct tm d = *localtime(&t);
    d.tm_hour = d.tm_min = d.tm_sec = 0;
    uint32_t day = mktime(&d);
    auto add = [&](int dayOffset, int hour, int minute, int minutes, const char *title, const char *where, bool allDay = false) {
      CalEvent e;
      strlcpy(e.title, title, sizeof e.title);
      strlcpy(e.where, where, sizeof e.where);
      e.start = day + dayOffset * 86400 + hour * 3600 + minute * 60;
      e.end = allDay ? e.start + 86400 : e.start + minutes * 60;
      e.allDay = allDay;
      events.push_back(e);
    };
    uint32_t nowStart = t - 20 * 60;  // something on right now, so the card says NOW
    CalEvent now;
    strlcpy(now.title, "Deep work: release notes", sizeof now.title);
    now.start = nowStart - nowStart % 300;
    now.end = now.start + 90 * 60;
    events.push_back(now);
    add(0, 23, 0, 30, "Call home", "");
    add(1, 9, 30, 30, "Team stand-up", "Video call");
    add(1, 12, 30, 60, "Prânz cu Ștefan și Ioana", "Bistro Țărăncuța");  // letters beyond ASCII, for screenshots
    add(1, 18, 0, 60, "Yoga", "Studio 3");
    add(2, 0, 0, 0, "Grandma's birthday", "", true);
    add(2, 10, 0, 90, "Car service", "Garage on Elm St");
    add(2, 19, 30, 120, "Book club", "Library");
    add(3, 8, 0, 45, "Dentist", "Smile Clinic");
    add(3, 17, 0, 60, "Встреча с Анной", "");
    add(4, 11, 0, 60, "Café mit Zoë und Jürgen", "Marktplatz");
    add(5, 10, 0, 180, "Hike", "North trail");
    std::sort(events.begin(), events.end(), [](const CalEvent &a, const CalEvent &b) { return a.start < b.start; });
    calendarOk = true;
  } else {
    events = real;
  }
  xSemaphoreGive(dataLock);
  Serial.printf("demo: %s\n", on ? "on" : "off");
  render(true);
}

// The files in LittleFS, over the serial port, to back them up and put them
// back (a new flash layout empties it). fsget <path>: "FSGET <path> <bytes>
// <base64>", or "FSGET <path> missing". fsput <path> <base64>: writes the
// file whole and answers "FSPUT <path> <bytes>" or "FSPUT <path> failed";
// restart afterwards, so the app reads what was put back.
static void fsGet(String path) {
  path.trim();
  File f = LittleFS.open(path, "r");
  if (!f || f.isDirectory() || f.size() > 3000) {  // the base64 of more than 3 KB won't come back through fsput
    Serial.printf("FSGET %s %s\n", path.c_str(), f ? "too large" : "missing");
    return;
  }
  size_t n = f.size(), b64n = 0;
  uint8_t *raw = (uint8_t *)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
  unsigned char *b64 = (unsigned char *)heap_caps_malloc(n * 4 / 3 + 8, MALLOC_CAP_SPIRAM);
  if (raw && b64 && f.read(raw, n) == n && mbedtls_base64_encode(b64, n * 4 / 3 + 8, &b64n, raw, n) == 0)
    Serial.printf("FSGET %s %u %.*s\n", path.c_str(), (unsigned)n, (int)b64n, b64);
  else Serial.printf("FSGET %s failed\n", path.c_str());
  free(raw);
  free(b64);
  f.close();
}

static void fsPut(const String &request) {
  int space = request.indexOf(' ', 6);
  String path = request.substring(6, space < 0 ? request.length() : space), b64 = space < 0 ? String() : request.substring(space + 1);
  b64.trim();
  size_t n = 0, cap = b64.length() * 3 / 4 + 4;
  uint8_t *raw = (uint8_t *)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
  bool ok = raw && path.startsWith("/") &&
            mbedtls_base64_decode(raw, cap, &n, (const unsigned char *)b64.c_str(), b64.length()) == 0;
  if (ok) {
    File f = LittleFS.open(path, "w");
    ok = f && f.write(raw, n) == n;
    if (f) f.close();
  }
  free(raw);
  if (ok) Serial.printf("FSPUT %s %u\n", path.c_str(), (unsigned)n);
  else Serial.printf("FSPUT %s failed\n", path.c_str());
}

// Files on the microSD card, from the Mac (books to read, without taking the
// card out): sdput <path> <offset> <base64> writes the bytes at that offset
// (0 makes the file afresh; anything else must be the file's size: pieces in
// order), answering "SDPUT <path> <size>" or "SDPUT <path> failed";
// sdls [folder], sdrm <path>, sdmkdir <path>. Paths from the card's top,
// with %XX for a space or any other byte.
static String sdPath(String p) {
  p.trim();
  String d;  // %XX: a byte (board.py writes spaces and the like that way)
  for (int i = 0; i < (int)p.length(); i++) {
    if (p[i] == '%' && i + 2 < (int)p.length() && isxdigit(p[i + 1]) && isxdigit(p[i + 2])) {
      d += (char)strtol(p.substring(i + 1, i + 3).c_str(), nullptr, 16);
      i += 2;
    } else d += p[i];
  }
  p = d;
  if (!p.startsWith("/")) p = "/" + p;
  return p.indexOf("/..") >= 0 ? String() : String(CARD_ROOT) + p;
}

static void sdPut(const String &request) {
  int s1 = request.indexOf(' ', 6), s2 = s1 < 0 ? -1 : request.indexOf(' ', s1 + 1);
  String rel = s1 < 0 ? String() : request.substring(6, s1), path = sdPath(rel);
  long offset = s2 < 0 ? -1 : request.substring(s1 + 1, s2).toInt();
  String b64 = s2 < 0 ? String() : request.substring(s2 + 1);
  b64.trim();
  size_t n = 0, cap = b64.length() * 3 / 4 + 4;
  uint8_t *raw = (uint8_t *)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
  bool ok = raw && path.length() && offset >= 0 && cardMount() &&
            mbedtls_base64_decode(raw, cap, &n, (const unsigned char *)b64.c_str(), b64.length()) == 0;
  long size = 0;
  if (ok) {
    FILE *f = fopen(path.c_str(), offset == 0 ? "wb" : "ab");
    if (f && offset) {
      fseek(f, 0, SEEK_END);
      ok = ftell(f) == offset;
    }
    ok = ok && f && fwrite(raw, 1, n, f) == n;
    if (f) size = ftell(f), ok = (fclose(f) == 0) && ok;
  }
  free(raw);
  if (ok) Serial.printf("SDPUT %s %ld\n", rel.c_str(), size);
  else Serial.printf("SDPUT %s failed\n", rel.c_str());
}

static void sdCommand(const String &line) {
  if (!cardMount()) {
    Serial.println("SD no card");
    return;
  }
  if (line.startsWith("sdrm ")) {
    String p = sdPath(line.substring(5));
    Serial.printf("SDRM %s\n", p.length() && (remove(p.c_str()) == 0 || rmdir(p.c_str()) == 0) ? "ok" : "failed");  // a file, or an empty folder
  } else if (line.startsWith("sdmkdir ")) {
    String p = sdPath(line.substring(8));
    Serial.printf("SDMKDIR %s\n", p.length() && mkdir(p.c_str(), 0775) == 0 ? "ok" : "failed");
  } else {
    String p = sdPath(line.length() > 5 ? line.substring(5) : String("/"));
    DIR *d = p.length() ? opendir(p.c_str()) : nullptr;
    if (!d) {
      Serial.println("SDLS failed");
      return;
    }
    while (dirent *e = readdir(d)) {
      struct stat st;
      String full = p + "/" + e->d_name;
      bool dir = stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
      Serial.printf("SDLS %s%s %ld\n", e->d_name, dir ? "/" : "", dir ? 0L : (long)st.st_size);
    }
    closedir(d);
    Serial.println("END");
  }
}

// For testing from the Mac, one command a line on the serial port:
//   shot       the picture as drawn: "SHOT 800 480", 480 lines of hex (1 bpp, 1 is white), "END"
//   app <n>    open app n (0 Clock ... 5 Claude)
//   ok         the same as pressing OK
//   tap <x> <y>
//
// And the setup app's "@cfg <json>" lines (provserial.h), which may be a few
// KB long: those collect in a buffer in PSRAM, not in `line`.
static void devCommands() {
  static String line;
  static char *cfgLine;  // PROV_SERIAL_LINE bytes, PSRAM
  static size_t cfgLen;
  static bool inCfg;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (inCfg) {
        if (cfgLen < PROV_SERIAL_LINE) cfgLine[cfgLen++] = c;  // past it: provSerialLine says "too large"
        continue;
      }
      if (line.length() < 160) line += c;
      if (line == "@cfg " || line == "fsput " || line == "sdput ") {  // long lines: into the PSRAM buffer
        if (!cfgLine) cfgLine = (char *)heap_caps_malloc(PROV_SERIAL_LINE, MALLOC_CAP_SPIRAM);
        if (cfgLine) {
          memcpy(cfgLine, line.c_str(), line.length());
          cfgLen = line.length();
          inCfg = true;
          line = "";
        }
      }
      continue;
    }
    if (inCfg) {
      inCfg = false;
      String request;
      request.concat(cfgLine, cfgLen);
      if (request.startsWith("fsput ")) fsPut(request);
      else if (request.startsWith("sdput ")) sdPut(request);
      else provSerialLine(request);
      continue;
    }
    if (line == "touchraw") {  // what the touch controller itself says, for 10 s
      static i2c_master_dev_handle_t raw;
      if (!raw) raw = i2cDevice(touchBus, touch.address());
      auto rd = [&](uint16_t reg, uint8_t *out, int n) {
        uint8_t r[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
        return i2c_master_transmit_receive(raw, r, 2, out, n, 100);
      };
      uint8_t id[4] = {}, res[4] = {}, cfg = 0;
      esp_err_t e1 = rd(0x8140, id, 4), e2 = rd(0x8146, res, 4), e3 = rd(0x8047, &cfg, 1);
      Serial.printf("touchraw: id %s %02x %02x %02x %02x, resolution %s %u x %u, config version %s 0x%02X, INT pin %d\n", esp_err_to_name(e1),
                    id[0], id[1], id[2], id[3], esp_err_to_name(e2), res[0] | res[1] << 8, res[2] | res[3] << 8,
                    esp_err_to_name(e3), cfg, digitalRead(PIN_TOUCH_INT));
      for (int i = 0; i < 50; i++) {
        uint8_t st = 0, pt[8] = {};
        esp_err_t e = rd(0x814E, &st, 1);
        if (st & 0x80) {
          rd(0x8150, pt, 8);
          uint8_t zero[3] = {0x81, 0x4E, 0};
          i2c_master_transmit(raw, zero, 3, 100);
        }
        if (i % 10 == 0 || (st & 0x0F)) Serial.printf("touchraw: status %s 0x%02X, point %u, %u, INT %d\n", esp_err_to_name(e), st,
                                                      pt[0] | pt[1] << 8, pt[2] | pt[3] << 8, digitalRead(PIN_TOUCH_INT));
        delay(200);
      }
    } else if (line.startsWith("voice ")) {  // a voice note of that many seconds, without the button
      static uint32_t until;
      until = millis() + line.substring(6).toInt() * 1000UL;
      screen = SCREEN_APP, app = APP_NOTES, noteOpen = -1, notesTyping = false;
      listenHint = T(S_SPEAK_NOW);
      render(false);
      until = millis() + line.substring(6).toInt() * 1000UL;  // the seconds count from when the card is up
      int16_t *pcm = nullptr;
      size_t samples = voiceRecord([] { return (int32_t)(millis() - until) < 0; }, &pcm);
      listenHint = nullptr;
      String why;
      if (!samples) notesSay = micError(), Serial.printf("voice: %s\n", notesSay.c_str());
      else if (!notesStart(JOB_NOTE, pcm, samples, "", why)) notesSay = why, Serial.printf("voice: %s\n", why.c_str());
      else serialVoice = true, Serial.println("voice: sent, thinking");  // "voice: <its answer>" when it's done
      render(false);
    } else if (line == "recipe test") {  // the recipe parser against good and broken replies
      recipeSelfTest();
    } else if (line == "recipe sample" || line == "recipe sample save") {  // a sample recipe on screen (and saved)
      String why, dropped;
      Recipe r;
      if (recipeParse(RECIPE_SAMPLE, r, why)) {
        if (line.endsWith("save")) recipeSave(r, dropped);
        recipeShown = r, recipeMode = RM_OPEN, recipePage = 0, recipeTicks = 0, recipeDeleteArmed = false;
        screen = SCREEN_APP, app = APP_RECIPES;
        render(false);
      }
      Serial.printf("recipe: sample %s%s\n", why.length() ? why.c_str() : "open", r.file.length() ? ", saved" : "");
    } else if (line.startsWith("note open ")) {  // note open <n>: Notes, the item on row n (0 the first, in list order) full screen
      std::vector<int> order = notesOrder();
      int n = line.substring(10).toInt();
      if (n < 0 || n >= (int)order.size()) Serial.printf("note: no item %d (%d in the list)\n", n, (int)order.size());
      else {
        screen = SCREEN_APP, app = APP_NOTES, notesTyping = false, noteOpen = order[n], noteDeleteArmed = false, noteSubPage = 0;
        render(false);
        Serial.printf("note: open %d: %s\n", n, notesItems()[noteOpen].text.c_str());
      }
    } else if (line.startsWith("note type ")) {  // note type <words>: Notes, the words sent as a typed note (the keyboard's Done)
      openApp(APP_NOTES);
      typeNote();
      noteKb.text = line.substring(10);
      typedNoteResult(KB_DONE);
    } else if (line.startsWith("note ai ")) {  // note ai <lines, | between them>: applied as if the AI had answered that
      String out = line.substring(8), say;
      out.replace("|", "\n");
      notesApplyAi(out, say);
      screen = SCREEN_APP, app = APP_NOTES, notesTyping = false, noteOpen = -1, notesPage = 0;
      notesSay = say;
      render(false);
      Serial.printf("note: %s\n", say.c_str());
    } else if (line.startsWith("recipe ask ")) {  // a typed request, as the keyboard sends it
      screen = SCREEN_APP, app = APP_RECIPES;
      recipeAsk(JOB_RECIPE_TYPED, nullptr, 0, line.substring(11));
    } else if (line.startsWith("recipe voice ")) {  // a spoken request of that many seconds, without the button
      static uint32_t until;
      until = millis() + line.substring(13).toInt() * 1000UL;
      screen = SCREEN_APP, app = APP_RECIPES, recipeMode = RM_LIST;
      listenHint = T(S_SPEAK_NOW);
      render(false);
      until = millis() + line.substring(13).toInt() * 1000UL;
      int16_t *pcm = nullptr;
      size_t samples = voiceRecord([] { return (int32_t)(millis() - until) < 0; }, &pcm);
      listenHint = nullptr;
      if (!samples) recipeSay = micError(), render(false);
      else recipeAsk(JOB_RECIPE_VOICE, pcm, samples, "");
    } else if (line.startsWith("airelay ")) {  // airelay <host> <port> | off: the AI's requests to a test server, until a restart
      String rest = line.substring(8);
      int space = rest.indexOf(' ');
      if (rest == "off" || space < 0) notesTestRelay("", 0);
      else notesTestRelay(rest.substring(0, space), rest.substring(space + 1).toInt());
    } else if (line.startsWith("hours ")) {  // Weather: day n's hours (0 the first in the forecast)
      int n = line.substring(6).toInt();
      screen = SCREEN_APP, app = APP_WEATHER;
      if (n >= 0 && n < weather.days) hourlyOpen(weather.dayDate[n]);
      else Serial.printf("hours: the forecast has %d days\n", weather.days);
    } else if (line == "book" || line.startsWith("book ")) {  // the Books app: see booksCommand()
      booksCommand(line.length() > 5 ? line.substring(5) : String());
    } else if (line.startsWith("sdls") || line.startsWith("sdrm ") || line.startsWith("sdmkdir ")) {
      sdCommand(line);
    } else if (line.startsWith("daily date ")) {  // the daily puzzles' today, test builds only: see dailyDateCommand()
      dailyDateCommand(line.substring(11));
    } else if (line == "game" || line.startsWith("game ")) {  // the Games app: see gamesCommand()
      gamesCommand(line.length() > 5 ? line.substring(5) : String());
    } else if (line == "quote new") {  // the Quote app's New quote
      screen = SCREEN_APP, app = APP_QUOTE;
      quoteNew();
    } else if (line == "listen show" || line == "listen think" || line == "listen off") {  // the voice card on its own, for screenshots
      voiceCardDemo = line == "listen show" ? 1 : line == "listen think" ? 2 : 0;
      Serial.printf("listen: %s\n", line.c_str() + 7);
      render(false);
    } else if (line == "about") {
      dumpAbout();
    } else if (line == "gauge") {  // the battery gauge's registers as read, and the scale chosen
      gaugeDump();
    } else if (line == "today") {  // fork: the Today app: linked or not, and what's on (todayapp.ino)
      todayCommand();
    } else if (line == "subway" || line.startsWith("subway ")) {  // fork: the Subway app's stations and trains (subwayapp.ino)
      subwayCommand(line.substring(6));
    } else if (line.startsWith("fetch ")) {  // fetch now for that app (1 Weather, 2 Calendar, 6 Claude, 13 Subway), as OK in it does
      fetchFor(constrain(line.substring(6).toInt(), 0, APP_COUNT - 1), true);
    } else if (line == "timezone" || line == "timezone check") {  // fork: Settings > Display > Time zone
      if (line.endsWith("check")) zoneCheckNow();
      zoneReport();
    } else if (line == "wifi scan") {  // Settings -> WiFi -> Add network: the network task scans
      screen = SCREEN_APP, app = APP_SETTINGS;
      wifiScanStart();
      settingsOpenPage(SP_WIFI_SCAN);
    } else if (line == "cal") {  // each calendar source: events, the last read, why it failed (never a link's address)
      xSemaphoreTake(dataLock, portMAX_DELAY);
      int n = events.size();
      xSemaphoreGive(dataLock);
      Serial.printf("CAL %d events shown\n", n);
      Serial.print(calStatus());
    } else if (line == "stats") {  // the numbers the fault tests watch
      Serial.printf("stats: up %lu s, reset %d, loop stall %lu ms, stack free loop %u net %u notes %u, heap free %u min %u largest %u, "
                    "psram free %u, tls peak %d lowest block %u, wifi %s, notes %s\n",
                    (unsigned long)(millis() / 1000), (int)esp_reset_reason(), (unsigned long)loopStallMs,
                    (unsigned)uxTaskGetStackHighWaterMark(loopTask), (unsigned)uxTaskGetStackHighWaterMark(netTaskHandle), (unsigned)notesStackFree(),
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                    (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                    netTlsPeak(), (unsigned)netTlsLowestBlock(), netUp() ? "up" : "down", notesBusy() ? "busy" : "idle");
      loopStallMs = 0;
    } else if (line.startsWith("fsget ")) {
      fsGet(line.substring(6));
    } else if (line == "update check") {  // the same as Settings -> Software update -> Check now
      updCheckAsk = true;
    } else if (line == "update install") {
      updInstallAsk = true;
    } else if (line == "welcome") {  // the first-start screen, without emptying the WiFi list
      screen = SCREEN_WELCOME;
      render(false);
    } else if (line == "shot4") {  // the four-grey frame last shown (a photo): 2 bits a pixel, 0 black
      Serial.printf("SHOT4 %d %d %d %d\n", NW, NH, rotation, greyShown ? 1 : 0);
      for (int y = 0; y < NH; y++) {
        for (int x = 0; x < NW / 4; x++) Serial.printf("%02x", grey[y * (NW / 4) + x]);
        Serial.println();
      }
      Serial.println("END");
    } else if (line == "shot") {
      Serial.printf("SHOT %d %d %d\n", NW, NH, rotation);  // the panel's own layout, whichever way the picture is turned
      const uint8_t *px = canvas->getBuffer();
      for (int y = 0; y < NH; y++) {
        for (int x = 0; x < NW / 8; x++) Serial.printf("%02x", px[y * (NW / 8) + x]);
        Serial.println();
      }
      Serial.println("END");
    } else if (line.startsWith("app ")) {
      openApp(line.substring(4).toInt());
    } else if (line == "ok") {
      action();
    } else if (line == "sleep") {  // what the quick settings' Sleep now does: the screen stays, with the moon
      deepSleep();
    } else if (line == "sleep preview") {  // the screen deepSleep() leaves, without sleeping (for `shot`)
      sleepingNow = true;
      render(true);
      sleepingNow = false;
    } else if (line == "demo on" || line == "demo off") {
      setDemo(line == "demo on");
    } else if (line.startsWith("lang ")) {  // lang <code>: Settings -> Language
      int l = i18nFind(line.substring(5).c_str());
      if (l < 0) Serial.println("lang: one of en es pt fr de it ru tr pl ro");
      else languageChoose(l), render(true);
    } else if (line == "settings language") {  // Settings, its Language page
      openApp(APP_SETTINGS);
      settingsOpenPage(SP_LANGUAGE);
    } else if (line == "keyboard" || line == "keyboard accents") {  // Notes' keyboard (and its page of accented letters, or the Latin letters in Russian)
      openApp(APP_NOTES);
      typeNote();
      if (line.endsWith("accents")) {
        if (i18nLang() == L_RU) noteKb.alt = true;
        else noteKb.layer = 3;
        render(false);
      }
    } else if (line.startsWith("turn ")) {  // turn <0..4>: the rotation setting (0 automatic)
      settings.turn = constrain(line.substring(5).toInt(), 0, TURN_COUNT - 1);
      settingsSave();
      setRotation(wantedRotation());
      render(true);
    } else if (line == "home") {
      goHome();
    } else if (line == "quick") {
      openQuick();
    } else if (line.startsWith("move ")) {
      moveBy(line.substring(5).toInt());
    } else if (line.startsWith("swipe ")) {  // swipe <x0> <y0> <dx> <dy>
      int v[4] = {}, at = 6;
      for (int i = 0; i < 4; i++) {
        int next = line.indexOf(' ', at);
        v[i] = line.substring(at, next < 0 ? line.length() : next).toInt();
        at = next + 1;
        if (next < 0) break;
      }
      swipe(v[0], v[1], v[2], v[3]);
    } else if (line.startsWith("tap ") || line.startsWith("dtap ")) {  // tap <x> <y>; dtap <x> <y>: a double tap
      bool twice = line[0] == 'd';
      int at = twice ? 5 : 4, space = line.indexOf(' ', at);
      for (int i = 0; space > 0 && i < (twice ? 2 : 1); i++) {
        touchDownAt = millis();
        tap(line.substring(at, space).toInt(), line.substring(space + 1).toInt());
      }
    } else if (line.startsWith("hold ")) {  // hold <x> <y>: a finger resting there (Notes: that item's menu)
      int space = line.indexOf(' ', 5);
      if (space > 0) noteHold(line.substring(5, space).toInt(), line.substring(space + 1).toInt());
    } else if (line == "full") {  // which apps are full screen
      Serial.printf("full: photos %s, quote %s, on screen %s\n", settings.fullScreen >> APP_PHOTOS & 1 ? "on" : "off",
                    settings.fullScreen >> APP_QUOTE & 1 ? "on" : "off", fullScreenOn() ? "yes" : "no");
    }
    line = "";
  }
}

bool cfgSeedFromBuild();  // config_seed.cpp


// The namespaces a factory reset erases besides the settings: the UI's own
// preferences (rotation, sound, hidden apps...) and the Bluetooth bonds.
static const char *const RESET_ERASES[] = {"sticky", "nimble_bond", "sticky_ota"};

// The setup protocol runs on the loop: wait 2 s at most for the radio
// (one join try holds it 10 s at most), then the app is told "busy, try again".
static bool wifiLockForSetup() { return netLockWifi(2000); }
static void wifiUnlockForSetup() { netUnlockWifi(); }

static void powerTick();  // fork_power.ino

void setup() {
  // Fork (v1.16): a wake by the timer only redraws the sleep screen's clock: 80 MHz is plenty.
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) setCpuFrequencyMhz(80);
  powerLatch();
  chargerEnable();
  // A setup app request line must fit while the loop waits on a refresh (provserial.h).
  Serial.setRxBufferSize(PROV_SERIAL_LINE + 256);
  Serial.begin(115200);
  Serial.println("\nsticky: starting");
  Serial.printf("power: charger enable GPIO %d driven low, reads %d\n", PIN_BAT_CHG_EN,
                gpio_get_level((gpio_num_t)PIN_BAT_CHG_EN));
  updBegin();  // which slot, and whether this firmware is new and on trial
  Serial.printf("sticky: Sticky OS %s, %s, source https://%s\n", updVersion(), SITE_URL, SOURCE_URL_SHORT);
  Serial.printf("sticky: reset reason %d\n", (int)esp_reset_reason());  // fork: 9 a brownout, 4-7 a crash (crashReport)
  crashReport();  // fork: the last crash's place, from the core dump (fork_crash.ino)
  cfg::begin();
  cfgSeedFromBuild();  // the author's board: its values, once, from an optional git-ignored header
  netApplyTimezone();
  i18nSet(i18nFind(cfg::str("device.language").c_str()));  // English when unset or unknown
  for (int pin : {PIN_BTN_OK, PIN_BTN_UP, PIN_BTN_DOWN}) pinMode(pin, INPUT_PULLUP);
  pinMode(PIN_EXTERNAL_POWER, INPUT);
  pinMode(PIN_SD_DETECT, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);

  bool screenOk = screenBegin();
  Serial.printf("screen: %s (%s)\n", screenOk ? "ok" : "FAILED", panelName);

  sensorBus = i2cBus(I2C_NUM_1, PIN_SENSOR_SDA, PIN_SENSOR_SCL);
  if (sensorBus) {
    sht40 = i2cDevice(sensorBus, ADDR_SHT40);
    gauge = i2cDevice(sensorBus, ADDR_BQ27220);
  }
  readSensors();
  touchOk = touchBegin();
  Serial.printf("touch: %s\n", touchOk ? "ok" : "FAILED");
  settingsLoad();
  if (sensorBus) rtcChipLoad();  // fork: the time from the clock chip, more exact than the ESP32's after deep sleep
  restartRecord();  // fork: About's Last restart (fork_crash.ino)
  bool ambient = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && sleepSwapApp >= 0;  // fork
  if (!ambient) sleepFaceRestore();
  if (!ambient) timerRestore();  // fork: a timer that was running carries on (a06_timer.ino)
  setupMode = prefs.getBool("setup_next", false);
  if (setupMode) prefs.remove("setup_next");  // once: a failed start doesn't come back to it
  if (screen == SCREEN_QUICK || screen == SCREEN_WELCOME || (screen == SCREEN_APP && !appShown(app))) screen = SCREEN_HOME;
  if (cfg::wifiNetworks().empty() && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED) screen = SCREEN_WELCOME;
  if (sensorBus) motionBegin();
  setRotation(wantedRotation());
  // Fork (v1.16): the clock's minute, as early as it can be: no files, apps or radio started.
  if (ambient && !setupMode) ambientWake();  // doesn't return
  // The boot screen, the right way up, after a start from off or a restart:
  // a full refresh, so the screen that follows can be a quick partial one.
  bool bootShown = screenOk && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED;
  if (bootShown) {
    drawBoot();
    show(true);
  }
  notesBegin();  // mounts LittleFS
  recipesBegin();
  gamesBegin();
  gamesUiBegin();
  booksBegin();
  hourlyCache = (HourlyDay *)heap_caps_calloc(HOURLY_DAYS, sizeof(HourlyDay), MALLOC_CAP_SPIRAM);
  subwayBegin();
  hassBoard = (HassBoard *)heap_caps_calloc(1, sizeof(HassBoard), MALLOC_CAP_SPIRAM);  // fork: Smart home
  todayBegin();
  photoStoreBegin(NW, NH - BAR_H, NH, NW - BAR_H, NW, NH);  // the Photos app's area, landscape and portrait; full screen
  batteryLog('b');  // fork: Settings > Battery
  netBegin();  // before the network task: what both tasks read is loaded once, here
  if (cfg::reverted()) prefs.putBool("revnote", true);  // shown until it's dismissed, across restarts
  revertNotice = prefs.getBool("revnote", false) && !setupMode;

  dataLock = xSemaphoreCreateMutex();
  attachInterrupt(PIN_BTN_UP, [] { buttonEdge(PIN_BTN_UP, upDown, upAt, upPresses); }, CHANGE);
  attachInterrupt(PIN_BTN_DOWN, [] { buttonEdge(PIN_BTN_DOWN, downDown, downAt, downPresses); }, CHANGE);
  attachInterrupt(PIN_BTN_OK, [] { buttonEdge(PIN_BTN_OK, okDown, okAt, okPresses); }, CHANGE);
  loopTask = xTaskGetCurrentTaskHandle();

  // The setup app's requests, over the cable now and over Bluetooth in setup mode.
  ProvDevice d;
  d.id = deviceId();
  d.name = setupMode ? bluetoothName() : deviceName();
  d.fw = updVersion();
  d.commit = STICKY_STR(STICKY_COMMIT);
  d.board = "reterminal-sticky";
  d.touch = touchOk;
  d.eraseOnReset = RESET_ERASES;
  d.eraseCount = sizeof(RESET_ERASES) / sizeof(RESET_ERASES[0]);
  if (!setupMode) d.wifiLock = wifiLockForSetup, d.wifiUnlock = wifiUnlockForSetup;
  d.extraOp = photoStoreOp;  // photo_list, photo_begin... (photostore.h)
  d.extraInfo = photoStoreInfo;
  provCoreInit(d);
  ProvSerialHooks sh;
  sh.after = serialSetupDone;
  provSerialBegin(sh);

  if (setupMode) {
    logHeap("setup mode, before Bluetooth");
    BleProvHooks h;
    h.name = d.name;
    h.show = setupShow;
    h.end = setupEnd;
    setupPasskey = 0;
    if (!bleProvStart(h)) {
      Serial.println("setup: Bluetooth didn't start");
      logHeap("setup mode, Bluetooth failed");
      setupEnding = T(S_BT_DIDNT_START);
      render(true);
      delay(4000);
      ESP.restart();
    }
    setupPasskey = bleProvPasskey();
    logHeap("setup mode, Bluetooth on");
  } else {
    xTaskCreatePinnedToCore(netTask, "net", 12288, nullptr, 1, &netTaskHandle, 0);
    notesWorkerBegin();
  }
  render(!bootShown);  // on screen at once; the network fills things in as it answers
  lastActivity = millis();
  beep(2000, 60);
  Serial.printf("sticky: ready%s, %u KB free, %u KB PSRAM free\n", setupMode ? " (Bluetooth setup mode)" : "",
                (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
  provSerialBanner();  // the setup app waits for this line after the port's open reset the board
}

void loop() {
  static uint32_t okDownAt, bothDownAt, lastTap;
  static bool wasTouching, okWas, okHeld, bothWas, okSeenUp;
  static int shownMinute = -1;

  // A new firmware is on trial until it has shown that it works: online
  // with its first screen up for a few seconds, or a minute in any case.
  if (updPendingVerify() && ((netUp() && millis() > 10000) || millis() > 60000))
    updMarkGood(netUp() ? "online and drawing" : "a minute without a crash");

  // An install: its progress fills the screen and nothing else runs. When
  // it fails, back to the update page with the reason; the old firmware stays.
  uint8_t updNow = updState();
  if (updNow == UPD_INSTALLING || updNow == UPD_RESTARTING) {
    int tenth = updNow == UPD_RESTARTING ? 10 : updPercent() / 10;
    if (!updScreen) {
      updScreen = true;
      updDrawnTenth = tenth;
      render(true);
    } else if (tenth != updDrawnTenth) {
      updDrawnTenth = tenth;
      render(false);
    }
    devCommands();
    delay(20);
    return;
  }
  if (updScreen) {
    updScreen = false;
    screen = SCREEN_APP, app = APP_SETTINGS, settingsPage = SP_UPDATE, listPage = 0;
    wifiTyping = notesTyping = false;
    noInterrupts();
    upPresses = downPresses = okPresses = 0;  // pressed while it wrote: not meant for the page
    interrupts();
    lastActivity = millis();
    render(true);
  }

  // Bluetooth setup mode: the setup app's requests, the pairing, the
  // countdown. OK or the Leave button ends it (action(), tap()).
  if (setupMode) bleProvTick();

  tapCatchType();  // fork: keys tapped during the last refresh
  if (touchOk) {
    // A touch acts when the finger lifts: little movement is a tap, more is a swipe.
    static int downX, downY, lastX, lastY;
    static uint32_t lastSeen;
    static bool held;  // fork: this touch was a long press, done already: lifting it does nothing
    if (tapCatch.down && !wasTouching) {  // fork: a finger came down during the refresh and is still there
      downX = tapCatch.downX, downY = tapCatch.downY, lastX = tapCatch.lastX, lastY = tapCatch.lastY;
      touchDownAt = tapCatch.downAt, lastSeen = lastActivity = millis();
      touchDowns++;
      wasTouching = true, held = false;
    }
    tapCatch.down = false;
    GTPoint points[GT911::kMaxTouchPoints];
    int8_t count = touch.read_points(points);
    touchReads++;
    if (count < 0 && count != GT911::kNoUpdate) touchFails++;
    if (count > 0) {
      touchToScreen(points[0], lastX, lastY);
      if (!wasTouching) {
        downX = lastX, downY = lastY, held = false;
        touchDownAt = millis();
        touchDowns++;
        Serial.printf("touch: down at %d, %d (sensor %u, %u)\n", lastX, lastY, points[0].x, points[0].y);
        homeTouchDown(lastY);  // fork: home's scrolling
      } else homeTouchMove(lastX, lastY, downX, downY);
      wasTouching = true;
      lastSeen = lastActivity = millis();
    } else if (wasTouching && (count == 0 || millis() - lastSeen > 150)) {  // 0: lifted; kNoUpdate: no new report yet
      wasTouching = false;
      int dx = lastX - downX, dy = lastY - downY;
      bool quick = keyboardShown || (screen == SCREEN_APP && (fullScreenApp(app) || app == APP_BOOKS));  // typing, a double tap, page turns: taps come fast
      if (held) held = false, lastTap = millis();
      else if (homeTouchUp()) lastTap = millis();  // fork: home scrolled (flicks may come as fast as they like)
      else if (millis() - lastTap > (quick ? 60u : 300u)) {
        lastTap = millis();
        if (abs(dx) > 70 || abs(dy) > 70) swipe(downX, downY, dx, dy);
        else {
          Serial.printf("touch: tap %d, %d\n", downX, downY);
          tap(downX, downY);
        }
      }
    }
    // Fork: a finger resting on a note: its menu, without waiting for the lift.
    if (wasTouching && !held && millis() - touchDownAt > TOUCH_HOLD_MS && millis() - lastSeen < 100 && abs(lastX - downX) < 25 && abs(lastY - downY) < 25)
      held = noteHold(downX, downY);
  }
  homeTick();  // fork: home scrolling: the next picture of it
  // A tap held back for a second one that didn't come (none down since, in time): it acts now.
  if (tapWait.on && millis() - tapWait.at > DTAP_MS && !(wasTouching && touchDownAt - tapWait.at <= DTAP_MS)) tapWaitFire();

  bool ok = digitalRead(PIN_BTN_OK) == LOW, up = digitalRead(PIN_BTN_UP) == LOW,
       down = digitalRead(PIN_BTN_DOWN) == LOW;
  if (ok || up || down) lastActivity = millis();
  powerTick();  // fork (v1.16): the CPU's speed, WiFi's power save, the panel's high voltage (fork_power.ino)
  if (!up && millis() - upAt > 60) upDown = false;  // a release the interrupt took for bounce
  if (!down && millis() - downAt > 60) downDown = false;
  if (!ok && millis() - okAt > 60) okDown = false;

  // UP and DOWN held together for 2 s: sleep. Otherwise every press counted
  // since the last look moves one app, and the screen is drawn once for all of them.
  if (up && down) {
    if (!bothWas) bothDownAt = millis();
    bothWas = true;
    if (millis() - bothDownAt > 2000 && !setupMode) { beep(1300, 120); deepSleep(); }
  } else if (!up && !down) {
    noInterrupts();
    int move = bothWas ? 0 : downPresses - upPresses;
    upPresses = downPresses = 0;
    interrupts();
    if (bothWas) { beep(2600, 30); goHome(); }  // both pressed and let go before 2 s: home
    bothWas = false;
    if (move) { beep(2600, 30); moveBy(move); }
  } else if (!bothWas && millis() - (up ? upAt : downAt) > 60) {  // one button, still down: act now, not on release
    noInterrupts();
    int move = downPresses - upPresses;
    upPresses = downPresses = 0;
    interrupts();
    if (move) { beep(2600, 30); moveBy(move); }
  }
  // Fork: UP or DOWN alone, held: open its app (Settings > Hold UP / Hold DOWN).
  {
    static uint32_t oneAt;
    static int oneWas;  // 0 none, 1 UP, 2 DOWN
    static bool oneFired;
    int one = up && !down ? 1 : down && !up ? 2 : 0;
    if (one != oneWas) { oneAt = millis(); oneFired = false; }
    oneWas = one;
    int target = one == 1 ? settings.upApp : one == 2 ? settings.downApp : -1;
    if (one && !oneFired && !bothWas && target >= 0 && target != KEY_NONE && !setupMode && millis() - oneAt > KEY_HOLD_MS) {
      oneFired = true;
      beep(1800, 60);
      keyDo(target, one == 1 ? "UP held" : "DOWN held");  // fork (v1.16.1): an app, sleep or home
    }
  }

  // OK: held 400 ms is a voice note (until it's let go); a short press is the app's action.
  // Fork (Settings > OK button): held, a question for the AI (Ask); pressed, sleep (okPress).
  // A hold only counts once OK has been up since the start: the press that woke the board isn't one.
  if (!ok) okSeenUp = true;
  if (ok && !okWas) { okDownAt = millis(); okHeld = false; }
  if (ok && !okHeld && okSeenUp && millis() - okDownAt > 400 && !setupMode) {
    okHeld = true;
    beep(2600, 40);
    if (screen == SCREEN_APP && app == APP_RECIPES && recipeMode == RM_LIST) recipeVoice(false);  // hold OK and say a dish
    else if (screen == SCREEN_APP && app == APP_NOTES) voiceNote();  // in Notes, a note, as its hint says
    else if (screen == SCREEN_APP && app == APP_ASK) askVoice(false);
    else keyDo(settings.okHoldDo, "OK held");  // fork (v1.16.1): Settings > Buttons > Hold OK
    okPresses = 0;
    ok = digitalRead(PIN_BTN_OK) == LOW;
  }
  if (!ok) {
    if (okPresses && !okHeld) { beep(2600, 30); okPresses = 0; okPress(); }
    okPresses = 0;
    okHeld = false;
  }
  okWas = ok;

  notesPoll();  // a note's answer has come: apply it and show it
  notesMarksTick();  // what it added stops standing out after a while
  gamesSave();  // a game's progress changed: written here, on the loop
  booksTick();  // Books: the card's scan, a book being got ready, the place written on leaving
  quotePoll();  // a quote has come from ZenQuotes

  // A join from Settings -> WiFi is over: back to the WiFi page, or, when a
  // typed password didn't work, back to the keyboard with the reason.
  if (wifiJoinDone) {
    wifiJoinDone = false;
    wifiJoining = false;
    if (wifiJoinFailed && !wifiJoinSaved && wifiJoinPass.length() && screen == SCREEN_APP && app == APP_SETTINGS) {
      String why;
      xSemaphoreTake(dataLock, portMAX_DELAY);
      why = wifiStatus;
      xSemaphoreGive(dataLock);
      wifiTyping = true;
      wifiKb.note = why;
    } else if (app == APP_SETTINGS) {
      settingsPage = SP_WIFI, listPage = 0;
    }
  }

  // Something arrived from the network for the app on screen: show it.
  bool redraw = false;
  for (int i = 0; i < APP_COUNT; i++)
    if (fetchDone[i]) {
      fetchDone[i] = false;
      if (screen == SCREEN_APP && i == app) redraw = true;
      if (screen == SCREEN_HOME && (i == APP_WEATHER || i == APP_CALENDAR || i == APP_CLAUDE || i == APP_CLOCK)) redraw = true;
      if (screen == SCREEN_QUICK && i == APP_SETTINGS) redraw = true;  // WiFi came back
    }
  if (redraw) render(false);

  // Typed: draw it once the taps pause, so none is missed while the panel refreshes.
  if (redrawDue && !wasTouching && millis() - redrawAskedAt > REDRAW_AFTER_MS) render(false);
  todayTick();  // fork: Today's Done, when its second tap doesn't come
  filesTick();  // fork: Settings > Files over WiFi's web server, while its page is open
  voiceQueueTick();  // fork: voice notes said offline, out once online

  // The timer: ring when it's done, and count down on its own screen.
  // Fork: each second (upstream: every 10 s, every 2 in the last minute), as a
  // cheap tick for the ghosting budget; not while a finger is down or just after
  // a touch (a refresh takes half a second, and a tap during one could be lost).
  if (timerRunning) {
    if ((long)(timerRingsAt - millis()) <= 0) timerRing();
    else if (screen == SCREEN_APP && app == APP_TIMER && !wasTouching && !redrawDue && millis() - lastActivity > 1000 &&
             timerSecondsLeft() != timerDrawnLeft) {
      showTick = true;
      render(false);
    } else if (barTimerMin >= 0 && (timerSecondsLeft() + 59) / 60 != barTimerMin && !(screen == SCREEN_APP && app == APP_TIMER)) {
      // Fork: the minutes in the status bar. Not over what a refresh would disturb: a finger, typing, a photo, speech.
      bool wait = wasTouching || redrawDue || keyboardShown || voiceBusy || greyShown || homeMotion.moving() || fullScreenOn() ||
                  (screen == SCREEN_APP && app == APP_PHOTOS) || millis() - lastActivity < 1000;
      if (!wait) {
        showTick = true;
        render(false);
      }
    }
  }

  // The board's photos changed (the setup app sent or deleted one): show the
  // new one if Photos is on screen, once the upload is over.
  photoStoreTick();
  static uint32_t photoGenSeen;
  if (photoStoreGen() != photoGenSeen && !photoStoreBusy()) {
    photoGenSeen = photoStoreGen();
    if (!setupMode && screen == SCREEN_APP && app == APP_PHOTOS) {
      if (photoStoreNewest() >= 0) photoIndex = photoStoreNewest();
      photoAt = millis();
      render(false);
    }
  }

  static uint32_t lastPass;
  if (lastPass) loopStallMs = max<uint32_t>(loopStallMs, millis() - lastPass);
  lastPass = millis();
  devCommands();

  // Turn the picture when the board is turned (twice the same answer, half a second apart).
  static uint32_t turnCheckAt;
  static int turnSeen = -1;
  if (millis() - turnCheckAt > 500) {
    turnCheckAt = millis();
    int wanted = wantedRotation();
    if (wanted != rotation && wanted == turnSeen) {
      Serial.printf("screen: turning to %d quarter turns\n", wanted);
      setRotation(wanted);
      wasTouching = false;
      homeMotion.stop();  // fork: its rows aren't the same height the other way up
      render(true);
    }
    turnSeen = wanted;
  }

  // On battery, sleep after the chosen time without a touch or a button.
  int sleepMin = SLEEP_MINUTES[settings.sleepChoice];
  if (sleepMin && !now.usb && !timerRunning && !setupMode && millis() - lastActivity > sleepMin * 60000UL) deepSleep();

  // Once a minute: fresh readings, anything due from the network, and the new time on screen.
  time_t t = time(nullptr);
  int minute = localtime(&t)->tm_min;
  if (minute != shownMinute && !setupMode) {  // setup mode redraws itself (bleprov's countdown)
    bool first = shownMinute < 0;
    shownMinute = minute;
    quoteRefresh();  // after midnight the day's quote; once a day, today's from ZenQuotes
    rtcChipTick();   // fork: NTP's time into the clock chip
    if (!first) {
      readSensors();
      if (minute % 10 == 0) batteryLog('w');  // fork: Settings > Battery
      if (screen == SCREEN_APP && app == APP_PHOTOS) {
        if (photoTotal() > 1 && millis() - photoAt > PHOTO_EVERY_MIN * 60000UL) {
          photoIndex++;
          photoAt = millis();
          render(false);
        }
      } else {
        render(false);
      }
    }
  }
  delay(10);
}
