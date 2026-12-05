"""Check exact public endpoints and save real fixtures for the host parser."""
import concurrent.futures, datetime, json, urllib.request, pathlib
TZ=datetime.timezone(datetime.timedelta(hours=-3))
today=datetime.datetime.now(TZ).date()
base="https://api.open-meteo.com/v1/forecast?latitude=-22.9068,-22.93278,-22.95583,-22.91609&longitude=-43.1729,-43.24333,-43.16667,-43.25083&timezone=America%2FSao_Paulo&temperature_unit=celsius&precipitation_unit=mm&cell_selection=land"
urls={
 "short":base+"&hourly=precipitation_probability,precipitation,weather_code&forecast_days=2",
 "base":base+"&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum&hourly=relative_humidity_2m,precipitation_probability,precipitation,weather_code&forecast_days=7",
 "models":base+"&models=ecmwf_ifs,gfs_seamless,icon_seamless,gem_seamless&daily=precipitation_sum,weather_code&hourly=precipitation,weather_code&forecast_days=7",
 "ensemble":"https://ensemble-api.open-meteo.com/v1/ensemble?latitude=-22.93278&longitude=-43.24333&models=ecmwf_ifs025_ensemble,ncep_gefs025&daily=precipitation_sum&timezone=America%2FSao_Paulo&forecast_days=7",
 "cor":"https://cor.rio/wp-json/wp/v2/posts?search=Alerta%20Rio&per_page=12&_fields=date,title&after="+str(today-datetime.timedelta(days=1))+"T00%3A00%3A00",
 "inmet":"https://apiprevmet3.inmet.gov.br/previsao/3304557",
 "gauges":"https://appcor.cor-rio.work/api/estacoes-chuva/",
 "match":"https://site.api.espn.com/apis/site/v2/sports/soccer/all/teams/819/schedule?season="+str(today.year),
}
def check(item):
 name,url=item
 try:
  req=urllib.request.Request(url,headers={"User-Agent":"RioEink/1.4.4 (personal weather display)","Accept":"application/json","Accept-Encoding":"identity"})
  with urllib.request.urlopen(req,timeout=15) as r: raw=r.read(1048577); status=r.status
  data=json.loads(raw)
  assert len(raw)<=1048576
  if name in ("base","models"): detail=f"locations={len(data)}; daily={len(data[1]['daily']['time'])}; hourly={len(data[1]['hourly']['time'])}"
  elif name=="short": detail=f"locations={len(data)}; hourly={len(data[1]['hourly']['time'])}"; assert len(raw)<=32768
  elif name=="ensemble": detail=f"daily keys={len(data['daily'])}"
  elif name=="cor": detail=f"posts={len(data)}"
  elif name=="gauges": detail=f"stations={len(data)}; "+str([(x["nome"],x["data"],x["chuva_1"],x["chuva_4"]) for x in data if x["nome"] in ("Tijuca/Muda","Tijuca","Grajaú","Urca")])
  elif name=="match": detail=f"events={len(data['events'])}; year={data.get('season',{}).get('year')}"
  else: detail=f"days={len(data['3304557'])}"
  pathlib.Path(__file__).with_name("live_"+name+".json").write_bytes(raw)
  print(name,status,len(raw),"bytes;",detail,flush=True)
 except Exception as e: print(name,"unavailable:",str(e),flush=True)
print("BRT date:",today,flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=5) as ex: list(ex.map(check,urls.items()))

