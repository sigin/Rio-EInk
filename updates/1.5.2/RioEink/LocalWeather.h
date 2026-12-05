#pragma once
#include "Forecast.h"
#include <time.h>
#include <algorithm>

namespace rio {
// Main screen always refers to a single primary point. Secondary sites may
// warn of nearby rain, but never replace Tijuca's temperature or millimeters.
inline bool parsePriorityWeather(const JsonDocument& json,const char* today,State& out,AfternoonRisk& risk,int startHour=12){
 JsonArrayConst loc=json.as<JsonArrayConst>();if(loc.size()!=4)return false;
 State c[4]={};bool good[4]={};
 risk=AfternoonRisk{};risk.complete=true;
 for(int i=0;i<4;i++){
  auto v=loc[i];
  if(!v.is<JsonObjectConst>()||(!v["location_id"].isNull()&&(!v["location_id"].is<int>()||v["location_id"].as<int>()!=i))){risk.complete=false;continue;}
  good[i]=parseWeather(v,today,c[i]);combineRisk(risk,parseAfternoonRisk(v,today,startHour));if(!good[i])risk.complete=false;
 }
 int order[]={1,3,0,2},base=-1;
 for(int i:order)if(good[i]){base=i;break;}
 if(base<0)return false;
 if(!out.count||out.baseArea!=base||strcmp(out.days[0].date,today))out.observedMin10=INVALID;
 memcpy(out.days,c[base].days,sizeof out.days);
 out.count=7;out.weatherStale=false;out.baseArea=out.todayArea=base;
 out.localRain=out.localForecast=out.nearbyRain=false;
 for(int i:order){
  if(!good[i]||i==base)continue;
  int m=c[i].days[0].mm10;
  if(m>=(i==1||i==3?10:30)&&m>out.days[0].mm10+5)out.nearbyRain=true;
 }
 return true;
}
inline bool parseTijucaFallback(const JsonDocument& json,const char* today,State& out,AfternoonRisk& risk,int startHour=12){
 bool keep=out.count&&out.baseArea==1&&!strcmp(out.days[0].date,today);
 if(!parseCentroFallback(json,today,out,risk))return false;
 auto v=json.as<JsonVariantConst>();if(v.is<JsonArrayConst>())v=v[0];
 risk=parseAfternoonRisk(v,today,startHour);risk.complete=false;
 if(!keep)out.observedMin10=INVALID;
 out.baseArea=out.todayArea=1;out.localRain=out.localForecast=out.nearbyRain=false;return true;
}
inline bool parseShortRisk(const JsonDocument& doc,const char* today,AfternoonRisk& risk,int startHour){
 auto loc=doc.as<JsonArrayConst>();risk=AfternoonRisk{};
 if(loc.size()!=4)return false;
 risk.complete=true;
 for(int i=0;i<4;i++){
  auto v=loc[i];
  if(!v.is<JsonObjectConst>()||(!v["location_id"].isNull()&&(!v["location_id"].is<int>()||v["location_id"].as<int>()!=i))){risk.complete=false;continue;}
  combineRisk(risk,parseAfternoonRisk(v,today,startHour));
 }
 return risk.complete;
}
inline bool rainCode(int code){return (code>=51&&code<=67)||(code>=80&&code<=82)||(code>=95);}
inline int rainKind(int code){return code>=95?4:code>=80&&code<=82?3:code>=61&&code<=67?2:code>=51&&code<=57?1:0;}
// Extra transient signals; no changes to the saved forecast structure.
// At least two deterministic models must support a nearby rainfall total.
struct RainSignals {
 int nearby10[2]={INVALID,INVALID};
 uint8_t nearbyArea[2]={255,255};
 bool regionalComplete[2]={false,false};
 int ensembleP20[2]={INVALID,INVALID}; // percentage from valid model families
};
inline bool applyModels(const JsonDocument& doc,State& s,AfternoonRisk& risk,int startHour=12,RainSignals* signals=nullptr){
 JsonArrayConst places=doc.as<JsonArrayConst>();if(places.size()!=4||!s.count||s.baseArea>3)return false;
 const char* models[]={"ecmwf_ifs","gfs_seamless","icon_seamless","gem_seamless"};
 bool complete=true;int area=s.baseArea;auto place=places[area];
 if(!place.is<JsonObjectConst>()||(!place["location_id"].isNull()&&(!place["location_id"].is<int>()||place["location_id"].as<int>()!=area)))return false;
 auto daily=place["daily"].as<JsonObjectConst>();
 for(int day=0;day<s.count;day++){
  Day& d=s.days[day];
  if(strcmp(daily["time"][day]|"",d.date)){if(day==0)complete=false;continue;}
  int low=10001,high=-1,sum=0,n=0,wet=0,votes[5]={};
  for(int m=0;m<4;m++){const char* model=models[m];
   char key[80];snprintf(key,sizeof key,"precipitation_sum_%s",model);
   int mm=dayVal(daily,key,day,0,1000,10);
   if(mm==INVALID){if(day==0&&m<3)complete=false;continue;}
   if(m<3){n++;sum+=mm;}if(mm>=4)wet++;if(mm<low)low=mm;if(mm>high)high=mm;
   snprintf(key,sizeof key,"weather_code_%s",model);
   int code=dayVal(daily,key,day,0,99);
   if(m<3&&validWmo(code)&&rainCode(code))votes[rainKind(code)]++;
  }
  // Backtest: equal-weight mean improves detection without taking the wettest
  // model; compare explicit models only, never count best_match twice.
  if(n>=2){
   d.mm10=(sum+n/2)/n;
   d.mmLow10=d.mmHigh10=INVALID;
   if(high-low>=20||(low<4&&high>=4)){d.mmLow10=low;d.mmHigh10=high;}
  }
  if(wet&&d.code<51)d.possibleRain=true;
  // Use a specific weather type only when actual model codes agree.
  if(d.code<51){const int codes[]={0,53,61,80,95};for(int k=1;k<=4;k++)if(votes[k]>=2){d.code=codes[k];break;}}
  if(votes[4]>=2)d.code=95;

 }
 // Context, not substitution: rainy surroundings trigger a discrete notice.
 for(int i=0;i<4;i++){
  auto v=places[i];
  if(!v.is<JsonObjectConst>()||(!v["location_id"].isNull()&&(!v["location_id"].is<int>()||v["location_id"].as<int>()!=i))){complete=false;continue;}
  auto d=v["daily"].as<JsonObjectConst>();
  if(strcmp(d["time"][0]|"",s.days[0].date)){complete=false;continue;}
  for(int m=0;m<4;m++){auto model=models[m];
   char key[80];snprintf(key,sizeof key,"precipitation_sum_%s",model);
   int mm=dayVal(d,key,0,0,1000,10);if(mm==INVALID){if(m<3)complete=false;continue;}
   if(i!=area&&mm>=(i==1||i==3?10:30)&&mm>s.days[0].mm10+5)s.nearbyRain=true;
  }
 }
 // Regional context is separate from the priority point's daily amount.
 // Check today/tomorrow, ranking areas by the second-highest valid model.
 if(signals)for(int day=0;day<2&&day<s.count;day++){
  signals->regionalComplete[day]=true;
  signals->nearby10[day]=INVALID;signals->nearbyArea[day]=255;
  for(int i:{1,3,0,2}){
   if(i==area)continue;
   auto v=places[i];auto d=v["daily"].as<JsonObjectConst>();
   if(!v.is<JsonObjectConst>()||(!v["location_id"].isNull()&&(!v["location_id"].is<int>()||v["location_id"].as<int>()!=i))||
      strcmp(d["time"][day]|"",s.days[day].date)){signals->regionalComplete[day]=false;continue;}
   int hi=INVALID,second=INVALID,n=0;
   for(auto model:models){char key[80];snprintf(key,sizeof key,"precipitation_sum_%s",model);
    int value=dayVal(d,key,day,0,1000,10);if(value==INVALID)continue;n++;
    if(value>=hi){second=hi;hi=value;}else if(value>second)second=value;
   }
   if(n<2){signals->regionalComplete[day]=false;continue;}
   if(second>signals->nearby10[day]){signals->nearby10[day]=second;signals->nearbyArea[day]=i;}
  }
 }
 // Evaluate only remaining hours (including the current partial hour).
 // Open-Meteo hourly precipitation is for the preceding hour.
 char tomorrow[11];if(!followingDate(s.days[0].date,tomorrow)||startHour<12||startHour>23)return false;
 const uint16_t expected=(1u<<(24-startHour))-1;
 for(int i=0;i<4;i++){
  int minTotal=100000,maxTotal=-1,validModels=0;
  auto hourly=places[i]["hourly"].as<JsonObjectConst>();auto times=hourly["time"].as<JsonArrayConst>();
  for(int m=0;m<4;m++){const char* model=models[m];
   char pk[80],ck[80];snprintf(pk,sizeof pk,"precipitation_%s",model);snprintf(ck,sizeof ck,"weather_code_%s",model);
   uint16_t pm=0,cm=0;int total=0;bool missing=false;
   for(size_t j=0;j<times.size();j++){
    const char* t=times[j]|"";
    if(strlen(t)!=16||t[10]!='T'||t[13]!=':'||t[14]!='0'||t[15]!='0'||t[11]<'0'||t[11]>'2'||t[12]<'0'||t[12]>'9')continue;
    int h=(t[11]-'0')*10+t[12]-'0';if(h>23)continue;
    bool today=!strncmp(t,s.days[0].date,10);
    int endHour=today?h:(!strncmp(t,tomorrow,10)&&h==0?24:-1);
    if(endHour>startHour&&endHour<=24){
     uint16_t bit=1u<<(endHour-startHour-1);int mm=decimal(hourly[pk][j],0,1000,10);
     if((pm&bit)||mm==INVALID)missing=true;else{pm|=bit;total+=mm;}
    }
    if(today&&h>=startHour){
     uint16_t bit=1u<<(h-startHour);int code=decimal(hourly[ck][j],0,99);
     if((cm&bit)||!validWmo(code))missing=true;else{cm|=bit;if(code>=95)risk.thunder=true;}
    }
   }
   if(pm==expected&&!missing){
    if(total>risk.mm10)risk.mm10=total;
    if(total<minTotal)minTotal=total;if(total>maxTotal)maxTotal=total;validModels++;
   }
   if(m<3&&(pm!=expected||cm!=expected||missing))risk.complete=false;
  }
  // Disagreement in the remaining period at the priority neighborhoods.
  if((i==1||i==3)&&validModels>=2&&maxTotal-minTotal>=30)risk.disagreement=true;
 }
 return complete;
}
// Daily chance of at least 0.4 mm in each ensemble family. Equal family
// weight prevents ECMWF's larger number of members from dominating by count.
inline int roundedChance(double p){
 if(p<=0)return 0;if(p>=100)return 100;
 int q=(int)round(p/5.0)*5;return q<5?5:(q>95?95:q);
}
// Weighted empirical quantiles. For two accepted families, a member of
// one carries the other family's valid count as integer weight. Thus each
// family contributes precisely half, independent of 51 vs 31 members.
struct RainMember { int16_t mm10;uint8_t family; };
inline int rainQuantile(const RainMember* sorted,int n,const int weights[2],int total,int pct){
 int acc=0;for(int i=0;i<n;i++){acc+=weights[sorted[i].family];if(acc*100>=total*pct)return sorted[i].mm10;}
 return n?sorted[n-1].mm10:INVALID;
}
inline int applyEnsemble(const JsonDocument& doc,State& s,RainSignals* signals=nullptr){
 auto daily=doc["daily"].as<JsonObjectConst>();if(daily.isNull())return 0;
 const char* family[]={"ecmwf_ifs025_ensemble","ncep_gefs025"};
 const int count[]={51,31};int days=0;
 for(int i=0;i<s.count;i++){
  auto& d=s.days[i];if(strcmp(daily["time"][i]|"",d.date))continue;
  RainMember members[82];int used=0,valid[2]={0,0},wet[2]={0,0},heavy[2]={0,0};
  for(int f=0;f<2;f++){
   int begin=used;
   for(int m=0;m<count[f];m++){
    char key[80];
    if(m==0)snprintf(key,sizeof key,"precipitation_sum_%s",family[f]);
    else snprintf(key,sizeof key,"precipitation_sum_member%02d_%s",m,family[f]);
    int mm=dayVal(daily,key,i,0,1000,10);if(mm==INVALID)continue;
    members[used++]={(int16_t)mm,(uint8_t)f};valid[f]++;wet[f]+=mm>=4;heavy[f]+=mm>=200;
   }
   // Require >=90% valid members per family; don't count missing values as dry.
   if(valid[f]*10<count[f]*9){used=begin;valid[f]=wet[f]=heavy[f]=0;}
  }
  if(!used)continue; // Keep deterministic range and probability fallback.
  int weights[]={valid[1]?valid[1]:1,valid[0]?valid[0]:1};
  int total=valid[0]*weights[0]+valid[1]*weights[1];
  const int wetWeight=wet[0]*weights[0]+wet[1]*weights[1];
  const int heavyWeight=heavy[0]*weights[0]+heavy[1]*weights[1];
  std::sort(members,members+used,[](const RainMember& a,const RainMember& b){return a.mm10<b.mm10;});
  int lo=rainQuantile(members,used,weights,total,10),mid=rainQuantile(members,used,weights,total,50),hi=rainQuantile(members,used,weights,total,90);
  d.mm10=mid;d.mmLow10=d.mmHigh10=INVALID;
  if(hi-lo>=20||(lo<4&&hi>=4)){d.mmLow10=lo;d.mmHigh10=hi;}
  d.rain=roundedChance(100.0*wetWeight/total);d.dailyProbability=true;days++;
  if(d.rain>=30&&d.code<51)d.possibleRain=true;
  if(signals&&i<2)signals->ensembleP20[i]=(heavyWeight*100+total/2)/total;
 }
 return days;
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
// The COR radar exposes municipal gauges as timestamped JSON, in local BRT.
// Four-hour totals before 04:00 cross midnight, so use the 1h total only
// after 01:00, or no daily bound at all. 24h rolling is never a calendar day.
struct CorGaugeResult {int fresh=0,primaryMin10=INVALID,recent10=INVALID;};
inline CorGaugeResult parseCorGauges(const JsonDocument& doc,const char* today,int64_t now,int primaryArea){
 CorGaugeResult r;
 if(!isoDate(today)||!doc.is<JsonArrayConst>())return r;
 for(auto x:doc.as<JsonArrayConst>()){
  const char* name=x["nome"]|"",*stamp=x["data"]|"";
  if(strcmp(x["fonte"]|"","AlertaRio")||!primaryGauge(name)||strlen(stamp)!=19||strncmp(stamp,today,10))continue;
  char z[26];snprintf(z,sizeof z,"%s-03:00",stamp);
  int64_t epoch=readingEpoch(z);if(epoch<0||now-epoch>1800||epoch-now>120)continue;
  int one=decimal(x["chuva_1"],0,1000,10),four=decimal(x["chuva_4"],0,1000,10);
  if(one==INVALID||four==INVALID||four<one)continue;
  r.fresh++;if(one>r.recent10)r.recent10=one;
  int hour=(stamp[11]-'0')*10+stamp[12]-'0';
  // Use the exact Tijuca/Muda gauge, not the wettest outlying neighborhood
  // as a numerical lower bound for the primary forecast.
  if(primaryArea==1&&(!strcmp(name,"Tijuca/Muda")||!strcmp(name,"Tijuca / Muda"))){
   int mm=hour>=4?four:(hour>=1?one:INVALID);
   if(mm>r.primaryMin10)r.primaryMin10=mm;
  }
 }
 return r;
}
inline void applyCorGauges(const CorGaugeResult& g,State& s,AfternoonRisk& risk){
 if(g.primaryMin10>s.observedMin10)s.observedMin10=g.primaryMin10;
 s.localRain=g.recent10>=4;
 if(s.localRain)risk.complete=false;
}
// Qualitative sources never invent numeric probabilities or rain amounts.
inline void lowerAscii(char* out,const char* in,size_t cap){
 size_t n=strlen(in);if(n>=cap)n=cap-1;
 for(size_t i=0;i<n;i++){char x=in[i];out[i]=x>='A'&&x<='Z'?x+32:x;}out[n]=0;
}
inline int rainPhrase(const char* lower){
 if(strstr(lower,"sem chuva")||strstr(lower,"sem previsão de chuva")||strstr(lower,"não há previsão de chuva")||strstr(lower,"não chove")||strstr(lower,"não deve chover"))return 0;
 if(strstr(lower,"chuva")||strstr(lower,"chuvisco")||strstr(lower,"garoa")||strstr(lower,"pancada")||strstr(lower,"trovoada"))return 1;
 return -1;
}
inline int parseBulletin(const JsonDocument& doc,const char* today){
 if(!doc.is<JsonArrayConst>()||!isoDate(today))return -1;
 int y,m,d;sscanf(today,"%d-%d-%d",&y,&m,&d);
 char marker[16],marker2[16];snprintf(marker,sizeof marker,"(%d/%d)",d,m);snprintf(marker2,sizeof marker2,"(%02d/%02d)",d,m);
 for(auto v:doc.as<JsonArrayConst>()){
  const char* date=v["date"]|"",*title=v["title"]["rendered"]|"";
  if(strlen(date)<16||strlen(title)>=512)continue;
  char t[512];lowerAscii(t,title,sizeof t);
  bool explicitDay=strstr(t,marker)||strstr(t,marker2);
  bool sameDay=!strncmp(date,today,10);
  if(!sameDay&&!explicitDay)continue;
  // Avoid headlines describing only another day, flood incidents, or storm
  // aftermath. Require an explicit forecast/possibility or dated condition.
  if(!explicitDay&&(strstr(t,"amanhã")||strstr(t,"próximos dias")||strstr(t,"fim de semana")))continue;
  if(explicitDay){char* future=strstr(t,"amanhã");if(!future)future=strstr(t,"próximos dias");if(future)*future=0;}
  if(strstr(t,"ressaca")||strstr(t,"alagamento")||strstr(t,"balanço")||strstr(t,"registro de chuva"))continue;
  bool forecast=strstr(t,"previsão")||strstr(t,"possibilidade")||strstr(t,"chance")||strstr(t,"tempo")||strstr(t,"pancadas de chuva")||explicitDay;
  if(!forecast)continue;
  int r=rainPhrase(t);if(r>=0)return r; // feed newest first, clear negative cancels only older qualitative flag
 }
 return -1;
}
inline int parseInmet(const JsonDocument& doc,const char* today){
 if(!isoDate(today))return -1;
 char key[11];snprintf(key,sizeof key,"%.2s/%.2s/%.4s",today+8,today+5,today);
 auto d=doc["3304557"][key].as<JsonObjectConst>();if(d.isNull())return -1;
 int seen=0;
 for(auto item:d){auto v=item.value();const char* phrase=v["resumo"]|"";
  if(!*phrase)continue;seen++;char lower[256];lowerAscii(lower,phrase,sizeof lower);
  if(rainPhrase(lower)==1)return 1;
 }
 return seen?0:-1;
}
}

