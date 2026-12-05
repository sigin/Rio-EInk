#pragma once
#include "Panel.h"
namespace rio {
enum class Issue : uint8_t { None, WiFi, DHCP, Clock, DNS, Transport, HTTP, JSON, Data, Battery };
struct Diagnostic { Issue issue=Issue::None; int detail=0; };
inline const char* issueName(Issue i){
 switch(i){
  case Issue::WiFi: return "Wi-Fi indisponível";
  case Issue::DHCP: return "Wi-Fi sem endereço IP";
  case Issue::Clock: return "Relógio não sincronizado";
  case Issue::DNS: return "Falha de DNS";
  case Issue::Transport: return "Falha na conexão HTTPS";
  case Issue::HTTP: return "Serviço de previsão indisponível";
  case Issue::JSON: return "Resposta da previsão inválida";
  case Issue::Data: return "Dados de previsão incompletos";
  case Issue::Battery: return "Bateria crítica";
  default: return "Previsão indisponível";
 }
}
inline const char* issueHint(Issue i){
 switch(i){
  case Issue::WiFi: return "Confira a rede de 2,4 GHz, a senha e o sinal.";
  case Issue::DHCP: return "Confira o DHCP do roteador.";
  case Issue::Clock: return "Confira a internet e o acesso ao NTP.";
  case Issue::DNS: return "Confira o acesso à internet e o DNS.";
  case Issue::Transport: return "Confira internet, horário e certificados.";
  case Issue::HTTP: return "A consulta ao serviço não foi concluída.";
  case Issue::JSON: case Issue::Data: return "Não foi possível validar a previsão recebida.";
  case Issue::Battery: return "Carregue a bateria antes da próxima consulta.";
  default: return "Aguardando uma previsão válida.";
 }
}
// Count only failures without any usable forecast. First 5 min, then 15,
// 30 and at most 60 min. Never delay a regular scheduled update.
inline uint32_t retryDelay(uint8_t failures){
 return failures<=1?300u:failures==2?900u:failures==3?1800u:3600u;
}
inline uint64_t cappedRetry(uint64_t regular,uint8_t failures,bool hasForecast,bool critical){
 if(hasForecast||critical||!failures)return regular;
 const uint64_t delay=retryDelay(failures);
 return regular<delay?regular:delay;
}
inline void renderDiagnostic(Canvas& c,const State& s,const Diagnostic& d){
 render(c,s);
 if(s.count)return; // Preserve the approved weather layout and the cached display.
 c.rect(0,85,W,H-85,false);
 c.text(28,126,issueName(d.issue),tomorrowFont);
 c.text(28,190,issueHint(d.issue),bodyFont);
 if(d.issue==Issue::WiFi||d.issue==Issue::DHCP)
  c.text(28,232,"Para trocar a rede: D1 + RESET.",bodyFont);
 else if(d.issue==Issue::HTTP||d.issue==Issue::Transport){
  char code[48];snprintf(code,sizeof(code),"Código de diagnóstico: %d",d.detail);
  c.text(28,232,code,captionFont);
 }
 if(d.issue!=Issue::Battery)
  c.text(28,304,"Nova tentativa automática. RESET tenta agora.",bodyFont);
 c.text(28,438,"Rio E-Ink 1.5.2 4G",captionFont);
}
}
