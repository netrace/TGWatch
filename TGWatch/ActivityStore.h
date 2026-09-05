#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "TalkgroupFilter.h"

struct Talkgroup {
  uint32_t id = 0;
  uint32_t last = 0;
  bool transmitting = false;
  uint32_t started = 0;
  char call[20] = {};
  char name[36] = {};
  char via[40] = {};
};

class ActivityStore {
public:
  inline static TalkgroupFilter filter;
  static constexpr size_t CAPACITY = 128;
  static constexpr uint32_t WINDOW = 60;
  Talkgroup rows[CAPACITY] = {};
  bool overflow = false;

  static bool italian(uint32_t id) {
    while (id > 999) id /= 10;
    return id == 222;
  }
  static bool recent(uint32_t stamp, uint32_t now) {
    return stamp && stamp <= now && now - stamp < WINDOW;
  }
  static bool live(const Talkgroup &r, uint32_t now) {
    return r.transmitting && r.last<=now && now-r.last<300;
  }
  void clearLive() { for (auto &r:rows) r.transmitting=false; }
  void prune(uint32_t now) {
    for (auto &r : rows) if (r.id && !live(r,now) && !recent(r.last, now)) r = Talkgroup{};
  }
  void add(uint32_t id, uint32_t stamp, uint32_t now, const char *call, const char *name, const char *via="", bool transmitting=false, uint32_t started=0) {
    if (!filter.matches(id) || !recent(stamp, now)) return;
    Talkgroup *slot = nullptr;
    for (auto &r : rows) if (r.id == id) { slot = &r; break; }
    if (slot && slot->started && started && started<slot->started) return;
    if (slot && stamp < slot->last) return; // reordered / replayed frames cannot rewind activity
    if (!slot) {
      for (auto &r : rows) if (!r.id || (!live(r,now) && !recent(r.last, now))) { slot = &r; break; }
    }
    if (!slot) {
      overflow = true;
      slot = &rows[0];
      for (auto &r : rows) if (r.last < slot->last) slot = &r;
      if (stamp <= slot->last) return;
    }
    if (slot->id != id) *slot = Talkgroup{};
    slot->id = id;
    // An end event wins over a duplicate start carrying the same timestamp.
    bool endedDuplicate=slot->started && slot->started==started && !slot->transmitting && slot->last==stamp;
    slot->last = stamp;
    slot->transmitting = transmitting && !endedDuplicate;
    slot->started = started;
    copy(slot->call, sizeof(slot->call), call);
    copy(slot->via, sizeof(slot->via), via);
    if (name && *name) copy(slot->name, sizeof(slot->name), name);
  }
  size_t sorted(const Talkgroup **out, uint32_t now) const {
    size_t n = 0;
    for (const auto &r : rows) if (r.id && (live(r,now) || recent(r.last, now))) {
      size_t at = n;
      while (at && (live(r,now)>live(*out[at-1],now) ||
             (live(r,now)==live(*out[at-1],now) &&
              (out[at-1]->last < r.last ||
               (out[at-1]->last == r.last && out[at-1]->id > r.id))))) {
        out[at] = out[at-1]; --at;
      }
      out[at] = &r; ++n;
    }
    return n;
  }
private:
  static void copy(char *dest, size_t size, const char *src) {
    size_t i=0;
    if (src) for (; i+1<size && src[i]; ++i) {
      unsigned char c=src[i]; dest[i]=(c>=32 && c<127) ? c : ' ';
    }
    dest[i]=0;
  }
};
