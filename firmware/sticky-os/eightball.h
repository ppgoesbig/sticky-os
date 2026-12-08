// The 8 Ball game's answers, and how a decision model picks one (games.ino draws it).
//
// You ask a yes-or-no question; one of ten answers comes back, as from a
// fortune-telling 8 ball: five lean yes, two can't say, three lean no. When
// the AI service is OpenRouter, a decision model (games.eightball_model,
// liquid/d1.3-ultra) picks the answer: it gets the question as its
// state and one "choice" question whose options are these ten, each with a
// line on when it fits. Its reply names the key it chose. Anywhere else, or
// when that call fails, the board picks one at random, like the real thing.
//
// Plain C++ with no Arduino in it, so the test (firmware/test/eightball) can
// build it on a computer. The words on the screen are in the i18n tables
// (S_8B_A0 ... S_8B_A9, in this order); the keys and lines here are only
// for the model, in English.
#pragma once
#include <stdint.h>
#include <string.h>

namespace eightball {

enum Kind : uint8_t { YES, MAYBE, NO };

struct Answer {
  const char *key;        // what the model answers with
  Kind kind;
  const char *criterion;  // when this answer fits, for the model
};

static const int COUNT = 10;
static const Answer ANSWERS[COUNT] = {
    {"absolutely_yes", YES, "A clear, confident yes: the question has an obvious happy answer."},
    {"stars_say_yes", YES, "Yes, said with a touch of mystery: hopes, luck, love or the future."},
    {"count_on_it", YES, "Yes about something the person can rely on or plan around."},
    {"looks_good", YES, "A friendly yes for an everyday plan or choice that sounds sensible."},
    {"probably_yes", YES, "Likely yes, but not certain: things that could still go either way."},
    {"ask_again", MAYBE, "Can't tell: the question is unclear, not a yes-or-no question, or too soon to know."},
    {"hard_to_say", MAYBE, "Truly uncertain: a coin toss, or the answer depends on things nobody knows yet."},
    {"not_likely", NO, "Probably not: unlikely, but not impossible."},
    {"wouldnt_bet", NO, "A doubtful no for a risky plan, a long shot or a wager."},
    {"no_way", NO, "A firm no: a bad idea, impossible, or clearly not going to happen."},
};

// The decision model, on OpenRouter (LiquidAI's d1.3-ultra), and the name of its one question.
static const char *const MODEL = "liquid/d1.3-ultra";
static const char *const QUESTION = "ball";
// What the model is told before the words: the state it decides on.
static const char *const STATE_INTRO =
    "Someone is playing with a fortune-telling 8 ball, a toy that answers yes-or-no questions. "
    "Pick the answer that fits their question best; keep it light. Their question (speech turned into text, so it may "
    "have small errors): ";

// The request's "questions": one choice, its options the ten keys, each with when it fits.
// Any string with += (Arduino's String, std::string). The texts here hold no quotes or backslashes.
template <class Str> void appendQuestions(Str &out) {
  out += "{\"";
  out += QUESTION;
  out += "\":{\"type\":\"choice\",\"instructions\":\"Which answer should the 8 ball give to this question?\",\"criteria\":{";
  for (int i = 0; i < COUNT; i++) {
    if (i) out += ",";
    out += "\"";
    out += ANSWERS[i].key;
    out += "\":\"";
    out += ANSWERS[i].criterion;
    out += "\"";
  }
  out += "}}}";
}

// The answer with this key (the first `n` bytes of `s`), or -1.
static inline int keyIndex(const char *s, size_t n) {
  for (int i = 0; i < COUNT; i++)
    if (strlen(ANSWERS[i].key) == n && !strncmp(ANSWERS[i].key, s, n)) return i;
  return -1;
}

// The answer a Decisions API reply chose ({"answers":{"ball":{"type":"choice","choice":"no_way",...}}}),
// or -1: an error, a refusal, or a key that isn't one of ours.
static inline int parseChoice(const char *reply) {
  if (!reply || !strstr(reply, "\"answers\"")) return -1;
  const char *at = strstr(reply, "\"choice\"");
  // "type":"choice" comes first: skip it, to the field named choice (a name followed by a colon).
  while (at) {
    const char *p = at + 8;
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    if (*p == ':') {
      p++;
      while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
      if (*p != '"') return -1;
      const char *end = strchr(++p, '"');
      return end ? keyIndex(p, end - p) : -1;
    }
    at = strstr(p, "\"choice\"");
  }
  return -1;
}

}  // namespace eightball
