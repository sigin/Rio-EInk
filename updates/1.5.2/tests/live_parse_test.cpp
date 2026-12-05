#include "../RioEink/LocalWeather.h"
#include <fstream>
#include <cstdio>
#include <cassert>
using namespace rio;
static bool read(const char* path,JsonDocument& doc){
 std::ifstream f(path);if(!f)return false;
 DeserializationError err;
 if(!strcmp(path,"live_match.json")){JsonDocument filter;espnFilter(filter);err=deserializeJson(doc,f,DeserializationOption::Filter(filter),DeserializationOption::NestingLimit(25));}
 else err=deserializeJson(doc,f,DeserializationOption::NestingLimit(15));
 if(err)fprintf(stderr,"LIVE %s: %s\n",path,err.c_str());
 assert(!err);return true;
}
int main(){
 JsonDocument base,models,ensemble,cor,inmet,gauges,match,shortDoc;
 if(!read("live_base.json",base)){puts("LIVE: base absent; synthetic tests still mandatory.");return 0;}
 char today[11];snprintf(today,sizeof today,"%s",base[0]["daily"]["time"][0]|"");
 State s{};AfternoonRisk risk;assert(parsePriorityWeather(base,today,s,risk));assert(s.baseArea==1);printf("LIVE base: %s, %d days\n",today,s.count);
 if(read("live_short.json",shortDoc)){AfternoonRisk shortRisk;bool complete=parseShortRisk(shortDoc,today,shortRisk,15);printf("LIVE short: complete=%d rain=%d%% remaining10=%d\n",complete,shortRisk.maxProbability,shortRisk.mm10);if(!complete)puts("LIVE short incomplete: firmware promotes to full.");}
 if(read("live_models.json",models)){assert(applyModels(models,s,risk));printf("LIVE models: mean10=%d (%d..%d); afternoon risk complete=%d\n",s.days[0].mm10,s.days[0].mmLow10,s.days[0].mmHigh10,risk.complete);}
 if(read("live_ensemble.json",ensemble)){RainSignals signals;int n=applyEnsemble(ensemble,s,&signals);assert(n>=1);printf("LIVE ensemble: %d days; today %d%% median10=%d range=%d..%d; tomorrow %d%% median10=%d range=%d..%d risk20=%d%%\n",n,s.days[0].rain,s.days[0].mm10,s.days[0].mmLow10,s.days[0].mmHigh10,s.days[1].rain,s.days[1].mm10,s.days[1].mmLow10,s.days[1].mmHigh10,signals.ensembleP20[1]);}
 if(read("live_cor.json",cor))printf("LIVE COR: %d\n",parseBulletin(cor,today));
 if(read("live_inmet.json",inmet))printf("LIVE INMET: %d\n",parseInmet(inmet,today));
 if(read("live_gauges.json",gauges)){
  auto g=parseCorGauges(gauges,today,time(nullptr),s.baseArea);
  applyCorGauges(g,s,risk);
  char txt[80];todayRainText(txt,sizeof txt,s);printf("LIVE COR gauges: %d fresh, floor10=%d, recent10=%d, display=%s\n",g.fresh,g.primaryMin10,g.recent10,txt);
 }
 if(read("live_match.json",match)){
  Match m;char hh[6];assert(parseMatch(match,today,m,hh));printf("LIVE MATCH today: %d %s\n",m,hh);
  if(!strcmp(today,"2026-12-05")){assert(m==NONE);assert(parseMatch(match,"2026-12-02",m,hh)&&m==MARACANA&&!strcmp(hh,"21:30"));}
 }
 return 0;
}

