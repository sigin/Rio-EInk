#include "../RioEink/Adaptive.h"
#include <cassert>
#include <cstdio>
using namespace rio;
static int at(int h,int m=0,int s=0){return h*3600+m*60+s;}
int main(){
 WakeRisk dry{true,true,false,false,false,0,0,0};
 WakeRisk wet=dry;wet.probability=30;
 WakeRisk storm=wet;storm.thunder=true;
 auto plan=[](int h,int m,int month,const WakeRisk& r,bool extra=true){return adaptivePlan(at(h,m),month,r,extra);};
 assert(plan(4,59,12,dry).slot==Slot::Morning&&plan(4,59,12,dry).seconds==60);
 assert(plan(5,0,12,dry).slot==Slot::Noon);
 for(int month=1;month<=12;month++){
  auto p=plan(12,0,month,dry);
  assert((p.slot==Slot::Afternoon)==(month>=10||month<=4));
  if(p.slot==Slot::Afternoon)assert(p.seconds==12600&&!p.full);
  assert(plan(12,0,month,wet).slot==Slot::Afternoon&&plan(12,0,month,wet).full);
  assert(plan(15,30,month,dry).slot==Slot::Morning);
  assert(plan(15,30,month,wet).slot==Slot::Evening&&plan(15,30,month,wet).seconds==10800);
  assert(plan(18,30,month,wet).slot==Slot::Morning);
  assert(plan(18,30,month,storm).slot==Slot::Late&&plan(18,30,month,storm).seconds==7200);
  assert(plan(20,30,month,storm).slot==Slot::Morning);
  assert(plan(12,0,month,storm,false).slot==Slot::Morning);
 }
 assert(adaptivePlan(at(15,29,59),12,dry,true).seconds==1);
 assert(adaptivePlan(at(18,29,59),12,wet,true).seconds==1);
 assert(adaptivePlan(at(20,29,59),12,storm,true).seconds==1);
 assert(adaptivePlan(at(23,59,59),12,storm,true).seconds==18001);
 WakeRisk unknown=dry;unknown.complete=false;
 assert(moderateRisk(unknown)&&!severeRisk(unknown));
 unknown=dry;unknown.weatherOK=false;assert(moderateRisk(unknown)&&!severeRisk(unknown));
 unknown=dry;unknown.localBulletin=true;assert(moderateRisk(unknown)&&!severeRisk(unknown));
 wet=dry;wet.recent10=4;assert(moderateRisk(wet)&&!severeRisk(wet));
 wet.recent10=20;assert(severeRisk(wet));
 wet=dry;wet.disagreement=true;wet.remaining10=30;assert(moderateRisk(wet)&&!severeRisk(wet));
 wet.remaining10=50;assert(severeRisk(wet));
 wet=dry;wet.probability=60;wet.remaining10=30;assert(severeRisk(wet));
 wet=dry;wet.remaining10=80;assert(severeRisk(wet));
 assert(!optionalAllowed(true,9,false)&&optionalAllowed(true,10,false));
 assert(!optionalAllowed(true,100,true)&&!optionalAllowed(false,100,false));
 assert(riskStartHour(5)==12&&riskStartHour(15)==15&&riskStartHour(20)==20);
 printf("Adaptive v1.4.4: exact 5 slots, 12 months, promotion, failure, battery and risk thresholds OK\n");
}
