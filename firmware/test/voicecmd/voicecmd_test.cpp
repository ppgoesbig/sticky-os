// AI Notes' spoken commands (voicecmd.cpp) on a computer: ./run.sh
#include <stdio.h>
#include <string.h>
#include "voicecmd.h"

static int fails, checks;

static void expect(const char *said, VoiceCmdKind kind, int seconds = 0, const char *app = "") {
  VoiceCmd c;
  bool hit = voiceCmdParse(said, c);
  checks++;
  bool ok = kind == VC_NONE ? !hit : hit && c.kind == kind && c.seconds == seconds && !strcmp(c.app, app);
  if (!ok) printf("FAIL \"%s\": got %d kind %d, %d s, \"%s\"; wanted kind %d, %d s, \"%s\"\n", said, hit, c.kind, c.seconds, c.app, kind, seconds, app), fails++;
}

static void ai(const char *word, const char *rest, VoiceCmdKind kind, int seconds = 0, const char *app = "") {
  VoiceCmd c;
  bool hit = voiceCmdFromAi(word, rest, c);
  checks++;
  bool ok = kind == VC_NONE ? !hit : hit && c.kind == kind && c.seconds == seconds && !strcmp(c.app, app);
  if (!ok) printf("FAIL AI %s: %s: got %d kind %d, %d s\n", word, rest, hit, c.kind, c.seconds), fails++;
}

int main() {
  // Timers, as Whisper writes them.
  expect("5 Minute Timer", VC_TIMER, 300);
  expect("5 minute timer.", VC_TIMER, 300);
  expect("Five minute timer.", VC_TIMER, 300);
  expect("5-minute timer", VC_TIMER, 300);
  expect("Set a timer for 10 minutes.", VC_TIMER, 600);
  expect("Set a 10 minute timer", VC_TIMER, 600);
  expect("Start a 25 minute timer, please.", VC_TIMER, 1500);
  expect("Timer for 90 seconds", VC_TIMER, 90);
  expect("90 second timer", VC_TIMER, 90);
  expect("Timer 10", VC_TIMER, 600);
  expect("Set a timer for 1 hour 20.", VC_TIMER, 4800);
  expect("Timer for one hour and twenty minutes", VC_TIMER, 4800);
  expect("Set a timer for 2 hours and 15 minutes", VC_TIMER, 8100);
  expect("Set a timer for half an hour.", VC_TIMER, 1800);
  expect("Timer for an hour and a half", VC_TIMER, 5400);
  expect("1.5 hour timer", VC_TIMER, 5400);
  expect("Twenty five minute timer", VC_TIMER, 1500);
  expect("A timer for 3 minutes", VC_TIMER, 180);
  expect("Hey, can you set a timer for 4 minutes?", VC_TIMER, 240);
  expect("Set a 5 minute timer for the pasta.", VC_TIMER, 300);
  expect("A couple of minutes timer", VC_TIMER, 120);
  expect("Timer for 2 minutes 30 seconds", VC_TIMER, 150);
  expect("10 mins timer", VC_TIMER, 600);
  expect("Give me a 15 minute timer", VC_TIMER, 900);
  // Too long, zero, or not a timer at all.
  expect("48 hour timer", VC_NONE);
  expect("0 minute timer", VC_NONE);
  expect("Buy a 5 minute timer for the kitchen and some eggs", VC_NONE);
  expect("Buy milk", VC_NONE);
  expect("Remind me to call mom in 5 minutes", VC_NONE);  // the AI's: a task and a timer
  expect("The timer broke", VC_NONE);
  expect("Timer", VC_NONE);

  // Focus.
  expect("Focus", VC_FOCUS);
  expect("Start focus.", VC_FOCUS);
  expect("Focus mode", VC_FOCUS);
  expect("Start a Pomodoro", VC_FOCUS);
  expect("Let's focus", VC_FOCUS);
  expect("Focus on the report", VC_NONE);

  // Stop and add.
  expect("Stop the timer.", VC_TIMER_STOP);
  expect("Cancel timer", VC_TIMER_STOP);
  expect("Turn off the timer", VC_TIMER_STOP);
  expect("End focus", VC_TIMER_STOP);
  expect("Stop", VC_NONE);
  expect("Stop buying coffee", VC_NONE);
  expect("Add 5 minutes.", VC_TIMER_ADD, 300);
  expect("Add five minutes to the timer", VC_TIMER_ADD, 300);
  expect("5 more minutes", VC_TIMER_ADD, 300);
  expect("Another 2 minutes", VC_TIMER_ADD, 120);
  expect("Extend the timer by 10 minutes", VC_TIMER_ADD, 600);
  expect("Add 5 minutes to the essay", VC_NONE);
  expect("Add eggs to the list", VC_NONE);

  // Open.
  expect("Open weather", VC_OPEN, 0, "weather");
  expect("Open the calendar.", VC_OPEN, 0, "calendar");
  expect("Show me the forecast", VC_OPEN, 0, "weather");
  expect("Go to transit", VC_OPEN, 0, "transit");
  expect("Open subway", VC_OPEN, 0, "transit");
  expect("Open the smart home app", VC_OPEN, 0, "smarthome");
  expect("Open Today", VC_OPEN, 0, "today");
  expect("Show me my day", VC_OPEN, 0, "today");
  expect("Open settings please", VC_OPEN, 0, "settings");
  expect("Go home", VC_OPEN, 0, "home");
  expect("Open the timer", VC_OPEN, 0, "timer");
  expect("Open a bank account", VC_NONE);
  expect("Show me how to cook rice", VC_NONE);
  expect("Weather", VC_NONE);

  // Politer, wordier ways to ask.
  expect("Start a 5-minute timer", VC_TIMER, 300);
  expect("I want to start a 5-minute timer.", VC_TIMER, 300);
  expect("I'd like to set a timer for five minutes", VC_TIMER, 300);
  expect("Go ahead and start a five minute timer", VC_TIMER, 300);
  expect("Set the timer to 5 minutes", VC_TIMER, 300);
  expect("Can you start a 5 minute timer for me, please?", VC_TIMER, 300);
  expect("I need to buy a timer", VC_NONE);

  // Long notes are notes.
  expect("Set a timer for five minutes and then remember that the meeting with the landlord moved to Thursday at three in the "
         "afternoon, so I need to bring the lease papers",
         VC_NONE);

  // The AI's lines.
  ai("TIMER", "300", VC_TIMER, 300);
  ai("TIMER", "stop", VC_TIMER_STOP);
  ai("TIMER", "focus", VC_FOCUS);
  ai("TIMER", "add 120", VC_TIMER_ADD, 120);
  ai("TIMER", "0", VC_NONE);
  ai("TIMER", "999999", VC_NONE);
  ai("TIMER", "five", VC_NONE);
  ai("OPEN", "weather", VC_OPEN, 0, "weather");
  ai("OPEN", "Transit", VC_OPEN, 0, "transit");
  ai("OPEN", "today", VC_OPEN, 0, "today");
  ai("OPEN", "bank", VC_NONE);
  ai("NOTE", "x", VC_NONE);

  // A task the AI wrote that is really a timer.
  auto task = [&](const char *t, const char *heard, VoiceCmdKind kind, int seconds = 0) {
    VoiceCmd got;
    voiceCmdFromTask(t, heard, got);
    checks++;
    if (got.kind != kind || got.seconds != seconds) fails++, printf("FAIL task \"%s\": %d, %d s\n", t, got.kind, got.seconds);
  };
  task("Start a 5-minute timer", "um so start me like a 5 minute timer", VC_TIMER, 300);
  task("Stop the timer", "make that timer stop", VC_TIMER_STOP);
  task("Start a 5-minute timer", "add a task to start a 5 minute timer", VC_NONE);
  task("Open settings", "look at the settings later", VC_NONE);
  task("Take the pasta off", "remind me in 5 minutes to take the pasta off", VC_NONE);

  // A timer said with no WiFi, heard later.
  auto left = [&](int seconds, long age, int want) {
    checks++;
    if (voiceTimerLeft(seconds, age) != want) fails++, printf("FAIL left %d, %ld: %d\n", seconds, age, voiceTimerLeft(seconds, age));
  };
  left(300, 0, 300);
  left(300, 45, 255);
  left(300, 300, 0);
  left(300, 9000, 0);
  left(300, -1, 0);

  printf("%d of %d voice command checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
