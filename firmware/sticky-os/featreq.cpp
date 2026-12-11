#include "featreq.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

uint32_t featreqKey(uint32_t added, const std::string &text) {
  uint32_t h = 2166136261u;  // FNV-1a over the time's 4 bytes, then the words
  for (int i = 0; i < 4; i++) h = (h ^ ((added >> (8 * i)) & 0xff)) * 16777619u;
  for (unsigned char c : text) h = (h ^ c) * 16777619u;
  return h ? h : 1;
}

static std::string trimmed(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (unsigned char)s[a] <= ' ') a++;
  while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
  return s.substr(a, b - a);
}

std::string featreqTitle(const std::string &text) {
  static const size_t MAX = 72;
  std::string line = trimmed(text.substr(0, text.find('\n')));
  if (line.empty()) return "Feature request";
  if (line.size() <= MAX) return line;
  size_t cut = MAX - 3;
  while (cut > 0 && ((unsigned char)line[cut] & 0xC0) == 0x80) cut--;  // not inside a character
  size_t space = line.rfind(' ', cut);
  if (space != std::string::npos && space > MAX / 2) cut = space;
  return trimmed(line.substr(0, cut)) + "...";
}

std::string featreqBody(const std::string &text, const std::string &under, const std::vector<std::string> &subnotes,
                        const std::string &version, const std::string &addedIso) {
  std::string out = trimmed(text) + "\n";
  if (!under.empty()) out += "\nIt is a subnote of the note \"" + trimmed(under) + "\".\n";
  if (!subnotes.empty()) {
    out += "\nIts subnotes:\n\n";
    for (const std::string &s : subnotes) out += "- " + trimmed(s) + "\n";
  }
  out += "\n---\nSent from a Feature request note on the board";
  if (!version.empty()) out += " (Sticky OS " + version + ")";
  if (!addedIso.empty()) out += ", noted " + addedIso;
  return out + ".\n";
}

static std::string escaped(const std::string &s) {
  std::string out;
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') out += '\\', out += (char)c;
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else if (c < 0x20) {
      char u[8];
      snprintf(u, sizeof u, "\\u%04x", c);
      out += u;
    } else out += (char)c;
  }
  return out;
}

std::string featreqRequestJson(const std::string &title, const std::string &body) {
  return "{\"title\":\"" + escaped(title) + "\",\"body\":\"" + escaped(body) + "\",\"labels\":[\"" + FEATREQ_LABEL + "\"]}";
}

long featreqIssueNumber(const std::string &reply) {
  // The issue's own "number" comes before any nested object (its user,
  // labels, milestone): the first one at the top level is it.
  int depth = 0;
  bool inString = false;
  for (size_t i = 0; i < reply.size(); i++) {
    char c = reply[i];
    if (inString) {
      if (c == '\\') i++;
      else if (c == '"') inString = false;
      continue;
    }
    if (c == '{' || c == '[') depth++;
    else if (c == '}' || c == ']') depth--;
    else if (c == '"') {
      if (depth == 1 && reply.compare(i, 8, "\"number\"") == 0) {
        size_t at = i + 8;
        while (at < reply.size() && (reply[at] == ' ' || reply[at] == ':')) at++;
        long n = 0;
        while (at < reply.size() && reply[at] >= '0' && reply[at] <= '9') n = n * 10 + (reply[at++] - '0');
        return n;
      }
      inString = true;
    }
  }
  return 0;
}

bool featreqRepoOk(const std::string &repo) {
  size_t slash = repo.find('/');
  if (slash == std::string::npos || slash == 0 || slash + 1 >= repo.size() || repo.find('/', slash + 1) != std::string::npos) return false;
  if (repo.size() > 140 || repo.compare(slash + 1, std::string::npos, "..") == 0 || repo.compare(slash + 1, std::string::npos, ".") == 0)
    return false;
  for (char c : repo)
    if (!(isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '/')) return false;
  return true;
}

uint32_t featreqRetryMs(int fails, int code) {
  static const uint32_t MINUTE = 60000, HOUR = 60 * MINUTE;
  if (code == 401 || code == 403 || code == 404 || code == 410 || code == 422) return HOUR;
  if (fails < 1) fails = 1;
  uint32_t ms = MINUTE << (fails - 1 < 6 ? fails - 1 : 6);
  return ms < HOUR ? ms : HOUR;
}
