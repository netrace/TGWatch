#include <cassert>
#include <iostream>
#include <fstream>
#include "ActivityStore.h"
#include "FeedParser.h"

int main(int argc,char **argv) {
  assert(ActivityStore::filter.set("prefix","222"));
  const uint32_t now=1800000000;
  ActivityStore s;
  assert(s.italian(222)); assert(s.italian(2229)); assert(s.italian(2221234));
  assert(s.italian(2229999999U));
  assert(!s.italian(22)); assert(!s.italian(1222)); assert(!s.italian(223)); assert(!s.italian(0));
  assert(s.recent(now-59,now)); assert(!s.recent(now-60,now));
  assert(!s.recent(now+1,now));
  s.add(222,now-20,now,"IZ0AAA","Italia");
  s.add(222,now-10,now,"IZ0BBB","Italia");
  s.add(222,now-15,now,"IZ0OLD","Italia");
  s.add(2221,now-5,now,"IZ1AAA","");
  s.add(3100,now,now,"N0AAA","");
  const Talkgroup *out[ActivityStore::CAPACITY];
  assert(s.sorted(out,now)==2); assert(out[0]->id==2221);
  assert(out[1]->last==now-10); assert(!strcmp(out[1]->call,"IZ0BBB"));
  s.prune(now+175); assert(s.sorted(out,now+175)==0);
  std::cout<<"PASS prefix, expiry boundary, deduplication, ordering, stale frames\n";

  ActivityStore ht,bm;
  JsonDocument d;
  deserializeJson(d,R"({"CallType":7,"DestinationID":22261,"CreationTime":1799999700,"UpdateTime":1799999990,"SourceCall":"TEST"})");
  ingestCall(ht,d.as<JsonVariantConst>(),true,false,now);
  assert(ht.sorted(out,now)==1 && out[0]->last==now-10);
  d["CallType"]=5; d["DestinationID"]=2221234;
  ingestCall(ht,d.as<JsonVariantConst>(),true,false,now); assert(ht.sorted(out,now)==1);
  deserializeJson(d,R"({"CallTypes":["Voice","Call"],"DestinationID":2221234,"Start":1799999995,"Stop":0,"Event":"Session-Start"})");
  ingestCall(bm,d.as<JsonVariantConst>(),false,false,now); assert(bm.sorted(out,now)==0);
  d["CallTypes"].to<JsonArray>().add("Group"); d["CallTypes"].as<JsonArray>().add("Voice");
  d["DestinationID"]=222;
  ingestCall(bm,d.as<JsonVariantConst>(),false,false,now); assert(bm.sorted(out,now)==1);
  d["Start"]=now-600; d["DestinationID"]=2222;
  ingestCall(bm,d.as<JsonVariantConst>(),false,true,now); assert(bm.sorted(out,now)==1);
  d["Event"]="Session-Update";
  ingestCall(bm,d.as<JsonVariantConst>(),false,false,now); assert(bm.sorted(out,now)==2);
  assert(out[0]->id==2222 && out[0]->last==now);
  d["Stop"]=now-181; d["DestinationID"]=2223; d["Event"]="Session-Stop";
  ingestCall(bm,d.as<JsonVariantConst>(),false,false,now); assert(bm.sorted(out,now)==2);
  d["Stop"]=now+600; ingestCall(bm,d.as<JsonVariantConst>(),false,false,now); assert(bm.sorted(out,now)==2);
  std::cout<<"PASS both schemas, private-call rejection, live update vs history, future timestamps\n";

  ActivityStore routes;
  deserializeJson(d,R"({"CallType":7,"DestinationID":22261,"UpdateTime":1799999990,"SourceCall":"IU0TEST","RepeaterCall":"IR0NODE","LinkName":"OpenBridge","DestinationName":"Abruzzo"})");
  ingestCall(routes,d.as<JsonVariantConst>(),true,false,now);
  assert(routes.sorted(out,now)==1);
  assert(!strcmp(out[0]->call,"IU0TEST") && !strcmp(out[0]->via,"IR0NODE"));
  assert(!strcmp(out[0]->name,"Abruzzo"));
  deserializeJson(d,R"({"CallTypes":["Group","Voice"],"DestinationID":222,"Start":1799999995,"Stop":0,"SourceCall":"IU1TEST","LinkCall":"IR1NODE","LinkName":"MMDVM Host"})");
  ingestCall(routes,d.as<JsonVariantConst>(),false,false,now);
  assert(routes.sorted(out,now)==2);
  assert(!strcmp(out[0]->call,"IU1TEST") && !strcmp(out[0]->via,"IR1NODE"));
  d["Start"]=now; d["LinkCall"]=""; d["SourceCall"]="";
  ingestCall(routes,d.as<JsonVariantConst>(),false,false,now);
  routes.sorted(out,now);
  assert(!strcmp(out[0]->via,"MMDVM Host") && !out[0]->call[0]);
  std::cout<<"PASS source callsign separated from via, both network schemas and fallback\n";

  ActivityStore capacity;
  ActivityStore ordering;
  ordering.add(2221,now,now,"RECENT","");
  ordering.add(2222,now-20,now,"TX1","","",true,now-20);
  ordering.add(2223,now-10,now,"TX2","","",true,now-10);
  assert(ordering.sorted(out,now)==3);
  assert(out[0]->id==2223 && out[1]->id==2222 && out[2]->id==2221);
  ordering.add(2223,now+1,now+1,"TX2","","",false,now-10);
  ordering.sorted(out,now+1);
  assert(out[0]->id==2222 && out[1]->id==2223 && out[2]->id==2221);
  std::cout<<"PASS live calls first, newest within each group, stop reorders row\n";
  ActivityStore liveHt,liveBm;
  deserializeJson(d,R"({"CallType":7,"DestinationID":222,"CreationTime":1800000000,"UpdateTime":1800000000})");
  ingestCall(liveHt,d.as<JsonVariantConst>(),true,false,now,"Intermediate");
  assert(liveHt.sorted(out,now)==1 && ActivityStore::live(*out[0],now));
  liveHt.prune(now+61);
  assert(liveHt.sorted(out,now+61)==1 && ActivityStore::live(*out[0],now+61));
  d["UpdateTime"]=now+62; d["State"]=2;
  ingestCall(liveHt,d.as<JsonVariantConst>(),true,false,now+62,"Final");
  assert(liveHt.sorted(out,now+62)==1 && !ActivityStore::live(*out[0],now+62));
  assert(liveHt.sorted(out,now+121)==1 && liveHt.sorted(out,now+122)==0);
  deserializeJson(d,R"({"CallTypes":["Group","Voice"],"DestinationID":222,"Start":1800000000,"Stop":0,"Event":"Session-Start"})");
  ingestCall(liveBm,d.as<JsonVariantConst>(),false,true,now);
  assert(liveBm.sorted(out,now)==1 && !ActivityStore::live(*out[0],now));
  d["Start"]=now+1;
  ingestCall(liveBm,d.as<JsonVariantConst>(),false,false,now+1);
  assert(liveBm.sorted(out,now+1)==1 && ActivityStore::live(*out[0],now+1));
  d["Start"]=now; d["Stop"]=now+2; d["Event"]="Session-Stop";
  ingestCall(liveBm,d.as<JsonVariantConst>(),false,false,now+2);
  assert(liveBm.sorted(out,now+2)==1 && ActivityStore::live(*out[0],now+2));
  d["Start"]=now+1;
  ingestCall(liveBm,d.as<JsonVariantConst>(),false,false,now+2);
  assert(liveBm.sorted(out,now+2)==1 && !ActivityStore::live(*out[0],now+2));
  d["Start"]=now+3; d["Stop"]=0; d["Event"]="Session-Start";
  ingestCall(liveBm,d.as<JsonVariantConst>(),false,false,now+3);
  assert(liveBm.sorted(out,now+3)==1 && ActivityStore::live(*out[0],now+3));
  assert(!ActivityStore::live(*out[0],now+303));
  liveBm.clearLive(); assert(!ActivityStore::live(*out[0],now+4));
  std::cout<<"PASS live TX vs recent history, stop, long call, stale stop, timeout, disconnect\n";

  for (size_t i=0;i<ActivityStore::CAPACITY+1;++i) capacity.add(222000+i,now,now,"T","");
  assert(capacity.overflow && capacity.sorted(out,now)==ActivityStore::CAPACITY);
  std::cout<<"PASS bounded capacity\n";

  // Replay locally captured real frames through exactly the parser used on the device.
  for (int f=1;f<argc;++f) {
    std::ifstream input(argv[f]); JsonDocument frames;
    assert(!deserializeJson(frames,input));
    bool hamthings=std::string(argv[f]).find("ht-")!=std::string::npos;
    uint32_t clock=0; size_t records=0;
    ActivityStore actual;
    for (JsonVariantConst raw:frames.as<JsonArrayConst>()) {
      std::string frame=raw.as<std::string>();
      if (frame.rfind("42[",0)) continue;
      JsonDocument outer,call;
      assert(!deserializeJson(outer,frame.substr(2)));
      if (strcmp(outer[0] | "","mqtt")) continue;
      assert(!deserializeJson(call,outer[1]["payload"].as<const char*>())); ++records;
      uint32_t stamp=hamthings?call["UpdateTime"].as<uint32_t>():call["Stop"].as<uint32_t>();
      if (!stamp) stamp=hamthings?call["CreationTime"].as<uint32_t>():call["Start"].as<uint32_t>();
      if (stamp>clock) clock=stamp;
      bool startup=!strcmp(outer[1]["topic"] | "","LH-Startup");
      ingestCall(actual,call.as<JsonVariantConst>(),hamthings,startup,clock,outer[1]["callEvent"] | "");
    }
    size_t n=actual.sorted(out,clock);
    for (size_t i=0;i<n;++i) { assert(actual.italian(out[i]->id)); assert(actual.recent(out[i]->last,clock) || actual.live(*out[i],clock)); }
    assert(records>0);
    std::cout<<"PASS replay "<<argv[f]<<": "<<records<<" records, "<<n<<" recent Italian TGs\n";
  }
}
