// Fork: Articles, sent from a phone (fork_articles.ino draws and stores
// them; Books' reader shows them).
//
// The Articles app shows a QR code. It opens the board's own page (the
// Files over WiFi server, fork_files.ino, behind its PIN): paste a link, or
// pick a file. A link is fetched on the network task through Jina Reader
// (https://r.jina.ai/<link>, free, no key), which answers with the page's
// article as Markdown: "Title: ...", "URL Source: ...", then the text. When
// Jina can't, the page itself is kept as HTML (Books reads that too). Either
// way it goes into PSRAM, ARTICLE_MAX_BYTES at most, and the loop writes it
// to the card's articles folder.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

static const uint32_t ARTICLE_MAX_BYTES = 2u << 20;  // a page bigger than this is refused
static const int ARTICLE_QUEUE_MAX = 8;              // links waiting at once

// A link worth fetching: http(s)://, a host, no spaces or control
// characters, 1000 bytes at most. Surrounding spaces are trimmed into `out`.
bool articlesLinkOk(const char *link, std::string &out);

// Jina Reader's address for a link.
std::string articlesReaderUrl(const std::string &link);

// The title in Jina's reply ("Title: ..." in its first lines), or "".
std::string articlesReplyTitle(const char *text, size_t n);

// A file name for an article: its title made safe for the card (no
// \ / : * ? " < > |, no leading dot, 80 bytes at most, cut on a character),
// else the link's host and path; then `ext` (".md", ".html").
std::string articlesFileName(const std::string &title, const std::string &link, const char *ext);

// A file name the card can take as it is.
bool articlesSafeName(const char *name);

#ifdef ARDUINO
#include <Arduino.h>
// On the network task: the link's article into a new PSRAM buffer (*buf,
// *len: free() it), and the name to save it under. False with a short reason.
bool articlesFetchLink(const std::string &link, uint8_t **buf, size_t *len, std::string &name, String &why);
#endif
