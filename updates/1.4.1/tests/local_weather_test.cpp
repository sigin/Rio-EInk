#include "../RioEink/LocalWeather.h"
#include <fstream>
#include <cassert>
#include <cstdio>
using namespace rio;
static Canvas canvas;
int main(int argc,char**argv){
 assert(argc==2);JsonDocument j;std::ifstream f(argv[1]);assert(!deserializeJson(j,f));
 JsonDocument fourth;fourth.set(j[1]);j.add(fourth.as<JsonVariantConst>());j[3]["location_id"]=3;
 for(int i=0;i<4;i++){j[i]["daily"]["precipitation_sum"][0]=0.;j[i]["daily"]["precipitation_probability_max"][0]=0;j[i]["daily"]["weather_code"][0]=0;}
 char today[11];strcpy(today,j[0]["daily"]["time"][0]|"");
 State s{};AfternoonRisk risk;
 assert(parsePriorityWeather(j,today,s,risk)&&s.todayArea==1&&s.baseArea==1);
 j[3]["daily"]["precipitation_sum"][0]=1.2;
 assert(parsePriorityWeather(j,today,s,risk)&&s.todayArea==3&&s.baseArea==1);
 j[3]["daily"]["precipitation_sum"][0]=0.;
 assert(parsePriorityWeather(j,today,s,risk)&&s.todayArea==1);
 JsonDocument m;auto arr=m.to<JsonArray>();
 for(int i=0;i<4;i++){
  auto p=arr.add<JsonObject>();p["location_id"]=i;auto d=p["daily"].to<JsonObject>();
  for(int k=0;k<2;k++){
   d["time"].add(s.days[k].date);
   d["precipitation_sum_ecmwf_ifs"].add(0.0);d["precipitation_sum_gfs_seamless"].add(6.3);d["precipitation_sum_icon_seamless"].add(4.1);
   d["weather_code_ecmwf_ifs"].add(0);d["weather_code_gfs_seamless"].add(80);d["weather_code_icon_seamless"].add(80);
  }
 }
 assert(applyModels(m,s,risk));assert(s.days[0].mm10==0&&s.days[0].mmHigh10==63&&s.days[0].possibleRain&&s.days[0].code==80);
 assert(s.days[0].rain==0&&!risk.complete);
 char b[64];rainDayText(b,sizeof b,s.days[0]);assert(!strcmp(b,"0–6,3 mm"));
 s.days[0].rain=70;rainDayText(b,sizeof b,s.days[0]);assert(!strcmp(b,"70% · 0–6,3 mm"));
 render(canvas,s,false);
 for(int lo:{0,12,123,1234,9999})for(int hi:{12,123,1234,9999,10000})if(hi>lo){
  Day d{};d.rain=100;d.mm10=lo;d.mmHigh10=hi;rainDayText(b,sizeof b,d);
  assert(canvas.width(b,smallFont)<=180);assert(canvas.width(b,smallFont)<=166);
 }
 JsonDocument obs;assert(!deserializeJson(obs,R"({"objects":[{"kind":"pluviometric","name":"Tijuca","read_at":"2026-12-05T14:45:00-03:00","data":{"h01":0.6}},{"kind":"pluviometric","name":"Tijuca/Muda","read_at":"2026-12-05T14:45:00-03:00","data":{"h01":0.2}},{"kind":"pluviometric","name":"Urca","read_at":"2026-12-05T14:45:00-03:00","data":{"h01":10}}]})"));
 int64_t now=readingEpoch("2026-12-05T15:00:00-03:00");assert(now==readingEpoch("2026-12-05T18:00:00Z"));
 auto g=parseGauges(obs,now);assert(g.fresh==2&&g.mm10==6);assert(parseGauges(obs,now+3600).fresh==0);assert(parseGauges(obs,now-3600).fresh==0);
 JsonDocument bullet;assert(!deserializeJson(bullet,R"([{"date":"2026-12-05T05:33:00","title":{"rendered":"Sábado (5/12) com previsão de chuva fraca a moderada a partir da tarde na cidade do Rio"}}])"));
 assert(parseBulletin(bullet,"2026-12-05")==1);assert(parseBulletin(bullet,"2026-12-06")==-1);
 bullet[0]["title"]["rendered"]="Sábado sem previsão de chuva";assert(parseBulletin(bullet,"2026-12-05")==-1);
 s.localRain=true;s.localForecast=true;ageForecast(s,today);assert(!s.localRain&&!s.localForecast);
 puts("Grande Tijuca, model range, real gauges, bulletin and fresh/stale protection: OK");
}
