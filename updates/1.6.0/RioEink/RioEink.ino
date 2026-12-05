#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SPI.h>
#include <GxEPD2_4G_4G.h>
#include <new>
#include <type_traits>
#include <esp_sleep.h>
#include <esp_heap_caps.h>
#include <driver/gpio.h>
#include <time.h>
#include "Config.h"
#include "Trust.h"
#include "LocalWeather.h"
#include "Provision.h"
#include "Diagnostic.h"
#include "Adaptive.h"
#include "Alerts.h"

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
static AlertStore alertCache{},alertFresh{};
static uint32_t persistedAlertHash=0;
static uint32_t alertCacheHash(){const uint8_t* p=(const uint8_t*)&alertCache;uint32_t h=2166136261u;for(size_t i=0;i<sizeof(alertCache);++i){h^=p[i];h*=16777619u;}return h;}
static void loadAlertCache(){
 Preferences p;if(p.begin("rio-alerts",true)){if(p.getBytesLength("cache")==sizeof(alertCache)&&p.getBytes("cache",&alertCache,sizeof(alertCache))==sizeof(alertCache)&&alertCache.version==0x52494101){}else alertCache=AlertStore{};p.end();}persistedAlertHash=alertCacheHash();
}
static void persistAlertCache(){
 uint32_t h=alertCacheHash();if(h==persistedAlertHash)return;Preferences p;if(p.begin("rio-alerts",false)){if(p.putBytes("cache",&alertCache,sizeof(alertCache))!=sizeof(alertCache))Serial.println("[ALERTS] NVS write failed");else persistedAlertHash=h;p.end();}
}
static void renderPanel(const State& s,const Diagnostic& d){renderDiagnostic(frame,s,d);if(time(nullptr)>1704067200)renderAlerts(frame,alertCache,s,time(nullptr),alertMask);}

RTC_DATA_ATTR static int64_t scheduledEpoch=0;
RTC_DATA_ATTR static Slot scheduledSlot=Slot::None;
RTC_DATA_ATTR static bool scheduledFull=true;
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
// HTTPClient removes chunk framing via writeToStream. Use bounded PSRAM
// instead of parsing an unframed socket or holding a huge String in SRAM.
class BoundedBody : public Stream {
 public:
  uint8_t* buf=nullptr;size_t used=0,cap=0;uint32_t started;
  explicit BoundedBody(size_t n):cap(n),started(millis()){
   if(!psramFound()&&cap>65536)cap=65536;
   buf=(uint8_t*)heap_caps_malloc(cap,psramFound()?(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):MALLOC_CAP_8BIT);
  }
  ~BoundedBody(){free(buf);}
  size_t write(uint8_t c) override{return write(&c,1);}
  size_t write(const uint8_t* p,size_t n) override{
   if(!buf||n>cap-used||millis()-started>22000){setWriteError();return 0;}
   memcpy(buf+used,p,n);used+=n;return n;
  }
  int available() override{return 0;}int read() override{return -1;}int peek() override{return -1;}
  void flush() override{}
};
static bool getJson(const String& url,JsonDocument& data,const char* service,Diagnostic& d,const JsonDocument* filter=nullptr,bool optional=false,size_t maxBody=192*1024,const char* accept="application/json"){
 riohub::TraceScope trace(service);
 Serial.printf("[%s] HTTPS start, heap=%lu PSRAM=%lu\n",service,(unsigned long)ESP.getFreeHeap(),(unsigned long)ESP.getFreePsram());
 WiFiClientSecure client;client.setCACert(ROOT_CA);client.setHandshakeTimeout(optional?6:12);
 HTTPClient http;http.setConnectTimeout(optional?5000:10000);http.setTimeout(optional?7000:15000);http.setReuse(false);
 if(!http.begin(client,url)){trace.issue=(int)Issue::Transport;d={Issue::Transport,0};Serial.printf("[%s] HTTP begin failed\n",service);return false;}
 const char* headers[]={"Content-Type","Content-Encoding"};
 http.collectHeaders(headers,2);
 http.setUserAgent("RioEink/1.6.0 (personal weather display)");
 http.addHeader("Accept",accept);http.addHeader("Accept-Encoding","identity");
 int code=http.GET();trace.http=code;int declared=http.getSize();
 Serial.printf("[%s] HTTP %d (size=%d)\n",service,code,declared);
 if(code!=200){
  if(code<=0){d={Issue::Transport,code};char err[160]={};int tls=client.lastError(err,sizeof(err));
   Serial.printf("[%s] %s; TLS=%d %s\n",service,HTTPClient::errorToString(code).c_str(),tls,err);}
  else d={Issue::HTTP,code};
  trace.issue=(int)d.issue;trace.detail=d.detail;http.end();return false;
 }
 String ct=http.header("Content-Type");ct.toLowerCase();
 if(ct.length()&&ct.indexOf("json")<0){trace.issue=(int)Issue::JSON;d={Issue::JSON,0};Serial.printf("[%s] Non-JSON content type\n",service);http.end();return false;}
 BoundedBody body(maxBody);
 if(!body.buf||(declared>=0&&(size_t)declared>body.cap)){
  trace.issue=(int)Issue::JSON;d={Issue::JSON,0};Serial.printf("[%s] Response exceeds bounded buffer\n",service);http.end();return false;
 }
 int n=http.writeToStream(&body);http.end();
 if(n<0||body.getWriteError()||!body.used||(declared>=0&&body.used!=(size_t)declared)){
  trace.issue=(int)Issue::Transport;trace.detail=n;d={Issue::Transport,n};Serial.printf("[%s] Incomplete HTTP body: %d bytes=%u\n",service,n,(unsigned)body.used);return false;
 }
 const char* raw=(const char*)body.buf;
 DeserializationError result=filter?deserializeJson(data,raw,body.used,DeserializationOption::Filter(*filter),DeserializationOption::NestingLimit(25)):deserializeJson(data,raw,body.used,DeserializationOption::NestingLimit(15));
 if(result||data.overflowed()){
  trace.issue=(int)Issue::JSON;d={Issue::JSON,0};Serial.printf("[%s] JSON failed: %s; overflow=%d\n",service,result.c_str(),data.overflowed());return false;
 }
 Serial.printf("[%s] JSON OK, bytes=%u\n",service,(unsigned)body.used);d={};trace.ok=true;return true;
}
// RSS is an alternate official WordPress endpoint. The REST API of
// Aguas do Rio currently returns HTTP 500. Reject incomplete or oversized bodies.
static bool getWater(const String& url,const char* target,AlertSource src,time_t now){
 riohub::TraceScope trace(src==SRC_WATER_T?"ALERT/WATER-T":"ALERT/WATER-V");
 WiFiClientSecure client;client.setCACert(ROOT_CA);client.setHandshakeTimeout(6);
 HTTPClient http;http.setConnectTimeout(4500);http.setTimeout(6000);http.setReuse(false);
 if(!http.begin(client,url))return false;
 const char* h[]={"Content-Type"};http.collectHeaders(h,1);
 http.setUserAgent("RioEink/1.6.0 (personal display)");http.addHeader("Accept","application/rss+xml, application/xml");http.addHeader("Accept-Encoding","identity");
 int code=http.GET(),declared=http.getSize();trace.http=code;String ct=http.header("Content-Type");ct.toLowerCase();
 if(code!=200||ct.indexOf("xml")<0){Serial.printf("[ALERT/WATER] HTTP %d type=%s\n",code,ct.c_str());http.end();return false;}
 BoundedBody body(160*1024);if(!body.buf||(declared>=0&&(size_t)declared>body.cap)){http.end();return false;}
 int n=http.writeToStream(&body);http.end();
 if(n<0||body.getWriteError()||!body.used||(declared>=0&&(size_t)declared!=body.used))return false;
 trace.ok=parseWaterFeed((const char*)body.buf,body.used,target,alertFresh,now,src);return trace.ok;
}
static String localDayString(time_t t){char b[11];tm lt{};localtime_r(&t,&lt);strftime(b,sizeof b,"%Y-%m-%d",&lt);return String(b);}
static bool fetchAlertCor(time_t now){
 Diagnostic d;JsonDocument j(&jsonAllocator);String url=String("https://cor.rio/wp-json/wp/v2/posts?per_page=40&_fields=date,title,excerpt,categories&after=")+localDayString(now-8*86400)+"T00%3A00%3A00";
 return getJson(url,j,"ALERT/COR",d,nullptr,true,65536)&&parseCorAlerts(j,alertFresh,now);
}
static bool fetchAlertInmet(time_t now){
 Diagnostic d;JsonDocument j(&jsonAllocator),filter;inmetAlertFilter(filter);
 return getJson("https://apiprevmet3.inmet.gov.br/avisos/ativos",j,"ALERT/INMET",d,&filter,true,1536*1024)&&parseInmetAlerts(j,alertFresh,now);
}
static bool fetchAlertLight(time_t now){
 Diagnostic d;JsonDocument j(&jsonAllocator),filter;
 for(const char* field:{"cityslug","surbubslug","data","timerange"})filter["d"]["results"][0][field]=true;
 filter["d"]["__next"]=true;
 String url="https://light.com.br/_api/Web/Lists/GetByTitle('Localizacoes')/Items?%24select=cityslug,surbubslug,data,timerange&%24top=100&%24filter=data%20ge%20datetime%27";
 url+=localDayString(now)+"T00%3A00%3A00%27%20and%20data%20lt%20datetime%27"+localDayString(now+2*86400)+"T00%3A00%3A00%27%20and%20cityslug%20eq%20%27rio-de-janeiro%27%20and%20(surbubslug%20eq%20%27tijuca%27%20or%20surbubslug%20eq%20%27vila-isabel%27%20or%20surbubslug%20eq%20%27centro%27%20or%20surbubslug%20eq%20%27urca%27%20or%20surbubslug%20eq%20%27maracana%27%20or%20surbubslug%20eq%20%27praca-da-bandeira%27)";
 return getJson(url,j,"ALERT/LIGHT",d,&filter,true,65536,"application/json; odata=verbose")&&parseLightAlerts(j,alertFresh,now);
}
static bool fetchAlertAir(time_t now){
 Diagnostic d;JsonDocument j(&jsonAllocator);
 String url="https://pgeo3.rio.rj.gov.br/arcgis/rest/services/Meio_Ambiente/Dados_di%C3%A1rios_do_%C3%8Dndice_de_Qualidade_do_ar_IQAR/MapServer/1/query?where=codnum%20IN%20(8,3)%20AND%20data%20IS%20NOT%20NULL%20AND%20iqar%20IS%20NOT%20NULL%20AND%20data%20%3E%3D%20date%20%27";
 url+=localDayString(now)+"%27&outFields=data,codnum,iqar,poluente&returnGeometry=false&orderByFields=data%20DESC&resultRecordCount=40&f=json";
 return getJson(url,j,"ALERT/AIR",d,nullptr,true,32768)&&parseAirAlerts(j,alertFresh,now);
}
static bool alertsNetworkEnabled(){return alertMask&((1u<<METEO)|(1u<<STAGE)|(1u<<HEAT)|(1u<<TRAFFIC)|(1u<<WATER)|(1u<<SURF)|(1u<<AIR)|(1u<<METRO)|(1u<<POWER));}
static void updateCityAlerts(bool full,time_t now,bool noon){
 uint32_t start=millis();const uint32_t budget=full?28000u:10000u;
 // The screen was already committed. Never propagate failures to weather.
 auto ready=[&](){return stationHasIP()&&millis()-start<budget;};
 auto run=[&](AlertSource src,auto fn){if(!ready())return;alertFresh=AlertStore{};bool ok=fn();if(ok)mergeAlerts(alertCache,alertFresh,src,now);Serial.printf("[ALERTS] source=%u ok=%d\n",(unsigned)src,ok);};
 if(alertMask&((1u<<STAGE)|(1u<<HEAT)|(1u<<TRAFFIC)|(1u<<SURF)|(1u<<METRO)|(1u<<METEO)))run(SRC_COR,[&](){return fetchAlertCor(now);});
 if(alertMask&((1u<<METEO)|(1u<<HEAT)|(1u<<SURF)))run(SRC_INMET,[&](){return fetchAlertInmet(now);});
 if(full){
  // Morning and noon alternate utility order so a slow source does not
  // perpetually starve the same subsequent source.
  auto water=[&](){if(enabledAlert(alertMask,WATER)){run(SRC_WATER_T,[&](){return getWater("https://www.aguasdorio.com.br/?s=Tijuca&feed=rss2","Tijuca",SRC_WATER_T,now);});run(SRC_WATER_V,[&](){return getWater("https://www.aguasdorio.com.br/?s=Vila+Isabel&feed=rss2","Vila Isabel",SRC_WATER_V,now);});}};
  auto power=[&](){if(enabledAlert(alertMask,POWER))run(SRC_LIGHT,[&](){return fetchAlertLight(now);});};
  if(noon){power();water();}else{water();power();}
  if(enabledAlert(alertMask,AIR))run(SRC_AIR,[&](){return fetchAlertAir(now);});
 }
 pruneAlerts(alertCache,now);persistAlertCache();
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
static CorGaugeResult fetchGauges(const char* today,int area){
 Diagnostic optional;JsonDocument json(&jsonAllocator);CorGaugeResult gauge;
 if(getJson("https://appcor.cor-rio.work/api/estacoes-chuva/",json,"COR/GAUGES",optional,nullptr,true,32768))
  gauge=parseCorGauges(json,today,time(nullptr),area);
 Serial.printf("[COR/GAUGES] fresh=%d primary daily minimum10=%d recent1h10=%d\n",gauge.fresh,gauge.primaryMin10,gauge.recent10);
 return gauge;
}
static bool fetchShortRisk(const char* today,AfternoonRisk& risk,int startHour){
 Diagnostic optional;JsonDocument json(&jsonAllocator);
 String url=weatherLocations(true)+"&hourly=precipitation_probability,precipitation,weather_code&forecast_days=2";
 return getJson(url,json,"WEATHER/SHORT",optional,nullptr,true,32768)&&parseShortRisk(json,today,risk,startHour);
}
static WakeRisk wakeRisk(const AfternoonRisk& r,bool weatherOK,const State& s,const CorGaugeResult& gauge){
 return {r.complete,weatherOK,r.thunder,r.disagreement,s.localForecast,r.maxProbability,r.mm10,gauge.recent10};
}
static void refineForecast(const char* today,State& s,AfternoonRisk& risk,int startHour){
 Diagnostic optional;uint32_t started=millis();RainSignals signals;

 {
  JsonDocument json(&jsonAllocator);
  String url=weatherLocations(true)+"&models=ecmwf_ifs,gfs_seamless,icon_seamless,gem_seamless&daily=precipitation_sum,weather_code&hourly=precipitation,weather_code&forecast_days=7";
  bool ok=getJson(url,json,"MODELS",optional,nullptr,true,192*1024)&&applyModels(json,s,risk,startHour,&signals);
  if(!ok)risk.complete=false;
  Serial.printf("[MODELS] complete=%d area=%s mean_mm10=%d range=%d..%d\n",ok,areaName(s.baseArea),s.days[0].mm10,s.days[0].mmLow10,s.days[0].mmHigh10);
 }
 if(millis()-started<27000&&s.baseArea<4){
  const double lats[]={LATITUDE,TIJUCA_LAT,URCA_LAT,VILA_LAT},lons[]={LONGITUDE,TIJUCA_LON,URCA_LON,VILA_LON};
  String url=String("https://ensemble-api.open-meteo.com/v1/ensemble?latitude=")+String(lats[s.baseArea],5)+"&longitude="+String(lons[s.baseArea],5)
     +"&models=ecmwf_ifs025_ensemble,ncep_gefs025&daily=precipitation_sum&timezone=America%2FSao_Paulo&forecast_days=7";
  JsonDocument json(&jsonAllocator);
  int n=getJson(url,json,"ENSEMBLE",optional,nullptr,true,65536)?applyEnsemble(json,s,&signals):0;
  Serial.printf("[ENSEMBLE] days=%d daily_rain=%d%% mm10=%d range=%d..%d tomorrow10=%d (%d..%d) risk20=%d/%d\n",n,s.days[0].rain,s.days[0].mm10,s.days[0].mmLow10,s.days[0].mmHigh10,s.days[1].mm10,s.days[1].mmLow10,s.days[1].mmHigh10,signals.ensembleP20[0],signals.ensembleP20[1]);
 }
 // Look back 24 hours: the 05:00 update often precedes today's COR bulletin.
 int bulletin=-1;
 if(millis()-started<34000){
  JsonDocument json(&jsonAllocator);char yesterday[11];time_t t=time(nullptr)-86400;tm lt;localtime_r(&t,&lt);strftime(yesterday,sizeof yesterday,"%Y-%m-%d",&lt);
  String url=String("https://cor.rio/wp-json/wp/v2/posts?search=Alerta%20Rio&per_page=12&_fields=date,title&after=")+yesterday+"T00%3A00%3A00";
  if(getJson(url,json,"COR",optional,nullptr,true,65536))bulletin=parseBulletin(json,today);
  Serial.printf("[COR] Applicable bulletin=%d\n",bulletin);
 }
 // INMET is the official independent fallback when COR has no applicable
 // bulletin. Its response includes large inline icons, so filter to summaries.
 if(bulletin<0&&millis()-started<42000){
  JsonDocument json(&jsonAllocator),filter;
  char date[11];snprintf(date,sizeof date,"%.2s/%.2s/%.4s",today+8,today+5,today);
  auto day=filter["3304557"][date];for(const char* k:{"manha","tarde","noite","dia"})day[k]["resumo"]=true;
  if(getJson("https://apiprevmet3.inmet.gov.br/previsao/3304557",json,"INMET",optional,&filter,true,512*1024))bulletin=parseInmet(json,today);
  Serial.printf("[INMET] Applicable forecast=%d\n",bulletin);
 }
 s.localForecast=bulletin==1;

 if(s.localForecast)risk.complete=false;
 updateRainContext(alertCache,s,signals,time(nullptr));
 pruneAlerts(alertCache,time(nullptr));persistAlertCache();
}
static bool fetchWeather(const char* today,State& state,AfternoonRisk& risk,Diagnostic& d,int startHour){
 IPAddress ip;
 if(!WiFi.hostByName("api.open-meteo.com",ip)){
  Serial.println("[WEATHER] DNS failed");d={Issue::DNS,0};return false;
 }
 Serial.printf("[WEATHER] DNS OK: %s\n",ip.toString().c_str());
 {
  JsonDocument json(&jsonAllocator);
  if(getJson(weatherUrl(true),json,"WEATHER/4",d)){
   if(parsePriorityWeather(json,today,state,risk,startHour)){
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
 if(!parseTijucaFallback(json,today,state,risk,startHour)){
  d={Issue::Data,0};Serial.printf("[WEATHER/1] Invalid data for date %s\n",today);return false;
 }
 Serial.println("[WEATHER/1] Valid Tijuca forecast; conservative afternoon check");
 d={};return true;
}
static bool fetchMatch(const char* today,State& state){
 if(!matchEnabled()){state.match=NONE;state.matchStale=false;return true;}
 // 'all' returns Flamengo's competition schedule. Date range may be ignored by ESPN;
 // stream parser retains only the tiny subset needed. No API key or account.
 String url=String("https://site.api.espn.com/apis/site/v2/sports/soccer/all/teams/819/schedule?season=")+String(today).substring(0,4);
 JsonDocument filter;JsonDocument json(&jsonAllocator);espnFilter(filter);Diagnostic matchDiagnostic;
 Match match;char hhmm[6];
 if(!getJson(url,json,"MATCH",matchDiagnostic,&filter,true,1024*1024)||!parseMatch(json,today,match,hhmm)||match==UNKNOWN){
  Serial.println("[MATCH] Unavailable/unknown; forecast remains unchanged");return false;
 }
 // Reuse the same response for tomorrow; the current-day stadium is still
 // only the icon. At year rollover the season cannot confirm tomorrow.
 String tomorrow=localDayString(time(nullptr)+86400);Match next=UNKNOWN;char nextTime[6];
 if(parseMatch(json,tomorrow.c_str(),next,nextTime)&&next!=UNKNOWN){
  clearAlerts(alertCache,SRC_MATCH);
  if(next==MARACANA){char b[96];if(nextTime[0])snprintf(b,sizeof b,"Jogo no Maracanã · %s",nextTime);else snprintf(b,sizeof b,"Jogo no Maracanã");time_t d=localStamp(tomorrow.c_str());addAlert(alertCache,GAME,SRC_MATCH,76,d,d+86400,b);}
  persistAlertCache();
 }
 // Only a definitive result may replace a prior same-day confirmed match.
 state.match=match;state.matchStale=false;snprintf(state.matchDate,11,"%s",today);snprintf(state.matchTime,6,"%s",hhmm);Serial.printf("[MATCH] confirmed=%u at %s\n",match,hhmm);return true;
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
static bool displayState(const State& s){renderPanel(s,{});return sendFrame();}
static void showProvision(const char* ssid,const char* pw,bool ok){
 frame.clear();frame.text(24,20,"RIO DE JANEIRO",dayFont);frame.rect(24,68,752,2);
 frame.text(24,88,ok?"Configuração de Wi-Fi":"Wi-Fi indisponível",tomorrowFont);
 if(ok){frame.text(24,162,"1. Conecte o celular à rede abaixo:",bodyFont);frame.text(24,194,ssid,dayFont);frame.text(24,248,"Senha temporária:",bodyFont);frame.text(24,278,pw,tomorrowFont);frame.text(24,348,"2. Abra  http://192.168.4.1  e informe sua rede.",mediumFont);frame.text(24,405,"Janela de configuração: 3 minutos. Se expirar, pressione RESET.",captionFont);}
 else frame.text(24,174,"Pressione RESET para tentar novamente.",bodyFont);
 sendFrame();
}
// Binary-compatible previous cache layouts. Copy fields rather than casting
// or discarding a still usable forecast if the first boot is offline.
struct LegacyDay140{
 char date[11],sunrise[6],sunset[6];int16_t code,hi,lo,rain,mm10,humLow,humHigh,feels,uv10,wind,periods[4];
};
struct LegacyDay141{
 char date[11],sunrise[6],sunset[6];int16_t code,hi,lo,rain,mm10,humLow,humHigh,feels,uv10,wind,periods[4],mmHigh10;bool possibleRain;
};
template<typename D> struct LegacyCommon {
 uint32_t version;D days[7];uint8_t count,todayArea,baseArea;Match match;
 bool matchStale,weatherStale,lowBattery,batteryUnknown;
 char matchTime[6],matchDate[11],updatedDate[11],updatedTime[6];
};
// The 1.4.1 State includes two additional flags after updatedTime.
struct LegacyState141{
 uint32_t version;LegacyDay141 days[7];uint8_t count,todayArea,baseArea;Match match;
 bool matchStale,weatherStale,lowBattery,batteryUnknown;
 char matchTime[6],matchDate[11],updatedDate[11],updatedTime[6];
 bool localRain,localForecast;
};
struct LegacyState142{
 uint32_t version;Day days[7];uint8_t count,todayArea,baseArea;Match match;
 bool matchStale,weatherStale,lowBattery,batteryUnknown;
 char matchTime[6],matchDate[11],updatedDate[11],updatedTime[6];
 bool localRain,localForecast,nearbyRain;
};
template<typename S> struct LegacySaved{S state;uint32_t visible;};
template<typename S> static bool migrateLegacy(Preferences& p,const char* key,uint32_t ver){
 LegacySaved<S> old{};
 if(p.getBytesLength(key)!=sizeof(old)||p.getBytes(key,&old,sizeof(old))!=sizeof(old)||old.state.version!=ver||old.state.count>7)return false;
 auto &o=old.state;State s{};s.version=VERSION;
 if(o.baseArea>3||o.todayArea>3||o.match>MARACANA)return false;
 s.count=o.count;s.baseArea=o.baseArea;s.todayArea=o.todayArea;s.match=o.match;s.matchStale=o.matchStale;s.weatherStale=true;s.lowBattery=o.lowBattery;s.batteryUnknown=o.batteryUnknown;
 memcpy(s.matchTime,o.matchTime,sizeof s.matchTime);memcpy(s.matchDate,o.matchDate,sizeof s.matchDate);memcpy(s.updatedDate,o.updatedDate,sizeof s.updatedDate);memcpy(s.updatedTime,o.updatedTime,sizeof s.updatedTime);
 for(int i=0;i<s.count;i++){
  auto& a=o.days[i];auto& d=s.days[i];
  if(a.date[10]||!isoDate(a.date)||!validWmo(a.code)||a.hi<a.lo)return false;
  memcpy(d.date,a.date,11);d.hi=a.hi;d.lo=a.lo;d.code=a.code;d.rain=a.rain;d.mm10=a.mm10;d.humLow=a.humLow;d.humHigh=a.humHigh;
  for(int j=0;j<4;j++)d.periods[j]=a.periods[j];
  if constexpr (std::is_same<S,LegacyState142>::value){d.mmLow10=a.mmLow10;d.mmHigh10=a.mmHigh10;d.possibleRain=a.possibleRain;d.dailyProbability=a.dailyProbability;}
 }
 // 1.4.1 cached mm10 was a lower bound when a range was present. Suppress
 // its amount rather than misleadingly treating that lower bound as mean.
 if(ver==0x52494F06)for(int i=0;i<s.count;i++)s.days[i].mm10=INVALID;
 saved.state=s;saved.visible=0;Serial.printf("[CACHE] Migrated %s\n",key);return true;
}
static bool loadSaved(){
 Preferences p;if(!p.begin("rio-eink",true))return false;
 bool ok=p.getBytesLength("state143")==sizeof(saved)&&p.getBytes("state143",&saved,sizeof(saved))==sizeof(saved)&&saved.state.version==VERSION&&saved.state.count<=7;
 if(!ok)ok=migrateLegacy<LegacyState142>(p,"state142",0x52494F07);
 if(!ok)ok=migrateLegacy<LegacyState141>(p,"state141",0x52494F06);
 if(!ok)ok=migrateLegacy<LegacyCommon<LegacyDay140>>(p,"state",0x52494F05);
 p.end();return ok;
}
static void saveState(const State& s,uint32_t hash){
 saved.state=s;saved.visible=hash;
 Preferences p;if(p.begin("rio-eink",false)){if(p.putBytes("state143",&saved,sizeof(saved))!=sizeof(saved))Serial.println("NVS write error");p.end();}
}
static void sleepUntilNext(bool demo=false,const WakeRisk& risk=WakeRisk{},bool hasForecast=true,bool critical=false,bool allowExtras=false,bool lowBattery=false,JsonDocument* hubReport=nullptr){
 digitalWrite(BAT_EN,LOW);gpio_hold_en((gpio_num_t)BAT_EN);gpio_deep_sleep_hold_en();
 uint64_t seconds=3600;time_t now=time(nullptr);WakePlan plan{3600,Slot::None,true};
 if(clockValid()){
  time_t base=now;
  // Consume the planned slot if the slow RTC woke slightly early.
  if(esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_TIMER&&scheduledEpoch>now&&scheduledEpoch-now<7200)base=scheduledEpoch;
  tm t;localtime_r(&base,&t);
  plan=adaptivePlan(t.tm_hour*3600+t.tm_min*60+t.tm_sec,t.tm_mon+1,risk,allowExtras);
  seconds=(uint64_t)(base-now)+plan.seconds;
 }
 uint64_t regular=seconds;
 seconds=cappedRetry(seconds,emptyForecastFailures,hasForecast,critical||lowBattery);
 scheduledEpoch=clockValid()?now+seconds:0;
 scheduledSlot=seconds==regular?plan.slot:Slot::None;
 scheduledFull=seconds==regular?plan.full:true;
 if(demo){scheduledEpoch=0;scheduledSlot=Slot::None;seconds=86400;}
 if(hubReport&&riohub::active){
  auto r=(*hubReport)["report"];r["next_epoch"]=scheduledEpoch;r["next_slot"]=(unsigned)scheduledSlot;r["next_full"]=scheduledFull;r["awake_ms"]=millis();
  riohub::report(*hubReport);
 }
 wifiOff();
 if(scheduledEpoch>0&&clockValid()){time_t left=scheduledEpoch-time(nullptr);seconds=left>0?(uint64_t)left:1;}
 Serial.printf("[SLEEP] %llu s, next slot=%u, full=%d, empty failures=%u\n",(unsigned long long)seconds,(unsigned)scheduledSlot,scheduledFull,(unsigned)emptyForecastFailures);
 Serial.flush();esp_sleep_enable_timer_wakeup(seconds*1000000ULL);esp_deep_sleep_start();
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
 Serial.printf("\nRio E-Ink 1.6.0 4G | wake=%d | heap=%lu | PSRAM=%lu\n",(int)esp_sleep_get_wakeup_cause(),(unsigned long)ESP.getFreeHeap(),(unsigned long)ESP.getFreePsram());
 setenv("TZ",TZ_RIO,1);tzset();
 const float v=voltage();const int pct=batteryPercent(v);Serial.printf("Battery %.3f V, ~%d%%\n",v,pct);
 loadAlertConfig();riohub::load(alertMask,ENABLE_ADAPTIVE);if(riohub::loaded)alertMask=riohub::settings.mask;loadAlertCache();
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
 bool extras=optionalAllowed(ENABLE_ADAPTIVE&&riohub::settings.adaptive,pct,critical);
 // A reset always forces a full refresh. Timer wake carries its planned slot.
 const Slot slot=manual?Slot::None:scheduledSlot;
 const bool extraSlot=optionalSlot(slot);
 const bool skipOptional=extraSlot&&!extras;
 bool network=false,validClock=false;
 if(critical){diagnostic={Issue::Battery,0};Serial.println("[BATTERY] Critical voltage; network skipped.");}
 else if(skipOptional)Serial.println("[BATTERY] Optional wake skipped; retaining forecast.");
 else network=connectWifi(diagnostic);
 if(network){
  const bool hubOK=riohub::check(pct,v);
  if(hubOK){alertMask=riohub::settings.mask;extras=optionalAllowed(ENABLE_ADAPTIVE&&riohub::settings.adaptive,pct,critical);}
  validClock=syncClock();if(!validClock)diagnostic={Issue::Clock,0};
 }
 char today[11],hm[6];dateNow(today,hm);
 ageMatch(s,today);
 tm local{};time_t epoch=time(nullptr);if(clockValid())localtime_r(&epoch,&local);
 const int startHour=riskStartHour(local.tm_hour);
 bool weatherOK=false,fullOK=false;AfternoonRisk risk;CorGaugeResult gauge;
 bool sameDay=s.count&&isoDate(today)&&!strcmp(s.days[0].date,today);
 if(network&&validClock){
  // In the stable rainy-season case, perform just a small 48h/hourly request
  // and gauge query. A new risk, recent rain or missing data promotes to full.
  bool light=extraSlot&&!scheduledFull&&sameDay&&!s.weatherStale&&riohub::pending.command!=riohub::Command::Full;
  if(light){
   gauge=fetchGauges(today,s.baseArea);
   bool shortOK=fetchShortRisk(today,risk,startHour);
   bool newObservation=gauge.primaryMin10>=4&&gauge.primaryMin10>s.observedMin10;
   bool promote=!shortOK||!gauge.fresh||newObservation||moderateRisk(wakeRisk(risk,shortOK,s,gauge));
   Serial.printf("[ADAPTIVE] light=%d shortOK=%d promote=%d\n",light,shortOK,promote);
   if(!promote)weatherOK=true;
  }
  if(!weatherOK){
   int oldArea=s.baseArea;
   fullOK=fetchWeather(today,s,risk,diagnostic,startHour);weatherOK=fullOK;
   // Gauges are independent of the weather provider: update a usable
   // same-day cached forecast even if the numerical service is unavailable.
   if(!light||!gauge.fresh||s.baseArea!=oldArea)gauge=fetchGauges(today,s.baseArea);
   if(fullOK)refineForecast(today,s,risk,startHour);
  }
 }else if(!skipOptional&&matchEnabled()){if(s.match==MARACANA)s.matchStale=true;else s.match=UNKNOWN;}
 if(!matchEnabled())s.match=NONE;
 if(!weatherOK&&(!skipOptional||!sameDay))ageForecast(s,today);
 if(s.count&&isoDate(today)&&!strcmp(s.days[0].date,today)&&gauge.fresh)applyCorGauges(gauge,s,risk);
 if(weatherOK||s.count||critical)emptyForecastFailures=0;
 else if(emptyForecastFailures<4)++emptyForecastFailures;
 Serial.printf("[RESULT] weather=%d, cached_days=%u, diagnostic=%u, detail=%d\n",weatherOK,(unsigned)s.count,(unsigned)diagnostic.issue,diagnostic.detail);
 // Commit the forecast to the physical panel and NVS BEFORE attempting sports.
 // If sports stalls, fails, or resets the MCU, today's forecast is already visible.
 if(fullOK){memcpy(s.updatedDate,today,11);memcpy(s.updatedTime,hm,6);}
 const bool sportsDue=matchEnabled()&&network&&validClock&&fullOK&&pct>=10&&
    (!extraSlot||(slot==Slot::Afternoon&&(s.match==UNKNOWN||s.matchStale)));
 const bool cityDue=network&&validClock&&pct>=10&&!critical&&alertsNetworkEnabled()&&(!extraSlot||scheduledFull||slot==Slot::Afternoon);
 if(clockValid())pruneAlerts(alertCache,time(nullptr));
 if(!sportsDue&&!cityDue&&!riohub::active)wifiOff();
 renderPanel(s,diagnostic);
 const uint32_t hash=frame.hash();
 bool screenOK=true,refreshed=false;
 if(!haveCache||hash!=saved.visible||manual||riohub::pending.command==riohub::Command::Redraw){
  if(!critical||v>=3.10f){
   screenOK=sendFrame();refreshed=screenOK;
   if(screenOK)saveState(s,hash);
  }else {screenOK=false;Serial.println("Critical battery: skip display and Wi-Fi.");}
 }else {
  Serial.println("No visual change; no e-paper refresh.");
  if(memcmp(&s,&saved.state,sizeof s))saveState(s,hash);
 }
 Serial.println("[WEATHER] Display stage complete; sports and city alerts are optional");
 // No sports when weather failed, display failed, battery low, or after a
 // successful sports check at the optional afternoon slot. A new icon alone can cause a
 // second refresh on match day. No refresh for unchanged match state.
 if((sportsDue||cityDue)&&screenOK){
  if(sportsDue&&!fetchMatch(today,s)){
   if(s.match==MARACANA)s.matchStale=true;
   else{s.match=UNKNOWN;s.matchTime[0]=0;s.matchStale=false;}
  }
  if(cityDue)updateCityAlerts(!extraSlot,time(nullptr),local.tm_hour>=12);
  if(!riohub::active)wifiOff();
  renderPanel(s,diagnostic);
  const uint32_t matchHash=frame.hash();
  if(matchHash!=hash){
   if(sendFrame()){saveState(s,matchHash);refreshed=true;}else screenOK=false;
  }else if(memcmp(&s,&saved.state,sizeof s))saveState(s,hash);
 }else if(!riohub::active)wifiOff();
 // Use the remaining-day risk, not whole-day totals, to decide the next slot.
 // The general local bulletin can trigger the early evening, but never 20:30
 // on its own; only substantial remaining rain, thunder or disagreement can.
 WakeRisk decision=wakeRisk(risk,weatherOK,s,gauge);
 Serial.printf("[ADAPTIVE] slot=%u full=%d complete=%d remaining=%d%%/%.1fmm thunder=%d spread=%d recent=%.1fmm allowed=%d\n",
  (unsigned)slot,fullOK,decision.complete,decision.probability,decision.remaining10/10.0,decision.thunder,decision.disagreement,decision.recent10/10.0,extras);
 JsonDocument report;
 if(riohub::active){
  const auto cmd=riohub::pending;const bool commandOK=cmd.command==riohub::Command::Full?fullOK:cmd.command==riohub::Command::Redraw?screenOK&&refreshed:true;
  const bool acked=cmd.id&&riohub::acknowledge(cmd.id);
  riohub::common(report,"report",pct,v);auto r=report["report"].to<JsonObject>();
  r["weather_ok"]=weatherOK;r["full"]=fullOK;r["clock_ok"]=validClock;r["display_ok"]=screenOK;r["refreshed"]=refreshed;
  r["match"]=(unsigned)s.match;r["stale"]=s.weatherStale;r["cached_days"]=s.count;r["base_area"]=s.baseArea;r["issue"]=(int)diagnostic.issue;r["detail"]=diagnostic.detail;
  r["recent10"]=gauge.recent10;r["observed10"]=s.observedMin10;r["remaining10"]=decision.remaining10;r["remaining_probability"]=decision.probability;
  r["frame_hash"]=saved.visible;r["forecast_date"]=s.updatedDate;r["forecast_time"]=s.updatedTime;
  if(acked){r["command_id"]=cmd.id;r["command_result"]=commandOK?"ok":"failed";}
  riohub::addTrace(r["services"].to<JsonArray>());
  auto days=r["days"].to<JsonArray>();for(unsigned i=0;i<s.count&&i<7;i++){auto& d=s.days[i];auto a=days.add<JsonObject>();a["date"]=d.date;a["lo"]=d.lo;a["hi"]=d.hi;a["rain"]=d.rain;a["mm10"]=d.mm10;a["low10"]=d.mmLow10;a["high10"]=d.mmHigh10;a["daily_probability"]=d.dailyProbability;a["code"]=d.code;}
  auto alerts=r["alerts"].to<JsonArray>();unsigned n=0;for(auto& a:alertCache.entries)if(alertValid(a)&&n<12){auto j=alerts.add<JsonObject>();j["text"]=a.text;j["source"]=a.source;j["kind"]=a.kind;j["priority"]=a.priority;j["start"]=a.start;j["end"]=a.end;j["visible"]=enabledAlert(alertMask,(AlertKind)a.kind);++n;}
 }
 sleepUntilNext(false,decision,s.count>0,critical,extras,s.lowBattery,riohub::active?&report:nullptr);
}
void loop(){}

