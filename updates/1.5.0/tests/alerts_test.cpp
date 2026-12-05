#include "../RioEink/Alerts.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace rio;
static const Alert* find(const AlertStore& bag,AlertKind k,const char* text=nullptr){
 for(const auto& a:bag.entries)if(alertValid(a)&&a.kind==k&&(!text||strstr(a.text,text)))return &a;return nullptr;
}
static JsonDocument json(const char* s){JsonDocument d;assert(!deserializeJson(d,s));return d;}
static std::string file(const char* path){std::ifstream f(path,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
int main(){
 setenv("TZ","BRT3",1);tzset();
 time_t now=localStamp("2026-12-05T18:00:00");
 AlertStore bag{};
 auto inmet=json(R"({"hoje":[{"geocodes":"3304557,3309999","encerrado":false,"inicio":"2026-12-05 00:01","fim":"2026-12-05 23:59","descricao":"Tempestade","severidade":"Perigo Potencial"},{"geocodes":"13304557","encerrado":false,"inicio":"2026-12-05 10:00","fim":"2026-12-05 23:59","descricao":"Chuvas Intensas","severidade":"Grande Perigo"},{"geocodes":"3304557","encerrado":true,"inicio":"2026-12-05 10:00","fim":"2026-12-05 23:59","descricao":"Baixa Umidade","severidade":"Grande Perigo"}],"futuro":[{"geocodes":"3304557","encerrado":false,"inicio":"2026-12-06 00:01","fim":"2026-12-06 23:59","descricao":"Tempestade","severidade":"Perigo"}]})");
 assert(parseInmetAlerts(inmet,bag,now));assert(find(bag,METEO,"amarelo"));assert(find(bag,METEO,"laranja"));assert(!find(bag,METEO,"vermelho"));
 assert(!parseInmetAlerts(json("{}"),bag,now));assert(!parseInmetAlerts(json("{\"hoje\":[{}],\"futuro\":[]}"),bag,now));
 auto cor=json(R"JSON([
 {"date":"2026-12-05T12:50:42","title":{"rendered":"Rua da Cerveja: interdição na Rua da Carioca segue até a madrugada de segunda-feira (7/12)"},"excerpt":{"rendered":"A CET-Rio informa que a Rua da Carioca segue interditada, entre a Avenida República do Paraguai e a Rua Uruguaiana, até às 2h de segunda-feira (07/12)."}},
 {"date":"2026-12-05T11:25:35","title":{"rendered":"Aviso de ressaca: ondas de até 3 metros podem atingir a orla do Rio a partir deste sábado (5/12)"},"excerpt":{"rendered":"A Marinha informa que foi iniciado às 9h deste sábado (5/12) o período de ressaca. O alerta de mar agitado é válido até 0h de segunda-feira (7/12)."}},
 {"date":"2026-12-04T19:08:30","title":{"rendered":"Área de lazer do Aterro do Flamengo será antecipada para Corrida Circuito das Estações"},"excerpt":{"rendered":"A CET-Rio vai implantar uma operação de trânsito no Aterro do Flamengo neste domingo (06/12)."}},
 {"date":"2026-12-04T16:00:00","title":{"rendered":"Túneis serão interditados para manutenção nesta sexta-feira (4/12)"},"excerpt":{"rendered":"A CET-Rio vai interditar o túnel Rebouças nesta sexta-feira (04/12)."}},
 {"date":"2026-12-05T11:00:00","title":{"rendered":"Município do Rio retornou ao Estágio 1"},"excerpt":{"rendered":"Município retornou ao estágio 1."}},
 {"date":"2026-12-05T09:00:00","title":{"rendered":"Município do Rio entrou em Estágio 3"},"excerpt":{"rendered":"Estágio 3 devido às chuvas."}},
 {"date":"2026-12-05T11:00:00","title":{"rendered":"Maracanã: operação para Flamengo x Vasco neste sábado (05/12)"},"excerpt":{"rendered":"A CET-Rio fará operação para o jogo entre Flamengo e Vasco no Maracanã."}},
 {"date":"2026-12-05T11:00:00","title":{"rendered":"Interdições na Barra da Tijuca (05/12)"},"excerpt":{"rendered":"O Centro de Operações informa que a CET-Rio fará obras na Barra da Tijuca."}}
 ])JSON");
 AlertStore c{};assert(parseCorAlerts(cor,c,now));assert(find(c,SURF,"3 m"));assert(find(c,TRAFFIC,"Corrida"));assert(find(c,TRAFFIC,"Centro"));assert(!find(c,STAGE));assert(!find(c,TRAFFIC,"Maracanã"));assert(!find(c,TRAFFIC,"Rebouças"));
 assert(mentionsTijuca("barra da tijuca e tijuca"));assert(!mentionsTijuca("barra da tijuca"));
 mergeAlerts(bag,c,SRC_COR,now);
 assert(find(bag,METEO)&&find(bag,SURF));
 const char* water=R"XML(<rss><channel><link>https://www.aguasdorio.com.br</link><item><title>Vila Isabel e partes da Tijuca</title><pubDate>Sat, 05 Dec 2026 13:00:00 +0000</pubDate><category><![CDATA[Comunicados]]></category><content:encoded><![CDATA[<p>A Águas do Rio informa que o abastecimento foi suspenso temporariamente em Vila Isabel e partes da Tijuca. Normalização pode levar até 48h.</p>]]></content:encoded></item></channel></rss>)XML";
 AlertStore w{};assert(parseWaterFeed(water,strlen(water),"Tijuca",w,now,SRC_WATER_T));assert(find(w,WATER,"Tijuca"));assert(!parseWaterFeed(water,30,"Tijuca",w,now,SRC_WATER_T));
 auto light=json(R"JSON({"d":{"results":[{"cityslug":"rio-de-janeiro","surbubslug":"vila-isabel","data":"2026-12-06T10:10:01Z","timerange":"Das 09:00 às 15:00"},{"cityslug":"rio-de-janeiro","surbubslug":"tijuca","data":"2026-12-05T10:10:01Z","timerange":"Das 09:00 às 15:00"},{"cityslug":"nova-iguacu","surbubslug":"centro","data":"2026-12-06T10:10:01Z","timerange":"Das 09:00 às 15:00"}]}})JSON");
 AlertStore l{};assert(parseLightAlerts(light,l,now));assert(find(l,POWER,"Vila Isabel"));assert(!find(l,POWER,"Tijuca"));assert(!find(l,POWER,"Centro"));
 auto air=json(R"({"features":[{"attributes":{"data":null,"iqar":null,"codnum":8}},{"attributes":{"data":1764903600000,"iqar":250,"codnum":8}}]})");
 AlertStore aq{};assert(parseAirAlerts(air,aq,now));assert(!find(aq,AIR));
 JsonDocument freshAir;freshAir["features"][0]["attributes"]["data"]=(int64_t)midnight(now)*1000;freshAir["features"][0]["attributes"]["iqar"]=250;freshAir["features"][0]["attributes"]["codnum"]=8;assert(parseAirAlerts(freshAir,aq,now));assert(find(aq,AIR,"Tijuca"));
 AlertStore level{};auto corLevel=json(R"({"date":"2026-12-05T12:00:00"})");corLevel.clear();corLevel[0]["date"]="2026-12-05T12:00:00";corLevel[0]["title"]["rendered"]="Município do Rio entrou em Estágio 3";corLevel[0]["excerpt"]["rendered"]="Estágio 3 devido a chuva intensa";corLevel[1]["date"]="2026-12-05T10:00:00";corLevel[1]["title"]["rendered"]="Município do Rio entrou em Calor 4";corLevel[1]["excerpt"]["rendered"]="Protocolo de calor";assert(parseCorAlerts(corLevel,level,now));assert(find(level,STAGE,"3"));assert(find(level,HEAT,"4"));
 calendarAlerts(bag,localStamp("2026-12-24T08:00:00"));assert(find(bag,FEDERAL));assert(find(bag,HOLIDAY,"Natal"));
 AlertStore expiry{};addAlert(expiry,WATER,SRC_WATER_T,88,now-60,now+60,"Aviso de falta d'água · Tijuca");
 const Alert* chosen[3]={};
 AlertStore dup{};addAlert(dup,METEO,SRC_INMET,74,midnight(now)+86400,midnight(now)+2*86400,"Alerta de temporal · amarelo");addAlert(dup,METEO,SRC_INMET,74,midnight(now),midnight(now)+86400,"Alerta de temporal · amarelo");assert(chooseAlerts(dup,now,ALERT_MASK_ALL,chosen)==1);assert(chosen[0]->start==midnight(now));assert(chooseAlerts(expiry,now,0,chosen)==0);assert(chooseAlerts(expiry,now,ALERT_MASK_ALL,chosen)==1);pruneAlerts(expiry,now+61);assert(!find(expiry,WATER));
 // Pixel test: unchanged when masked off; no alteration outside the header
 // including artwork, week, weather data, football and low-battery icons.
 auto* canvas=new Canvas;State s{};s.version=VERSION;s.count=1;s.match=MARACANA;s.lowBattery=true;strcpy(s.days[0].date,"2026-12-05");s.days[0].code=2;s.days[0].hi=27;s.days[0].lo=20;s.days[0].rain=80;s.days[0].mm10=250;s.days[0].humLow=75;s.days[0].humHigh=95;
 render(*canvas,s,true);auto* base=new Canvas(*canvas);renderAlerts(*canvas,bag,s,now,0);assert(canvas->hash()==base->hash());
 renderAlerts(*canvas,bag,s,now,ALERT_MASK_ALL);assert(canvas->hash()!=base->hash());
 for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(x<342||x>=686||y>=64)assert(canvas->grayAt(x,y)==base->grayAt(x,y));
 // Actual rendering for review, 800x480 with native four levels.
 std::ofstream pgm("alerts-preview.pgm",std::ios::binary);pgm<<"P5\n800 480\n255\n";for(int y=0;y<H;y++)for(int x=0;x<W;x++){unsigned char shade=canvas->grayAt(x,y)*85;pgm.write((const char*)&shade,1);}pgm.close();
 delete canvas;delete base;
 // Parse actual data collected by CI. No claim of current alert if source unavailable.
 std::string date=file("live_alert_date.txt");if(date.size()>=10){
  time_t actual=localStamp((date.substr(0,10)+"T12:00:00").c_str()); // compare civil date with real time for validity
  actual=time(nullptr);AlertStore live{};
  for(const char* source:{"cor","inmet","light","air","water_t","water_v"}){
   std::string key=source;bool rss=key.find("water")==0;std::string data=file(("live_alert_"+key+(rss?".xml":".json")).c_str());if(data.empty()){std::cout<<"LIVE "<<key<<" unavailable\n";continue;}
   AlertStore fresh{};bool ok=false;
   if(rss)ok=parseWaterFeed(data.data(),data.size(),key=="water_t"?"Tijuca":"Vila Isabel",fresh,actual,key=="water_t"?SRC_WATER_T:SRC_WATER_V);
   else{JsonDocument doc;if(key=="inmet"){JsonDocument filter;inmetAlertFilter(filter);assert(!deserializeJson(doc,data,DeserializationOption::Filter(filter)));}else assert(!deserializeJson(doc,data));
    if(key=="cor")ok=parseCorAlerts(doc,fresh,actual);else if(key=="inmet")ok=parseInmetAlerts(doc,fresh,actual);else if(key=="light")ok=parseLightAlerts(doc,fresh,actual);else if(key=="air")ok=parseAirAlerts(doc,fresh,actual);}
   assert(ok);std::cout<<"LIVE "<<key<<" parsed OK";for(const auto& a:fresh.entries)if(alertValid(a))std::cout<<" | "<<a.text;std::cout<<"\n";
  }
 }
 std::cout<<"Alert parser, priority, expiration, masks, pixel isolation OK\n";
}
