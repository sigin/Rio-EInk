"""Smoke test public endpoints from the build host; never require optional feeds."""
import concurrent.futures, datetime, json, urllib.request, urllib.parse
TZ=datetime.timezone(datetime.timedelta(hours=-3))
today=datetime.datetime.now(TZ).strftime("%Y-%m-%d")
base="https://api.open-meteo.com/v1/forecast?latitude=-22.9068,-22.93278,-22.95583,-22.91609&longitude=-43.1729,-43.24333,-43.16667,-43.25083&timezone=America%2FSao_Paulo&cell_selection=land"
urls={
 "MODELS":base+"&models=ecmwf_ifs,gfs_seamless,icon_seamless&daily=precipitation_sum,weather_code&forecast_days=2",
 "COR":"https://cor.rio/wp-json/wp/v2/posts?search=Alerta%20Rio&per_page=6&_fields=date,title&after="+today+"T00%3A00%3A00",
 "GAUGES":"https://websempre.rio.rj.gov.br/json/chuvas"
}
def check(item):
 name,url=item
 try:
  req=urllib.request.Request(url,headers={"User-Agent":"RioEInk/1.4.1 (personal weather display)","Accept":"application/json","Accept-Encoding":"identity"})
  with urllib.request.urlopen(req,timeout=12) as r:
   data=json.load(r)
  if name=="MODELS":
   print(name, "locations", len(data), "keys", list(data[1]["daily"]), flush=True)
   for i,d in enumerate(data):
    print(name,i,d["daily"],flush=True)
  elif name=="COR":
   print(name,"posts",len(data),[(x.get("date"),x.get("title")) for x in data][:3],flush=True)
  elif name=="GAUGES":
   candidates=[x for x in data["objects"] if x.get("name") in ("Tijuca","Tijuca/Muda","Grajaú","Vila Isabel")]
   print(name,"stations",len(data["objects"]),candidates,flush=True)
 except Exception as e:
  print(name,"unavailable on build host:",str(e),flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=3) as ex:
 list(ex.map(check,urls.items()))
