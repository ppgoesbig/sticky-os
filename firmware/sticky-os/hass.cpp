#include "hass.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "config.h"
#include "i18n.h"
#include "json.h"
#include "net.h"
#include "ota.h"

bool hassConfigured() {
  char ids[HASS_MAX][64];
  return cfg::str("ha.url").length() && cfg::str("ha.token").length() && hassEntityIds(ids, HASS_MAX) > 0;
}

int hassEntityIds(char ids[][64], int max) {
  String all = cfg::str("ha.entities");
  int n = 0, from = 0;
  while (from < (int)all.length() && n < max) {
    int comma = all.indexOf(',', from);
    if (comma < 0) comma = all.length();
    String id = all.substring(from, comma);
    id.trim();
    if (id.indexOf('.') > 0 && id.length() < 64) strlcpy(ids[n++], id.c_str(), 64);
    from = comma + 1;
  }
  return n;
}

bool hassToggleable(const char *id) {
  static const char *const DOMAINS[] = {"light.", "switch.", "fan.", "input_boolean.", "automation.", "script.", "scene."};
  for (const char *d : DOMAINS)
    if (!strncmp(id, d, strlen(d))) return true;
  return false;
}

// One request to Home Assistant. http:// for a server on your own network, or https://.
static int hassRequest(const char *method, const String &path, const String &payload, String &body) {
  String base = cfg::str("ha.url");
  while (base.endsWith("/")) base.remove(base.length() - 1);
  String url = base + path;
  bool tlsOn = url.startsWith("https://");
  NetTls *use = tlsOn ? new NetTls() : nullptr;
  WiFiClientSecure tls;
  WiFiClient plain;
  if (tlsOn) {
    netTrust(tls, true);  // your own CA (mqtt.ca) when set, else the public ones
    tls.setTimeout(10000);
  }
  HTTPClient http;
  http.setTimeout(10000);
  http.setConnectTimeout(5000);
  http.setUserAgent(String("sticky-os/") + updVersion());
  bool begun = tlsOn ? http.begin(tls, url) : http.begin(plain, url);
  int status = HTTPC_ERROR_CONNECTION_REFUSED;
  if (begun) {
    http.addHeader("Authorization", "Bearer " + cfg::str("ha.token"));
    http.addHeader("Content-Type", "application/json");
    status = !strcmp(method, "POST") ? http.POST(payload) : http.GET();
    if (status == 200 && !netReadBody(http, body, 16384)) status = NET_ERR_BAD_BODY;
    http.end();
  }
  delete use;
  return status;
}

bool hassFetch(HassBoard &out, String &error) {
  error = "";
  memset(&out, 0, sizeof out);  // no temporary on the network task's stack
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  char ids[HASS_MAX][64];
  int n = hassEntityIds(ids, HASS_MAX);
  int got = 0;
  for (int i = 0; i < n; i++) {
    HassEntity &e = out.e[out.n++];
    strlcpy(e.id, ids[i], sizeof e.id);
    strlcpy(e.name, ids[i], sizeof e.name);
    strlcpy(e.state, "?", sizeof e.state);
    e.unit[0] = 0;
    String body;
    int status = hassRequest("GET", String("/api/states/") + ids[i], "", body);
    if (status != 200) {
      Serial.printf("hass: %s: %d\n", ids[i], status);
      if (status == 401 || status == 403 || status < 0) {  // the whole server: no use asking for the rest
        error = netFailText("Home Assistant", status, "token");
        break;
      }
      continue;
    }
    String name = jsonString(body, "friendly_name"), state = jsonString(body, "state"), unit = jsonString(body, "unit_of_measurement");
    if (name.length()) strlcpy(e.name, name.c_str(), sizeof e.name);
    strlcpy(e.state, state.c_str(), sizeof e.state);
    strlcpy(e.unit, unit.c_str(), sizeof e.unit);
    got++;
  }
  out.at = time(nullptr);
  out.ok = got > 0;
  if (!got && !error.length()) error = netFailText("Home Assistant", -1, "token");
  Serial.printf("hass: %d of %d entities read\n", got, n);
  return out.ok;
}

bool hassToggle(const char *id, String &error) {
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  String body;
  int status = hassRequest("POST", "/api/services/homeassistant/toggle", String("{\"entity_id\":") + jsonEscape(id) + "}", body);
  Serial.printf("hass: toggle %s: %d\n", id, status);
  if (status != 200) return error = netFailText("Home Assistant", status, "token"), false;
  return true;
}
