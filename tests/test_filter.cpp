#include <cassert>
#include <iostream>
#include <string>
#include "ActivityStore.h"
#include "FeedParser.h"
int main() {
  TalkgroupFilter f;
  assert(f.all() && f.matches(222) && f.matches(91) && !f.matches(0));
  assert(f.set("prefix","222") && f.matches(22261) && !f.matches(91));
  assert(f.set("prefix","9") && f.matches(91) && f.matches(999) && !f.matches(222));
  assert(f.set("favorites"," 91, 22261,91, 4294967295 "));
  assert(f.count==3 && f.matches(91) && f.matches(22261) && !f.matches(222610));
  for (auto bad:{"0", "01", "-1", "1,", "1,,2", "4294967296", "1;2", "1, x", "1,   "}) {
    assert(!f.set("favorites",bad)); assert(f.count==3 && f.matches(91));
  }
  assert(!f.set("prefix","222,91") && !f.set("other","222"));
  assert(f.set("prefix","  \t") && f.all() && f.matches(3100));
  assert(f.set("favorites","") && f.all() && f.matches(91));
  std::string ids;
  for (int i=1;i<=32;++i) { if(i>1)ids+=","; ids+=std::to_string(i); }
  assert(f.set("favorites",ids.c_str()));
  assert(!f.set("favorites",(ids+",33").c_str()));
  ActivityStore::filter=f;
  ActivityStore store; JsonDocument d;
  deserializeJson(d,R"({"CallType":7,"DestinationID":9,"CreationTime":1800000000})");
  ingestCall(store,d.as<JsonVariantConst>(),true,false,1800000000,"Intermediate");
  const Talkgroup *out[128]; assert(store.sorted(out,1800000000)==1);
  d["DestinationID"]=222; ingestCall(store,d.as<JsonVariantConst>(),true,false,1800000000);
  assert(store.sorted(out,1800000000)==1);
  assert(ActivityStore::filter.set("prefix","91"));
  deserializeJson(d,R"({"CallTypes":["Group","Voice"],"DestinationID":91,"Start":1800000000,"Stop":0,"Event":"Session-Start"})");
  ingestCall(store,d.as<JsonVariantConst>(),false,false,1800000000);
  assert(store.sorted(out,1800000000)==2);
  std::cout<<"PASS prefix, exact favorites, duplicates, validation, overflow, limit, both feeds\n";
}
