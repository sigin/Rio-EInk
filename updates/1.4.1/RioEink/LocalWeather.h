#pragma once
#include "Forecast.h"
#include <time.h>

namespace rio {
// Keep location IDs identical to 1.4.0; Vila Isabel is appended.
// Temperature, humidity and seven-day reference follow the Grande Tijuca.
// Centro and Urca are secondary: a meaningful wetter forecast can be surfaced.
inline bool parsePriorityWeather(const JsonDocument& json,const char* today,State& out,AfternoonRisk& risk){
 JsonArrayConst loc=json.as<JsonArrayConst>();
 if(loc.size()!=4)return false;
 State c[4]={};bool good[4]={};
 risk=AfternoonRisk{};risk.complete=true;
 for(int i=0;i<4;i++){
  auto v=loc[i];
  if(!v.is<JsonObjectConst>()||(!v["location_id"].isNull()&&(!v["location_id"].is<int>()||v["location_id"].as<int>()!=i))){risk.complete=false;continue;}
  good[i]=parseWeather(v,today,c[i]);
  combineRisk(risk,parseAfternoonRisk(v,today));if(!good[i])risk.complete=false;
 }
 int order[]={1,3,0,2},base=-1;
 for(int i:order)if(good[i]){base=i;break;}
 if(base<0)return false;
 int chosen=base;
 for(int i:order){
  if(!good[i]||i==chosen)continue;
  int m=c[i].days[0].mm10,p=c[chosen].days[0].mm10;
  if(m!=INVALID&&(p==INVALID||m-p>=(i==1||i==3?10:30)))chosen=i;
 }
 memcpy(out.days,c[base].days,sizeof out.days);out.days[0]=c[chosen].days[0];
 out.count=7;out.weatherStale=false;out.baseArea=base;out.todayArea=chosen;out.localRain=out.localForecast=false;
 return true;
}
inline bool parseTijucaFallback(const JsonDocument& json,const char* today,State& out,AfternoonRisk& risk){
 if(!parseCentroFallback(json,today,out,risk))return false;
 out.baseArea=out.todayArea=1;out.localRain=out.localForecast=false;return true;
}
// These are separate numerical solutions, not independent probability samples.
// Use the range of real predicted amounts; never average/add neighborhoods or
// infer a precipitation probability from the fraction of deterministic models.
inline bool applyModels(const JsonDocument& doc,State& s,AfternoonRisk& risk){
 JsonArrayConst places=doc.as<JsonArrayConst>();if(places.size()!=4||s.count<2)return false;
 const char* models[]={"ecmwf_ifs","gfs_seamless","icon_seamless"};
 bool complete=true;
 for(int day=0;day<2;day++){
  Day& d=s.days[day];int area=day==0?s.todayArea:s.baseArea;
  if(area>3){complete=false;continue;}
  auto place=places[area];
  if(!place.is<JsonObjectConst>()||(!place["location_id"].isNull()&&(!place["location_id"].is<int>()||place["location_id"].as<int>()!=area))){complete=false;continue;}
  auto daily=place["daily"].as<JsonObjectConst>();
  if(strcmp(daily["time"][day]|"",d.date)!=0){complete=false;continue;}
  int low=d.mm10,high=d.mm10,n=0,wet=0,thunder=0;
  for(const char* model:models){
   char key[80];snprintf(key,sizeof key,"precipitation_sum_%s",model);
   int mm=dayVal(daily,key,day,0,1000,10);
   if(mm==INVALID){complete=false;continue;}
   n++;if(mm>=2)wet++;
   if(low==INVALID||mm<low)low=mm;
   if(high==INVALID||mm>high)high=mm;
   snprintf(key,sizeof key,"weather_code_%s",model);
   int code=dayVal(daily,key,day,0,99);
   if(code>=95)thunder++;
  }
  if(!n)continue;
  if(n>=2&&(high-low>=10||(low==0&&high>=2))){d.mm10=low;d.mmHigh10=high;}
  else if(d.mm10==INVALID&&n>=2)d.mm10=high;
  if(wet&&d.code<51)d.possibleRain=true;
  // A shared wet signal changes the dry illustration, but do not invent a
  // thunderstorm/strong-rain classification from one model alone.
  if((wet>=2||d.mm10>=10)&&d.code<51)d.code=80;
  if(thunder>=2)d.code=95;
  if(day==0&&(high>=30||wet>=2||thunder)){
   // Daily discordance cannot prove that afternoon will be dry.
   risk.complete=false;if(thunder)risk.thunder=true;
  }
 }
 // Check other neighborhood forecasts, without substituting their amounts
 // or probability for the chosen point. One substantial local signal is enough
 // to show uncertainty when the primary point is dry.
 for(int area=0;area<4;area++){
  auto v=places[area];
  if(!v.is<JsonObjectConst>()||(!v["location_id"].isNull()&&(!v["location_id"].is<int>()||v["location_id"].as<int>()!=area))){complete=false;continue;}
  auto daily=v["daily"].as<JsonObjectConst>();if(strcmp(daily["time"][0]|"",s.days[0].date)){complete=false;continue;}
  int wet=0;
  for(auto model:models){
   char key[80];snprintf(key,sizeof key,"precipitation_sum_%s",model);
   int mm=dayVal(daily,key,0,0,1000,10);if(mm==INVALID){complete=false;continue;}
   if(mm>=30||(mm>=10&&(area==1||area==3)))wet++;
   if(mm>=30)risk.complete=false;
  }
  if(wet&&(area==1||area==3)&&s.days[0].code<51){s.days[0].possibleRain=true;risk.complete=false;}
 }
 return complete;
}
// Exact time with numeric offset or Z; reject stale or future readings.
inline int64_t readingEpoch(const char* s){
 if(!s||strlen(s)<20)return -1;
 int y,m,d,h,mi,sec,n=0;
 if(sscanf(s,"%d-%d-%dT%d:%d:%d%n",&y,&m,&d,&h,&mi,&sec,&n)!=6||n!=19||y<2020||y>2100||m<1||m>12||d<1||d>daysInMonth(y,m)||h<0||h>23||mi<0||mi>59||sec<0||sec>59)return -1;
 const char* p=s+n;
 if(*p=='.'){++p;while(*p>='0'&&*p<='9')++p;}
 int offset=0;
 if(*p=='Z'&&!p[1]){}
 else {
  int oh,om,k=0;if((*p!='+'&&*p!='-')||sscanf(p+1,"%d:%d%n",&oh,&om,&k)!=2||k!=5||p[1+k]||oh<0||oh>14||om<0||om>59)return -1;
  offset=(*p=='+'?1:-1)*(oh*3600+om*60);
 }
 int64_t days=0;for(int yr=1970;yr<y;yr++)days+=365+leap(yr);
 for(int mo=1;mo<m;mo++)days+=daysInMonth(y,mo);
 return (days+d-1)*86400LL+h*3600+mi*60+sec-offset;
}
inline bool primaryGauge(const char* name){
 return !strcmp(name,"Tijuca")||!strcmp(name,"Tijuca/Muda")||!strcmp(name,"Tijuca / Muda")||
        !strcmp(name,"Grajaú")||!strcmp(name,"Grajau")||!strcmp(name,"Vila Isabel");
}
struct GaugeResult {int fresh=0,mm10=INVALID;};
inline GaugeResult parseGauges(const JsonDocument& doc,int64_t now,bool mirror=false){
 GaugeResult r;JsonArrayConst a=mirror?doc["chuva_estacoes"]["estacoes"].as<JsonArrayConst>():doc["objects"].as<JsonArrayConst>();
 for(auto v:a){
  const char* name=mirror?(v["nome"]|""):(v["name"]|"");
  if(!primaryGauge(name))continue;
  if(!mirror&&strcmp(v["kind"]|"","pluviometric"))continue;
  const char* stamp=mirror?(v["lido_em"]|""):(v["read_at"]|"");
  int64_t t=readingEpoch(stamp);
  if(t<0||now-t>3600||t-now>120)continue;
  int mm=decimal(mirror?v["h01"]:v["data"]["h01"],0,1000,10);
  if(mm==INVALID)continue;
  r.fresh++;if(mm>r.mm10)r.mm10=mm;
 }
 return r;
}
// The public COR feed covers the municipality, not a specific neighborhood.
// Only use clearly affirmative rain headlines on the local calendar date.
// Latest applicable bulletin wins; never infer mm or percentages from prose.
inline int parseBulletin(const JsonDocument& doc,const char* today){
 if(!doc.is<JsonArrayConst>()||!isoDate(today))return -1;
 for(auto v:doc.as<JsonArrayConst>()){
  const char* date=v["date"]|"",*title=v["title"]["rendered"]|"";
  if(strlen(date)<16||strncmp(date,today,10))continue;
  char t[512];size_t n=strlen(title);if(n>=sizeof t)continue;
  for(size_t i=0;i<=n;i++){char x=title[i];t[i]=x>='A'&&x<='Z'?x+32:x;}
  // Discard unrelated headlines, tomorrow-only, or those with conflicting phrasing.
  if(!strstr(t,"chuva")||strstr(t,"amanhã")||strstr(t,"próximos dias")||strstr(t,"fim de semana")||strstr(t,"sem chuva")||strstr(t,"sem previsão")||strstr(t,"não há previsão"))continue;
  if(strstr(t,"previsão de chuva")||strstr(t,"previsão de pancadas")||strstr(t,"pancadas de chuva")||
     strstr(t,"possibilidade de chuva")||strstr(t,"chance de chuva")||strstr(t,"com chuva fraca")||strstr(t,"com chuva moderada"))return 1;
 }
 return -1;
}
}
