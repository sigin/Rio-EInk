#include "../RioEink/Forecast.h"
#include <fstream>
#include <iostream>
#include <cassert>
using namespace rio;
int main(int argc,char** argv){
 char d[11],h[6];assert(localGameDate("2026-12-03T00:30Z",d,h));assert(strcmp(d,"2026-12-02")==0&&strcmp(h,"21:30")==0);
 assert(localGameDate("2028-03-01T02:30Z",d,h));assert(strcmp(d,"2028-02-29")==0);
 assert(localGameDate("2027-01-01T00:00Z",d,h));assert(strcmp(d,"2026-12-31")==0);
 JsonDocument j;
 assert(!deserializeJson(j,R"({"status":"success","team":{"id":"819"},"events":[{"date":"2026-12-03T00:30Z","timeValid":true,"competitions":[{"date":"2026-12-03T00:30Z","venue":{"fullName":"Estádio do Maracanã"},"competitors":[{"team":{"id":"819"}},{"team":{"id":"123"}}],"status":{"type":{"name":"STATUS_SCHEDULED"}}}]}]})"));
 Match m;char hm[6];
 assert(parseMatch(j,"2026-12-02",m,hm)&&m==MARACANA&&strcmp(hm,"21:30")==0);
 assert(parseMatch(j,"2026-12-03",m,hm)&&m==NONE);
 j["events"][0]["competitions"][0]["status"]["type"]["name"]="STATUS_POSTPONED";
 assert(parseMatch(j,"2026-12-02",m,hm)&&m==NONE);
 j["events"][0]["competitions"][0]["status"]["type"]["name"]="STATUS_SCHEDULED";
 j["events"][0]["competitions"][0]["venue"]["fullName"]="Maracanazinho";
 assert(parseMatch(j,"2026-12-02",m,hm)&&m==NONE);
 j["events"][0]["competitions"][0]["venue"]["fullName"]="";
 assert(parseMatch(j,"2026-12-02",m,hm)&&m==UNKNOWN);
 j["events"][0]["competitions"][0]["venue"]["fullName"]="Estádio Jornalista Mário Filho";
 assert(parseMatch(j,"2026-12-02",m,hm)&&m==MARACANA);
 j["events"][0]["competitions"][0]["venue"]["address"]["city"]="Sao Paulo";
 assert(parseMatch(j,"2026-12-02",m,hm)&&m==NONE);
 j["events"][0]["competitions"][0]["venue"]["address"]["city"]="Rio de Janeiro";
 j["events"][0]["competitions"][0]["status"]["type"]["name"]="STATUS_CANCELED";
 assert(parseMatch(j,"2026-12-02",m,hm)&&m==NONE);
 j["season"]["year"]=2025;assert(!parseMatch(j,"2026-12-02",m,hm));
 j.remove("season");j["events"].to<JsonArray>();assert(parseMatch(j,"2026-12-02",m,hm)&&m==UNKNOWN);
 assert(!localGameDate("2026-02-30T00:30Z",d,h));
 assert(!localGameDate("2026-12-03T00:30ZjunkZ",d,h));
 j["status"]="error";assert(!parseMatch(j,"2026-12-02",m,hm));
 if(argc>2){
  JsonDocument weather,espn,filter;std::ifstream f(argv[1]),g(argv[2]);
  assert(!deserializeJson(weather,f));espnFilter(filter);assert(!deserializeJson(espn,g,DeserializationOption::Filter(filter),DeserializationOption::NestingLimit(25)));
  State s{};const char* today=weather["daily"]["time"][0];assert(parseWeather(weather,today,s));assert(s.count==7);assert(s.days[0].hi>=s.days[0].lo);assert(s.days[0].humHigh>=s.days[0].humLow);
  std::cout<<"Weather "<<today<<": "<<s.days[0].lo<<"/"<<s.days[0].hi<<" rain "<<s.days[0].rain<<" humidity "<<s.days[0].humLow<<"-"<<s.days[0].humHigh<<"\n";
  assert(parseMatch(espn,today,m,hm));std::cout<<"ESPN "<<today<<": match state "<<int(m)<<" "<<hm<<"\n";
  assert(parseMatch(espn,"2026-11-18",m,hm)&&m==MARACANA&&strcmp(hm,"20:30")==0);
  assert(parseMatch(espn,"2026-11-21",m,hm)&&m==NONE);
  assert(parseMatch(espn,"2026-12-02",m,hm));std::cout<<"ESPN 2026-12-02: "<<int(m)<<" "<<hm<<"\n";
  char next[11];strcpy(next,s.days[1].date);ageForecast(s,next);assert(s.weatherStale&&s.count==6&&strcmp(s.days[0].date,next)==0);
  ageForecast(s,"2090-01-01");assert(s.count==0);
  weather["daily"]["temperature_2m_max"][0]=nullptr;assert(!parseWeather(weather,today,s));
 }
 std::cout<<"Parser and edge cases OK\n";
}
