import json,datetime,urllib.request,concurrent.futures,pathlib,ssl
p=pathlib.Path('probe2');p.mkdir(exist_ok=True)
today=datetime.datetime.now(datetime.timezone(datetime.timedelta(hours=-3))).date()
base='https://api.open-meteo.com/v1/forecast?latitude=-22.9068,-22.93278,-22.95583,-22.91609&longitude=-43.1729,-43.24333,-43.16667,-43.25083&timezone=America%2FSao_Paulo&temperature_unit=celsius&precipitation_unit=mm&cell_selection=land'
urls={'gauges':'https://appcor.cor-rio.work/api/estacoes-chuva/','expanded':base+'&models=ecmwf_ifs,gfs_seamless,icon_seamless,gem_seamless&daily=precipitation_sum,weather_code&hourly=precipitation,weather_code&forecast_days=7',
'gem_aifs':base+'&models=gem_seamless,ecmwf_aifs025&daily=precipitation_sum,weather_code&hourly=precipitation,weather_code&forecast_days=7',
'schedule_dates':'https://site.api.espn.com/apis/site/v2/sports/soccer/all/teams/819/schedule?season=2026&dates='+today.strftime('%Y%m%d')+'-'+(today+datetime.timedelta(days=1)).strftime('%Y%m%d'),
}
def get(item):
 name,url=item
 try:
  req=urllib.request.Request(url,headers={'User-Agent':'RioEink/1.4.3 (personal weather display)','Accept':'application/json','Accept-Encoding':'identity'})
  with urllib.request.urlopen(req,timeout=18) as r: data=r.read(2*1024*1024);print(name,r.status,len(data),r.headers.get('Content-Type'),flush=True)
  x=json.loads(data);(p/(name+'.json')).write_bytes(data)
  if name=='gauges': print(name,type(x).__name__,str(x)[:1400],flush=True)
  elif name=='schedule_dates':print(name,len(x.get('events',[])),x.get('season'),flush=True)
  else:
   for site in x:print(name,site.get('location_id'),{k:v[:2] for k,v in site['daily'].items()},flush=True)
 except Exception as e: print(name,'ERROR',str(e),flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool: list(pool.map(get,urls.items()))
