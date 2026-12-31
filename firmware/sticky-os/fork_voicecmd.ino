// Fork: spoken commands in AI Notes. A note that is a command ("5 minute timer",
// "start focus", "stop the timer", "add 5 minutes", "open weather") runs here,
// on the loop, once notesPoll() has it (notesTakeCommand). The matching is
// voicecmd.cpp's; the AI can send the same commands as TIMER: and OPEN: lines.

// The app a command names (voicecmd.h's canonical names); -1: the home screen.
static int voiceCmdApp(const char *name) {
  static const struct {
    const char *name;
    int app;
  } APPS[] = {{"weather", APP_WEATHER}, {"calendar", APP_CALENDAR}, {"notes", APP_NOTES},     {"ask", APP_ASK},
              {"habits", APP_HABITS},   {"timer", APP_TIMER},       {"photos", APP_PHOTOS},   {"books", APP_BOOKS},
              {"transit", APP_SUBWAY},  {"smarthome", APP_HASS},    {"quote", APP_QUOTE},     {"recipes", APP_RECIPES},
              {"games", APP_GAMES},     {"claude", APP_CLAUDE},     {"settings", APP_SETTINGS}, {"about", APP_ABOUT},
              {"today", APP_TODAY}};
  for (auto &a : APPS)
    if (!strcmp(a.name, name)) return a.app;
  return -1;
}

static time_t vqSaidAt;               // when the queued note on its way was said (voiceQueueTick)
static const long VOICE_FRESH_S = 60;  // a late command other than a timer still runs this soon after

// A timer of any number of seconds (the Timer's buttons go by whole minutes).
static void voiceTimerStart(int seconds) {
  pomoOn = false;
  timerEntry[0] = 0;  // the keypad is back at 0:00 once this one ends
  timerMinutes = max(1, (seconds + 59) / 60);
  timerTotalS = seconds;
  timerRingsAt = millis() + (uint32_t)seconds * 1000UL;
  timerRunning = true;
  timerSay = "";
  timerSave();
}

// "5 min", "1 h 30 min", "45 s", "2 min 30 s"
static String voiceLasts(int seconds) {
  String s = seconds >= 60 ? calDuration(seconds - seconds % 60) : String();
  if (seconds % 60 || !s.length()) s += (s.length() ? " " : "") + String(seconds % 60) + " s";
  return s;
}
// ...and what the AI said, when it also added something ("... and buy milk"); else that only says the same again.
static String voiceWith(const String &did, const String &say) { return say.length() && notesMarked() ? did + ". " + say : did; }

// `say`: the AI's words, when it sent the command (a task it added, say), for Notes.
static void voiceCmdRun(const VoiceCmd &cmd, const String &say) {
  Serial.printf("voice command: %d, %d s, \"%s\"\n", cmd.kind, cmd.seconds, cmd.app);
  notesSay = say;
  notesPage = 0;
  String did;  // fork: for the banner: what was done, and what the AI said with it (a task it added)
  switch (cmd.kind) {
    case VC_TIMER:
      voiceTimerStart(cmd.seconds);
      did = TF(S_VOICE_TIMER, voiceLasts(cmd.seconds).c_str());
      break;
    case VC_FOCUS:
      pomoOn = true, pomoRound = 1, pomoBreak = false;
      pomoPhase(POMO_FOCUS_MIN);
      did = T(S_VOICE_FOCUS);
      break;
    case VC_TIMER_STOP:
      did = T(timerRunning ? S_VOICE_STOPPED : S_VOICE_NO_TIMER);
      if (timerRunning) timerSay = T(S_TIMER_STOPPED);
      timerRunning = false, pomoOn = false;
      timerSave();
      break;
    case VC_TIMER_ADD:
      did = TF(timerRunning ? S_VOICE_ADDED : S_VOICE_TIMER, voiceLasts(cmd.seconds).c_str());
      if (!timerRunning) voiceTimerStart(cmd.seconds);  // nothing to add to: a timer of that length
      else {
        timerRingsAt += (uint32_t)cmd.seconds * 1000UL;
        timerTotalS = max(timerTotalS + cmd.seconds, timerSecondsLeft());
        timerSave();
      }
      break;
    case VC_OPEN: {
      int a = voiceCmdApp(cmd.app);
      beep(2600, 30);
      if (a < 0) {
        voiceDid(VS_APP, voiceWith(T(S_VOICE_HOME), say));
        return goHome();
      }
      if (!appShown(a) && a != APP_SETTINGS) {  // hidden in Settings: say so in Notes
        notesSay = TF(S_VOICE_APP_HIDDEN, T(APP_LABELS[a]));
        voiceDid(VS_PLAIN, notesSay);
        return render(false);
      }
      voiceDid(VS_APP, voiceWith(TF(S_VOICE_OPENED, T(APP_LABELS[a])), say));
      return openApp(a);
    }
    default:
      return;
  }
  beep(2600, 30);
  voiceDid(VS_TIMER, voiceWith(did, say));
  openApp(APP_TIMER);  // every timer command shows the Timer
}

// A command said with no WiFi, or while another note was on its way, and heard
// only now. A timer counts from when it was said; anything else runs only
// while it's fresh. Never a task: Notes says it came too late.
static void voiceCmdLate(VoiceCmd cmd, const String &say, const String &heard) {
  long age = timeKnown() && vqSaidAt > 1700000000 ? max(0L, (long)(time(nullptr) - vqSaidAt)) : -1;
  bool fresh = age >= 0 && age <= VOICE_FRESH_S;
  bool run = fresh;
  if (cmd.kind == VC_TIMER) {
    cmd.seconds = voiceTimerLeft(cmd.seconds, age);
    run = cmd.seconds > 0 && (fresh || !timerRunning);  // a timer set since then stays
  }
  Serial.printf("voice command: said %ld s ago, %s\n", age, run ? "runs now" : "too late");
  if (run) return voiceCmdRun(cmd, say);
  notesSay = TF(S_VOICE_TOO_LATE, heard.c_str());
  notesPage = 0;
  if (screen == SCREEN_APP && app == APP_NOTES) render(false);
}
