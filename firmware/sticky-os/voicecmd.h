// Fork (v1.17): spoken commands in AI Notes. "5 minute timer", "start focus",
// "stop the timer", "add 5 minutes", "open weather" run at once instead of
// becoming a note. A quick match on the board first (no AI, no cost); other
// wordings can still come back from the AI as TIMER: / OPEN: lines.
// Plain C++ (no Arduino), so firmware/test/voicecmd runs it on a computer.
#pragma once

enum VoiceCmdKind {
  VC_NONE,
  VC_TIMER,        // start a timer of `seconds`
  VC_FOCUS,        // start the Focus (Pomodoro) cycle
  VC_TIMER_STOP,   // stop the running timer or cycle
  VC_TIMER_ADD,    // add `seconds` to the running timer
  VC_OPEN,         // open the app called `app` (one of VOICE_APPS' names), "home" for the home screen
};

struct VoiceCmd {
  VoiceCmdKind kind = VC_NONE;
  int seconds = 0;
  char app[16] = {0};
};

// The longest timer a command may start: 24 hours.
static const int VOICE_TIMER_MAX_S = 24 * 3600;

// True when the whole of `text` (English, as speech to text writes it) is one
// command; anything more ("5 minute timer and buy milk") is left to the AI.
bool voiceCmdParse(const char *text, VoiceCmd &out);

// One of the AI's lines, the part after "TIMER:" ("300", "stop", "focus",
// "add 120") or after "OPEN:" ("weather"). False when it makes no sense.
bool voiceCmdFromAi(const char *word, const char *rest, VoiceCmd &out);

// True when a task the AI wrote is really a timer command it should have sent
// as TIMER: ("Start a 5-minute timer"). Not when the person (`heard`) asked for a task or a note.
bool voiceCmdFromTask(const char *task, const char *heard, VoiceCmd &out);

// A timer of `seconds` asked for `age` seconds ago (a note kept with no WiFi):
// what's left of it now. 0: it would have rung already, or the age isn't known (-1).
int voiceTimerLeft(int seconds, long age);

// The apps a command can open, by their canonical names: weather, calendar,
// notes, ask, habits, timer, photos, books, transit, smarthome, quote,
// recipes, games, claude, settings, about, today, home.
extern const char *const VOICE_APPS[];
extern const int VOICE_APP_COUNT;
