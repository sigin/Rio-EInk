#pragma once
#include <stdint.h>

namespace rio {
// Local civil time (BRT). Mandatory slots are independent of the risk score.
// Keep the policy independent of Arduino and the renderer for host tests.
enum class Slot : uint8_t { None, Morning, Noon, Afternoon, Evening, Late };
struct WakePlan { int seconds; Slot slot; bool full; };
struct WakeRisk {
 bool complete=false, weatherOK=false, thunder=false, disagreement=false;
 bool localBulletin=false;
 int probability=-999, remaining10=-999, recent10=-999;
};
inline bool rainySeason(int month){return month>=10||month<=4;}
inline bool moderateRisk(const WakeRisk& r){
 return !r.weatherOK||!r.complete||r.thunder||r.disagreement||r.localBulletin||
        r.probability>=30||r.remaining10>=30||r.recent10>=4;
}
inline bool severeRisk(const WakeRisk& r){
 // Missing data or a general city bulletin alone never causes the late slot.
 return r.thunder||r.remaining10>=80||r.recent10>=20||
        (r.probability>=60&&r.remaining10>=30)||(r.disagreement&&r.remaining10>=50);
}
inline bool optionalAllowed(bool enabled,int battery,bool critical){
 return enabled&&!critical&&(battery<0||battery>=10);
}
inline WakePlan adaptivePlan(int secondOfDay,int month,const WakeRisk& r,bool allowExtras){
 if(secondOfDay<5*3600)return {5*3600-secondOfDay,Slot::Morning,true};
 if(secondOfDay<12*3600)return {12*3600-secondOfDay,Slot::Noon,true};
 if(allowExtras){
  if(secondOfDay<15*3600+30*60&&(rainySeason(month)||moderateRisk(r)))
   return {15*3600+30*60-secondOfDay,Slot::Afternoon,moderateRisk(r)};
  if(secondOfDay<18*3600+30*60&&moderateRisk(r))
   return {18*3600+30*60-secondOfDay,Slot::Evening,true};
  if(secondOfDay<20*3600+30*60&&severeRisk(r))
   return {20*3600+30*60-secondOfDay,Slot::Late,true};
 }
 return {29*3600-secondOfDay,Slot::Morning,true};
}
inline bool optionalSlot(Slot s){return s==Slot::Afternoon||s==Slot::Evening||s==Slot::Late;}
inline int riskStartHour(int localHour){return localHour<12?12:(localHour>23?23:localHour);}
}
