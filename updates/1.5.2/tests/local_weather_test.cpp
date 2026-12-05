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
 assert(parsePriorityWeather(j,today,s,risk)&&s.todayArea==1&&s.baseArea==1&&s.nearbyRain);
 j[3]["daily"]["precipitation_sum"][0]=0.;
 assert(parsePriorityWeather(j,today,s,risk)&&s.todayArea==1);
 JsonDocument m;auto arr=m.to<JsonArray>();
 for(int i=0;i<4;i++){
  auto p=arr.add<JsonObject>();p["location_id"]=i;auto d=p["daily"].to<JsonObject>();
  for(int k=0;k<7;k++){
   d["time"].add(s.days[k].date);
   d["precipitation_sum_ecmwf_ifs"].add(0.0);d["precipitation_sum_gfs_seamless"].add(6.3);d["precipitation_sum_icon_seamless"].add(4.1);
   d["weather_code_ecmwf_ifs"].add(0);d["weather_code_gfs_seamless"].add(80);d["weather_code_icon_seamless"].add(80);
  }
 }
 assert(applyModels(m,s,risk));assert(s.days[0].mm10==35&&s.days[0].mmLow10==0&&s.days[0].mmHigh10==63&&s.days[0].possibleRain&&s.days[0].code==80);
 assert(s.days[0].rain==0&&!risk.complete);
 // Nearby-day warning evidence must have two supporting forecasts, not one outlier.
 RainSignals regional;int localTomorrow=s.days[1].mm10;
 m[3]["daily"]["precipitation_sum_gfs_seamless"][1]=35.0;
 assert(applyModels(m,s,risk,12,&regional)&&regional.regionalComplete[1]&&regional.nearby10[1]<200);
 m[3]["daily"]["precipitation_sum_ecmwf_ifs"][1]=26.0;
 assert(applyModels(m,s,risk,12,&regional)&&regional.nearbyArea[1]==3&&regional.nearby10[1]==260);
 assert(s.days[1].mm10==localTomorrow); // do not replace Tijuca by wetter Vila Isabel
 m[3]["daily"]["precipitation_sum_gfs_seamless"][1]=6.3;
 m[3]["daily"]["precipitation_sum_ecmwf_ifs"][1]=0.0;

 m[1]["daily"]["precipitation_sum_gem_seamless"][0]=13.6;
 assert(applyModels(m,s,risk)&&s.days[0].mm10==35&&s.days[0].mmHigh10==136);
 m[1]["daily"].remove("precipitation_sum_gem_seamless");
 assert(applyModels(m,s,risk)&&s.days[0].mmHigh10==63);
 char b[64];rainDayText(b,sizeof b,s.days[0]);assert(!strcmp(b,"0–6,3 mm"));
 s.days[0].rain=70;s.days[0].dailyProbability=true;rainDayText(b,sizeof b,s.days[0]);assert(!strcmp(b,"70% · 0–6,3 mm"));
 render(canvas,s,false);
 for(int lo:{0,12,123,1234,9999})for(int hi:{12,123,1234,9999,10000})if(hi>lo){
  Day d{};d.rain=100;d.dailyProbability=true;d.mm10=lo;d.mmLow10=lo;d.mmHigh10=hi;rainDayText(b,sizeof b,d);
  assert(canvas.width(b,smallFont)<=180);assert(canvas.width(b,smallFont)<=166);
 }
 JsonDocument obs;assert(!deserializeJson(obs,R"({"objects":[{"kind":"pluviometric","name":"Tijuca","read_at":"2026-12-05T14:45:00-03:00","data":{"h01":0.6}},{"kind":"pluviometric","name":"Tijuca/Muda","read_at":"2026-12-05T14:45:00-03:00","data":{"h01":0.2}},{"kind":"pluviometric","name":"Urca","read_at":"2026-12-05T14:45:00-03:00","data":{"h01":10}}]})"));
 int64_t now=readingEpoch("2026-12-05T15:00:00-03:00");assert(now==readingEpoch("2026-12-05T18:00:00Z"));
 auto g=parseGauges(obs,now);assert(g.fresh==2&&g.mm10==6);assert(parseGauges(obs,now+3600).fresh==0);assert(parseGauges(obs,now-3600).fresh==0);
 JsonDocument bullet;assert(!deserializeJson(bullet,R"([{"date":"2026-12-05T05:33:00","title":{"rendered":"Sábado (5/12) com previsão de chuva fraca a moderada a partir da tarde na cidade do Rio"}}])"));
 assert(parseBulletin(bullet,"2026-12-05")==1);assert(parseBulletin(bullet,"2026-12-06")==-1);
 bullet[0]["title"]["rendered"]="Sábado sem previsão de chuva";assert(parseBulletin(bullet,"2026-12-05")==0);
 // The modeled rain that happened before noon must not itself schedule 16h in winter.
 for(int site=0;site<4;site++){
  auto hh=m[site]["hourly"].to<JsonObject>();auto ts=hh["time"].to<JsonArray>();
  for(int h=0;h<25;h++){
   char stamp[17];if(h==24)snprintf(stamp,sizeof stamp,"%sT00:00",s.days[1].date);else snprintf(stamp,sizeof stamp,"%sT%02d:00",s.days[0].date,h);ts.add(stamp);
   for(auto model:{"ecmwf_ifs","gfs_seamless","icon_seamless"}){
    char pk[80],ck[80];snprintf(pk,sizeof pk,"precipitation_%s",model);snprintf(ck,sizeof ck,"weather_code_%s",model);
    hh[pk].add(h==10?15.0:0.0);hh[ck].add(0);
   }
  }
 }
 risk=AfternoonRisk{};risk.complete=true;risk.mm10=0;risk.maxProbability=0;
 assert(applyModels(m,s,risk)&&risk.complete&&risk.mm10==0&&!extraWakeNeeded(7,true,risk));
 m[3]["hourly"]["precipitation_ecmwf_ifs"][24]=4.0;
 risk=AfternoonRisk{};risk.complete=true;risk.mm10=0;risk.maxProbability=0;
 assert(applyModels(m,s,risk)&&risk.complete&&risk.mm10==40&&extraWakeNeeded(7,true,risk));
 // At 18:30 ignore precipitation before 18:00, including an earlier storm.
 m[3]["hourly"]["precipitation_ecmwf_ifs"][24]=0.0;
 m[1]["hourly"]["precipitation_ecmwf_ifs"][16]=9.0;
 m[1]["hourly"]["weather_code_ecmwf_ifs"][16]=95;
 risk=AfternoonRisk{};risk.complete=true;risk.mm10=0;risk.maxProbability=0;
 assert(applyModels(m,s,risk,18)&&risk.complete&&risk.mm10==0&&!risk.thunder&&!risk.disagreement);
 // Disagreement and midnight-ending accumulation still trigger after 18:00.
 m[1]["hourly"]["precipitation_ecmwf_ifs"][24]=5.0;
 risk=AfternoonRisk{};risk.complete=true;risk.mm10=0;risk.maxProbability=0;
 assert(applyModels(m,s,risk,18)&&risk.complete&&risk.mm10==50&&risk.disagreement);
 // Short risk reads no daily fields and ignores earlier rain.
 for(int i=0;i<4;i++)for(int h=0;h<25;h++){
  j[i]["hourly"]["precipitation"][h]=0;
  j[i]["hourly"]["precipitation_probability"][h]=0;
  j[i]["hourly"]["weather_code"][h]=0;
 }
 j[1]["hourly"]["precipitation"][17]=12;
 j[1]["hourly"]["precipitation_probability"][17]=100;
 j[1]["hourly"]["weather_code"][17]=95;
 assert(parseShortRisk(j,today,risk,18)&&risk.mm10==0&&risk.maxProbability==0&&!risk.thunder);
 j[3]["hourly"]["precipitation_probability"][24]=70;
 j[3]["hourly"]["precipitation"][24]=2.0;
 assert(parseShortRisk(j,today,risk,18)&&risk.mm10==20&&risk.maxProbability==70);
 j[3]["hourly"]["precipitation"][24]=nullptr;
 assert(!parseShortRisk(j,today,risk,18)&&!risk.complete);
 // The probability is a daily event fraction, not the peak hourly chance.
 JsonDocument ens;auto e=ens["daily"].to<JsonObject>();
 for(int i=0;i<7;i++)e["time"].add(s.days[i].date);
 const char* families[]={"ecmwf_ifs025_ensemble","ncep_gefs025"};int counts[]={51,31};
 for(int f=0;f<2;f++)for(int k=0;k<counts[f];k++){
  char key[80];if(k==0)snprintf(key,sizeof key,"precipitation_sum_%s",families[f]);else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",k,families[f]);
  for(int i=0;i<7;i++)e[key].add(f==0?(k<26?0.4:0.0):(k<8?1.0:0.0));
 }
 RainSignals ensSignals;
 assert(applyEnsemble(ens,s,&ensSignals)==7&&s.days[0].rain==40&&s.days[0].dailyProbability);
 assert(s.days[0].mm10==0&&s.days[0].mmLow10==0&&s.days[0].mmHigh10==10&&ensSignals.ensembleP20[0]==0);
 // Distinct weighted families: 51 values at 10 mm, 31 at 30 mm. Exactly
 // half the mass lies at 10 mm, so P50=10, not an unweighted pooled result.
 for(int f=0;f<2;f++)for(int k=0;k<counts[f];k++){
  char key[80];if(k==0)snprintf(key,sizeof key,"precipitation_sum_%s",families[f]);else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",k,families[f]);
  e[key][1]=f==0?10.0:30.0;
 }
 assert(applyEnsemble(ens,s,&ensSignals)==7&&s.days[1].rain==100);
 assert(s.days[1].mmLow10==100&&s.days[1].mm10==100&&s.days[1].mmHigh10==300&&ensSignals.ensembleP20[1]==50);
 // Reverse the family volumes: weighted median remains 10, not 30 (51 vs 31).
 for(int f=0;f<2;f++)for(int k=0;k<counts[f];k++){
  char key[80];if(k==0)snprintf(key,sizeof key,"precipitation_sum_%s",families[f]);else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",k,families[f]);
  e[key][1]=f==0?30.0:10.0;
 }
 assert(applyEnsemble(ens,s,&ensSignals)==7&&s.days[1].mm10==100&&s.days[1].mmHigh10==300&&ensSignals.ensembleP20[1]==50);
 // One extreme scenario alone doesn't widen the central P10–P90 band.
 for(int f=0;f<2;f++)for(int k=0;k<counts[f];k++){
  char key[80];if(k==0)snprintf(key,sizeof key,"precipitation_sum_%s",families[f]);else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",k,families[f]);
  e[key][2]=(f==0&&k==50)?99.0:5.0;
 }
 assert(applyEnsemble(ens,s,&ensSignals)==7&&s.days[2].mm10==50&&s.days[2].mmLow10==INVALID&&s.days[2].mmHigh10==INVALID);

 // All absent ECMWF values do not count as zeros; use the complete GFS family only.
 for(int k=0;k<51;k++){char key[80];if(k==0)snprintf(key,sizeof key,"precipitation_sum_%s",families[0]);else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",k,families[0]);e.remove(key);}
 assert(applyEnsemble(ens,s)==7&&s.days[0].rain==25&&s.days[0].mm10==0&&s.days[0].mmHigh10==10);
 // With <90% of remaining family, preserve the deterministic value/range.
 for(int k=0;k<4;k++){char key[80];if(k==0)snprintf(key,sizeof key,"precipitation_sum_%s",families[1]);else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",k,families[1]);e[key][3]=nullptr;}
 s.days[3].mm10=65;s.days[3].mmLow10=7;s.days[3].mmHigh10=90;
 assert(applyEnsemble(ens,s)==6&&s.days[3].mm10==65&&s.days[3].mmLow10==7&&s.days[3].mmHigh10==90);
 // Restore day 3 for the wrong-date test.
 for(int k=0;k<4;k++){char key[80];if(k==0)snprintf(key,sizeof key,"precipitation_sum_%s",families[1]);else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",k,families[1]);e[key][3]=1.0;}

 e["time"][0]="2020-01-01";s.days[0].rain=77;
 assert(applyEnsemble(ens,s)==6&&s.days[0].rain==77);
 assert(!isoDate("2026-02-29")&&isoDate("2028-02-29")&&!isoDate("2026-11-31"));
 j[1]["daily"]["time"][2]=j[1]["daily"]["time"][1];assert(!parseWeather(j[1].as<JsonVariantConst>(),today,s));
 // No unsupported WMO code accepted.
 j[1]["daily"]["time"][2]=j[3]["daily"]["time"][2];j[1]["daily"]["weather_code"][0]=27;assert(!parseWeather(j[1].as<JsonVariantConst>(),today,s));
 // A newer clear dry bulletin wins; yesterday's explicit date works.
 assert(!deserializeJson(bullet,R"([{"date":"2026-12-04T18:00:00","title":{"rendered":"Sábado (5/12) com previsão de chuva fraca a moderada"}}])"));
 assert(parseBulletin(bullet,"2026-12-05")==1);
 JsonDocument inmet;assert(!deserializeJson(inmet,R"({"3304557":{"05/12/2026":{"manha":{"resumo":"Muitas nuvens"},"tarde":{"resumo":"Muitas nuvens com pancadas de chuva isoladas"},"noite":{"resumo":"Nublado"}}}})"));
 assert(parseInmet(inmet,"2026-12-05")==1&&parseInmet(inmet,"2026-12-06")==-1);
 // Exhaustive width checks incl. fallback probability, range and high totals.
 for(int p:{0,5,50,100})for(int lo:{0,12,123,1234,9999})for(int hi:{12,123,1234,9999,10000})if(hi>lo){
  Day d{};d.rain=p;d.mm10=(hi+lo)/2;d.mmLow10=lo;d.mmHigh10=hi;
  for(bool daily:{false,true}){d.dailyProbability=daily;rainDayText(b,sizeof b,d);assert(canvas.width(b,smallFont)<=180);}
 }
 s.localRain=true;s.localForecast=true;s.nearbyRain=true;ageForecast(s,today);assert(!s.localRain&&!s.localForecast&&!s.nearbyRain);
 // Direct COR gauge schema. Use rolling 4h exclusively when fully within today.
 JsonDocument cor;
 assert(!deserializeJson(cor,R"([{"nome":"Tijuca/Muda","fonte":"AlertaRio","data":"2026-12-05T15:55:00","chuva_1":5.2,"chuva_4":5.8,"chuva_24":99},{"nome":"Tijuca","fonte":"AlertaRio","data":"2026-12-05T15:55:00","chuva_1":8,"chuva_4":20}])"));
 int64_t localNow=readingEpoch("2026-12-05T15:59:00-03:00");
 auto cg=parseCorGauges(cor,"2026-12-05",localNow,1);assert(cg.fresh==2&&cg.primaryMin10==58&&cg.recent10==80);
 assert(parseCorGauges(cor,"2026-12-05",localNow+2400,1).fresh==0);
 assert(parseCorGauges(cor,"2026-12-05",localNow-1800,1).fresh==0);
 assert(parseCorGauges(cor,"2026-12-05",localNow,3).primaryMin10==INVALID);
 cor[0]["data"]="2026-12-05T03:55:00";assert(parseCorGauges(cor,"2026-12-05",readingEpoch("2026-12-05T03:59:00-03:00"),1).primaryMin10==52);
 cor[0]["data"]="2026-12-05T00:55:00";assert(parseCorGauges(cor,"2026-12-05",readingEpoch("2026-12-05T00:59:00-03:00"),1).primaryMin10==INVALID);
 State v{};v.count=7;strcpy(v.days[0].date,"2026-12-05");strcpy(v.days[1].date,"2026-12-06");v.baseArea=1;
 v.days[0].mm10=8;v.days[0].mmLow10=0;v.days[0].mmHigh10=15;v.days[0].rain=75;
 applyCorGauges(cg,v,risk);todayRainText(b,sizeof b,v);assert(!strcmp(b,"100% · 5,8+ mm"));
 v.days[0].mmHigh10=136;todayRainText(b,sizeof b,v);assert(!strcmp(b,"100% · 5,8–13,6 mm"));assert(canvas.width(b,smallFont)<=180);
 CorGaugeResult dry;dry.primaryMin10=0;dry.recent10=0;applyCorGauges(dry,v,risk);assert(v.observedMin10==58&&!v.localRain);
 ageForecast(v,"2026-12-06");assert(v.observedMin10==INVALID);
 puts("Grande Tijuca, model range, balanced ensemble quantiles, missing-member fallback, nearby tomorrow risk, gauges and freshness: OK");
}

