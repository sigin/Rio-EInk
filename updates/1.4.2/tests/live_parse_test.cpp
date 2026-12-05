#include "../RioEink/LocalWeather.h"
#include <fstream>
#include <cstdio>
#include <cassert>
using namespace rio;
static bool read(const char* path,JsonDocument& doc){std::ifstream f(path);if(!f)return false;assert(!deserializeJson(doc,f));return true;}
int main(){
 JsonDocument base,models,ensemble,cor,inmet;
 if(!read("live_base.json",base)){puts("LIVE: base absent; synthetic tests still mandatory.");return 0;}
 char today[11];snprintf(today,sizeof today,"%s",base[0]["daily"]["time"][0]|"");
 State s{};AfternoonRisk risk;assert(parsePriorityWeather(base,today,s,risk));assert(s.baseArea==1);printf("LIVE base: %s, %d days\n",today,s.count);
 if(read("live_models.json",models)){assert(applyModels(models,s,risk));printf("LIVE models: mean10=%d (%d..%d); afternoon risk complete=%d\n",s.days[0].mm10,s.days[0].mmLow10,s.days[0].mmHigh10,risk.complete);}
 if(read("live_ensemble.json",ensemble)){int n=applyEnsemble(ensemble,s);assert(n>=1);printf("LIVE ensemble: %d days; %d%%\n",n,s.days[0].rain);}
 if(read("live_cor.json",cor))printf("LIVE COR: %d\n",parseBulletin(cor,today));
 if(read("live_inmet.json",inmet))printf("LIVE INMET: %d\n",parseInmet(inmet,today));
 return 0;
}
