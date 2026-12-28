// Fork: is the AI's tidied dictation still what was said? A small model can
// answer the words, add to them or drop half of them; then the words stay as
// heard. Tested on a computer: firmware/test/voicewave.
#pragma once
#include <ctype.h>
#include <algorithm>
#include <string>
#include <vector>

static const int DICTATION_MIN_WORDS = 4;  // fewer: nothing worth a second request

static inline std::vector<std::string> dictationWords(const char *s) {
  std::vector<std::string> words;
  std::string w;
  for (;; s++) {
    unsigned char c = *s;
    if (c >= 0x80 || isalnum(c)) w += c < 0x80 ? (char)tolower(c) : (char)c;
    else if (c != '\'' && !w.empty()) words.push_back(w), w.clear();
    if (!c) return words;
  }
}

// At least 4 of 5 of its words were said, and at least 2 of 5 of what was said is still there.
static inline bool dictationKept(const char *heard, const char *tidied) {
  std::vector<std::string> said = dictationWords(heard), now = dictationWords(tidied);
  if (now.empty() || now.size() > said.size() + 2) return false;
  size_t known = 0;
  for (const std::string &w : now) known += std::find(said.begin(), said.end(), w) != said.end();
  return known * 5 >= now.size() * 4 && now.size() * 5 >= said.size() * 2;
}
