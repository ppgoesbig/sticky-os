// Fork: the one request that files a Feature request note as a GitHub issue
// (featreq.h; fork_featreq.ino decides when). Runs on the network task.
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "featreq.h"
#include "net.h"
#include "ota.h"

int featreqPost(const String &repo, const String &token, const String &json, String &reply) {
  reply = "";
  NetTls use;
  WiFiClientSecure tls;
  netTrust(tls, false);  // GitHub: the public CAs, and the 8 s handshake
  tls.setTimeout(20000);
  HTTPClient http;
  http.setTimeout(20000);
  http.setConnectTimeout(NET_CONNECT_MS);
  http.setUserAgent(String("sticky-os/") + updVersion());
  if (!http.begin(tls, "https://api.github.com/repos/" + repo + "/issues")) return HTTPC_ERROR_CONNECTION_REFUSED;
  http.addHeader("Authorization", "Bearer " + token);
  http.addHeader("Accept", "application/vnd.github+json");
  http.addHeader("X-GitHub-Api-Version", "2022-11-28");
  http.addHeader("Content-Type", "application/json");
  int code = http.POST((uint8_t *)json.c_str(), json.length());
  // The new issue's JSON runs to a few KB; 201 counts even if it can't be read.
  if (code > 0 && !netReadBody(http, reply, 65536)) reply = "";
  http.end();
  return code;
}
