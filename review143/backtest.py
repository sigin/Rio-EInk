"""Compare archived fixed-lead forecasts with observed UTC-day rainfall.
No training on the holdout; report per-season and per-station results.
CEMADEN daily series republished by Pimentel-Andre; excludes flagged sensors
and days without readings. Presence does not prove complete 24h coverage.
"""
import datetime as dt
import json, math, statistics as st, urllib.request, urllib.parse, csv, pathlib, time
from concurrent.futures import ThreadPoolExecutor
OUT=pathlib.Path("review-output");OUT.mkdir(exist_ok=True)
START=dt.date(2026,1,1); END=dt.date(2026,8,31)
MODELS=["ecmwf_ifs","gfs_seamless","icon_seamless","gem_seamless"]
TARGETS=[("Tijuca/Muda",-22.93278,-43.24333),("Vila Isabel",-22.91609,-43.25083)]
SOURCE="https://raw.githubusercontent.com/Pimentel-Andre/monitor-chuva-rj/main/web/public/data/serie.json"
def get(url,tries=2):
 for i in range(tries):
  try:
   req=urllib.request.Request(url,headers={"User-Agent":"RioEInk/1.4.2 (personal forecast verification)","Accept":"application/json"})
   with urllib.request.urlopen(req,timeout=45) as r: return json.load(r)
  except Exception as e:
   if i==tries-1: raise
   time.sleep(2)
def distance(lat,lon,s):
 return 111*math.hypot(lat-s["lat"],math.cos(math.radians(lat))*(lon-s["lon"]))
raw=get(SOURCE)
dates=raw["datas"]
stations=raw["estacoes"]
print("DATA SOURCE",SOURCE,"days",dates[0],dates[-1],"stations",len(stations),flush=True)
selected=[]
for target,lat,lon in TARGETS:
 candidates=sorted([(distance(lat,lon,s),s["codestacao"],s) for s in stations if not s.get("suspeita") and s["presenca"].count("1")>=200],key=lambda x:x[0])
 print("Nearest to",target,[(round(d,2),s["nome"],s["codestacao"],s["presenca"].count("1")) for d,_,s in candidates[:6]],flush=True)
 for d,_,s in candidates:
  if d<=7 and not any(q[2]["codestacao"]==s["codestacao"] for q in selected):
   selected.append((target,d,s));break
if len(selected)<2:raise RuntimeError("Not enough nearby gauges")
# For each gauge use forecasts at the actual station, not a different grid cell.
def fetch_station(item):
 target,dist,s=item
 # query 3 months at once (bounded length) and include the following midnight.
 # Each timestamp represents preceding hour; UTC rainfall amount for a day uses
 # 01:00 to next midnight, not 00:00 to 23:00.
 data={}
 for lo,hi in [(START,dt.date(2026,3,31)),(dt.date(2026,4,1),dt.date(2026,6,30)),(dt.date(2026,7,1),END)]:
  q={"latitude":s["lat"],"longitude":s["lon"],"timezone":"GMT","start_date":lo.isoformat(),"end_date":(hi+dt.timedelta(days=1)).isoformat(),"hourly":"precipitation_previous_day1","models":",".join(MODELS),"cell_selection":"land"}
  url="https://previous-runs-api.open-meteo.com/v1/forecast?"+urllib.parse.urlencode(q)
  j=get(url);h=j["hourly"];print("FORECAST",s["nome"],lo,len(h["time"]),list(h),flush=True)
  for i,t in enumerate(h["time"]):
   d,hour=t.split("T")
   if hour=="00:00": d=(dt.date.fromisoformat(d)-dt.timedelta(days=1)).isoformat()
   if not(lo.isoformat()<=d<=hi.isoformat()):continue
   for m in MODELS:
    key="precipitation_previous_day1_"+m
    if key not in h: raise RuntimeError("Missing "+key)
    v=h[key][i]
    data.setdefault((d,m),[]).append(v)
 # all variables with no missing or duplicate hours
 rows=[]
 for i,d in enumerate(dates):
  if s["presenca"][i]!="1":continue
  if not all(len(data.get((d,m),[]))==24 and all(isinstance(v,(int,float)) and math.isfinite(v) and v>=0 for v in data[(d,m)]) for m in MODELS):continue
  obs=s["acum_24h"][i]
  if not isinstance(obs,(int,float)) or not 0<=obs<1000:continue
  row={"target":target,"station":s["nome"],"station_id":s["codestacao"],"distance_km":round(dist,2),"date":d,"observed":round(obs,2)}
  row.update({m:round(sum(data[(d,m)]),2) for m in MODELS})
  rows.append(row)
 print("COMPLETE",s["nome"],len(rows),"rain total",round(sum(r["observed"] for r in rows),1),flush=True)
 return rows
with ThreadPoolExecutor(max_workers=2) as pool: rows=[r for rr in pool.map(fetch_station,selected) for r in rr]
if len(rows)<300:raise RuntimeError("Insufficient common samples")
def methods(r):
 x=[r[m] for m in MODELS]
 return dict(zip(MODELS,x))|{"median":st.median(x),"mean":st.mean(x),"mean3":st.mean(x[:3]),"max":max(x),"max3":max(x[:3]),"min":min(x)}
def metrics(rows,method):
 if not rows:return {}
 obs=[r["observed"] for r in rows];p=[methods(r)[method] for r in rows]
 out={"n":len(rows),"mae":round(st.mean(abs(a-b) for a,b in zip(obs,p)),3),"bias":round(st.mean(b-a for a,b in zip(obs,p)),3),"rmse":round(math.sqrt(st.mean((a-b)**2 for a,b in zip(obs,p))),3)}
 for cutoff in (.4,1,5,10):
  hits=sum(a>=cutoff and b>=cutoff for a,b in zip(obs,p));miss=sum(a>=cutoff and b<cutoff for a,b in zip(obs,p));fa=sum(a<cutoff and b>=cutoff for a,b in zip(obs,p))
  out[str(cutoff)]={"hits":hits,"miss":miss,"false_alarm":fa,"csi":round(hits/(hits+miss+fa),3) if hits+miss+fa else None}
 return out
# Split by time, holdout not used to derive weights; also report individual stations.
groups={"all":rows,"train_Jan-May":[r for r in rows if r["date"]<"2026-06-01"],"holdout_Jun-Aug":[r for r in rows if r["date"]>="2026-06-01"],"wet_Jan-Apr":[r for r in rows if r["date"]<"2026-05-01"],"dry_May-Aug":[r for r in rows if r["date"]>="2026-05-01"]}
for _,_,s in selected:groups[s["nome"]+" "+s["codestacao"]]=[r for r in rows if r["station_id"]==s["codestacao"]]
report={}
for name,rs in groups.items():
 report[name]={m:metrics(rs,m) for m in [*MODELS,"median","mean","mean3","max","max3","min"]}
 report[name]["range"]={"n":len(rs),"contained4":sum(min(r[m] for m in MODELS)<=r["observed"]<=max(r[m] for m in MODELS) for r in rs),"contained3":sum(min(r[m] for m in MODELS[:3])<=r["observed"]<=max(r[m] for m in MODELS[:3]) for r in rs)}
 print(name,json.dumps(report[name],ensure_ascii=False),flush=True)
with (OUT/"comparacao.csv").open("w") as f:
 w=csv.DictWriter(f,fieldnames=list(rows[0]));w.writeheader();w.writerows(rows)
(OUT/"metricas.json").write_text(json.dumps(report,indent=2,ensure_ascii=False))
(OUT/"metodologia.txt").write_text("Observations: "+SOURCE+"\nModels: Open-Meteo Previous Runs API, precipitation_previous_day1, UTC windows 01:00 through next midnight.\nPresence indicates at least one observation; daily completeness unavailable. Fixed 24h lead, not snapshots at 05h/12h.\nSelected gauges: "+str([(t,round(d,2),s['nome'],s['codestacao'],s['lat'],s['lon']) for t,d,s in selected])+"\n")
