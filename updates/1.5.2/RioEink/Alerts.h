#pragma once
#include "LocalWeather.h"
#include <string>
#include <string_view>
#include <algorithm>
#include <time.h>
#include <ctype.h>
namespace rio {
// Independent of the forecast NVS layout and weather/sports diagnostics.
enum AlertKind : uint8_t { METEO, STAGE, HEAT, TRAFFIC, WATER, SURF, AIR, HOLIDAY, FEDERAL, METRO, POWER, GAME, KIND_COUNT };
enum AlertSource : uint8_t { SRC_COR, SRC_INMET, SRC_WATER_T, SRC_WATER_V, SRC_AIR, SRC_LIGHT, SRC_DERIVED, SRC_CALENDAR, SRC_UNIRIO, SRC_MATCH, SRC_RAIN_MODELS, SRC_RAIN_ENSEMBLE };
constexpr uint32_t ALERT_MASK_ALL=(1u<<KIND_COUNT)-1;
inline bool enabledAlert(uint32_t mask,AlertKind k){return (mask&(1u<<k))!=0;}
inline const char* alertKindName(int i){
 const char* n[]={"Tempo severo","Estágios da cidade","Calor extremo","Trânsito e eventos","Abastecimento de água","Ressaca","Qualidade do ar","Feriados","Pontos facultativos federais/UNIRIO","Metrô (alterações programadas)","Energia (manutenção programada)","Flamengo no Maracanã"};
 return i>=0&&i<KIND_COUNT?n[i]:"";
}
struct Alert {
 int64_t start=0,end=0;
 uint8_t kind=0,source=0,priority=0;
 char text[96]{};
};
constexpr int MAX_ALERTS=24;
struct AlertStore {
 uint32_t version=0x52494101;
 Alert entries[MAX_ALERTS]{};
};
inline bool alertValid(const Alert& a){return a.kind<KIND_COUNT&&a.source<=SRC_RAIN_ENSEMBLE&&a.priority>0&&a.priority<=100&&a.text[0]&&!a.text[95]&&a.start>1704067200&&a.end>a.start&&a.end-a.start<=7*86400;}
inline void pruneAlerts(AlertStore& bag,time_t now){if(now<=1704067200)return;for(auto& a:bag.entries)if(!alertValid(a)||a.end<=now)a={};}
inline void clearAlerts(AlertStore& bag,AlertSource src){for(auto& a:bag.entries)if(a.source==src)a={};}
inline time_t civilTime(int y,int m,int d,int h=0,int min=0,int sec=0){
 if(y<2024||y>2099||m<1||m>12||d<1||d>daysInMonth(y,m)||h<0||h>23||min<0||min>59||sec<0||sec>59)return 0;
 tm t{};t.tm_year=y-1900;t.tm_mon=m-1;t.tm_mday=d;t.tm_hour=h;t.tm_min=min;t.tm_sec=sec;t.tm_isdst=-1;return mktime(&t);
}
inline time_t localStamp(const char* s){
 if(!s||strlen(s)<10)return 0;
 char date[11]{};memcpy(date,s,10);if(!isoDate(date))return 0;
 int y=0,m=0,d=0,h=0,min=0,sec=0;
 sscanf(date,"%d-%d-%d",&y,&m,&d);
 if(strlen(s)>10){if(strlen(s)<16||(s[10]!='T'&&s[10]!=' ')||s[13]!=':'||sscanf(s+11,"%2d:%2d",&h,&min)!=2)return 0;}
 if(strlen(s)>=19&&s[16]==':')sscanf(s+17,"%2d",&sec);
 return civilTime(y,m,d,h,min,sec);
}
inline time_t midnight(time_t now){tm t{};localtime_r(&now,&t);return civilTime(t.tm_year+1900,t.tm_mon+1,t.tm_mday);}
inline time_t earlier(time_t a,time_t b){return a<b?a:b;}
inline time_t later(time_t a,time_t b){return a>b?a:b;}
inline void addAlert(AlertStore& bag,AlertKind kind,AlertSource source,int priority,time_t start,time_t end,const char* text){
 if(!text||strlen(text)>=sizeof(Alert::text)||end<=start||priority<1||priority>100)return;
 Alert a{};a.kind=kind;a.source=source;a.priority=priority;a.start=start;a.end=end;snprintf(a.text,sizeof a.text,"%s",text);
 if(!alertValid(a))return;
 Alert* hole=nullptr;Alert* worst=nullptr;
 for(auto& old:bag.entries){
  if(old.priority&&old.kind==a.kind&&old.start==a.start&&!strcmp(old.text,a.text)){
   // Different sources reporting the same event must not stack duplicates.
   if(old.source==source){old=a;return;}
   if(old.end>=a.end&&old.priority>=a.priority)return;
  }
  if(!old.priority&&!hole)hole=&old;
  if(!worst||old.priority<worst->priority)worst=&old;
 }
 if(hole)*hole=a;else if(worst&&a.priority>worst->priority)*worst=a;
}
inline void mergeAlerts(AlertStore& bag,const AlertStore& fresh,AlertSource src,time_t now){
 clearAlerts(bag,src);pruneAlerts(bag,now);
 for(const auto& a:fresh.entries)if(alertValid(a))addAlert(bag,(AlertKind)a.kind,src,a.priority,a.start,a.end,a.text);
}
// Fold Portuguese and common HTML entities to searchable ASCII. Limit text
// length; never show untrusted raw HTML, news titles, or publisher-provided strings.
inline std::string folded(const char* src,size_t limit=12000){
 std::string r;if(!src)return r;r.reserve(std::min<size_t>(strlen(src),limit));
 bool tag=false;
 for(size_t i=0;src[i]&&i<limit;i++){
  unsigned char c=src[i];
  if(c=='<'){tag=true;if(!r.empty()&&r.back()!=' ')r+=' ';continue;}
  if(c=='>'&&tag){tag=false;continue;}if(tag)continue;
  if(c=='&'){size_t j=i+1;while(j<i+12&&src[j]&&src[j]!=';'&&src[j]!=' ')++j;if(src[j]==';'){std::string e(src+i+1,j-i-1);i=j;if(e=="nbsp"||e=="#160")c=' ';else if(e=="#8211"||e=="#8212"||e=="ndash"||e=="mdash")c='-';else if(e=="apos"||e=="#8217"||e=="#39")c='\'';else if(e=="amp")c='&';else if(e=="#176"||e=="deg")c=' ';else c=' ';}}
  if(c==0xc3&&src[i+1]){unsigned char z=src[++i];if(z>=0x80&&z<=0x9f)z+=32;switch(z){case 0xa0:case 0xa1:case 0xa2:case 0xa3:case 0xa4:c='a';break;case 0xa7:c='c';break;case 0xa8:case 0xa9:case 0xaa:case 0xab:c='e';break;case 0xac:case 0xad:case 0xae:case 0xaf:c='i';break;case 0xb2:case 0xb3:case 0xb4:case 0xb5:case 0xb6:c='o';break;case 0xb9:case 0xba:case 0xbb:case 0xbc:c='u';break;default:c=' ';}}
  else if(c>=128)c=' ';
  if(isspace(c))c=' ';c=(char)tolower(c);
  if(c!=' '||r.empty()||r.back()!=' ')r+=(char)c;
 }
 return r;
}
inline bool has(const std::string& s,const char* word){return s.find(word)!=std::string::npos;}
inline bool wholeWord(const std::string& s,const char* word){
 size_t p=0,n=strlen(word);while((p=s.find(word,p))!=std::string::npos){if((!p||!isalnum((unsigned char)s[p-1]))&&(p+n==s.size()||!isalnum((unsigned char)s[p+n])))return true;p+=n;}return false;
}
inline bool csvHasCode(const char* s,const char* target){
 if(!s)return false;size_t n=strlen(target);for(const char* p=s;*p;){while(*p==','||*p==' ')++p;if(!*p)break;const char* e=p;while(*e&&*e!=',')++e;const char* end=e;while(end>p&&end[-1]==' ')--end;if((size_t)(end-p)==n&&!memcmp(p,target,n))return true;p=e;}return false;
}
inline void inmetAlertFilter(JsonDocument& f){
 for(const char* k:{"hoje","futuro"})for(const char* field:{"geocodes","inicio","fim","descricao","severidade","encerrado"})f[k][0][field]=true;
}
inline bool parseInmetAlerts(const JsonDocument& doc,AlertStore& fresh,time_t now){
 if(!doc["hoje"].is<JsonArrayConst>()||!doc["futuro"].is<JsonArrayConst>())return false;
 for(const char* key:{"hoje","futuro"})for(JsonVariantConst v:doc[key].as<JsonArrayConst>())if(!v.is<JsonObjectConst>()||!v["geocodes"].is<const char*>()||!v["inicio"].is<const char*>()||!v["fim"].is<const char*>()||!v["encerrado"].is<bool>()||!v["descricao"].is<const char*>()||!v["severidade"].is<const char*>())return false;
 for(const char* key:{"hoje","futuro"})for(JsonObjectConst a:doc[key].as<JsonArrayConst>()){
  const char* geo=a["geocodes"]|"";if(!*geo)continue;if(!csvHasCode(geo,"3304557"))continue;
  if(!a["encerrado"].is<bool>()||a["encerrado"].as<bool>())continue;
  time_t start=localStamp(a["inicio"]|""),end=localStamp(a["fim"]|"");
  if(!start||!end||end<=now||start>=midnight(now)+2*86400||end-start>7*86400)continue;
  auto desc=folded(a["descricao"]|"");auto sev=folded(a["severidade"]|"");
  int p=sev=="grande perigo"?100:sev=="perigo"?94:sev=="perigo potencial"?74:0;if(!p)continue;
  const char* what=nullptr;AlertKind kind=METEO;
  if(desc=="tempestade"||desc=="tempestade de raios")what="Alerta de temporal";
  else if(desc=="chuvas intensas"||desc=="acumulado de chuva")what="Alerta de chuva intensa";
  else if(desc=="vendaval"||desc=="ventos costeiros")what="Alerta de ventos fortes";
  else if(desc=="baixa umidade")what="Alerta de baixa umidade";
  else if(desc=="declinio de temperatura"||desc=="onda de frio")what="Alerta de frio";
  else if(desc=="onda de calor"){what="Alerta de onda de calor";kind=HEAT;}
  else if(desc=="ressaca"){what="Alerta de ressaca";kind=SURF;}
  else if(desc=="granizo"||desc=="tornados"){what="Alerta de tempo severo";}
  if(!what)continue;
  const char* level=p==100?"vermelho":p==94?"laranja":"amarelo";
  char b[96];snprintf(b,sizeof b,"%s · %s",what,level);
  addAlert(fresh,kind,SRC_INMET,p,start,end,b);
 }
 return true;
}
// Parse an explicit day/month in a Brazilian date in a news item. Resolve
// year relative to publication, not current year; reject impossible dates.
inline time_t dateDM(const char* p,time_t pub){
 if(!p||!isdigit((unsigned char)*p))return 0;
 char* end=nullptr;long d=strtol(p,&end,10);if(end==p||*end!='/')return 0;
 const char* mstart=end+1;if(!isdigit((unsigned char)*mstart))return 0;long m=strtol(mstart,&end,10);
 if(d<1||d>31||m<1||m>12)return 0;
 tm t{};localtime_r(&pub,&t);int y=t.tm_year+1900;
 if(*end=='/'&&isdigit((unsigned char)end[1])){long v=strtol(end+1,&end,10);if(v<100)v+=2000;y=(int)v;}
 time_t a=civilTime(y,m,d);if(!a)return 0;
 if(a<pub-180*86400LL)a=civilTime(y+1,m,d);
 if(a>pub+180*86400LL)a=civilTime(y-1,m,d);
 if(!a||llabs((long long)(a-midnight(pub)))>31*86400LL)return 0;
 return a;
}
inline time_t firstDM(const std::string& s,time_t pub,size_t from=0){
 for(size_t i=from;i<s.size();++i)if(isdigit((unsigned char)s[i])&&(i==0||!isdigit((unsigned char)s[i-1]))){time_t t=dateDM(s.c_str()+i,pub);if(t)return t;}
 return 0;
}
inline int hourNear(const std::string& s,size_t from,size_t until){
 until=std::min(until,s.size());
 for(size_t i=from;i<until;i++)if(isdigit((unsigned char)s[i])&&(!i||!isdigit((unsigned char)s[i-1]))){
  char* e=nullptr;long h=strtol(s.c_str()+i,&e,10);if(*e!='h'||h<0||h>23)continue;
  int m=0;if(isdigit((unsigned char)e[1])){long v=strtol(e+1,&e,10);if(v>59)continue;m=(int)v;}return (int)h*60+m;
 }return -1;
}
inline int lastHourBefore(const std::string& s,size_t end){
 int v=-1;size_t pos=end>70?end-70:0;while(pos<end){int h=hourNear(s,pos,end);if(h<0)break;v=h;size_t x=s.find('h',pos);if(x==std::string::npos||x>=end)break;pos=x+1;}return v;
}
inline time_t endExplicit(const std::string& s,time_t pub){
 // "até as 2h de segunda-feira (07/12)" or "término às 9h de sábado (28/11)".
 for(const char* mark:{"valido ate","segue ate","seguem ate","interditada ate","termino as","ate as","ate 0h","ate 23h","ate 2h","ate 4h","ate 5h","ate 6h","ate 9h","ate a madrugada","ate a noite","ate o dia"}){
  size_t p=s.find(mark);if(p==std::string::npos)continue;
  std::string vicinity=s.substr(p,110);time_t day=firstDM(vicinity,pub);if(!day)continue;
  size_t limit=std::min(s.size(),p+95);int hm=hourNear(s,p,limit);
  if(hm>=0)return day+hm*60;
  return day+86400;
 }return 0;
}
inline bool mentionsTijuca(const std::string& s){
 size_t pos=0;while((pos=s.find("tijuca",pos))!=std::string::npos){
  bool whole=(!pos||!isalnum((unsigned char)s[pos-1]))&&(pos+6==s.size()||!isalnum((unsigned char)s[pos+6]));
  bool barra=pos>=9&&s.compare(pos-9,9,"barra da ")==0;
  if(whole&&!barra)return true;pos+=6;
 }return false;
}
inline const char* localArea(const std::string& s){
 // Prefer home neighborhoods, then routes and work neighborhoods.
 if(wholeWord(s,"vila isabel"))return "Vila Isabel";
 if(mentionsTijuca(s))return "Tijuca";
 if(wholeWord(s,"praca da bandeira"))return "Praça da Bandeira";
 if(wholeWord(s,"maracana")&&!has(s,"maracanazinho"))return "Maracanã";
 if(wholeWord(s,"reboucas"))return "Rebouças";
 if(wholeWord(s,"santa barbara"))return "Santa Bárbara";
 if(has(s,"paulo de frontin")||has(s,"freyssinet"))return "Paulo de Frontin";
 if(has(s,"aterro do flamengo")||has(s,"infante dom henrique"))return "Aterro";
 if(has(s,"enseada de botafogo")||has(s,"nacoes unidas")||wholeWord(s,"botafogo"))return "Botafogo";
 if(wholeWord(s,"urca"))return "Urca";
 if((wholeWord(s,"centro")&&!has(s,"centro de operacoes"))||has(s,"no centro")||has(s,"bairro do centro")||has(s,"regiao central")||has(s,"rua da carioca")||has(s,"rua uruguaiana")||has(s,"presidente vargas")||has(s,"rio branco"))return "Centro";
 return nullptr;
}
inline bool localTijuca(const std::string& s){return wholeWord(s,"vila isabel")||(mentionsTijuca(s))||has(s,"praca da bandeira")||has(s,"maracana")||has(s,"andarai");}
inline int numericLevel(const std::string& s,const char* word){
 size_t p=s.find(word);while(p!=std::string::npos){size_t i=p+strlen(word);if(i<s.size()&&s[i]>='1'&&s[i]<='5'&&(i+1==s.size()||!isdigit((unsigned char)s[i+1])))return s[i]-'0';p=s.find(word,p+1);}return 0;
}
inline bool corTransition(const std::string& t){return has(t,"entrou")||has(t,"retornou")||has(t,"continua")||has(t,"permanece")||has(t,"esta em")||has(t,"atingiu")||has(t,"passou");}
inline void eventText(char* b,size_t n,const char* what,const char* area,time_t start,time_t end,bool hour){
 if(hour){tm t{};localtime_r(&start,&t);if(t.tm_hour||t.tm_min){if(t.tm_min)snprintf(b,n,"%s · %s %dh%02d",what,area,t.tm_hour,t.tm_min);else snprintf(b,n,"%s · %s %dh",what,area,t.tm_hour);return;}}
 (void)end;snprintf(b,n,"%s · %s",what,area);
}
inline bool parseCorAlerts(const JsonDocument& doc,AlertStore& fresh,time_t now){
 if(!doc.is<JsonArrayConst>())return false;
 for(JsonVariantConst v:doc.as<JsonArrayConst>())if(!v.is<JsonObjectConst>()||!v["date"].is<const char*>()||!v["title"]["rendered"].is<const char*>()||!v["excerpt"]["rendered"].is<const char*>())return false;
 bool stageSeen=false,heatSeen=false,surfSeen=false;
 time_t day=midnight(now);
 for(JsonObjectConst o:doc.as<JsonArrayConst>()){
  time_t pub=localStamp(o["date"]|"");if(!pub||pub>now+300||pub<day-8*86400)continue;
  std::string title=folded(o["title"]["rendered"]|""),text=folded(o["excerpt"]["rendered"]|"");
  if(title.empty()||text.empty())continue;
  std::string all=title+" "+text;
  bool metro=has(title,"metro")&&(has(title,"operacao")||has(title,"manutencao")||has(title,"alteracao")||has(title,"interrupcao"));
  if(metro && (has(text,"linha 1")||has(text,"linha 2")||has(text,"linha 4"))){time_t date=firstDM(title,pub);if(!date)date=firstDM(text,pub);if(date>=day&&date<=day+86400){char b[96];const char* line=has(text,"linha 1")?"Linha 1":has(text,"linha 2")?"Linha 2":"Linha 4";snprintf(b,sizeof b,"Metrô · alteração na %s",line);addAlert(fresh,METRO,SRC_COR,70,date,date+86400,b);}}
  if(!stageSeen&&corTransition(title)&&has(title,"estagio ")){
   int level=numericLevel(title,"estagio ");if(level){stageSeen=true;
    if((level>=3||(level==2&&localTijuca(text)))&&pub+36*3600>now){
     char b[96];snprintf(b,sizeof b,"Rio em estágio %d · último boletim",level);addAlert(fresh,STAGE,SRC_COR,level>=4?98:level==3?92:79,pub,earlier(pub+36*3600,now+8*3600),b);
    }
   }
  }
  if(!heatSeen&&corTransition(title)&&has(title,"calor ")){
   int level=numericLevel(title,"calor ");if(level){heatSeen=true;if(level>=3&&pub+36*3600>now){char b[96];snprintf(b,sizeof b,"Calor intenso · Nível %d",level);addAlert(fresh,HEAT,SRC_COR,level>=4?96:83,pub,earlier(pub+36*3600,now+8*3600),b);}}
  }
  if(!surfSeen&&has(title,"ressaca")){
   if(has(title,"encerrado")||has(title,"terminou")||has(title,"reaberta")){surfSeen=true;}
   else if(has(title,"aviso de ressaca")||has(title,"alerta de ressaca")){
    surfSeen=true;time_t end=endExplicit(text,pub),start=firstDM(title,pub);
    if(!start)start=firstDM(text,pub);
    if(start&&end>now&&end>start&&end-start<=4*86400){char b[96]="Ressaca · aviso para a orla";size_t p=title.find("ondas de ate ");if(p!=std::string::npos){double m=0;std::string v=title.substr(p+13,8);std::replace(v.begin(),v.end(),',','.');if(sscanf(v.c_str(),"%lf",&m)==1&&m>=2&&m<10){int m10=(int)(m*10+.5);if(m10%10)snprintf(b,sizeof b,"Ressaca · ondas até %d,%d m",m10/10,m10%10);else snprintf(b,sizeof b,"Ressaca · ondas até %d m",m10/10);}}addAlert(fresh,SURF,SRC_COR,76,start,end,b);}
   }
  }
  // Only use explicitly identified local occurrence, not historical balance reports.
  if(pub+3*3600>now&&(has(title,"alagamento")||has(title,"deslizamento"))&&!has(title,"balanco")&&!has(title,"liberad")&&!has(title,"reabert")&&(has(title,"interdi")||has(title,"alerta")||has(title,"risco"))){
   const char* area=localArea(title);
   if(area){char b[96];snprintf(b,sizeof b,"%s · %s",has(title,"deslizamento")?"Aviso de deslizamento":"Aviso de alagamento",area);addAlert(fresh,METEO,SRC_COR,94,pub,pub+3*3600,b);}
  }
  // Planned and ongoing disruption, not routine road reports or sports news.
  bool transit=has(title,"interdi")||has(title,"opera")||has(title,"esquema de transito")||has(title,"area de lazer")||has(title,"fechamento");
  if(!transit||(!has(text,"cet-rio")&&!has(text,"operacao de transito")&&!has(text,"interdi")&&!has(title,"operacao especial")))continue;
  if(has(title,"liberad")||has(title,"reabert")||has(title,"encerrad")||has(title,"normalizad")||has(title,"cancelad"))continue;
  // Don't duplicate the dedicated Flamengo icon. This is a separate event filter.
  if(has(title,"flamengo x")||has(title," x flamengo")||has(text,"jogo entre flamengo")||has(text,"jogo entre o flamengo"))continue;
  const char* area=localArea(title);if(!area)area=localArea(text);if(!area)continue;
  // Excerpt boilerplate "O Centro de Operações" must not be a location.
  if(!strcmp(area,"Centro")&&!has(title,"centro")&&!has(title,"rua da carioca")&&!has(text,"rua uruguaiana")&&!has(text,"bairro do centro")&&!has(text,"no centro")&&!has(text,"presidente vargas")&&!has(text,"rio branco"))continue;
  time_t end=endExplicit(text,pub);
  bool through=has(title,"segue ate")||has(title,"seguem ate")||has(title,"interditada ate");
  time_t date=through&&end?midnight(pub):firstDM(title,pub);if(!date)date=firstDM(text,pub);
  if(!date||date>day+86400||date<day-86400)continue;
  time_t start=date;
  int h=-1;size_t ap=text.find("a partir das ");if(ap!=std::string::npos)h=hourNear(text,ap,ap+30);
  if(h>=0)start+=h*60;
  // If only a date is published, use end of that day, not an inferred
  // reopening hour, even for a night-time operation.
  if(!end){end=date+86400;}
  if(end<=now||end<=start||end-start>3*86400)continue;
  const char* what=has(all,"corrida")||has(all,"maratona")?"Corrida":has(all,"bloco")||has(all,"carnaval")?"Bloco":has(all,"manifestacao")?"Manifestação":has(all,"arvore de natal")?"Evento de Natal":has(all,"show")?"Show":has(all,"jogo")?"Jogo":has(all,"manutencao")?"Manutenção":has(all,"obra")?"Obras":"Interdição";
  char b[96];eventText(b,sizeof b,what,area,start,end,h>=0);
  if(through&&end){tm et{};localtime_r(&end,&et);snprintf(b,sizeof b,"%s · %s até %02d/%02d %dh",what,area,et.tm_mday,et.tm_mon+1,et.tm_hour);}
  addAlert(fresh,TRAFFIC,SRC_COR,(!strcmp(area,"Tijuca")||!strcmp(area,"Vila Isabel")||!strcmp(area,"Maracanã")||!strcmp(area,"Praça da Bandeira"))?87:80,start,end,b);
 }
 return true;
}
inline std::string xmlTag(const std::string& item,const char* name){
 std::string open="<"+std::string(name)+">", close="</"+std::string(name)+">";
 size_t a=item.find(open);if(a==std::string::npos)return {};a+=open.size();
 size_t b=item.find(close,a);if(b==std::string::npos||b-a>32000)return {};
 std::string v=item.substr(a,b-a);
 if(v.compare(0,9,"<![CDATA[")==0&&v.size()>=12&&v.compare(v.size()-3,3,"]]>")==0)v=v.substr(9,v.size()-12);
 return v;
}
inline time_t rssDate(const std::string& s){
 char mon[4]={},zone[8]={};int d=0,y=0,h=0,m=0,sec=0;const char* p=strchr(s.c_str(),',');
 if(!p||sscanf(p+1," %d %3s %d %d:%d:%d %7s",&d,mon,&y,&h,&m,&sec,zone)!=7)return 0;
 const char* months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
 int month=0;for(int k=0;k<12;k++)if(!strcmp(mon,months[k]))month=k+1;
 if(strcmp(zone,"+0000")&&strcmp(zone,"GMT"))return 0;
 time_t t=civilTime(y,month,d,h,m,sec);return t?t-3*3600:0;
}
inline const char* waterArea(const std::string& s,const char* target){
 if(!strcmp(target,"Tijuca"))return mentionsTijuca(s)?"Tijuca":nullptr;
 return wholeWord(s,"vila isabel")?"Vila Isabel":nullptr;
}
inline bool parseWaterFeed(const char* xml,size_t length,const char* target,AlertStore& fresh,time_t now,AlertSource src){
 if(!xml||!length||length>160*1024)return false;
 std::string_view feed(xml,length);
 if(feed.find("<rss")==feed.npos||feed.find("</rss>")==feed.npos||feed.find("<channel>")==feed.npos||feed.find("</channel>")==feed.npos||feed.find("aguasdorio.com.br")==feed.npos)return false;
 size_t pos=0;time_t day=midnight(now);
 while((pos=feed.find("<item>",pos))!=std::string::npos){
  size_t end=feed.find("</item>",pos);if(end==std::string::npos)return false;
  if(end-pos>40000){pos=end+7;continue;}
  std::string item(feed.substr(pos,end-pos));pos=end+7;
  if(folded(xmlTag(item,"category").c_str())!="comunicados")continue;
  time_t pub=rssDate(xmlTag(item,"pubDate"));if(!pub||pub>now+300||pub<day-7*86400)continue;
  std::string title=folded(xmlTag(item,"title").c_str()),body=folded(xmlTag(item,"content:encoded").c_str());
  if(body.empty())continue;
  const char* area=waterArea(title,target);
  if(!area){
   // Only explicit affected-area listing, not stray neighborhood references.
   for(const char* term:{"regioes afetadas","bairros afetados","bairros impactados","seguintes regioes","seguintes bairros","abastecimento nos bairros","abastecimento em partes","abastecimento em pontos","distribuicao nas seguintes","suspenso em partes","suspender o abastecimento nos bairros","suspensao do abastecimento em partes","afeta o abastecimento em"}){
    size_t z=body.find(term);if(z!=std::string::npos){std::string part=body.substr(z,3500);if(waterArea(part,target)){area=target;break;}}
   }
  }
  if(!area)continue;
  bool recovery=has(title,"recuperacao")||has(title,"retomada")||has(body,"servico foi concluido")||has(body,"reparo foi concluido")||has(body,"abastecimento esta sendo retomado")||has(body,"abastecimento segue em recuperacao");
  bool normal=has(title,"normalizado")||has(title,"restabelecido")||has(body,"abastecimento foi normalizado")||has(body,"abastecimento esta normalizado");
  if(normal&&!recovery)return true; // newest applicable definitive notice wins.
  bool planned=has(body,"manutencao programada")||has(body,"realizara")||has(body,"sera necessario suspender");
  bool disruption=has(body,"interromp")||has(body,"suspens")||has(body,"suspender")||has(body,"reduzido")||has(body,"reduzir")||has(body,"intermitencia")||has(body,"afeta")||has(body,"impacta")||has(body,"prejudicado");
  if(!recovery&&!disruption)continue;
  time_t start=pub,expires=pub+36*3600;const char* what=recovery?"Água em recuperação":"Aviso de falta d'água";
  if(planned){time_t date=0;for(const char* term:{"realizara","manutencao programada","sera necessario suspender","sera realizada"}){size_t pos=body.find(term);if(pos!=std::string::npos){date=firstDM(body.substr(pos,170),pub);if(date)break;}}if(!date||date<day||date>day+86400)continue;start=date;expires=date+86400;what="Manutenção de água";}
  else if(has(body,"ate 72h")||has(body,"ate 72 horas"))expires=pub+72*3600;
  else if(has(body,"ate 48h")||has(body,"ate 48 horas"))expires=pub+48*3600;
  if(expires<=now)continue;
  char b[96];snprintf(b,sizeof b,"%s · %s",what,target);addAlert(fresh,WATER,src,88,start,expires,b);return true;
 }
 return true;
}
inline bool parseLightAlerts(const JsonDocument& doc,AlertStore& fresh,time_t now){
 if(!doc["d"]["results"].is<JsonArrayConst>()||!doc["d"]["__next"].isNull())return false;
 time_t day=midnight(now);
 for(JsonObjectConst a:doc["d"]["results"].as<JsonArrayConst>()){
  if(strcmp(a["cityslug"]|"","rio-de-janeiro"))continue;
  const char* slug=a["surbubslug"]|"";const char* area=nullptr;
  if(!strcmp(slug,"tijuca"))area="Tijuca";else if(!strcmp(slug,"vila-isabel"))area="Vila Isabel";else if(!strcmp(slug,"centro"))area="Centro";else if(!strcmp(slug,"urca"))area="Urca";else if(!strcmp(slug,"maracana"))area="Maracanã";else if(!strcmp(slug,"praca-da-bandeira"))area="Praça da Bandeira";
  if(!area)continue;
  const char* dateStr=a["data"]|"";time_t utc=localStamp(dateStr);if(!utc||strlen(dateStr)<19||dateStr[strlen(dateStr)-1]!='Z')continue;
  time_t date=midnight(utc-3*3600);if(date<day||date>day+86400)continue;
  std::string hours=folded(a["timerange"]|"");int h1=-1,m1=-1,h2=-1,m2=-1;size_t pos=hours.find("das ");
  if(pos==std::string::npos||sscanf(hours.c_str()+pos,"das %d:%d as %d:%d",&h1,&m1,&h2,&m2)!=4||h1<0||h1>23||h2<0||h2>23||m1<0||m1>59||m2<0||m2>59)continue;
  time_t start=date+h1*3600+m1*60,end=date+h2*3600+m2*60;if(end<=start||end<=now)continue;
  char b[96];snprintf(b,sizeof b,"Energia · manutenção %s %02d:%02d–%02d:%02d",area,h1,m1,h2,m2);addAlert(fresh,POWER,SRC_LIGHT,85,start,end,b);
 }
 return true;
}
inline bool parseAirAlerts(const JsonDocument& doc,AlertStore& fresh,time_t now){
 if(!doc["features"].is<JsonArrayConst>()||!doc["error"].isNull())return false;
 // The official feed is daily, not real-time. Only today's values may be shown.
 time_t day=midnight(now);int maxT=0,maxC=0;
 for(JsonObjectConst feature:doc["features"].as<JsonArrayConst>()){
  auto a=feature["attributes"];if(!a["data"].is<int64_t>()||!a["iqar"].is<int>())continue;
  time_t date=(time_t)(a["data"].as<int64_t>()/1000);int value=a["iqar"].as<int>(),station=a["codnum"]|0;
  if(date<day||date>=day+86400||value<0||value>500)continue;
  if(station==8)maxT=std::max(maxT,value);if(station==3)maxC=std::max(maxC,value);
 }
 for(int idx=0;idx<2;idx++){int q=idx?maxC:maxT;if(q<200)continue;
  char b[96];snprintf(b,sizeof b,"Ar %s · %s (IQAR %d)",q>=300?"péssimo":"ruim",idx?"Centro":"Tijuca",q);addAlert(fresh,AIR,SRC_AIR,77,day,day+86400,b);}
 return true;
}
// Forecast context uses the existing alert cache; no separate network call.
 // Sources are distinct so failed queries do not erase a valid earlier warning.
inline void clearRainDay(AlertStore& bag,AlertSource src,time_t day){
 for(auto& a:bag.entries)if(a.source==src&&a.start==day)a={};
}
inline void updateRainContext(AlertStore& bag,const State& s,const RainSignals& r,time_t now){
 if(now<1704067200||!s.count||s.weatherStale)return;
 time_t today=midnight(now);
 for(int i=0;i<2&&i<s.count;i++){
  time_t day=localStamp(s.days[i].date);
  if(day!=today+i*86400)continue;
  const auto& d=s.days[i];
  if(r.regionalComplete[i]||r.nearby10[i]>=200){
   clearRainDay(bag,SRC_RAIN_MODELS,day);
   // Only flag a wetter surrounding neighborhood when corroborated by
   // two deterministic models; never turn this into the local mm estimate.
   if(r.nearby10[i]>=200&&r.nearbyArea[i]<4&&r.nearbyArea[i]!=s.baseArea&&d.mm10>=0&&d.mm10<200){
    char b[96];snprintf(b,sizeof b,"Possível 20+ mm · %s",areaName(r.nearbyArea[i]));
    addAlert(bag,METEO,SRC_RAIN_MODELS,70,day,day+86400,b);
   }
  }
  if(r.ensembleP20[i]!=INVALID){
   clearRainDay(bag,SRC_RAIN_ENSEMBLE,day);
   // Model-derived threshold probability, not an official warning. Require
   // >=20% of the weighted distribution to avoid an alert for every wet day.
   if(r.ensembleP20[i]>=20){
    char b[96];snprintf(b,sizeof b,"Risco de 20+ mm · ~%d%%",roundedChance(r.ensembleP20[i]));
    addAlert(bag,METEO,SRC_RAIN_ENSEMBLE,72,day,day+86400,b);
   }
  }
 }
}
inline void derivedAlerts(AlertStore& bag,const State& s,time_t now){
 if(!s.count||s.weatherStale||!now)return;
 time_t day=midnight(now);char today[11];tm t{};localtime_r(&now,&t);strftime(today,sizeof today,"%Y-%m-%d",&t);
 if(strcmp(s.days[0].date,today))return;
 if(s.days[0].humLow!=INVALID&&s.days[0].humLow<30)addAlert(bag,METEO,SRC_DERIVED,62,day,day+86400,"Umidade prevista abaixo de 30%");
 if(s.count>=2&&s.days[0].hi!=INVALID&&s.days[1].hi!=INVALID&&s.days[0].hi-s.days[1].hi>=8){char b[96];snprintf(b,sizeof b,"Máxima cai %d°C amanhã",s.days[0].hi-s.days[1].hi);addAlert(bag,METEO,SRC_DERIVED,57,day,day+86400,b);}
}
inline void calendarAlerts(AlertStore& bag,time_t now){
 time_t day=midnight(now);
 for(int i=0;i<=1;i++){time_t date=day+i*86400;tm t{};localtime_r(&date,&t);int m=t.tm_mon+1,d=t.tm_mday,y=t.tm_year+1900;
  const char* what=nullptr;const char* scope="Feriado";
  if(m==1&&d==1)what="Ano Novo";else if(m==1&&d==20){what="São Sebastião";scope="Feriado municipal";}
  else if(m==4&&d==21)what="Tiradentes";else if(m==4&&d==23){what="São Jorge";scope="Feriado estadual";}
  else if(m==5&&d==1)what="Dia do Trabalho";else if(m==9&&d==7)what="Independência";
  else if(m==10&&d==12)what="N. Sra. Aparecida";else if(m==11&&d==2)what="Finados";else if(m==11&&d==15)what="Proclamação da República";else if(m==11&&d==20)what="Consciência Negra";else if(m==12&&d==25)what="Natal";
  // Computus (Gregorian Easter) for established civil holidays in Rio:
  int a=y%19,b=y/100,c=y%100,e=b%4,f=(b+8)/25,g=(b-f+1)/3,h=(19*a+b-b/4-g+15)%30,l=(32+2*e+2*(c/4)-h-c%4)%7,n=(a+11*h+22*l)/451;
  int em=(h+l-7*n+114)/31,ed=(h+l-7*n+114)%31+1;time_t easter=civilTime(y,em,ed);
  if(date==easter-2*86400){what="Sexta-feira Santa";scope="Feriado";}
  if(date==easter-47*86400){what="Carnaval";scope="Feriado estadual";}
  if(date==easter+60*86400){what="Corpus Christi";scope="Feriado estadual";}
  if(what){char b[96];snprintf(b,sizeof b,"%s · %s",scope,what);addAlert(bag,HOLIDAY,SRC_CALENDAR,53,date,date+86400,b);}
  // Only confirmed federal points for 2026; don't assume 2027 enactment.
  if(y==2026&&m==12&&(d==24||d==31))addAlert(bag,FEDERAL,SRC_CALENDAR,60,date,date+86400,"Federal · Ponto facultativo após 13h");
 }
}
inline int chooseAlerts(const AlertStore& bag,time_t now,uint32_t mask,const Alert* out[3]){
 if(now<1704067200)return 0;
 time_t today=midnight(now);const Alert* candidates[MAX_ALERTS]{};int n=0;
 auto score=[&](const Alert* a){return a->priority-(a->start>=today+86400?17:0);};
 for(const auto& a:bag.entries){
  if(!alertValid(a)||a.end<=now||a.start>=today+2*86400||!enabledAlert(mask,(AlertKind)a.kind)||(a.kind==GAME&&a.start<today+86400))continue;
  candidates[n++]=&a;
 }
 std::sort(candidates,candidates+n,[&](const Alert* a,const Alert* b){int x=score(a),y=score(b);if(x!=y)return x>y;if(a->start!=b->start)return a->start<b->start;return strcmp(a->text,b->text)<0;});
 int used=0;for(int i=0;i<n&&used<3;i++){bool duplicate=false;for(int j=0;j<used;j++)if(!strcmp(out[j]->text,candidates[i]->text))duplicate=true;if(!duplicate)out[used++]=candidates[i];}
 return used;
}
inline void alertGlyph(Canvas& c,AlertKind k,int x,int y){
 // tiny outline icons, with text doing the primary work.
 if(k==WATER){c.line(x+6,y,x+1,y+8,1);c.line(x+6,y,x+11,y+8,1);c.ellipse(x+6,y+9,5,4,false,true,1);}
 else if(k==TRAFFIC||k==METRO){c.border(x+1,y+3,11,8);c.rect(x+2,y+11,2,2);c.rect(x+9,y+11,2,2);c.line(x+3,y+6,x+10,y+6);}
 else if(k==HOLIDAY||k==FEDERAL){c.border(x+1,y+2,11,11);c.line(x+1,y+5,x+11,y+5);c.rect(x+3,y,2,4);c.rect(x+8,y,2,4);}
 else if(k==SURF){for(int i=0;i<2;i++){c.line(x,y+3+i*5,x+3,y+1+i*5);c.line(x+3,y+1+i*5,x+8,y+4+i*5);c.line(x+8,y+4+i*5,x+12,y+2+i*5);}}
 else if(k==HEAT){c.ellipse(x+6,y+9,3,3,false,true,1);c.border(x+4,y,5,9);c.line(x+6,y+5,x+6,y+9,1);}
 else if(k==POWER){c.line(x+7,y,x+2,y+7,2);c.line(x+2,y+7,x+10,y+7,2);c.line(x+10,y+7,x+5,y+13,2);}
 else{c.line(x+6,y,x,y+12,1);c.line(x+6,y,x+12,y+12,1);c.line(x,y+12,x+12,y+12,1);c.line(x+6,y+4,x+6,y+8,1);c.p(x+6,y+10);}
}
inline void renderAlerts(Canvas& c,const AlertStore& stored,const State& s,time_t now,uint32_t mask){
 if(now<1704067200||!mask)return;
 AlertStore bag=stored;pruneAlerts(bag,now);derivedAlerts(bag,s,now);calendarAlerts(bag,now);
 const Alert* chosen[3]={};int n=chooseAlerts(bag,now,mask,chosen);
 // Move the entire alert group as far right as possible. The longest
 // visible string defines the shared icon/text columns for every row.
 const int left=300;
 int right=772;
 if(s.lowBattery)right=std::min(right,737);
 if(s.match==MARACANA)right=std::min(right,690);
 if(s.weatherStale&&s.count)right=std::min(right,772-c.width("Dados anteriores",smallFont)-8);
 char texts[3][128]{};const Font* fonts[3]={};int maxWidth=0;
 for(int i=0;i<n;i++){
  snprintf(texts[i],sizeof texts[i],"%s%s",chosen[i]->start>=midnight(now)+86400?"Amanhã · ":"",chosen[i]->text);
  const Font* f=&smallStrongFont;if(c.width(texts[i],*f)>right-left-17)f=&smallFont;
  if(c.width(texts[i],*f)>right-left-17)f=&compactFont;
  int w=c.width(texts[i],*f);if(w>right-left-17)continue;
  fonts[i]=f;maxWidth=std::max(maxWidth,w);
 }
 const int x=right-maxWidth-17;int row=0;
 for(int i=0;i<n;i++)if(fonts[i]){
  int y=3+row++*20;
  alertGlyph(c,(AlertKind)chosen[i]->kind,x,y+2);c.text(x+17,y,texts[i],*fonts[i]);
 }

}
}
