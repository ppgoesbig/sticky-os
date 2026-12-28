#include "today.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "config.h"
#include "i18n.h"
#include "json.h"
#include "net.h"
#include "ota.h"

static const char *const WHO = "Today Timer";

static String todayServer() {
  String url = cfg::str("today.url");
  while (url.endsWith("/")) url.remove(url.length() - 1);
  if (url.length()) return url;
  String owner = updRepo();
  owner = owner.substring(0, owner.indexOf('/'));
  owner.toLowerCase();
  return "https://today." + owner + ".workers.dev";
}

// One request. The server answers in lines when it's asked for plain text (todayplan.h).
static int todayRequest(const char *method, const String &path, const String &token, const String &payload, String &body) {
  String url = todayServer() + path;
  bool tlsOn = url.startsWith("https://");
  NetTls *use = tlsOn ? new NetTls() : nullptr;
  WiFiClientSecure tls;
  WiFiClient plain;
  if (tlsOn) {
    netTrust(tls, false);
    tls.setTimeout(10000);
  }
  HTTPClient http;
  http.setTimeout(10000);
  http.setConnectTimeout(NET_CONNECT_MS);
  http.setUserAgent(String("sticky-os/") + updVersion());
  bool begun = tlsOn ? http.begin(tls, url) : http.begin(plain, url);
  int status = HTTPC_ERROR_CONNECTION_REFUSED;
  if (begun) {
    http.addHeader("Accept", "text/plain");
    if (token.length()) http.addHeader("Authorization", "Bearer " + token);
    if (payload.length()) http.addHeader("Content-Type", "application/json");
    status = !strcmp(method, "POST") ? http.POST(payload) : http.GET();
    if (status == 200 && !netReadBody(http, body, 16384)) status = NET_ERR_BAD_BODY;
    http.end();
  }
  delete use;
  return status;
}

// The value of a "key value" line.
static String lineValue(const String &body, const char *key) {
  String look = String(key) + " ";
  int at = body.startsWith(look) ? 0 : body.indexOf("\n" + look);
  if (at < 0) return "";
  at += (at ? 1 : 0) + look.length();
  int end = body.indexOf('\n', at);
  String v = body.substring(at, end < 0 ? body.length() : end);
  v.trim();
  return v;
}

static bool saveToken(const String &token) {
  String json = "\"" + token + "\"", err;
  pj::Val val;
  bool ok = pj::parse(json.c_str(), json.length(), val) && cfg::setInPlace("today.token", val, err);
  if (!ok) Serial.printf("today: the link wasn't saved: %s\n", err.c_str());
  return ok;
}

bool todayLinked() { return cfg::str("today.token").length() > 0; }

bool todayForget() { return saveToken(""); }

static TodayAnswer dayAnswer(int status, const String &body, dayplan::Day &out, String &error) {
  if (status == 204) return TODAY_SAME;
  if (status == 401) return TODAY_UNLINKED;
  if (status == 409) return TODAY_LATE;
  if (status == 404) {  // nothing planned yet, ever
    memset(&out, 0, sizeof out);
    return TODAY_NEW;
  }
  if (status == 200 && !dayplan::parse(body.c_str(), out)) status = NET_ERR_BAD_BODY;
  if (status == 200) return TODAY_NEW;
  return error = netFailText(WHO, status, "token"), TODAY_FAILED;
}

TodayAnswer todayFetch(const char *since, dayplan::Day &out, String &error) {
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), TODAY_FAILED;
  String body, path = "/v1/day";
  if (since[0]) path += String("?since=") + since;
  int status = todayRequest("GET", path, cfg::str("today.token"), "", body);
  if (status != 204) Serial.printf("today: the day: %d, %u bytes\n", status, (unsigned)body.length());
  return dayAnswer(status, body, out, error);
}

TodayAnswer todayDone(const char *id, const char *date, double minute, dayplan::Day &out, String &error) {
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), TODAY_FAILED;
  String body, payload = String("{\"id\":") + jsonEscape(id) + ",\"date\":\"" + date + "\",\"minute\":" + String(minute, 2) + "}";
  int status = todayRequest("POST", "/v1/done", cfg::str("today.token"), payload, body);
  Serial.printf("today: done: %d\n", status);
  return dayAnswer(status, body, out, error);
}

bool todayLinkStart(TodayLink &link, String &error) {
  memset(&link, 0, sizeof link);
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  String body;
  int status = todayRequest("POST", "/v1/link", "", "{\"kind\":\"sticky\",\"name\":\"Sticky\"}", body);
  String code = lineValue(body, "code"), secret = lineValue(body, "secret");
  long seconds = lineValue(body, "seconds").toInt();
  if (status == 200 && (code.length() != 4 || !secret.length() || secret.length() >= sizeof link.secret || seconds < 30)) status = NET_ERR_BAD_BODY;
  Serial.printf("today: a code to link with: %d\n", status);
  if (status != 200) return error = netFailText(WHO, status, "token"), false;
  strlcpy(link.code, code.c_str(), sizeof link.code);
  strlcpy(link.secret, secret.c_str(), sizeof link.secret);
  link.until = millis() + (uint32_t)min(seconds, 3600L) * 1000UL;
  return true;
}

TodayAnswer todayLinkCheck(const TodayLink &link, String &error) {
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), TODAY_FAILED;
  String body;
  int status = todayRequest("GET", String("/v1/link/") + link.code, link.secret, "", body);
  if (status != 200) return error = netFailText(WHO, status, "token"), TODAY_FAILED;
  String token = lineValue(body, "linked");
  if (token.length()) {
    Serial.println("today: linked");
    return saveToken(token) ? TODAY_NEW : TODAY_FAILED;
  }
  return body.startsWith("waiting") ? TODAY_SAME : TODAY_UNLINKED;
}
