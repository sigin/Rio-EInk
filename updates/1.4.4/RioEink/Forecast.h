#pragma once
#include <ArduinoJson.h>
#include "Panel.h"

namespace rio {
inline bool leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
inline int daysInMonth(int y,int m){static const int n[]={31,28,31,30,31,30,31,31,30,31,30,31};return n[m-1]+(m==2&&leap(y));}
inline bool isoDate(const char* s){int y=0,m=0,d=0;
 if(!s||strlen(s)!=10||s[4]!='-'||s[7]!='-')return false;
 for(int i=0;i<10;i++)if(i!=4&&i!=7&&(s[i]<'0'||s[i]>'9'))return false;
 return sscanf(s,"%d-%d-%d",&y,&m,&d)==3&&y>=2020&&y<=2100&&m>=1&&m<=12&&d>=1&&d<=daysInMonth(y,m);
}
inline bool followingDate(const char* today,char* tomorrow);
inline bool validWmo(int c){return c==0||c==1||c==2||c==3||c==45||c==48||c==51||c==53||c==55||c==56||c==57||c==61||c==63||c==65||c==66||c==67||c==71||c==73||c==75||c==77||c==80||c==81||c==82||c==85||c==86||c==95||c==96||c==99;}
inline bool localGameDate(const char* iso,char* date,char* hhmm){
 int y,m,d,h,mi;
 if(!iso||strlen(iso)<17||strlen(iso)>25||iso[10]!='T'||iso[13]!=':'||iso[strlen(iso)-1]!='Z')return false;
 char utcDate[11];memcpy(utcDate,iso,10);utcDate[10]=0;if(!isoDate(utcDate))return false;
 for(int k:{11,12,14,15})if(iso[k]<'0'||iso[k]>'9')return false;
 size_t len=strlen(iso);
 if(iso[16]=='Z'){if(len!=17)return false;}
 else {if(iso[16]!=':'||len<20||iso[17]<'0'||iso[17]>'5'||iso[18]<'0'||iso[18]>'9')return false;
  if(len!=20){if(iso[19]!='.')return false;for(size_t i=20;i<len-1;i++)if(iso[i]<'0'||iso[i]>'9')return false;}
 }
 if(sscanf(iso,"%d-%d-%dT%d:%d",&y,&m,&d,&h,&mi)!=5||h<0||h>23||mi<0||mi>59)return false;
 // Rio de Janeiro: UTC-3; fixed offset, matching the current civil time in Brazil.
 h-=3;if(h<0){h+=24;if(--d==0){if(--m==0){m=12;y--;}d=daysInMonth(y,m);}}
 snprintf(date,11,"%04d-%02d-%02d",y,m,d);snprintf(hhmm,6,"%02d:%02d",h,mi);return true;
}
inline int decimal(JsonVariantConst v,float lo,float hi,int scale=1){
 if(v.isNull()||(!v.is<float>()&&!v.is<int>()))return INVALID;
 float n=v.as<float>();if(!isfinite(n)||n<lo||n>hi)return INVALID;
 return roundf(n*scale);
}
inline int dayVal(JsonObjectConst d,const char* key,int i,float lo,float hi,int scale=1){return decimal(d[key][i],lo,hi,scale);}
inline void clockPart(JsonVariantConst v,char* a){
 a[0]=0;const char* s=v.as<const char*>();if(s&&strlen(s)>=16&&s[10]=='T'){memcpy(a,s+11,5);a[5]=0;}
}
inline bool parseWeather(JsonVariantConst doc,const char* today,State& out){
 JsonObjectConst daily=doc["daily"],hourly=doc["hourly"];
 if(daily.isNull()||hourly.isNull()||daily["time"].size()!=7||hourly["time"].size()<24)return false;
 if(!isoDate(today)||strcmp(daily["time"][0]|"",today)!=0)return false;
 Day temp[7]={};
 for(int i=0;i<7;i++){
  Day &a=temp[i];const char* date=daily["time"][i]|"";
  if(!isoDate(date))return false;
  if(i>0){char next[11];if(!followingDate(temp[i-1].date,next)||strcmp(next,date))return false;}
  memcpy(a.date,date,11);a.code=dayVal(daily,"weather_code",i,0,99);a.hi=dayVal(daily,"temperature_2m_max",i,-30,60);a.lo=dayVal(daily,"temperature_2m_min",i,-30,60);
  if(a.hi==INVALID||a.lo==INVALID||!validWmo(a.code)||a.lo>a.hi)return false;
  a.rain=dayVal(daily,"precipitation_probability_max",i,0,100);
  a.mm10=dayVal(daily,"precipitation_sum",i,0,1000,10);
  a.feels=dayVal(daily,"apparent_temperature_max",i,-50,80);
  a.uv10=dayVal(daily,"uv_index_max",i,0,30,10);
  a.wind=dayVal(daily,"wind_speed_10m_max",i,0,300);
  clockPart(daily["sunrise"][i],a.sunrise);clockPart(daily["sunset"][i],a.sunset);
  a.humLow=a.humHigh=INVALID;
  for(int j=0;j<4;j++)a.periods[j]=INVALID;
 }
 JsonArrayConst hours=hourly["time"];
 for(size_t i=0;i<hours.size();i++){
  const char* dt=hours[i]|"";
  if(strlen(dt)!=16||dt[10]!='T'||dt[13]!=':'||dt[14]!='0'||dt[15]!='0'||dt[11]<'0'||dt[11]>'2'||dt[12]<'0'||dt[12]>'9')continue;
  int h=(dt[11]-'0')*10+dt[12]-'0';if(h<0||h>23)continue;
  for(auto &a:temp)if(strncmp(a.date,dt,10)==0){
   int hum=decimal(hourly["relative_humidity_2m"][i],0,100),rain=decimal(hourly["precipitation_probability"][i],0,100);
   if(hum!=INVALID){if(a.humLow==INVALID||hum<a.humLow)a.humLow=hum;if(a.humHigh==INVALID||hum>a.humHigh)a.humHigh=hum;}
   if(rain!=INVALID&&rain>a.periods[h/6])a.periods[h/6]=rain;
   break;
  }
 }
 // Display integer temperatures and exact percent; no sensitivity to raw decimals beyond displayed precision.
 memcpy(out.days,temp,sizeof temp);out.count=7;out.weatherStale=false;out.todayArea=out.baseArea=0;return true;
}
inline bool parseWeather(const JsonDocument& doc,const char* today,State& out){
 return parseWeather(doc.as<JsonVariantConst>(),today,out);
}

// These values are separate from the daily values drawn on screen. A dry afternoon
// does not trigger simply because rain happened or was predicted in the morning.
struct AfternoonRisk {
 bool complete=false;
 int maxProbability=INVALID, mm10=INVALID; // maximum across sites, not a sum of sites
 bool thunder=false, disagreement=false;
};
inline bool wetSeason(int month){return month>=11||month<=4;}
inline bool extraWakeNeeded(int month,bool forecastOK,const AfternoonRisk& risk,
                           int probabilityLimit=30,int mm10Limit=30){
 return wetSeason(month)||!forecastOK||!risk.complete||risk.thunder||
        risk.maxProbability>=probabilityLimit||risk.mm10>=mm10Limit;
}
inline bool followingDate(const char* today,char* tomorrow){
 if(!isoDate(today))return false;
 int y,m,d;sscanf(today,"%d-%d-%d",&y,&m,&d);
 if(d>daysInMonth(y,m))return false;
 if(++d>daysInMonth(y,m)){d=1;if(++m>12){m=1;y++;}}
 snprintf(tomorrow,11,"%04d-%02d-%02d",y,m,d);return true;
}
inline AfternoonRisk parseAfternoonRisk(JsonVariantConst doc,const char* today,int startHour=12){
 AfternoonRisk r;char tomorrow[11];if(!followingDate(today,tomorrow))return r;
 JsonObjectConst hourly=doc["hourly"];JsonArrayConst times=hourly["time"];
 if(startHour<12||startHour>23)return r;
 const uint16_t expected=(1u<<(24-startHour))-1;
 uint16_t precipMask=0,codeMask=0;int total=0;bool invalid=false;
 for(size_t i=0;i<times.size();i++){
  const char* t=times[i]|"";
  if(strlen(t)!=16||t[10]!='T'||t[13]!=':'||t[14]!='0'||t[15]!='0'||t[11]<'0'||t[11]>'2'||t[12]<'0'||t[12]>'9')continue;
  int h=(t[11]-'0')*10+t[12]-'0';if(h>23)continue;
  bool isToday=strncmp(today,t,10)==0;
  int endHour=isToday?h:((strncmp(tomorrow,t,10)==0&&h==0)?24:-1);
  // Hourly rainfall and its probability refer to the preceding hour.
  // Use startHour+1..24:00 including midnight (the current hour is partial).
  if(endHour>startHour&&endHour<=24){
   uint16_t bit=1u<<(endHour-startHour-1);
   int probability=decimal(hourly["precipitation_probability"][i],0,100);
   int amount=decimal(hourly["precipitation"][i],0,1000,10);
   if((precipMask&bit)||probability==INVALID||amount==INVALID)invalid=true;
   else {precipMask|=bit;total+=amount;if(probability>r.maxProbability)r.maxProbability=probability;}
  }
  // Weather code is instantaneous: cover startHour through 23:00.
  if(isToday&&h>=startHour){
   uint16_t bit=1u<<(h-startHour);
   int code=decimal(hourly["weather_code"][i],0,99);
   if((codeMask&bit)||!validWmo(code))invalid=true;
   else {codeMask|=bit;if(code>=95)r.thunder=true;}
  }
 }
 if(precipMask==expected)r.mm10=total;
 r.complete=!invalid&&precipMask==expected&&codeMask==expected;
 return r;
}
inline void combineRisk(AfternoonRisk& result,const AfternoonRisk& local){
 result.complete=result.complete&&local.complete;
 if(local.maxProbability>result.maxProbability)result.maxProbability=local.maxProbability;
 if(local.mm10>result.mm10)result.mm10=local.mm10;
 result.thunder|=local.thunder;result.disagreement|=local.disagreement;
}

// One HTTPS request returns an array of locations in the request order. The
// normal weekly reference remains Centro; if a valid other site has at least
// 3 mm more daily precipitation, all TODAY metrics use that site, with a label.
inline bool parseMultiWeather(const JsonDocument& json,const char* today,State& out,
                              AfternoonRisk& risk,int differenceMM10=30){
 risk=AfternoonRisk{};
 JsonArrayConst locations=json.as<JsonArrayConst>();
 if(locations.isNull()||locations.size()!=3)return false;
 State candidates[3]={};bool valid[3]={};
 risk.complete=true;
 for(int i=0;i<3;i++){
  JsonVariantConst location=locations[i];
  // Open-Meteo omits location_id for site zero. Reject mismatched explicit IDs.
  if(!location.is<JsonObjectConst>()||(!location["location_id"].isNull()&&
     (!location["location_id"].is<int>()||location["location_id"].as<int>()!=i))){
   risk.complete=false;continue;
  }
  valid[i]=parseWeather(location,today,candidates[i]);
  combineRisk(risk,parseAfternoonRisk(location,today));
  if(!valid[i])risk.complete=false;
 }
 int base=-1;
 for(int i=0;i<3;i++)if(valid[i]){base=i;break;}
 if(base<0)return false;
 int chosen=base;
 for(int i=0;i<3;i++){
  if(!valid[i]||candidates[i].days[0].mm10==INVALID||candidates[i].days[0].rain==INVALID)continue;
  if(candidates[chosen].days[0].mm10==INVALID||candidates[chosen].days[0].rain==INVALID||
     candidates[i].days[0].mm10>candidates[chosen].days[0].mm10)chosen=i;
 }
 const Day& ref=candidates[base].days[0];
 if(ref.mm10!=INVALID&&ref.rain!=INVALID&&
    (candidates[chosen].days[0].mm10-ref.mm10<differenceMM10))chosen=base;
 memcpy(out.days,candidates[base].days,sizeof out.days);
 out.days[0]=candidates[chosen].days[0];
 out.count=7;out.weatherStale=false;out.baseArea=base;out.todayArea=chosen;
 return true;
}
// Fallback when a multi-location response cannot be consumed. Accept only a
// valid forecast for the explicitly requested Centro point and its local date.
// The risk is incomplete because Tijuca/Urca were not checked: retain 16h wake.
inline bool parseCentroFallback(const JsonDocument& json,const char* today,State& out,AfternoonRisk& risk){
 JsonVariantConst v=json.as<JsonVariantConst>();
 if(v.is<JsonArrayConst>()){
  if(v.size()!=1)return false;
  v=v[0];
 }
 if(!parseWeather(v,today,out))return false;
 risk=parseAfternoonRisk(v,today);
 risk.complete=false;
 return true;
}
inline void espnFilter(JsonDocument& filter){
 filter["status"]=true;filter["team"]["id"]=true;filter["season"]["year"]=true;filter["requestedSeason"]["year"]=true;filter["timestamp"]=true;
 auto ev=filter["events"][0];ev["date"]=true;ev["timeValid"]=true;
 auto co=ev["competitions"][0];co["date"]=true;co["timeValid"]=true;co["venue"]["fullName"]=true;co["venue"]["id"]=true;co["venue"]["address"]["city"]=true;co["status"]["type"]["name"]=true;
 co["competitors"][0]["team"]["id"]=true;
}
inline bool inactiveMatch(const char* code){
 return strstr(code,"POSTPON")||strstr(code,"CANCEL")||strstr(code,"ABANDON")||strstr(code,"SUSPEND");
}
inline bool parseMatch(const JsonDocument& doc,const char* today,Match& result,char* time){
 time[0]=0;result=UNKNOWN;
 if(!isoDate(today)||strcmp(doc["status"]|"","success")!=0||strcmp(doc["team"]["id"]|"","819")!=0||!doc["events"].is<JsonArrayConst>())return false;
 int year=atoi(today);
 int season=doc["requestedSeason"]["year"]|(doc["season"]["year"]|year);
 if(season!=year)return false;
 auto events=doc["events"].as<JsonArrayConst>();
 if(events.size()==0)return true; // no usable season schedule, not a confirmed "no game"
 result=NONE;
 for(JsonObjectConst e:events){
  const char* eventDate=e["date"]|"";
  JsonArrayConst comps=e["competitions"];
  if(comps.isNull()||comps.size()==0){char d[11],h[6];if(localGameDate(eventDate,d,h)&&strcmp(d,today)==0)result=UNKNOWN;continue;}
  for(JsonObjectConst co:comps){
   char d[11],h[6]; if(!localGameDate(co["date"]|eventDate,d,h)){result=UNKNOWN;continue;}if(strcmp(d,today)!=0)continue;
   const char* status=co["status"]["type"]["name"]|"";
   if(inactiveMatch(status))continue;
   bool fla=false;
   for(JsonObjectConst comp:co["competitors"].as<JsonArrayConst>())if(strcmp(comp["team"]["id"]|"","819")==0)fla=true;
   if(!fla||!status[0]){result=UNKNOWN;continue;}
   if(!strcmp(status,"STATUS_TBD")||!strcmp(status,"STATUS_UNKNOWN")){result=UNKNOWN;continue;}
   const char* venue=co["venue"]["fullName"]|"";
   const char* id=co["venue"]["id"]|"",*city=co["venue"]["address"]["city"]|"";
   if(!venue[0]&&!id[0]){result=UNKNOWN;continue;}
   if(city[0]&&strcmp(city,"Rio de Janeiro")&&strcmp(city,"Rio De Janeiro"))continue;
   if(!strcmp(id,"5120")||venueMatches(venue)){
    result=MARACANA;
    bool tv=co["timeValid"]|(e["timeValid"]|false);
    if(tv)memcpy(time,h,6);
    return true;
   }
  }
 }
 return true;
}
inline void ageForecast(State& s,const char* today){
 s.weatherStale=true;s.localRain=s.localForecast=s.nearbyRain=false;
 if(!isoDate(today)||!s.count){s.observedMin10=INVALID;return;}
 for(int i=0;i<s.count;i++)if(strcmp(s.days[i].date,today)==0){
  if(i){memmove(s.days,s.days+i,(s.count-i)*sizeof(Day));s.count-=i;s.todayArea=s.baseArea;s.observedMin10=INVALID;}
  return;
 }
 // No forecast for today in cache: never show a past date as today's forecast.
 s.count=0;s.observedMin10=INVALID;
}
inline void ageMatch(State& s,const char* today){
 if(!isoDate(today)||strcmp(s.matchDate,today)!=0){s.match=UNKNOWN;s.matchTime[0]=0;s.matchDate[0]=0;s.matchStale=false;}
}
}

