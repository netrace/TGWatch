#pragma once
#include <ArduinoJson.h>
#include "ActivityStore.h"

// Shared by the firmware and host tests; input schemas verified against both live feeds.
inline bool groupCall(JsonVariantConst call, bool hamthings) {
  if (hamthings) {
    const int kind=call["CallType"] | 0;
    return kind==7 || kind==11;
  }
  bool group=false, voice=false;
  for (JsonVariantConst type : call["CallTypes"].as<JsonArrayConst>()) {
    const char *s=type.as<const char*>();
    if (!s) continue;
    if (!strcmp(s,"Group")) group=true;
    if (!strcmp(s,"Voice")) voice=true;
  }
  return group && voice;
}

inline void ingestCall(ActivityStore &store, JsonVariantConst call, bool hamthings,
                       bool startup, uint32_t now, const char *callEvent="") {
  if (!groupCall(call,hamthings)) return;
  uint32_t tg=call["DestinationID"].as<uint32_t>();
  if (!ActivityStore::filter.matches(tg)) return;
  uint32_t stamp=0;
  if (hamthings) {
    stamp=call["UpdateTime"].as<uint32_t>();
    if (!stamp) stamp=call["CreationTime"].as<uint32_t>();
  } else {
    uint32_t stop=call["Stop"].as<uint32_t>();
    uint32_t start=call["Start"].as<uint32_t>();
    const char *event=call["Event"] | "";
    // Start/stop and startup history keep source time. Only an actual live
    // in-progress update is evidence of continued activity after Start.
    if (stop) stamp=stop;
    else if (!startup && !strcmp(event,"Session-Update") && start && start<=now) stamp=now;
    else stamp=start;
  }
  // Small source clock skew is tolerated, but never a timestamp far in the future.
  if (stamp>now && stamp-now<=5) stamp=now;
  const char *callsign=call["SourceCall"] | "";
  const char *via=hamthings?(call["RepeaterCall"] | ""):(call["LinkCall"] | "");
  if (!*via) via=call["LinkName"] | "";
  bool transmitting=false;
  uint32_t started=call[hamthings?"CreationTime":"Start"].as<uint32_t>();
  if (!startup) {
    if (hamthings) {
      const bool finalEvent=!strcmp(callEvent,"Final") || !strcmp(callEvent,"final");
      const bool ended=!call["State"].isNull() && call["State"].as<int>()<=2;
      transmitting=!finalEvent && !ended && (!strcmp(callEvent,"Intermediate") ||
                    (!call["State"].isNull() && call["State"].as<int>()>2));
    } else {
      const char *event=call["Event"] | "";
      transmitting=!call["Stop"].as<uint32_t>() &&
        (!strcmp(event,"Session-Start") || !strcmp(event,"Session-Update"));
    }
  }
  store.add(tg,stamp,now,callsign,call["DestinationName"] | "",via,transmitting,started);
}
