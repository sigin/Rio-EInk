import json,urllib.request,urllib.parse,concurrent.futures
base="https://ensemble-api.open-meteo.com/v1/ensemble?latitude=-22.93278&longitude=-43.24333&models=ecmwf_ifs025_ensemble,ncep_gefs025&daily=precipitation_sum&timezone=America%2FSao_Paulo&forecast_days=7"
urls={"ENSEMBLE":base,"INMET":"https://apiprevmet3.inmet.gov.br/previsao/3304557","DATARIO_DOC":"https://gw.dados.rio/openapi.json","ALERTA_HIST":"https://www.sistema-alerta-rio.com.br/dados-meteorologicos/download/dados-pluviometricos/"}
def check(kv):
 k,u=kv
 try:
  req=urllib.request.Request(u,headers={"User-Agent":"RioEink/1.4.2 (personal forecast review)"})
  with urllib.request.urlopen(req,timeout=12) as f:
   b=f.read(1500000);print(k,f.status,f.headers.get("Content-Type"),len(b),flush=True)
  if k=="ENSEMBLE":
   d=json.loads(b)["daily"];print(k,"keys",len(d),list(d)[:5],list(d)[-5:],"example",{n:d[n] for n in list(d)[:4]},flush=True)
  elif k=="DATARIO_DOC":
   d=json.loads(b);print(k,"paths",list(d.get("paths",{})),flush=True)
  elif k=="INMET":
   d=json.loads(b);print(k,str(d)[:6000],flush=True)
  elif k=="ALERTA_HIST":
   import re
   print(k,[x for x in re.findall(r'href=["\']([^"\']+)["\']',b.decode(errors="ignore")) if any(y in x.lower() for y in ["zip","txt","download","2025","2026"])][:50],flush=True)
 except Exception as e:print(k,"failed",str(e),flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:list(ex.map(check,urls.items()))
