#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "Fonts.h"
#include "Art.h"
#include "Icons.h"
#include "GrayDecode.h"

namespace rio {
constexpr int W=800,H=480,INVALID=-999;
enum Match : uint8_t { UNKNOWN=0, NONE=1, MARACANA=2 };
struct Day {
 char date[11], sunrise[6], sunset[6];
 int16_t code, hi, lo, rain, mm10, humLow, humHigh, feels, uv10, wind;
 int16_t periods[4];
 int16_t mmHigh10=INVALID; // spread of deterministic models; not observation
 int16_t mmLow10=INVALID;
 bool possibleRain=false;
 bool dailyProbability=false;
};
struct State {
 uint32_t version;
 Day days[7];
 uint8_t count;
 uint8_t todayArea, baseArea; // 0=Centro, 1=Tijuca, 2=Urca, 3=Vila Isabel
 Match match;
 bool matchStale, weatherStale, lowBattery, batteryUnknown;
 char matchTime[6], matchDate[11], updatedDate[11], updatedTime[6];
 bool localRain=false, localForecast=false, nearbyRain=false;
 // Proven lower bound of rainfall since local midnight, at the primary gauge.
 int16_t observedMin10=INVALID;
};
constexpr uint32_t VERSION=0x52494F08;
inline int quantRain(int n) { return n<0?INVALID:((n+2)/5)*5; }
inline int nextSlotSeconds(int h,int m,int s,bool afternoon=false) {
 int now=h*3600+m*60+s;
 if(now<5*3600)return 5*3600-now;
 if(now<12*3600)return 12*3600-now;
 if(afternoon&&now<16*3600)return 16*3600-now;
 return 29*3600-now;
}
inline int batteryPercent(float v) {
 if(!isfinite(v)||v<2.5f||v>4.5f)return -1;
 const float volts[]={3.20,3.50,3.60,3.70,3.75,3.80,3.85,3.92,4.00,4.10,4.20};
 const int perc[]={0,5,10,20,30,40,50,60,75,90,100};
 if(v<=volts[0])return 0;
 for(int i=1;i<11;i++)if(v<=volts[i])return (int)roundf(perc[i-1]+(v-volts[i-1])/(volts[i]-volts[i-1])*(perc[i]-perc[i-1]));
 return 100;
}
inline bool venueMatches(const char* v) {
 // ESPN usually uses "Estadio do Maracana"; support accented UTF-8 and common names.
 char b[128]; int j=0;
 for(int i=0;v&&v[i]&&j<126;i++){
  unsigned char c=v[i]; if(c==0xc3 && v[i+1]) {unsigned char n=v[++i]; if(n==0xa3||n==0x83||n==0xa1||n==0x81)c='a';else if(n==0xa9||n==0x89||n==0xaa||n==0x8a)c='e';else if(n==0xad||n==0x8d)c='i';else continue;}
  if(c>='A'&&c<='Z')c+=32;
  b[j++]=(char)c;
 } b[j]=0;
 if(strstr(b,"maracanazinho"))return false;
 return !strcmp(b,"maracana")||strstr(b,"estadio do maracana")||strstr(b,"estadio maracana")||strstr(b,"mario filho")||strstr(b,"estdio do maracana");
}
inline int weekday(const char* s) {
 int y=0,m=0,d=0;
 if(sscanf(s,"%d-%d-%d",&y,&m,&d)!=3||m<1||m>12||d<1||d>31)return 0;
 static const int t[]={0,3,2,5,0,3,5,1,4,6,2,4}; if(m<3)y--;
 return (y+y/4-y/100+y/400+t[m-1]+d)%7;
}
inline const char* dow(const char* s) { const char* names[]={"DOM","SEG","TER","QUA","QUI","SEX","SÁB"}; return names[weekday(s)]; }
inline void shortDate(const char* date,char* b){ if(strlen(date)==10)snprintf(b,6,"%.2s/%.2s",date+8,date+5);else strcpy(b,"--/--");}
inline const char* weather(int c) {
 if(c==0)return "Céu limpo";if(c==1||c==2)return "Sol e nuvens";if(c==3)return "Nublado";
 if(c<0)return "Sem dados";if(c<=48)return "Neblina";if(c<=57)return "Garoa";if(c<=67)return "Chuva";
 if(c<=77)return "Neve";if(c<=82)return "Pancadas";if(c<=86)return "Neve";return "Trovoadas";
}
inline const char* uvLevel(int u){if(u<0)return "--";if(u<30)return "baixo";if(u<60)return "moderado";if(u<80)return "alto";if(u<110)return "muito alto";return "extremo";}
inline void number(char* b,size_t n,int x,const char* units=""){if(x==INVALID)snprintf(b,n,"--");else snprintf(b,n,"%d%s",x,units);}
inline uint16_t codepoint(const char*& p){unsigned char c=*p++;if(c<128)return c; if((c&0xe0)==0xc0&&*p){return ((c&31)<<6)|(*p++&63);} if((c&0xf0)==0xe0&&*p&&p[1]){uint16_t n=((c&15)<<12)|((p[0]&63)<<6)|(p[1]&63);p+=2;return n;}return '?';}
inline const Glyph& glyph(const Font& f,uint16_t cp){for(int i=0;i<f.count;i++)if(f.glyph[i].cp==cp)return f.glyph[i];return f.glyph['?'-32];}
struct Canvas {
 uint8_t data[W*H/4];
 void clear(){memset(data,255,sizeof data);}
 uint8_t grayAt(int x,int y)const{if(x<0||x>=W||y<0||y>=H)return 3;return (data[y*(W/4)+x/4]>>(6-2*(x%4)))&3;}
 void gray(int x,int y,uint8_t shade){if(x<0||x>=W||y<0||y>=H)return;uint8_t& b=data[y*(W/4)+x/4];uint8_t shift=6-2*(x%4);b=(b&~(3u<<shift))|((shade&3u)<<shift);}
 void ink(int x,int y,uint8_t coverage,bool black=true){if(!coverage)return;uint8_t old=grayAt(x,y),v=black?3-coverage:coverage;if((black&&v<old)||(!black&&v>old))gray(x,y,v);}
 void p(int x,int y,bool black=true){gray(x,y,black?0:3);}
 void rect(int x,int y,int w,int h,bool black=true){for(int j=0;j<h;j++)for(int i=0;i<w;i++)p(x+i,y+j,black);}
 void border(int x,int y,int w,int h,int a=1){rect(x,y,w,a);rect(x,y+h-a,w,a);rect(x,y,a,h);rect(x+w-a,y,a,h);}
 void line(int x,int y,int a,int b,int thick=1,bool black=true){int dx=abs(a-x),sx=x<a?1:-1,dy=-abs(b-y),sy=y<b?1:-1,err=dx+dy;for(;;){rect(x-thick/2,y-thick/2,thick,thick,black);if(x==a&&y==b)break;int e=2*err;if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}}}
 void ellipse(int cx,int cy,int rx,int ry,bool fill=true,bool black=true,int t=2){if(rx<=0||ry<=0)return;for(int y=-ry;y<=ry;y++)for(int x=-rx;x<=rx;x++){float a=(float)x*x/(rx*rx)+(float)y*y/(ry*ry);float inner=0;if(rx>t&&ry>t)inner=(float)x*x/((rx-t)*(rx-t))+(float)y*y/((ry-t)*(ry-t));if(a<=1&&(fill||inner>=1))p(cx+x,cy+y,black);}}
 int width(const char* s,const Font& f){int w=0;while(*s)w+=glyph(f,codepoint(s)).advance;return w;}
 void text(int x,int y,const char* s,const Font& f,bool black=true){while(*s){auto &g=glyph(f,codepoint(s));int stride=(g.w+3)/4;for(int j=0;j<g.h;j++)for(int i=0;i<g.w;i++){uint8_t alpha=(f.bits[g.offset+j*stride+i/4]>>(6-2*(i%4)))&3;ink(x+i+g.dx,y+j+g.dy,alpha,black);}x+=g.advance;}}
 void center(int x,int y,const char* s,const Font& f,bool black=true){text(x-width(s,f)/2,y,s,f,black);}
 void right(int x,int y,const char* s,const Font& f){text(x-width(s,f),y,s,f);}
 uint32_t hash(){uint32_t h=2166136261u;for(auto b:data){h^=b;h*=16777619u;}return h;}
};
inline void cloud(Canvas& c,int x,int y,int r) {
 c.ellipse(x-r/2,y,r/2,r/3,true);c.ellipse(x,y-r/4,r/2,r/2,true);c.ellipse(x+r/2,y,r/2,r/3,true);c.rect(x-r/2,y,r,r/3+1);
 c.ellipse(x-r/2,y,r/2-2,r/3-2,true,false);c.ellipse(x,y-r/4,r/2-2,r/2-2,true,false);c.ellipse(x+r/2,y,r/2-2,r/3-2,true,false);c.rect(x-r/2,y-1,r,r/3-1,false);
}
inline void sun(Canvas& c,int x,int y,int r){c.ellipse(x,y,r/2,r/2,false,true,2);for(int i=0;i<8;i++){float a=i*3.14159265f/4;c.line(x+(int)(cosf(a)*r*.68f),y+(int)(sinf(a)*r*.68f),x+(int)(cosf(a)*r),y+(int)(sinf(a)*r),2);}}
inline void sky(Canvas& c,int x,int y,int r,int code) {
 if(code<0){c.center(x,y-r/2,"?",mediumFont);return;}
 if(code==0){sun(c,x,y,r);return;}
 if(code==1||code==2){sun(c,x-r/3,y-r/3,r*2/3);cloud(c,x+r/6,y+r/4,r*4/5);return;}
 cloud(c,x,y-r/5,r);
 if(code>=45&&code<=48){for(int i=0;i<2;i++)c.line(x-r/2,y+r/4+i*r/5,x+r/2,y+r/4+i*r/5,2);return;}
 if(code>=51&&code<95){for(int i=-1;i<=1;i++)c.line(x+i*r/2,y+r/4,x+i*r/2-r/8,y+r/2,2);}
 if(code>=95){c.line(x+2,y+r/5,x-r/5,y+r/2,3);c.line(x-r/5,y+r/2,x+r/6,y+r/2,3);c.line(x+r/6,y+r/2,x-r/8,y+r*4/5,3);}
}
inline void stadium(Canvas& c,int x,int y){
 c.ellipse(x,y,18,18,false,true,2);c.ellipse(x,y-3,12,6,false,true,2);
 c.line(x-12,y-2,x-10,y+8,2);c.line(x+12,y-2,x+10,y+8,2);c.ellipse(x,y+5,10,5,false,true,1);
 for(int i=-2;i<=2;i++)c.line(x+i*4,y+2,x+i*4,y+7,1);
}
inline void battery(Canvas& c,int x,int y){
 c.border(x,y,25,13,2);c.rect(x+25,y+4,3,5);c.rect(x+3,y+3,3,7);c.text(x+33,y-4,"<10%",labelFont);
}
inline void rainbar(Canvas& c,int x,int y,int w,int val){c.border(x,y,w,7);if(val>=0)c.rect(x+1,y+1,(w-2)*val/100,5);}

// Nine original monochrome landscape scenes. WMO codes identify the dominant daily condition.
inline int artIndex(int code){
 if(code==0)return 0;
 if(code==1||code==2)return 1;
 if(code==3)return 2;
 if(code==45||code==48)return 3;
 if(code>=51&&code<=57)return 4;
 if(code==65||code==67||code==82)return 7;
 if(code>=61&&code<=67)return 5;
 if(code==80||code==81)return 6;
 if(code>=95&&code<=99)return 8;
 // Frozen precipitation is not expected in Rio; never label it as a different condition.
 if(code>=71&&code<=86)return 2;
 return 2;
}
inline const char* condition(int code){
 if(code<0)return "Sem dados";
 if(code==65||code==67||code==82)return "Chuva forte";
 if(code>=71&&code<=77)return "Neve";
 if(code==85||code==86)return "Neve";
 return weather(code);
}
inline const uint8_t* smallIcon(int code,int size) {
 if(code==0)return size==49?ico_sun_49:ico_sun_44;
 if(code==1||code==2)return size==49?ico_part_49:ico_part_44;
 if(code>=95)return size==49?ico_storm_49:ico_storm_44;
 if((code>=51&&code<=67)||(code>=80&&code<=82))return size==49?ico_rain_49:ico_rain_44;
 return size==49?ico_cloud_49:ico_cloud_44;
}
inline void blit(Canvas& c,const uint8_t* bits,int sw,int sh,int x,int y,int w,int h){
 const int stride=(sw+3)/4;
 for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){
  int sx=xx*sw/w,sy=yy*sh/h;
  uint8_t v=(bits[sy*stride+sx/4]>>(6-2*(sx%4)))&3;c.ink(x+xx,y+yy,3-v);
 }
}
inline void iconAt(Canvas& c,const uint8_t* bits,int x,int y,int size){blit(c,bits,size,size,x,y,size,size);}
inline bool decodeArt(const GrayArt& art,uint8_t* out){
 if(!grayInflate(out,ART_BYTES,art.data,art.size))return false;
 uint32_t h=2166136261u;for(int i=0;i<ART_BYTES;i++){h^=out[i];h*=16777619u;}return h==art.hash;
}
inline bool drawArt(Canvas& c,const GrayArt& art,int x,int y){
 uint8_t* out=(uint8_t*)grayAlloc(ART_BYTES);if(!out)return false;
 bool ok=decodeArt(art,out);if(ok)blit(c,out,ART_W,ART_H,x,y,ART_W,ART_H);free(out);return ok;
}
inline void rainText(char* b,size_t n,int rain,int mm10) {
 char prob[16];number(prob,sizeof prob,rain,"%");
 // Only show the daily precipitation total if some rain is forecast.
 if(mm10!=INVALID&&(rain>0||mm10>0)){
  if(mm10%10==0)snprintf(b,n,"%s · %d mm",prob,mm10/10);
  else snprintf(b,n,"%s · %d,%d mm",prob,mm10/10,mm10%10);
 }else snprintf(b,n,"%s",prob);
}
inline void amountText(char* b,size_t n,int mm10){
 if(mm10%10==0)snprintf(b,n,"%d",mm10/10);
 else snprintf(b,n,"%d,%d",mm10/10,mm10%10);
}
inline void rainDayText(char* b,size_t n,const Day& a,bool local=false){
 char prob[16],lo[16],hi[16];
 if(a.rain==INVALID)snprintf(prob,sizeof prob,"--");
 else snprintf(prob,sizeof prob,a.dailyProbability?"%d%%":"~%d%%",a.rain);
 if(a.mmHigh10!=INVALID&&a.mmLow10>=0&&a.mmHigh10>a.mmLow10){
  amountText(lo,sizeof lo,a.mmLow10);amountText(hi,sizeof hi,a.mmHigh10);
  if(a.rain<=0)snprintf(b,n,"%s–%s mm",lo,hi);
  else snprintf(b,n,"%s · %s–%s mm",prob,lo,hi);
 }else if((local||a.possibleRain)&&a.mm10<=0){
  if(a.rain>0)snprintf(b,n,"%s · -- mm",prob);
  else snprintf(b,n,"-- mm");
 }else{
  if(a.mm10>=0&&(a.rain>0||a.mm10>0)){
   amountText(lo,sizeof lo,a.mm10);
   if(a.rain<=0&&a.mm10>0)snprintf(b,n,"%s mm",lo);
   else snprintf(b,n,"%s · %s mm",prob,lo);
  }else snprintf(b,n,"%s",prob);
 }
}
// The rolling observed period is a proven minimum, not a forecast of
// remaining rain. Never display a total or lower end below that amount.
inline void todayRainText(char* b,size_t n,const State& s){
 const Day& a=s.days[0];Day d=a;
 if(s.observedMin10>=4){
  d.rain=100;d.dailyProbability=true;
  int high=d.mmHigh10>=0?d.mmHigh10:d.mm10;
  if(high<=s.observedMin10){char mm[16];amountText(mm,sizeof mm,s.observedMin10);snprintf(b,n,"100%% · %s+ mm",mm);return;}
  if(d.mmLow10>=0&&d.mmLow10<s.observedMin10)d.mmLow10=s.observedMin10;
  if(d.mmLow10==d.mmHigh10)d.mmLow10=d.mmHigh10=INVALID;
  if(d.mm10<s.observedMin10)d.mm10=s.observedMin10;
 }
 rainDayText(b,n,d,s.localRain||s.localForecast||s.nearbyRain);
}
inline void dateLong(const char* date,char* b,size_t n){
 int y=0,m=0,d=0;
 const char* wd[]={"Domingo","Segunda-feira","Terça-feira","Quarta-feira","Quinta-feira","Sexta-feira","Sábado"};
 const char* mons[]={"janeiro","fevereiro","março","abril","maio","junho","julho","agosto","setembro","outubro","novembro","dezembro"};
 if(sscanf(date,"%d-%d-%d",&y,&m,&d)!=3||m<1||m>12||d<1||d>31){b[0]=0;return;}
 snprintf(b,n,"%s, %d de %s",wd[weekday(date)],d,mons[m-1]);
}
inline const char* areaName(uint8_t i){const char* names[]={"Centro","Tijuca","Urca","Vila Isabel"};return i<4?names[i]:"";}
// The date determines one collection per day, stable across resets and checks.
// Stride 5 is coprime with 12: all 12 collections appear once per 12 days.
inline int collectionForDate(const char* date){
 int y=0,m=0,d=0; char extra=0;
 if(!date||strlen(date)!=10||sscanf(date,"%d-%d-%d%c",&y,&m,&d,&extra)!=3||y<1||y>9999||m<1||m>12)return 0;
 const bool leap=(y%4==0&&(y%100!=0||y%400==0));
 const int lens[]={31,leap?29:28,31,30,31,30,31,31,30,31,30,31};
 if(d<1||d>lens[m-1])return 0;
 int ym1=y-1,ordinal=365*ym1+ym1/4-ym1/100+ym1/400+d-1;
 for(int i=0;i<m-1;i++)ordinal+=lens[i];
 return (ordinal*5+3)%ART_COLLECTIONS;
}
inline void render(Canvas& c,const State& s,bool stamp=true,int collectionOverride=-1){
 (void)stamp; // Last-check timestamp is intentionally not rendered.
 c.clear();char b[100],v[24],v2[24];
 c.text(28,7,"Rio de Janeiro",headerFont);
 // Only warnings that actually apply. No permanent badges or labels.
 if(s.match==MARACANA)iconAt(c,ico_stadium_36,698,16,36);
 if(s.lowBattery)iconAt(c,ico_battery_32,745,17,32);
 if(!s.count){
  c.text(28,126,"Previsão indisponível",tomorrowFont);
  c.text(28,190,"Tentaremos novamente no horário programado.",bodyFont);
  return;
 }
 const Day& a=s.days[0];
 dateLong(a.date,b,sizeof b);c.text(28,40,b,captionFont);
 if(s.weatherStale)c.right(772,49,"Dados anteriores",smallFont);
 c.text(28,81,s.weatherStale?"PREVISÃO":"HOJE",labelFont);
 number(v,sizeof v,a.hi,"°");c.text(24,85,v,giantFont);
 number(v,sizeof v,a.lo,"°");c.text(226,147,v,minTempFont);
 c.text(227,211,"mínima",smallFont);
 c.text(28,231,(s.localRain&&a.code<51)?"Chuva registrada":((s.localForecast||a.possibleRain||s.nearbyRain)&&a.code<51?"Chuva possível":condition(a.code)),mediumFont);
 iconAt(c,ico_umbrella_27,28,276,27);
 todayRainText(b,sizeof b,s);
 c.text(63,273,b,c.width(b,rainFont)<=180?rainFont:(c.width(b,bodyFont)<=180?bodyFont:smallFont));
 if(s.observedMin10>=4){char mm[16];amountText(mm,sizeof mm,s.observedMin10);snprintf(b,sizeof b,"Já: %s mm (mín.)",mm);c.text(63,304,b,smallFont);}
 else if(s.localRain)c.text(63,304,"Chuva recente na região",smallFont);
 else if(s.localForecast&&a.code<51)c.text(63,304,"Risco local de chuva",smallFont);
 else if(s.nearbyRain&&a.code<51)c.text(63,304,"Chuva nos arredores",smallFont);
 else c.text(63,304,areaName(s.todayArea),smallFont);
 iconAt(c,ico_drop_26,248,276,26);
 number(v,sizeof v,a.humLow);number(v2,sizeof v2,a.humHigh,"%");
 snprintf(b,sizeof b,"%s–%s",v,v2);c.text(283,273,b,rainFont);
 // The landscape is stored in flash as two bits per pixel, losslessly compressed, not fetched over the network.
 const int collection=collectionOverride>=0&&collectionOverride<ART_COLLECTIONS?collectionOverride:collectionForDate(a.date);
 int sceneCode=a.code;
 if(sceneCode<3&&(a.possibleRain||s.localForecast||s.localRain||s.nearbyRain))sceneCode=3;
 drawArt(c,ART[collection][artIndex(sceneCode)],392,68);
 // Tomorrow is visibly wider and larger than the five later days.
 c.rect(28,337,744,1);
 if(s.count>1){
  const Day& t=s.days[1];snprintf(b,sizeof b,"AMANHÃ · %s",dow(t.date));c.center(113,343,b,smallStrongFont);
  iconAt(c,smallIcon(t.possibleRain&&t.code<51?80:t.code,49),88,367,49);
  number(v,sizeof v,t.hi,"°");number(v2,sizeof v2,t.lo,"°");snprintf(b,sizeof b,"%s / %s",v,v2);c.center(113,413,b,mediumFont);
  rainDayText(b,sizeof b,t);c.center(113,444,b,c.width(b,captionFont)<=166?captionFont:(c.width(b,smallFont)<=166?smallFont:compactFont));
 }else c.center(113,395,"--",bodyFont);
 c.rect(202,354,1,111);
 for(int i=2;i<7;i++){
  int cx=260+(i-2)*114;
  if(i>=s.count){c.center(cx,395,"--",bodyFont);continue;}
  const Day& d=s.days[i];c.center(cx,343,dow(d.date),smallStrongFont);
  iconAt(c,smallIcon(d.code,44),cx-22,370,44);
  number(v,sizeof v,d.hi,"°");number(v2,sizeof v2,d.lo,"°");snprintf(b,sizeof b,"%s  %s",v,v2);c.center(cx,416,b,weekFont);
  Day compact=d;compact.mmLow10=compact.mmHigh10=INVALID;
  rainDayText(b,sizeof b,compact);
  // Extreme amounts may not fit in a small weekday cell. Keep rain volume legible.
  if(c.width(b,compactFont)>110){char mm[16];amountText(mm,sizeof mm,d.mm10);snprintf(b,sizeof b,"%s mm",mm);}
  c.center(cx,444,b,c.width(b,smallFont)>110?compactFont:smallFont);
 }
}
inline uint32_t visibleHash(Canvas& c,const State& s){render(c,s,false);return c.hash();}
}
