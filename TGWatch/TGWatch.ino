#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <esp_system.h>
#include "ActivityStore.h"
#include "FeedParser.h"
#include "TrustAnchors.h"
#include "SwipeDetector.h"

// Waveshare ESP32-C6-Touch-LCD-1.47, JD9853 panel.
constexpr int LCD_MOSI=2, LCD_SCLK=1, LCD_CS=14, LCD_DC=15;
constexpr int LCD_RST=22, LCD_BL=23, BUTTON_PIN=8, SD_CS=4;
constexpr uint8_t ROTATION=1; // 320 x 172 landscape; use 3 to flip 180 degrees
constexpr uint16_t BG=0x0842, CARD=0x10C4, WHITE=0xFFFF, MUTED=0x8C71;
constexpr uint16_t GREEN=0x3F0F, ORANGE=0xFD20, RED=0xF986, CYAN=0x3E7F;
Adafruit_ST7789 display(&SPI,LCD_CS,LCD_DC,LCD_RST);
GFXcanvas16 strip(320,32); // 20 KB buffer; leaves RAM for two TLS connections
WebServer web(80);
DNSServer dns;
Preferences prefs;
String wifiSsid, wifiPassword, apName, apPassword;
bool portal=false, socketsStarted=false, rebootPending=false;
bool mdnsStarted=false;
uint32_t lastMdnsTry=0;
uint32_t bootAt=0, restartAt=0, lastDraw=0, pageAt=0, lastWifiTry=0;
uint8_t selected=0;
size_t page=0;
SwipeDetector swipe;
bool touchReady=false;
bool nightMode=false;
constexpr uint8_t NIGHT_BRIGHTNESS=38, DAY_BRIGHTNESS=255;
uint8_t nightBrightness=NIGHT_BRIGHTNESS,dayBrightness=DAY_BRIGHTNESS;
uint32_t brightnessSaveAt=0;
uint32_t touchReads=0,swipeCount=0;
const char *bootStage="globals";

void traceBoot(const char *stage) {
  bootStage=stage;
  Serial.printf("TGWatch v0.11: %s, heap=%u, reset=%d\n",stage,ESP.getFreeHeap(),(int)esp_reset_reason());
}

void toggleBrightness() {
  nightMode=!nightMode;
  ledcWrite(LCD_BL,nightMode?nightBrightness:dayBrightness);
  prefs.putBool("night",nightMode);
  lastDraw=0;
  Serial.printf("Brightness: %s\n",nightMode?"Dark":"Light");
}

void switchNetwork() {
  selected^=1;
  prefs.putUChar("view",selected);
  page=0; pageAt=millis(); lastDraw=0;
  Serial.printf("View: %s\n",selected?"BrandMeister":"HamThings");
}

void initTouch() {
  // AXS5106L, official Waveshare Touch example: SDA18/SCL19, reset20, IRQ21.
  Wire.begin(18,19,400000);
  Wire.setTimeOut(20);
  pinMode(21,INPUT_PULLUP);
  pinMode(20,OUTPUT); digitalWrite(20,LOW); delay(200);
  digitalWrite(20,HIGH); delay(300);
  Wire.beginTransmission(0x63);
  touchReady=Wire.endTransmission()==0;
  Serial.printf("Touch AXS5106L 0x63: %s\n",touchReady?"OK":"not detected");
}

void checkSwipe() {
  static uint32_t lastRead=0,lastGood=0;
  static bool touching=false,tapCandidate=false;
  static int tapX=0,tapY=0;
  static uint32_t tapAt=0;
  if (!touchReady || millis()-lastRead<20) return;
  lastRead=millis();
  uint8_t data[14];
  Wire.beginTransmission(0x63); Wire.write(0x01);
  bool ok=Wire.endTransmission()==0;
  if (ok) ok=Wire.requestFrom((uint8_t)0x63,(size_t)sizeof(data))==sizeof(data);
  if (!ok) {
    while (Wire.available()) Wire.read();
    if (millis()-lastGood>200) { swipe.sample(false,0,0,millis()); touching=false; tapCandidate=false; }
    return;
  }
  Wire.readBytes(data,sizeof(data)); lastGood=millis();
  if (portal || data[1]!=1) {
    if (touching) Serial.printf("TAP release count=%u candidate=%d ms=%lu\n",data[1],tapCandidate,(unsigned long)(millis()-tapAt));
    if (!portal && data[1]==0 && touching && tapCandidate && millis()-tapAt>=40 && millis()-tapAt<1000) toggleBrightness();
    touching=false; tapCandidate=false;
    swipe.sample(false,0,0,millis()); return;
  }
  int rawX=((data[2]&15)<<8)|data[3];
  int rawY=((data[4]&15)<<8)|data[5];
  if (rawX>=172 || rawY>=320) { touching=false; tapCandidate=false; swipe.sample(false,0,0,millis()); return; }
  ++touchReads;
  // Adafruit panel orientation is 180 degrees from the Waveshare Arduino_GFX example.
  // Confirmed on hardware: bottom-right taps report raw X~17, Y~27.
  int x=319-rawY, y=171-rawX;
  if (ROTATION==3) { x=319-x; y=171-y; }
  if (!touching) {
    touching=true; tapX=x; tapY=y; tapAt=millis();
    // Generous target extends above the footer; rows have no competing tap action.
    tapCandidate=x>=208 && y>=132;
    Serial.printf("TAP start raw=%d,%d xy=%d,%d candidate=%d\n",rawX,rawY,x,y,tapCandidate);
  }
  if (abs(x-tapX)>20 || abs(y-tapY)>20) tapCandidate=false;
  int direction=swipe.sample(true,x,y,millis());
  if (direction) { tapCandidate=false; ++swipeCount; switchNetwork(); }
}

struct Feed {
  WebSocketsClient socket;
  ActivityStore store;
  const char *name;
  const char *host;
  const char *path;
  bool connected=false;
  bool schemaError=false;
  uint32_t connectedAt=0;
  uint32_t packetAt=0;
  uint32_t timeoutMs=45000;
  uint32_t parseErrors=0;
  uint32_t accepted=0;
  uint32_t retryAt=0;
};
Feed feeds[2];

uint32_t epochNow() { return static_cast<uint32_t>(time(nullptr)); }
bool clockReady() { return epochNow()>1700000000UL; }

void initWavesharePanel() {
  // JD9853 register sequence from Waveshare's TOUCH demo, 01_gfx_helloworld.
  // Standard DCS pixel/rotation commands are compatible with the ST7789 class.
  struct Setting { uint8_t cmd,len,bytes[32]; };
  static const Setting settings[]={
    {0xDF,2,{0x98,0x53}}, {0xB2,1,{0x23}},
    {0xB7,4,{0x00,0x47,0x00,0x6F}},
    {0xBB,6,{0x1C,0x1A,0x55,0x73,0x63,0xF0}},
    {0xC0,2,{0x44,0xA4}}, {0xC1,1,{0x16}},
    {0xC3,8,{0x7D,0x07,0x14,0x06,0xCF,0x71,0x72,0x77}},
    {0xC4,12,{0x00,0x00,0xA0,0x79,0x0B,0x0A,0x16,0x79,0x0B,0x0A,0x16,0x82}},
    {0xC8,32,{0x3F,0x32,0x29,0x29,0x27,0x2B,0x27,0x28,0x28,0x26,0x25,0x17,0x12,0x0D,0x04,0x00,0x3F,0x32,0x29,0x29,0x27,0x2B,0x27,0x28,0x28,0x26,0x25,0x17,0x12,0x0D,0x04,0x00}},
    {0xD0,5,{0x04,0x06,0x6B,0x0F,0x00}}, {0xD7,2,{0x00,0x30}},
    {0xE6,1,{0x14}}, {0xDE,1,{0x01}},
    {0xB7,5,{0x03,0x13,0xEF,0x35,0x35}}, {0xC1,3,{0x14,0x15,0xC0}},
    {0xC2,2,{0x06,0x3A}}, {0xC4,2,{0x72,0x12}}, {0xBE,1,{0x00}},
    {0xDE,1,{0x02}}, {0xE5,3,{0x00,0x02,0x00}}, {0xE5,3,{0x01,0x02,0x00}},
    {0xDE,1,{0x00}}, {0x35,1,{0x00}}, {0x3A,1,{0x05}},
    {0x2A,4,{0x00,0x22,0x00,0xCD}}, {0x2B,4,{0x00,0x00,0x01,0x3F}},
    {0xDE,1,{0x02}}, {0xE5,3,{0x00,0x02,0x00}},
    {0xDE,1,{0x00}}, {0x36,1,{0x00}}
  };
  display.sendCommand(0x11); delay(120);
  for (const auto &s:settings) display.sendCommand(s.cmd,s.bytes,s.len);
  display.sendCommand(0x21);
  display.sendCommand(0x11); delay(120);
  display.sendCommand(0x29); delay(20);
}

void label(int x,int y,const String &s,uint16_t color=WHITE,int size=1) {
  strip.setTextSize(size); strip.setTextColor(color); strip.setCursor(x,y); strip.print(s);
}
void line(int y,uint16_t color=BG) { strip.fillScreen(color); }
void flush(int y,int h=32) { display.drawRGBBitmap(0,y,strip.getBuffer(),320,h); }
String clipped(const char *s,size_t len) {
  String text=s; if (text.length()>len) text=text.substring(0,len-1)+"~"; return text;
}

void drawPortal() {
  display.fillScreen(BG);
  line(0); label(14,9,"WI-FI SETUP",CYAN,2); flush(0);
  line(32); label(14,6,"1. Connect your phone to:"); label(14,19,apName,WHITE); flush(32);
  line(64); label(14,6,"Password: "+apPassword,ORANGE,2); flush(64);
  line(96); label(14,6,"2. Open http://192.168.4.1",WHITE); label(14,21,"   and enter your Wi-Fi details.",MUTED); flush(96);
  line(128); label(14,14,"BOOT: exit setup",MUTED); flush(128);
}

const char WEB_HTML[] PROGMEM=R"HTML(<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>TGWatch</title>
<style>body{font:17px system-ui;background:#0c1420;color:#edf6ff;max-width:440px;margin:40px auto;padding:24px}section{background:#172335;padding:24px;border-radius:20px}button{font:inherit;padding:12px 24px;border-radius:12px;border:1px solid #657585;background:#172335;color:white;margin:4px}button[aria-pressed=true]{background:#53dcbb;color:#071713}input,textarea,select{box-sizing:border-box;width:100%;font:inherit;padding:10px;border-radius:8px;border:1px solid #657585;background:#0c1420;color:#edf6ff;margin:10px 0 18px}input[type=range]{padding:0;border:0}input[type=checkbox]{width:auto;margin:0 8px 0 0;accent-color:#53dcbb}output{font-size:32px}small{color:#bdcddd}</style>
<h1>TGWatch</h1><p><small>Created by IU2VTP</small></p><section><h2>Display brightness</h2><p>Choose a profile and adjust its level.</p>
<button id="day" aria-pressed="false">Light</button><button id="night" aria-pressed="false">Dark</button>
<p><label for="level">Brightness</label> <output id="value">--</output></p>
<input id="level" type="range" min="1" max="100" value="100" disabled>
<small id="status" role="status">Connecting...</small></section>
<section style="margin-top:20px"><h2>Talkgroup filter</h2>
<label for="filterMode">Mode</label><select id="filterMode" style="font:inherit;padding:10px;margin:12px;width:90%"><option value="prefix">Prefix</option><option value="favorites">Favorites</option></select>
<label for="filterValue">Prefix or comma-separated talkgroup IDs</label>
<textarea id="filterValue" rows="3" maxlength="351" style="box-sizing:border-box;width:100%;font:inherit;padding:12px;margin:12px 0" placeholder="Empty = all talkgroups"></textarea>
<small>Leave empty to show all talkgroups. Otherwise enter one prefix or up to 32 comma-separated favorite IDs. Saved for both networks.</small>
<p><button id="saveFilter" disabled>Save filter</button></p><small id="filterStatus" role="status">Loading filter...</small></section>

<section style="margin-top:20px">
<h2>Wi-Fi</h2>

<p>Current network: <strong id="currentSsid">--</strong></p>
<p><small id="wifiInfo">Loading network information...</small></p>

<label for="wifiSsid">Network name (SSID)</label>
<input id="wifiSsid" maxlength="32" autocomplete="off">

<label for="wifiPassword">Wi-Fi password</label>
<input id="wifiPassword"
       type="password"
       maxlength="63"
       autocomplete="new-password"
       placeholder="Leave blank to keep current password">

<label style="display:block;margin:4px 0 20px">
<input id="wifiOpen" type="checkbox">
Open network (no password)
</label>

<p><button id="saveWifi" disabled>Save Wi-Fi &amp; restart</button></p>
<small id="wifiStatus" role="status"></small>
</section>

<script>
const level=document.querySelector('#level'),value=document.querySelector('#value'),status=document.querySelector('#status');
let mode='day',timer;
function show(s){mode=s.mode;level.value=s.percent;value.textContent=s.percent+'%';for(const m of ['day','night'])document.getElementById(m).setAttribute('aria-pressed',m===mode);level.disabled=false;}
async function request(body){const r=await fetch('/brightness',body?{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body}:{});if(!r.ok)throw Error();return r.json();}
async function save(body){level.disabled=true;for(const m of ['day','night'])document.getElementById(m).disabled=true;try{show(await request(body));status.textContent='Applied. Saving automatically.';}catch{status.textContent='Connection unavailable. Try again.';}finally{level.disabled=false;for(const m of ['day','night'])document.getElementById(m).disabled=false;}}
for(const m of ['day','night'])document.getElementById(m).onclick=()=>{clearTimeout(timer);save('mode='+m);};
level.oninput=()=>{value.textContent=level.value+'%';status.textContent='Adjusting...';clearTimeout(timer);timer=setTimeout(()=>save('mode='+mode+'&percent='+level.value),250);};
request().then(s=>{show(s);status.textContent='Levels saved separately for Light and Dark.';}).catch(()=>status.textContent='Unable to read the display. Reload the page.');
const fm=document.querySelector('#filterMode'),fv=document.querySelector('#filterValue'),fs=document.querySelector('#filterStatus'),fb=document.querySelector('#saveFilter');
fetch('/filter').then(r=>{if(!r.ok)throw Error();return r.json();}).then(s=>{fm.value=s.mode;fv.value=s.value;fb.disabled=false;fs.textContent='Current filter loaded.';}).catch(()=>fs.textContent='Unable to load filter. Reload the page.');
fm.onchange=()=>{fv.placeholder=fm.value==='prefix'?'Empty = all talkgroups':'Empty = all; example: 222, 91';};
fb.onclick=async()=>{fb.disabled=true;try{const r=await fetch('/filter',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({mode:fm.value,value:fv.value})});if(!r.ok){fs.textContent=await r.text();return;}fs.textContent='Filter saved. Waiting for new activity.';}catch{fs.textContent='Connection unavailable. Try again.';}finally{fb.disabled=false;}};

const wifiSsidEl=document.querySelector('#wifiSsid'),
      wifiPassEl=document.querySelector('#wifiPassword'),
      wifiOpenEl=document.querySelector('#wifiOpen'),
      wifiSaveEl=document.querySelector('#saveWifi'),
      wifiStatusEl=document.querySelector('#wifiStatus'),
      wifiInfoEl=document.querySelector('#wifiInfo'),
      currentSsidEl=document.querySelector('#currentSsid');

fetch('/wifi')
.then(r=>{
  if(!r.ok) throw Error();
  return r.json();
})
.then(w=>{
  wifiSsidEl.value=w.ssid||'';
  currentSsidEl.textContent=w.ssid||'Not configured';

  if(w.portal){
    wifiInfoEl.textContent='Setup mode · device address: 192.168.4.1';
  }else{
    wifiInfoEl.textContent=
      (w.ip ? 'IP: '+w.ip+' · ' : '')+
      'tgwatch.local';
  }

  wifiSaveEl.disabled=false;
})
.catch(()=>{
  wifiInfoEl.textContent='Unable to load Wi-Fi information.';
});

wifiOpenEl.onchange=()=>{
  wifiPassEl.disabled=wifiOpenEl.checked;

  if(wifiOpenEl.checked){
    wifiPassEl.value='';
  }
};

wifiSaveEl.onclick=async()=>{
  if(!confirm('Save Wi-Fi settings and restart TGWatch?'))
    return;

  wifiSaveEl.disabled=true;
  wifiStatusEl.textContent='Saving Wi-Fi settings...';

  try{
    const r=await fetch('/wifi',{
      method:'POST',
      headers:{
        'Content-Type':'application/x-www-form-urlencoded'
      },
      body:new URLSearchParams({
        ssid:wifiSsidEl.value,
        password:wifiPassEl.value,
        open:wifiOpenEl.checked?'1':'0'
      })
    });

    const text=await r.text();

    if(!r.ok){
      wifiStatusEl.textContent=text;
      wifiSaveEl.disabled=false;
      return;
    }

    wifiStatusEl.textContent=
      'Saved. TGWatch is restarting...';

  }catch{
    wifiStatusEl.textContent=
      'Connection closed while TGWatch restarted.';
  }
};
</script></html>)HTML";

void startWeb() {
  web.on("/filter",HTTP_ANY,[]{
    if (web.method()==HTTP_POST) {
      String mode=web.arg("mode"),value=web.arg("value");
      if (value.length()>351 || !ActivityStore::filter.set(mode.c_str(),value.c_str())) {
        web.send(400,"text/plain","Leave empty for all TGs, or enter a prefix / up to 32 comma-separated TG IDs (1..4294967295), without leading zeros."); return;
      }
      prefs.putString("filterMode",mode); prefs.putString("filterValue",value);
      for (auto &f:feeds) {
        for (auto &row:f.store.rows) row=Talkgroup{};
        f.store.overflow=false;
        if (f.connected) f.socket.disconnect();
      }
      page=0; pageAt=millis(); lastDraw=0;
    } else if (web.method()!=HTTP_GET) { web.send(405,"text/plain",""); return; }
    JsonDocument response;
    response["mode"]=ActivityStore::filter.favorites?"favorites":"prefix";
    String value;
    if (ActivityStore::filter.favorites) {
      for (size_t i=0;i<ActivityStore::filter.count;++i) { if (i) value+=","; value+=String(ActivityStore::filter.ids[i]); }
    } else if (ActivityStore::filter.prefix) value=String(ActivityStore::filter.prefix);
    response["value"]=value;
    String body; serializeJson(response,body);
    web.sendHeader("Cache-Control","no-store"); web.send(200,"application/json",body);
  });
  web.on("/wifi",HTTP_ANY,[]{
    if (web.method()==HTTP_POST) {
      String ssid=web.arg("ssid");
      String pass=web.arg("password");
      bool open=web.arg("open")=="1";

      if (!ssid.length() || ssid.length()>32) {
        web.send(400,
                 "text/plain; charset=utf-8",
                 "Invalid network name.");
        return;
      }

      if (!open && pass.length() &&
          (pass.length()<8 || pass.length()>63)) {
        web.send(400,
                 "text/plain; charset=utf-8",
                 "Wi-Fi password must contain 8-63 characters.");
        return;
      }

      String newPassword;

      if (open) {
        newPassword="";
      }
      else if (pass.length()) {
        newPassword=pass;
      }
      else if (ssid==wifiSsid) {
        // Blank password + unchanged SSID:
        // keep the existing saved password.
        newPassword=wifiPassword;
      }
      else {
        web.send(400,
                 "text/plain; charset=utf-8",
                 "Enter the password for the new network, or select Open network.");
        return;
      }

      prefs.putString("ssid",ssid);
      prefs.putString("password",newPassword);

      wifiSsid=ssid;
      wifiPassword=newPassword;

      web.sendHeader("Cache-Control","no-store");
      web.send(200,
               "text/plain; charset=utf-8",
               "Wi-Fi settings saved. Restarting.");

      restartAt=millis()+1200;
      rebootPending=true;
      return;
    }

    if (web.method()!=HTTP_GET) {
      web.send(405,"text/plain","");
      return;
    }

    JsonDocument response;

    response["ssid"]=wifiSsid;
    response["portal"]=portal;
    response["hostname"]="tgwatch.local";

    if (portal) {
      response["ip"]=WiFi.softAPIP().toString();
    } else if (WiFi.status()==WL_CONNECTED) {
      response["ip"]=WiFi.localIP().toString();
    } else {
      response["ip"]="";
    }

    String body;
    serializeJson(response,body);

    web.sendHeader("Cache-Control","no-store");
    web.send(200,"application/json",body);
  });

  web.on("/",HTTP_GET,[]{ web.send(200,"text/html; charset=utf-8",WEB_HTML); });
  web.on("/brightness",HTTP_ANY,[]{
    if (web.method()==HTTP_POST) {
      String mode=web.arg("mode"),percent=web.arg("percent");
      if (mode!="day" && mode!="night") { web.send(400,"text/plain","Invalid profile"); return; }
      int p=percent.toInt();
      if (web.hasArg("percent") && (p<1 || p>100 || String(p)!=percent)) { web.send(400,"text/plain","Invalid level"); return; }
      nightMode=mode=="night";
      if (web.hasArg("percent")) (nightMode?nightBrightness:dayBrightness)=(p*255+50)/100;
      ledcWrite(LCD_BL,nightMode?nightBrightness:dayBrightness);
      brightnessSaveAt=millis(); lastDraw=0;
    } else if (web.method()!=HTTP_GET) { web.send(405,"text/plain",""); return; }
    int percent=((nightMode?nightBrightness:dayBrightness)*100+127)/255;
    web.sendHeader("Cache-Control","no-store");
    web.send(200,"application/json",String("{\"mode\":\"")+(nightMode?"night":"day")+"\",\"percent\":"+String(percent)+"}");
  });
  web.begin();
}

void startPortal() {
  if (portal) return;
  traceBoot("portal: starting");
  if (socketsStarted) for (auto &f:feeds) { f.socket.disconnect(); f.connected=false; }
  socketsStarted=false;
  portal=true;
  traceBoot("portal: AP mode");
  if (mdnsStarted) {
    MDNS.end();
    mdnsStarted=false;
  }
  bool modeOk=WiFi.mode(WIFI_AP);
  Serial.printf("AP mode: %d\n",modeOk);
  char suffix[7], password[11];
  snprintf(suffix,sizeof(suffix),"%06lX",(unsigned long)(ESP.getEfuseMac()&0xFFFFFF));
  snprintf(password,sizeof(password),"%08lX",(unsigned long)esp_random());
  apName=String("TGWatch-")+suffix;
  apPassword=prefs.getString("apPass","");
  if (apPassword.length()<8) { apPassword=password; prefs.putString("apPass",apPassword); }
  bool apOk=WiFi.softAP(apName.c_str(),apPassword.c_str());
  Serial.printf("AP started: %d, IP: %s\n",apOk,WiFi.softAPIP().toString().c_str());
  dns.start(53,"*",WiFi.softAPIP());
  web.onNotFound([]{ web.sendHeader("Location","http://192.168.4.1/",true); web.send(302,"text/plain",""); });
  web.begin(); drawPortal(); traceBoot("portal: ready");
}

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("tgwatch");
  WiFi.setAutoReconnect(true);
  WiFi.begin(wifiSsid.c_str(),wifiPassword.c_str());
  lastWifiTry=millis();
  configTime(0,0,"pool.ntp.org","time.cloudflare.com","time.google.com");
}

void onPacket(uint8_t index,WStype_t type,uint8_t *data,size_t len) {
  Feed &feed=feeds[index];
  if (type==WStype_DISCONNECTED) { feed.connected=false; feed.store.clearLive(); Serial.printf("%s: disconnected\n",feed.name); return; }
  if (type==WStype_ERROR) { Serial.printf("%s: WebSocket error %.*s\n",feed.name,(int)len,data?(char*)data:""); return; }
  if (type==WStype_CONNECTED) { feed.packetAt=millis(); return; }
  if (type!=WStype_TEXT || !len) return;
  feed.packetAt=millis();
  if (data[0]=='0') {
    JsonDocument hello;
    if (!deserializeJson(hello,data+1,len-1)) {
      uint32_t interval=hello["pingInterval"] | 25000;
      uint32_t timeout=hello["pingTimeout"] | 20000;
      feed.timeoutMs=constrain(interval+timeout,10000UL,120000UL);
    }
    feed.socket.sendTXT("40"); return;
  }
  if (len==1 && data[0]=='2') { feed.socket.sendTXT("3"); return; }
  if (len>=2 && data[0]=='4' && data[1]=='0') {
    feed.connected=true; feed.connectedAt=millis(); feed.schemaError=false;
    if (index==0) feed.socket.sendTXT("42[\"join\",{}]");
    else {
      feed.socket.sendTXT("42[\"join\",\"everything\"]");
      // Populate the 60-second window from live events. Keep the join callback
      // small; history is optional and must not interrupt the live connection.
    }
    Serial.printf("%s: connected, heap %u\n",feed.name,ESP.getFreeHeap());
    return;
  }
  if ((len==1 && data[0]=='1') || (len>=2 && data[0]=='4' && data[1]=='1')) {
    feed.socket.disconnect(); feed.connected=false; return;
  }
  if (len<3 || data[0]!='4' || data[1]!='2') return;
  JsonDocument outer;
  if (len>16384 || deserializeJson(outer,data+2,len-2)) { ++feed.parseErrors; feed.schemaError=true; return; }
  if (strcmp(outer[0] | "","mqtt")) return;
  JsonVariantConst wrapper=outer[1];
  bool startup=!strcmp(wrapper["topic"] | "","LH-Startup");
  JsonDocument inner;
  JsonVariantConst call;
  if (wrapper["payload"].is<const char*>()) {
    if (deserializeJson(inner,wrapper["payload"].as<const char*>())) { ++feed.parseErrors; feed.schemaError=true; return; }
    call=inner.as<JsonVariantConst>();
  } else call=wrapper["payload"];
  if (!call.is<JsonObjectConst>() || call["DestinationID"].isNull()) {
    ++feed.parseErrors; feed.schemaError=true; return;
  }
  if (index==0 ? call["CallType"].isNull() : !call["CallTypes"].is<JsonArrayConst>()) {
    ++feed.parseErrors; feed.schemaError=true; return;
  }
  ingestCall(feed.store,call,index==0,startup,epochNow(),wrapper["callEvent"] | "");
  ++feed.accepted;
}

void startSockets() {
  feeds[0].socket.onEvent([](WStype_t t,uint8_t *p,size_t n){onPacket(0,t,p,n);});
  feeds[1].socket.onEvent([](WStype_t t,uint8_t *p,size_t n){onPacket(1,t,p,n);});
  for (auto &f:feeds) {
    f.socket.setReconnectInterval(15000);
    // Empty subprotocol, same as the public web clients. TLS validates hostname and CA.
    f.socket.beginSslWithCA(f.host,443,f.path,TLS_ROOTS,"");
    f.packetAt=millis();
  }
  feeds[0].socket.setExtraHeaders("Origin: https://www.hamthings.it");
  feeds[1].socket.setExtraHeaders("Origin: https://brandmeister.network");
  socketsStarted=true;
}

void drawStatus() {
  if (portal) return;
  Feed &feed=feeds[selected];
  uint32_t now=epochNow();
  const Talkgroup *sorted[ActivityStore::CAPACITY];
  size_t count=feed.store.sorted(sorted,now);
  size_t pages=max((size_t)1,(count+3)/4);
  if (millis()-pageAt>=6000) { page=(page+1)%pages; pageAt=millis(); }
  if (page>=pages) page=0;
  uint16_t accent=selected?ORANGE:CYAN;
  line(0); label(12,6,feed.name,accent,2);
  label(24+strlen(feed.name)*12,6,String(page+1)+"/"+String(pages),WHITE,2);
  String status;
  uint16_t statusColor=MUTED;
  if (WiFi.status()!=WL_CONNECTED) status="NO WI-FI";
  else if (!clockReady()) status="NTP WAIT";
  else if (!feed.connected) { status="OFFLINE"; statusColor=RED; }
  else if (feed.schemaError) { status="DATA ERR"; statusColor=RED; }
  else { status=WiFi.localIP().toString(); statusColor=GREEN; }
  int statusX=312-(int)status.length()*6;
  if (statusX<200) statusX=200;
  label(statusX,5,status,statusColor);
  label(12,24,ActivityStore::filter.all()?"All TGs / 60s":(ActivityStore::filter.favorites?"Favorites / 60s":"TG "+String(ActivityStore::filter.prefix)+"* / 60s"),MUTED);
  label(164,24,String(count)+(feed.store.overflow?"+ TG":" TG"),MUTED);
  flush(0);
  for (size_t slot=0;slot<4;++slot) {
    line(32+slot*30,slot%2?BG:CARD);
    size_t at=page*4+slot;
    if (at<count) {
      auto &tg=*sorted[at];
      bool live=feed.connected && WiFi.status()==WL_CONNECTED && ActivityStore::live(tg,now);
      if (live) {
        strip.fillScreen(selected?0x3900:0x0228);
        strip.fillRect(3,2,3,26,accent);
        strip.drawRoundRect(7,0,308,30,4,accent);
      }
      uint32_t age=now-tg.last;
      label(12,3,String(tg.id),WHITE,2);
      String who=tg.call[0]?clipped(tg.call,17):"--";
      label(154,3,who,accent);
      String detail=tg.name[0]?clipped(tg.name,21):"Name unavailable";
      label(12,20,detail,MUTED);
      String via=tg.via[0]?"via "+clipped(tg.via,21):"via --";
      label(154,20,via,MUTED);
      char ageText[10]; snprintf(ageText,sizeof(ageText),"%lu:%02lu",(unsigned long)(age/60),(unsigned long)(age%60));
      label(281,3,live?"TX":ageText,live?accent:MUTED);
    } else if (!count && slot==1) {
      label(20,5,feed.connected?"No matching TGs in the last minute":"Waiting for connection...",MUTED);
    }
    flush(32+slot*30,30);
  }
  line(152);
  String foot=touchReady?"< SWIPE > BOOT 3s: Wi-Fi":"No touch | BOOT: network";
  if (feed.connected && millis()-feed.connectedAt<ActivityStore::WINDOW*1000UL) foot="Partial history | SWIPE";
  label(12,5,foot,MUTED);
  strip.fillRoundRect(208,0,104,20,4,CARD);
  strip.drawRoundRect(208,0,104,20,4,MUTED);
  label(nightMode?236:230,2,nightMode?"Dark":"Light",WHITE,2);
  flush(152,20);
}

void checkButton() {
  static bool rawLast=false,stable=false,longDone=false;
  static uint32_t changedAt=0,pressedAt=0;
  bool down=digitalRead(BUTTON_PIN)==LOW;
  if (down!=rawLast) { rawLast=down; changedAt=millis(); }
  if (millis()-changedAt>=35 && stable!=down) {
    stable=down;
    if (down) { pressedAt=millis(); longDone=false; }
    else if (!longDone) {
      if (portal && wifiSsid.length()) ESP.restart();
      if (!portal) switchNetwork();
    }
  }
  if (stable && !longDone && millis()-pressedAt>=3000) { longDone=true; startPortal(); }
}

void setup() {
  Serial.begin(115200);
  traceBoot("setup");
  pinMode(BUTTON_PIN,INPUT_PULLUP);
  pinMode(SD_CS,OUTPUT); digitalWrite(SD_CS,HIGH);
  pinMode(LCD_BL,OUTPUT); digitalWrite(LCD_BL,LOW);
  prefs.begin("tg222",false);
  nightMode=prefs.getBool("night",false);
  ActivityStore::filter.set(prefs.getString("filterMode","prefix").c_str(),prefs.getString("filterValue","").c_str());
  nightBrightness=max((uint8_t)3,prefs.getUChar("nightLevel",NIGHT_BRIGHTNESS));
  dayBrightness=max((uint8_t)3,prefs.getUChar("dayLevel",DAY_BRIGHTNESS));
  ledcAttach(LCD_BL,5000,8);
  ledcWrite(LCD_BL,nightMode?nightBrightness:dayBrightness);
  traceBoot("backlight");
  SPI.begin(LCD_SCLK,-1,LCD_MOSI,LCD_CS);
  traceBoot("SPI");
  display.init(172,320); display.setSPISpeed(20000000);
  initWavesharePanel(); display.setRotation(ROTATION);
  traceBoot("LCD initialized");
  display.fillScreen(BG);
  display.setTextColor(CYAN); display.setTextSize(2); display.setCursor(118,42);
  display.print("TGWatch");
  display.setTextColor(MUTED); display.setTextSize(1); display.setCursor(103,76);
  display.print("v0.11 / Starting...");
  display.drawFastHLine(40,105,240,CARD);
  display.setTextColor(WHITE); display.setCursor(109,122);
  display.print("Created by IU2VTP");
  delay(1200);
  display.fillScreen(BG); strip.setTextWrap(false);
  feeds[0].name="HamThings"; feeds[0].host="www.hamthings.it"; feeds[0].path="/socket.io/?EIO=4&transport=websocket";
  feeds[1].name="BrandMeister"; feeds[1].host="api.brandmeister.network"; feeds[1].path="/lh/?EIO=4&transport=websocket";
  wifiSsid=prefs.getString("ssid",""); wifiPassword=prefs.getString("password","");
  selected=prefs.getUChar("view",0)&1;
  initTouch();
  traceBoot("NVS ready");
  bootAt=millis();
  if (!wifiSsid.length()) { startWeb(); startPortal(); } else { connectWifi(); startWeb(); drawStatus(); }
}

void loop() {
  web.handleClient();

  if (rebootPending &&
      (int32_t)(millis()-restartAt)>=0) {
    ESP.restart();
  }
  if (brightnessSaveAt && millis()-brightnessSaveAt>=1000) {
    prefs.putUChar("nightLevel",nightBrightness); prefs.putUChar("dayLevel",dayBrightness);
    prefs.putBool("night",nightMode); brightnessSaveAt=0;
  }
  if (Serial.available() && Serial.read()=='p' && portal) {
    Serial.printf("AP_NAME=%s AP_PASSWORD=%s\n",apName.c_str(),apPassword.c_str());
  }
  static uint32_t lastTrace=0;
  if (millis()-lastTrace>2000) {
    lastTrace=millis();
    const Talkgroup *active[ActivityStore::CAPACITY];
    Serial.printf("TGWatch: AP=%d WiFi=%d IP=%s heap=%u H=%d/%lu/%lu/%u B=%d/%lu/%lu/%u\n",portal,(int)WiFi.status(),(portal?WiFi.softAPIP():WiFi.localIP()).toString().c_str(),ESP.getFreeHeap(),feeds[0].connected,(unsigned long)feeds[0].accepted,(unsigned long)feeds[0].parseErrors,(unsigned)feeds[0].store.sorted(active,epochNow()),feeds[1].connected,(unsigned long)feeds[1].accepted,(unsigned long)feeds[1].parseErrors,(unsigned)feeds[1].store.sorted(active,epochNow()));
  }
  static uint32_t touchStatusAt=0;
  if (millis()-touchStatusAt>5000) {
    touchStatusAt=millis();
    Serial.printf("TOUCH ready=%d samples=%lu swipes=%lu\n",touchReady,(unsigned long)touchReads,(unsigned long)swipeCount);
  }
  checkSwipe();
  checkButton();
  if (portal) {
    dns.processNextRequest();
    delay(2); return;
  }
  if (WiFi.status()==WL_CONNECTED) {
    lastWifiTry=millis();

    if (!mdnsStarted && millis()-lastMdnsTry>=10000) {
      lastMdnsTry=millis();
      if (MDNS.begin("tgwatch")) {
        MDNS.addService("http","tcp",80);
        mdnsStarted=true;
        Serial.printf("mDNS ready: http://tgwatch.local/ (%s)\n",
                      WiFi.localIP().toString().c_str());
      } else {
        Serial.println("mDNS: startup failed");
      }
    }

    if (clockReady() && !socketsStarted) startSockets();
    if (socketsStarted) for (auto &f:feeds) {
      f.socket.loop();
      if (f.connected && millis()-f.packetAt>f.timeoutMs) { f.socket.disconnect(); f.connected=false; }
    }
  } else {
    if (mdnsStarted) {
      MDNS.end();
      mdnsStarted=false;
    }
    for (auto &f:feeds) if (f.connected) { f.socket.disconnect(); f.connected=false; }
    if (millis()-lastWifiTry>45000 && millis()-bootAt<60000) startPortal();
  }
  if (millis()-lastDraw>=1000) {
    for (auto &f:feeds) f.store.prune(epochNow());
    drawStatus(); lastDraw=millis();
  }
  delay(2);
}

