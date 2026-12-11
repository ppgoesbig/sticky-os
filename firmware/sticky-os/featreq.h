// Fork: a Feature request note becomes an issue on the fork's GitHub repository
// (fork_featreq.ino sends it). The parts that are only text, kept apart in
// plain C++ so they are tested on a computer (test/featreq).
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

// The label the board puts on its issues. The repository's "Feature request
// agent" workflow (.github/workflows/feature-request-agent.yml) runs on it.
static const char *const FEATREQ_LABEL = "feature-request";

// Which note it is, for the board's own bookkeeping while it waits to go:
// when it was added, and its words. Changing the words gives a new key.
uint32_t featreqKey(uint32_t added, const std::string &text);

// The issue's title: the note's first line, cut at a word to 72 bytes at
// most (whole UTF-8 characters), with "..." when it was cut. Never empty.
std::string featreqTitle(const std::string &text);

// The issue's body, in Markdown: the note's words in full, the note it is
// under (`under`, "" for none), its subnotes as a list, and a last line
// saying where it came from (`version`, and `addedIso` when known).
std::string featreqBody(const std::string &text, const std::string &under, const std::vector<std::string> &subnotes,
                        const std::string &version, const std::string &addedIso);

// The JSON for POST /repos/{owner}/{name}/issues: title, body, the label.
std::string featreqRequestJson(const std::string &title, const std::string &body);

// From GitHub's answer to that POST: the new issue's number; 0 if it has none.
long featreqIssueNumber(const std::string &reply);

// "owner/name": letters, digits, '-', '_' and '.', one '/'. Anything else is
// refused, so a setting can't send the request elsewhere.
bool featreqRepoOk(const std::string &repo);

// How long to wait before trying again after `fails` failures in a row (1, 2,
// 4... minutes, an hour at most), in milliseconds. A refused token or a
// repository that isn't there (401, 403, 404, 410, 422) waits an hour at once.
uint32_t featreqRetryMs(int fails, int code);

#ifdef ARDUINO
#include <Arduino.h>
// On the board (featreq_net.cpp), on the network task: POST `json` to
// https://api.github.com/repos/<repo>/issues with `token`. The HTTP status
// (201: made), or a negative HTTPClient error; `reply` holds GitHub's answer.
int featreqPost(const String &repo, const String &token, const String &json, String &reply);
#endif
