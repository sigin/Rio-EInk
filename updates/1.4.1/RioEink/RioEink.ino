#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SPI.h>
#include <GxEPD2_4G_4G.h>
#include <new>
#include <esp_sleep.h>
#include <esp_heap_caps.h>
#include <driver/gpio.h>
#include <time.h>
#include "Config.h"
#include "Trust.h"
#include "LocalWeather.h"
#include "Provision.h"
#include "Diagnostic.h"

using namespace rio;
static constexpr int EPD_CS=44,EPD_DC=10,EPD_RST=38,EPD_BUSY=4,EPD_CLK=7,EPD_MOSI=9;
static constexpr int BAT_ADC=1,BAT_EN=6;
static constexpr uint32_t WIFI_TIMEOUT=22000;
static constexpr char TZ_RIO[]="BRT3";
static GxEPD2_750_GDEY075T7 panel(EPD_CS,EPD_DC,EPD_RST,EPD_BUSY);
static Canvas* frameStorage=nullptr;
#define frame (*frameStorage)
struct Saved { State state; uint32_t visible; };
static Saved saved{};
RTC_DATA_ATTR static int64_t scheduledEpoch=0;
RTC_DATA_ATTR static uint8_t emptyForecastFailures=0;
// The Plus has 8 MiB of PSRAM. Keep large JSON allocations out of the
// internal heap needed by Wi-Fi/TLS. Fall back to normal RAM if unavailable.
class ForecastAllocator : public ArduinoJson::Allocator {
 public:
  void* allocate(size_t size) override {
   return heap_caps_malloc(size,psramFound()?(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):MALLOC_CAP_8BIT);
  }
  void* reallocate(void* ptr,size_t size) override {
   return heap_caps_realloc(ptr,size,psramFound()?(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):MALLOC_CAP_8BIT);
  }
  void deallocate(void* ptr) override {heap_caps_free(ptr);}
};
static ForecastAllocator jsonAllocator;

static bool clockValid(){return time(nullptr)>1704067200;}
static void dateNow(char* date,char* hm){
 date[0]=hm[0]=0;if(!clockValid())return;
 time_t now=time(nullptr);struct tm t;localtime_r(&now,&t);
 strftime(date,11,"%Y-%m-%d",&t);strftime(hm,6,"%H:%M",&t);
}
static void wifiOff(){WiFi.disconnect(false,false);WiFi.mode(WIFI_OFF);}
static bool connectWifi(Diagnostic& d){
 if(wifiSsid.isEmpty()){d={Issue::WiFi,0};return false;}
 WiFi.persistent(false);WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(false);
 Serial.println("[WIFI] Associating (2.4 GHz)...");
 WiFi.begin(wifiSsid.c_str(),wifiPassword.c_str());
 uint32_t start=millis();
 while(!stationHasIP()&&millis()-start<WIFI_TIMEOUT)delay(100);
 if(!stationHasIP()){
  const int status=WiFi.status();
  d={WiFi.STA.connected()?Issue::DHCP:Issue::WiFi,status};
  Serial.printf("[WIFI] Failed, status=%d, elapsed=%lu ms\n",status,(unsigned long)(millis()-start));
  return false;
 }
 Serial.printf("[WIFI] OK, IP=%s RSSI=%ld dBm DNS=%s\n",WiFi.localIP().toString().c_str(),(long)WiFi.RSSI(),WiFi.dnsIP().toString().c_str());
 return true;
}
static bool syncClock(){
 const bool alreadyValid=clockValid();
 Serial.println("[NTP] Synchronizing...");
 configTzTime(TZ_RIO,"pool.ntp.org","time.google.com","time.cloudflare.com");
 uint32_t start=millis();uint32_t budget=alreadyValid?1800:20000;
 while(millis()-start<budget){if(!alreadyValid&&clockValid())break;delay(100);}
 char date[11],hm[6];dateNow(date,hm);
 if(clockValid())Serial.printf("[NTP] Valid clock: %s %s BRT\n",date,hm);
 else Serial.println("[NTP] Failed: no valid clock. HTTPS not attempted.");
 return clockValid();
}
static float voltage(){
 gpio_deep_sleep_hold_dis();gpio_hold_dis((gpio_num_t)BAT_EN);
 pinMode(BAT_EN,OUTPUT);digitalWrite(BAT_EN,LOW);
 analogReadResolution(12);analogSetPinAttenuation(BAT_ADC,ADC_11db);
 digitalWrite(BAT_EN,HIGH);delay(15);
 long total=0;for(int i=0;i<30;i++){total+=analogReadMilliVolts(BAT_ADC);delay(1);}
 digitalWrite(BAT_EN,LOW);
 return total/30.0f/1000.0f*2.0f*ADC_CALIBRATION;
}
static bool getJson(const String& url,JsonDocument& data,const char* service,Diagnostic& d,const JsonDocument* filter=nullptr,bool optional=false){
 Serial.printf("[%s] HTTPS start, heap=%lu PSRAM=%lu\n",service,(unsigned long)ESP.getFreeHeap(),(unsigned long)ESP.getFreePsram());
 WiFiClientSecure client;client.setCACert(ROOT_CA);client.setHandshakeTimeout(optional?6:12);
 HTTPClient http;http.setConnectTimeout(optional?5000:10000);http.setTimeout(optional?7000:15000);
 http.useHTTP10(true);http.setReuse(false);
 if(!http.begin(client,url)){d={Issue::Transport,0};Serial.printf("[%s] HTTP begin failed\n",service);return false;}
 http.setUserAgent("RioEInk/1.4.1 (personal weather display)");
 http.addHeader("Accept","application/json");http.addHeader("Accept-Encoding","identity");
 int code=http.GET();
 Serial.printf("[%s] HTTP %d (size=%d)\n",service,code,http.getSize());
 if(code!=200){
  if(code<=0){
   d={Issue::Transport,code};char err[160]={};int tls=client.lastError(err,sizeof(err));
   Serial.printf("[%s] %s; TLS=%d %s\n",service,HTTPClient::errorToString(code).c_str(),tls,err);
  }else d={Issue::HTTP,code};
  http.end();return false;
 }
 DeserializationError result=filter?deserializeJson(data,http.getStream(),DeserializationOption::Filter(*filter),DeserializationOption::NestingLimit(25)):deserializeJson(data,http.getStream(),DeserializationOption::NestingLimit(15));
 http.end();
 if(result||data.overflowed()){
  d={Issue::JSON,0};Serial.printf("[%s] JSON failed: %s; overflow=%d\n",service,result.c_str(),data.overflowed());return false;
 }
 Serial.printf("[%s] JSON OK\n",service);
 d={};return true;
}
static String weatherLocations(bool multi){
 String url=String("https://api.open-meteo.com/v1/forecast?latitude=");
 if(multi)url+=String(LATITUDE,4)+","+String(TIJUCA_LAT,5)+","+String(URCA_LAT,5)+","+String(VILA_LAT,5);
 else url+=String(TIJUCA_LAT,5);
 url+="&longitude=";
 if(multi)url+=String(LONGITUDE,4)+","+String(TIJUCA_LON,5)+","+String(URCA_LON,5)+","+String(VILA_LON,5);
 else url+=String(TIJUCA_LON,5);
 return url+"&timezone=America%2FSao_Paulo&temperature_unit=celsius&precipitation_unit=mm&cell_selection=land";
}
static String weatherUrl(bool multi){
 return weatherLocations(multi)+"&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum"
 "&hourly=relative_humidity_2m,precipitation_probability,precipitation,weather_code&forecast_days=7";
}
static void refineForecast(const char* today,State& s,AfternoonRisk& risk){
 Diagnostic optional;
 {
  JsonDocument json(&jsonAllocator);
  String url=weatherLocations(true)+"&models=ecmwf_ifs,gfs_seamless,icon_seamless&daily=precipitation_sum,weather_code&forecast_days=2";
  bool ok=getJson(url,json,"MODELS",optional,nullptr,true)&&applyModels(json,s,risk);
  if(!ok)risk.complete=false;
  Serial.printf("[MODELS] complete=%d, area=%s rain=%d mm10=%d..%d\n",ok,areaName(s.todayArea),s.days[0].rain,s.days[0].mm10,s.days[0].mmHigh10);
 }
 // Published COR machine-readable WordPress feed. If unavailable, keep the
 // numerical models; a failed source can never assert dry weather.
 {
  JsonDocument json(&jsonAllocator);
  String url=String("https://cor.rio/wp-json/wp/v2/posts?search=Alerta%20Rio&per_page=6&_fields=date,title&after=")+today+"T00%3A00%3A00";
  if(getJson(url,json,"COR",optional,nullptr,true)){
   s.localForecast=parseBulletin(json,today)==1;
   Serial.printf("[COR] Same-day positive rain bulletin=%d\n",s.localForecast);
  }
 }
 {
  JsonDocument json(&jsonAllocator),filter;
  auto f=filter["objects"][0];f["kind"]=true;f["name"]=true;f["read_at"]=true;f["data"]["h01"]=true;
  if(getJson("https://websempre.rio.rj.gov.br/json/chuvas",json,"GAUGES",optional,&filter,true)){
   GaugeResult g=parseGauges(json,time(nullptr));
   s.localRain=g.fresh>0&&g.mm10>=2;
   Serial.printf("[GAUGES] Fresh Grande Tijuca stations=%d, last-hour max mm10=%d\n",g.fresh,g.mm10);
  }
 }
 if(s.localForecast||s.localRain)risk.complete=false;
}
static bool fetchWeather(const char* today,State& state,AfternoonRisk& risk,Diagnostic& d){
 IPAddress ip;
 if(!WiFi.hostByName("api.open-meteo.com",ip)){
  Serial.println("[WEATHER] DNS failed");d={Issue::DNS,0};return false;
 }
 Serial.printf("[WEATHER] DNS OK: %s\n",ip.toString().c_str());
 {
  JsonDocument json(&jsonAllocator);
  if(getJson(weatherUrl(true),json,"WEATHER/4",d)){
   if(parsePriorityWeather(json,today,state,risk)){
    Serial.printf("[WEATHER/4] Valid forecast, today=%s, days=%u\n",today,(unsigned)state.count);
    return true;
   }
   d={Issue::Data,0};
   Serial.printf("[WEATHER/4] Invalid data, expected date=%s, locations=%u, first=%s\n",today,(unsigned)json.size(),json[0]["daily"]["time"][0]|"missing");
  }
 }
 // A smaller request can succeed on constrained memory, truncation or an
 // incompatible multi-location response. Do not repeat a rate-limit, DNS,
 // TLS or network failure; instead use the scheduled backoff.
 if(!stationHasIP()||d.issue==Issue::Transport||(d.issue==Issue::HTTP&&(d.detail==429||d.detail>=500)))return false;
 Serial.println("[WEATHER] Trying Tijuca fallback");
 JsonDocument json(&jsonAllocator);
 if(!getJson(weatherUrl(false),json,"WEATHER/1",d))return false;
 if(!parseTijucaFallback(json,today,state,risk)){
  d={Issue::Data,0};Serial.printf("[WEATHER/1] Invalid data for date %s\n",today);return false;
 }
 Serial.println("[WEATHER/1] Valid Tijuca forecast; conservative afternoon check");
 d={};return true;
}
static bool fetchMatch(const char* today,State& state){
 if(!ENABLE_GAME){state.match=NONE;state.matchStale=false;return true;}
 // 'all' returns Flamengo's competition schedule. Date range may be ignored by ESPN;
 // stream parser retains only the tiny subset needed. No API key or account.
 String url=String("https://site.api.espn.com/apis/site/v2/sports/soccer/all/teams/819/schedule?season=")+String(today).substring(0,4);
 JsonDocument filter;JsonDocument json(&jsonAllocator);espnFilter(filter);Diagnostic matchDiagnostic;
 Match match;char hhmm[6];
 if(!getJson(url,json,"MATCH",matchDiagnostic,&filter)||!parseMatch(json,today,match,hhmm))return false;
 // Unknown venue/time data is not treated as a confirmed game/no game.
 state.match=match;state.matchStale=false;snprintf(state.matchDate,11,"%s",today);snprintf(state.matchTime,6,"%s",hhmm);return true;
}
static void rotate180(){
 for(size_t a=0,b=sizeof(frame.data)-1;a<=b;a++,b--){
  auto rev=[](uint8_t x){return (uint8_t)(((x&0xc0)>>6)|((x&0x30)>>2)|((x&0x0c)<<2)|((x&0x03)<<6));};
  uint8_t x=rev(frame.data[a]);frame.data[a]=rev(frame.data[b]);frame.data[b]=x;
 }
}
static bool sendFrame(){
 if(ROTATE_180)rotate180();
 SPI.begin(EPD_CLK,-1,EPD_MOSI,EPD_CS);
 panel.init(115200);
 panel.writeImage_4G(frame.data,2,0,0,W,H,false,false,false);
 panel.refresh(false); // 4G full-screen waveform; never use grey partial refresh.
 bool ready=digitalRead(EPD_BUSY)==HIGH; // UC8179 busy is active low.
 panel.hibernate();SPI.end();
 if(!ready)Serial.println("Display BUSY after refresh: cache not committed.");
 return ready;
}
static bool displayState(const State& s){render(frame,s,true);return sendFrame();}
static void showProvision(const char* ssid,const char* pw,bool ok){
 frame.clear();frame.text(24,20,"RIO DE JANEIRO",dayFont);frame.rect(24,68,752,2);
 frame.text(24,88,ok?"Configuração de Wi-Fi":"Wi-Fi indisponível",tomorrowFont);
 if(ok){frame.text(24,162,"1. Conecte o celular à rede abaixo:",bodyFont);frame.text(24,194,ssid,dayFont);frame.text(24,248,"Senha temporária:",bodyFont);frame.text(24,278,pw,tomorrowFont);frame.text(24,348,"2. Abra  http://192.168.4.1  e informe sua rede.",mediumFont);frame.text(24,405,"Janela de configuração: 3 minutos. Se expirar, pressione RESET.",captionFont);}
 else frame.text(24,174,"Pressione RESET para tentar novamente.",bodyFont);
 sendFrame();
}
static bool loadSaved(){
 Preferences p;if(!p.begin("rio-eink",true))return false;
 bool ok=p.getBytesLength("state141")==sizeof(saved)&&p.getBytes("state141",&saved,sizeof(saved))==sizeof(saved)&&saved.state.version==VERSION&&saved.state.count<=7;
 p.end();return ok;
}
static void saveState(const State& s,uint32_t hash){
 saved.state=s;saved.visible=hash;
 Preferences p;if(p.begin("rio-eink",false)){if(p.putBytes("state141",&saved,sizeof(saved))!=sizeof(saved))Serial.println("NVS write error");p.end();}
}
static void sleepUntilNext(bool demo=false,bool afternoon=false,bool hasForecast=true,bool critical=false){
 wifiOff();digitalWrite(BAT_EN,LOW);gpio_hold_en((gpio_num_t)BAT_EN);gpio_deep_sleep_hold_en();
 uint64_t seconds=3600;time_t now=time(nullptr);
 if(clockValid()){
  time_t base=now;
  // Avoid a duplicate wake when the RTC timer drifts early due to slow-clock drift.
  if(esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_TIMER&&scheduledEpoch>now&&scheduledEpoch-now<7200)base=scheduledEpoch;
  tm t;localtime_r(&base,&t);
  seconds=(uint64_t)(base-now)+nextSlotSeconds(t.tm_hour,t.tm_min,t.tm_sec,afternoon);
 }
 seconds=cappedRetry(seconds,emptyForecastFailures,hasForecast,critical);
 scheduledEpoch=clockValid()?now+seconds:0;
 if(demo){scheduledEpoch=0;seconds=86400;}
 Serial.printf("[SLEEP] %llu s, afternoon=%d, empty failures=%u\n",(unsigned long long)seconds,afternoon,(unsigned)emptyForecastFailures);Serial.flush();
 esp_sleep_enable_timer_wakeup(seconds*1000000ULL);esp_deep_sleep_start();
}
static void sampleState(State& s){
 s={};s.version=VERSION;s.count=7;s.match=MARACANA;s.lowBattery=true;strcpy(s.matchTime,"19:30");strcpy(s.matchDate,"2026-11-26");strcpy(s.updatedDate,"2026-11-26");strcpy(s.updatedTime,"05:00");
 const char* dates[]={"2026-11-26","2026-11-27","2026-11-28","2026-11-29","2026-11-30","2026-12-01","2026-12-02"};
 int codes[]={2,80,0,3,95,1,61},high[]={31,28,29,30,27,28,29},low[]={23,22,21,22,23,21,22},rain[]={65,80,10,20,90,25,60},rainmm[]={82,145,4,13,302,20,105};
 for(int i=0;i<7;i++){Day& a=s.days[i];strcpy(a.date,dates[i]);strcpy(a.sunrise,"04:58");strcpy(a.sunset,"18:21");a.code=codes[i];a.hi=high[i];a.lo=low[i];a.rain=rain[i];a.mm10=rainmm[i];a.humLow=62;a.humHigh=91;a.feels=35;a.uv10=83;a.wind=18;int p[]={10,25,65,50};for(int j=0;j<4;j++)a.periods[j]=p[j];}
}
void setup(){
 Serial.begin(115200);delay(350);
 void* frameMemory=grayAlloc(sizeof(Canvas));
 if(!frameMemory){Serial.println("[DISPLAY] Frame allocation failed; sleeping");esp_sleep_enable_timer_wakeup(3600ULL*1000000ULL);esp_deep_sleep_start();return;}
 frameStorage=new(frameMemory) Canvas;
 Serial.printf("\nRio E-Ink 1.4.1 4G | wake=%d | heap=%lu | PSRAM=%lu\n",(int)esp_sleep_get_wakeup_cause(),(unsigned long)ESP.getFreeHeap(),(unsigned long)ESP.getFreePsram());
 setenv("TZ",TZ_RIO,1);tzset();
 const float v=voltage();const int pct=batteryPercent(v);Serial.printf("Battery %.3f V, ~%d%%\n",v,pct);
 State s{};bool haveCache=loadSaved();if(haveCache)s=saved.state;else{s.version=VERSION;s.match=UNKNOWN;}
 if(DEMO){sampleState(s);displayState(s);sleepUntilNext(true);return;}
 bool manual=esp_sleep_get_wakeup_cause()!=ESP_SLEEP_WAKEUP_TIMER;
 bool hasNetwork=loadNetwork();
 // D1 = GPIO2, active-low on the EE04; hold while tapping the reset button to reconfigure.
 pinMode(2,INPUT_PULLUP);delay(25);bool forceSetup=manual&&digitalRead(2)==LOW;
 if(manual&&(forceSetup||!hasNetwork)&&!(pct>=0&&v<3.25f)){
  if(provisionWifi(showProvision)){ESP.restart();return;}
  // Restore cached forecast on timeout. Otherwise, show reset instructions rather than fake forecast.
  if(haveCache&&saved.state.count)displayState(saved.state);
  else{frame.clear();frame.text(24,20,"RIO DE JANEIRO",dayFont);frame.rect(24,68,752,2);frame.text(24,100,"Configuração não concluída",tomorrowFont);frame.text(24,177,"Pressione D1 + RESET para tentar novamente.",bodyFont);sendFrame();}
  sleepUntilNext();return;
 }
 if(!hasNetwork){
  if(pct>=0&&v<3.25f&&v>=3.10f&&!s.count){
   s.lowBattery=true;renderDiagnostic(frame,s,{Issue::Battery,0});sendFrame();
  }
  sleepUntilNext();return;
 }
 s.lowBattery=pct>=0&&pct<10;s.batteryUnknown=pct<0;
 bool critical=pct>=0&&v<3.25f;
 Diagnostic diagnostic;
 bool network=false,validClock=false;
 if(critical){diagnostic={Issue::Battery,0};Serial.println("[BATTERY] Critical voltage; network skipped.");}
 else network=connectWifi(diagnostic);
 if(network){validClock=syncClock();if(!validClock)diagnostic={Issue::Clock,0};}
 char today[11],hm[6];dateNow(today,hm);
 ageMatch(s,today);
 bool weatherOK=false;AfternoonRisk risk;
 // The planned wake identifies the optional afternoon slot even if the RTC drifts.
 bool extraSlot=false;
 if(!manual&&scheduledEpoch>0&&clockValid()){
  time_t planned=(time_t)scheduledEpoch;tm pt;localtime_r(&planned,&pt);extraSlot=pt.tm_hour==16;
 }
 if(network&&validClock){
  weatherOK=fetchWeather(today,s,risk,diagnostic);
  if(weatherOK)refineForecast(today,s,risk);
  // Normally check sports twice daily. If no result was obtained, retry at 16:00 too.
  if((weatherOK||!s.count&&emptyForecastFailures==0||s.count>0)&&(!extraSlot||s.match==UNKNOWN||s.matchStale)&&!fetchMatch(today,s)){
   if(s.match==MARACANA)s.matchStale=true;
   else {s.match=UNKNOWN;s.matchTime[0]=0;s.matchStale=false;}
  }
 }else if(ENABLE_GAME){if(s.match==MARACANA)s.matchStale=true;else s.match=UNKNOWN;}
 if(!ENABLE_GAME)s.match=NONE;
 if(!weatherOK)ageForecast(s,today);
 if(weatherOK||s.count||critical)emptyForecastFailures=0;
 else if(emptyForecastFailures<4)++emptyForecastFailures;
 Serial.printf("[RESULT] weather=%d, cached_days=%u, diagnostic=%u, detail=%d\n",weatherOK,(unsigned)s.count,(unsigned)diagnostic.issue,diagnostic.detail);
 wifiOff();
 renderDiagnostic(frame,s,diagnostic);
 const uint32_t hash=frame.hash();
 if(!haveCache||hash!=saved.visible||manual){
  if(weatherOK){memcpy(s.updatedDate,today,11);memcpy(s.updatedTime,hm,6);}
  if(!critical||v>=3.10f){
   renderDiagnostic(frame,s,diagnostic);
   if(sendFrame())saveState(s,hash);
  }else Serial.println("Critical battery: skip display and Wi-Fi.");
 }else Serial.println("No visual change; no e-paper refresh.");
 // The midday result controls today's optional 16:00 wake regardless of whether
 // the bitmap changed. No extra NVS write is needed; RTC timer retains the slot.
 bool afternoon=false;
 if(ENABLE_ADAPTIVE&&!critical&&clockValid()){
  time_t now=time(nullptr);tm t;localtime_r(&now,&t);
  afternoon=extraWakeNeeded(t.tm_mon+1,weatherOK,risk,AFTERNOON_RAIN_PERCENT,AFTERNOON_RAIN_MM10);
  Serial.printf("Afternoon risk: complete=%d, maxProb=%d%%, maxRain=%.1f mm, thunder=%d, extra=%d\n",
                risk.complete,risk.maxProbability,risk.mm10/10.0,risk.thunder,afternoon);
 }
 sleepUntilNext(false,afternoon,s.count>0,critical);
}
void loop(){}
