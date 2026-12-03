// Fork: Articles, fetched from a GitHub folder (fork_articles.ino draws and
// stores them; Books' reader shows them).
//
// Settings (setup app, its "articles" group):
//   articles.source   the folder: https://github.com/<owner>/<repo>/tree/<branch>/<folder>,
//                     or https://github.com/<owner>/<repo> (its top, default branch),
//                     or <owner>/<repo>/<folder> (default branch)
//   articles.token    a GitHub token that can read that repository's contents
//                     (a fine-grained one, read-only); empty for a public one
//
// Get new articles lists the folder (GitHub's contents API: one request),
// then fetches each readable file it hasn't got yet (one request each, the
// file's own bytes), one at a time into PSRAM, never more than
// ARTICLE_MAX_BYTES. GitHub answers 60 requests an hour without a token.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

static const uint32_t ARTICLE_MAX_BYTES = 3u << 20;  // a file bigger than this is skipped
static const int ARTICLE_MAX_FILES = 60;              // listed from the folder at most
static const size_t ARTICLE_LIST_MAX = 96 * 1024;     // the folder's listing, bytes

struct ArticleSource {
  std::string owner, repo, ref, path;  // ref "": the default branch; path "": the top
};

struct ArticleRemote {
  std::string name;  // "wellbeing-and-ai-use.md": the file's name in the folder
  std::string sha;   // GitHub's blob sha: a changed file has a new one
  uint32_t size = 0;
};

// The articles.source setting; false when it isn't one of the shapes above.
bool articlesSourceParse(const char *setting, ArticleSource &out);

// GitHub's listing of a folder (a JSON array of entries) into `out`: its
// files that Books can read (ebook.h's formats), with a name safe on the
// card, ARTICLE_MAX_FILES at most. False when it isn't a listing.
bool articlesParseListing(const char *json, size_t n, std::vector<ArticleRemote> &out);

// A file name the card can take as it is: no slashes, no leading dot, no
// control characters, none of FAT's  \ : * ? " < > |, 120 bytes at most.
bool articlesSafeName(const char *name);

// The API's addresses: the folder, and one file in it.
std::string articlesListUrl(const ArticleSource &s);
std::string articlesFileUrl(const ArticleSource &s, const std::string &name);

#ifdef ARDUINO
#include <Arduino.h>
// On the network task. The listing; false with a short reason for the screen.
bool articlesList(const ArticleSource &s, std::vector<ArticleRemote> &out, String &why);
// One file into a new PSRAM buffer (*buf, *len; free() it); false with a reason.
bool articlesDownload(const ArticleSource &s, const ArticleRemote &f, uint8_t **buf, size_t *len, String &why);
#endif
