#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

class TalkgroupFilter {
public:
  static constexpr size_t MAX_FAVORITES=32;
  bool favorites=false;
  uint32_t prefix=0;
  uint32_t ids[MAX_FAVORITES]={};
  size_t count=0;
  bool all() const { return favorites?count==0:prefix==0; }

  bool matches(uint32_t id) const {
    if (!id) return false;
    if (all()) return true;
    if (favorites) {
      for (size_t i=0;i<count;++i) if (ids[i]==id) return true;
      return false;
    }
    while (id>prefix) id/=10;
    return id==prefix;
  }
  // Validate into a temporary value: invalid input leaves the active filter intact.
  bool set(const char *mode,const char *value) {
    if (!mode || !value) return false;
    TalkgroupFilter next;
    next.favorites=!strcmp(mode,"favorites");
    if (!next.favorites && strcmp(mode,"prefix")) return false;
    const char *p=value;
    while (*p==' ' || *p=='\t' || *p=='\n' || *p=='\r') ++p;
    if (!*p) { *this=next; return true; }
    while (*p) {
      while (*p==' ' || *p=='\t' || *p=='\n' || *p=='\r') ++p;
      if (!*p || *p<'1' || *p>'9') return false;
      uint32_t id=0;
      while (*p>='0' && *p<='9') {
        uint32_t digit=*p++-'0';
        if (id>(UINT32_MAX-digit)/10) return false;
        id=id*10+digit;
      }
      while (*p==' ' || *p=='\t' || *p=='\n' || *p=='\r') ++p;
      if (!next.favorites) {
        if (*p) return false;
        next.prefix=id; *this=next; return true;
      }
      bool duplicate=false;
      for (size_t i=0;i<next.count;++i) if (next.ids[i]==id) duplicate=true;
      if (!duplicate) {
        if (next.count==MAX_FAVORITES) return false;
        next.ids[next.count++]=id;
      }
      if (!*p) break;
      if (*p++!=',') return false;
      if (!*p) return false;
    }
    if (!next.count) return false;
    *this=next; return true;
  }
};
