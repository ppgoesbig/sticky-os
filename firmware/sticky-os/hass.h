// Fork: Home Assistant, through its REST API (hass.cpp, homeapp.ino).
// Settings (setup app, its "ha" group): ha.url (http://homeassistant.local:8123,
// or your https address), ha.token (a long-lived access token: your HA profile,
// Security) and ha.entities (up to HASS_MAX entity ids, comma separated:
// sensor.living_room_temperature, light.desk, switch.kettle).
#pragma once
#include <Arduino.h>

static const int HASS_MAX = 8;

struct HassEntity {
  char id[64];     // light.desk
  char name[40];   // its friendly_name, or the id
  char state[24];  // "on", "21.5", "unavailable"
  char unit[8];    // "°C", "%", ""
};

struct HassBoard {
  HassEntity e[HASS_MAX];
  int n = 0;
  time_t at = 0;  // when it was read
  bool ok = false;
};

bool hassConfigured();  // ha.url, ha.token and at least one entity
int hassEntityIds(char ids[][64], int max);  // ha.entities, split
bool hassFetch(HassBoard &out, String &error);  // every entity's state
bool hassToggle(const char *entityId, String &error);  // light, switch, fan, input_boolean... : homeassistant.toggle
bool hassToggleable(const char *entityId);  // its domain can be toggled
