// ---------------------------------------------------------------- 8 Ball
//
// Fork: the 8 Ball. Ask a yes-or-no question, spoken (the round microphone button) or typed (the
// keyboard one, whose own microphone dictates too), and one of ten answers shows in the ball's
// window: five lean yes, two can't say, three lean no (eightball.h; the words are S_8B_A0 ... A9).
//
// Who picks: a decision model on OpenRouter (LiquidAI's d1.3-ultra, eightball::MODEL), over the
// notes task's JOB_DECIDE_* (notes.h), when the AI service is OpenRouter, a key and WiFi are there
// and games.ai is on. It gets the question as its state and one "choice" question whose options
// are the ten answers. Anywhere else, or when that call fails or the model doesn't choose, the
// board picks at random, as the toy does; the small line under the question says which, and why.
// Nothing is kept: the last question and answer stay until the board restarts.
//
// Layout (eightball_draw.h, from W, H): the header, the ball; beside it in landscape (under it
// upright) the question, the line on who picked, Ask again, and the Speak and Type buttons.
//
// Targets, in ring order (UP / DOWN), and the ids `game pick <id>` takes:
//   20       Speak (records until a tap, as Ask does)
//   21       Type (the keyboard)
//   903      Ask again (ID_AGAIN): the same question once more; while thinking, Cancel (ID_CANCEL, 905)
//   900      Back (ID_BACK)
// OK with no ring: while thinking, Cancel; else the keyboard.
// `game peek`: "8ball <question> -> <answer key> (<d1.3-ultra|random: why>)", or "(thinking)".
// `game type <words>`: <words> asked as if typed.

#include "eightball.h"
#include "eightball_draw.h"

static const int EB_SPEAK = 20, EB_TYPE = 21;
static String ebQuestion;      // the question last asked ("" before any, or when speech gave no words)
static int ebAnswer = -1;      // its answer (eightball::ANSWERS), -1 before any
static bool ebByModel = false;  // the decision model picked it; else the board, at random
static String ebWhy;           // why at random ("" when there's nothing to say)
static bool ebWaiting = false;  // the decision model is thinking

static const char *ebAnswerText(int i) { return i >= 0 && i < eightball::COUNT ? T((StrId)(S_8B_A0 + i)) : ""; }

// The board picks, as the toy does: `why` says why not the model ("" for nothing to say).
static void ebRandom(const String &why) {
  ebAnswer = gameRnd(0, eightball::COUNT - 1);
  ebByModel = false;
  ebWhy = why;
  ebWaiting = false;
  beep(1800, 60);
  Serial.printf("games: 8 ball at random (%s): %s\n", why.length() ? why.c_str() : "-", eightball::ANSWERS[ebAnswer].key);
}

static void ebShow() {
  gs->gFocusId = -1;
  if (screen == SCREEN_APP && app == APP_GAMES && gs->gGame == GAME_EIGHTBALL && !gs->gTyping) render(true);
}

// A question to the decision model: `pcm` spoken (handed over: the job frees it), or `typed`.
static void ebAsk(int16_t *pcm, size_t samples, const String &typed) {
  ebQuestion = typed;
  ebWhy = "";
  if (demoMode) {  // the screenshots: no network
    free(pcm);
    if (!ebQuestion.length()) ebQuestion = T(S_8B_KB_EG);
    ebAnswer = 8, ebByModel = true, ebWaiting = false;
    return ebShow();
  }
  String why = gAiWhyNot();
  if (!why.length() && !notesDecideReady()) why = T(S_8B_NOT_OPENROUTER);
  bool spoken = pcm != nullptr;
  if (!why.length()) {
    String questions;
    eightball::appendQuestions(questions);
    if (notesStartDecide(pcm, samples, typed, eightball::MODEL, eightball::STATE_INTRO, questions, why)) {
      pcm = nullptr;  // the job has it
      ebWaiting = true;
      voiceBusy = true;
      Serial.printf("games: 8 ball asked %s: \"%s\"\n", eightball::MODEL, spoken ? "(spoken)" : typed.c_str());
      return ebShow();
    }
    pcm = nullptr;  // notesStartDecide freed it
  }
  free(pcm);
  ebRandom(why);
  ebShow();
}

// The round microphone button: record until a tap, then ask (as Ask does).
static void ebVoice() {
  if (notesBusy()) {  // the last question (or a note) is still on the network
    ebWhy = T(S_N_STILL_FINISHING);
    waitForLift();
    return render(false);
  }
  voiceBusy = true;
  listenHint = T(S_LISTEN_HINT);
  render(false);
  int16_t *pcm = nullptr;
  micTapPhase = 0;
  size_t samples = voiceRecord(keepListeningTouch, &pcm);
  listenHint = nullptr;
  waitForLift();
  beep(2000, 40);
  if (samples < 16000 / 2) {  // under half a second: a slip
    free(pcm);
    voiceBusy = notesBusy();
    ebWhy = samples ? T(S_TOO_SHORT_SENT) : micError();
    return render(false);
  }
  ebAsk(pcm, samples, "");
}

static void eightballTyped(const String &typed) { ebAsk(nullptr, 0, typed); }

// The decision model's reply (notesPoll(), through gamesDecideArrived()).
static void eightballArrived(const String &say, const String &heard, const String &raw) {
  if (!ebWaiting) return;  // cancelled meanwhile
  if (heard.length()) ebQuestion = heard;
  int i = say.length() ? -1 : eightball::parseChoice(raw.c_str());
  if (i < 0) {
    if (!say.length()) Serial.printf("games: 8 ball, no choice in: %s\n", raw.substring(0, 200).c_str());
    ebRandom(say.length() ? say : String(T(S_8B_NO_PICK)));
  } else {
    ebAnswer = i, ebByModel = true, ebWhy = "", ebWaiting = false;
    beep(1800, 60);
    Serial.printf("games: 8 ball, %s picked %s\n", eightball::MODEL, eightball::ANSWERS[i].key);
  }
  ebShow();
}

static void eightballOpen() {
  if (demoMode && ebAnswer < 0) ebQuestion = T(S_8B_KB_EG), ebAnswer = 8, ebByModel = true;
}

static void eightballIcon(int cx, int cy, int s) {  // the ball: a window with an 8 in it (two small rings)
  int r = s / 2, k = max(2, r / 7);
  canvas->fillCircle(cx, cy, r, INK);
  canvas->fillCircle(cx, cy, r * 56 / 100, PAPER);
  for (int t = 0; t < (s >= 50 ? 2 : 1); t++) {
    canvas->drawCircle(cx, cy - k, k - t, INK);
    canvas->drawCircle(cx, cy + k + 1, k + 1 - t, INK);
  }
}

static String eightballLine() { return ebAnswer >= 0 ? TF(S_8B_LINE_LAST, ebAnswerText(ebAnswer)) : String(T(S_8B_LINE)); }

static void drawEightball() {
  gHeader(gameName(GAME_EIGHTBALL));
  eightball::Layout L = eightball::layout(W, H, gTop());
  fdraw::measure = textW;
  eightball::ballDraw(*canvas, L.cx, L.cy, L.R, ebAnswer >= 0 && !ebWaiting ? ebAnswerText(ebAnswer) : nullptr, ebWaiting,
                      &FreeSansBold12pt7b, &FreeSansBold9pt7b, &ClockDigits120);
  int mid = L.px + L.pw / 2;
  if (ebQuestion.length()) gCentred(mid, L.questionY, &FreeSans12pt7b, "\"" + ebQuestion + "\"", L.pw, 28, 2);
  else if (ebAnswer < 0 && !ebWaiting) textCentre(mid, L.questionY, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, T(S_8B_PROMPT), L.pw).c_str());
  String note = ebWaiting ? String(T(S_8B_SHAKING))
                : ebAnswer >= 0 ? (ebByModel ? String(T(S_8B_BY_MODEL)) : ebWhy.length() ? TF(S_8B_BY_CHANCE_WHY, ebWhy.c_str()) : String(T(S_8B_BY_CHANCE)))
                                : ebWhy;
  if (note.length()) gCentred(mid, L.noteY, &FreeSans9pt7b, note, L.pw, 20, 2);
  if (ebWaiting) gButton(L.px, L.againY, L.pw, L.againH, T(S_G_CANCEL), false, ID_CANCEL);
  else {
    micButton(L.speakX, L.buttonsY, false);
    typeButton(L.typeX, L.buttonsY);
    gTarget(L.speakX - MIC_R - 6, L.buttonsY - MIC_R - 6, 2 * MIC_R + 12, 2 * MIC_R + 40, EB_SPEAK);
    gTarget(L.typeX - MIC_R - 6, L.buttonsY - MIC_R - 6, 2 * MIC_R + 12, 2 * MIC_R + 40, EB_TYPE);
    textCentre(L.speakX, L.buttonsY + MIC_R + 22, &FreeSans9pt7b, fitted(&FreeSans9pt7b, T(S_8B_SPEAK), 130).c_str());
    textCentre(L.typeX, L.buttonsY + MIC_R + 22, &FreeSans9pt7b, fitted(&FreeSans9pt7b, T(S_8B_TYPE), 130).c_str());
    if (ebAnswer >= 0) gButton(L.px, L.againY, L.pw, L.againH, T(S_8B_AGAIN), false, ID_AGAIN);
  }
}

static void actEightball(int id) {
  if (id == ID_BACK) {  // the launcher; a question on its way still lands (its answer waits here)
    gs->gGame = -1, gs->gFocusId = -1;
    return render(false);
  }
  if (id == ID_CANCEL && ebWaiting) {
    notesCancel();
    ebWaiting = false;
    ebWhy = T(S_G_CANCELLED);
    ebAnswer = -1;
    return ebShow();
  }
  if (ebWaiting) return;
  if (id == EB_SPEAK) return ebVoice();
  if (id == EB_TYPE) return gStartTyping(GAME_EIGHTBALL);
  if (id == ID_AGAIN) {
    if (ebQuestion.length()) return ebAsk(nullptr, 0, ebQuestion);
    ebRandom("");
    return ebShow();
  }
}

// OK with no ring: while thinking, Cancel; else the keyboard.
static bool eightballOk() {
  if (ebWaiting) return actEightball(ID_CANCEL), true;
  gStartTyping(GAME_EIGHTBALL);
  return true;
}

static void eightballPeek(String &s) {
  s += "8ball \"" + ebQuestion + "\"";
  if (ebWaiting) s += " (thinking)";
  else if (ebAnswer >= 0) {
    s += String(" -> ") + eightball::ANSWERS[ebAnswer].key + " (" + (ebByModel ? eightball::MODEL : "random");
    if (ebWhy.length()) s += ": " + ebWhy;
    s += ")";
  }
}
