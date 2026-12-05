"""Independent retrospective measurement timing audit, not a forecast backtest.
Rio municipal gauges (2020–22), publicly archived by etrotta.
Only aggregate statistics are emitted; no source data redistribution.
"""
import collections, csv, datetime as dt, hashlib, json, math, pathlib, sys, urllib.request
URL = "https://huggingface.co/datasets/etrotta/weather-alertario/resolve/main/datario_alertario_weather_2020_to_2022.csv"
PATH = pathlib.Path("gauge.csv")
if not PATH.exists():
    with urllib.request.urlopen(URL, timeout=90) as r, PATH.open("wb") as w:
        while block := r.read(1024 * 1024):
            w.write(block)
print("SOURCE", URL, "bytes", PATH.stat().st_size, flush=True)
print("SHA256", hashlib.sha256(PATH.read_bytes()).hexdigest(), flush=True)
STATIONS = {33:"Tijuca/Muda", 4:"Tijuca/Sumaré", 7:"Grajaú", 15:"Saúde/Centro", 2:"Urca"}
rows = collections.defaultdict(dict)
duplicates = collections.Counter()
bad = collections.Counter()
with PATH.open(encoding="utf-8-sig", newline="") as f:
    reader = csv.DictReader(f)
    print("COLUMNS", reader.fieldnames, flush=True)
    for row in reader:
        try: st = int(row["id_estacao"])
        except (ValueError, TypeError): continue
        if st not in STATIONS: continue
        try:
            date = dt.date.fromisoformat(row["data_particao"][:10])
            time = dt.time.fromisoformat(row["horario"].split(" ")[-1])
            if time.minute % 15 or time.second: raise ValueError("off-quarter")
            mm = float(row["acumulado_chuva_15_min"])
            if not math.isfinite(mm) or not 0 <= mm <= 150: raise ValueError("invalid rain")
            # Right-hand timestamp refers to the preceding 15 min; midnight
            # belongs to previous day, as in the 1997–2016 Alerta Rio study.
            q = time.hour * 60 + time.minute
            if not q: date -= dt.timedelta(days=1); q = 1440
            if not dt.date(2020,1,1)<=date<=dt.date(2022,12,31): continue
        except (ValueError,TypeError,KeyError):
            bad[st]+=1; continue
        d=rows[st,date]
        if q in d:
            duplicates[st]+=1
            if d[q]!=mm:d[q]=None
        else: d[q]=mm
OLD = [300,720,960,1740]; NEW = [300,720,930,1110,1230,1740]
def delay(q, schedule): return next(x-q for x in schedule if x>=q)
def calc(st, rainy):
    n=wetdays=0
    totals=[0.0]*4; wet=[0]*4; heavy=[0]*4; lateDays=0
    oldwait=newwait=0; rainq=0; oldlong=newlong=0
    hours=[0]*24
    for (station, date), d in rows.items():
        if station!=st or (date.month>=10 or date.month<=4)!=rainy: continue
        # Require full 96-point civil day; missing is not zero.
        if len(d)!=96 or any(v is None for v in d.values()): continue
        n+=1
        if sum(d.values())>=1:wetdays+=1
        if sum(v for q,v in d.items() if q>960)>=1:lateDays+=1
        for q, mm in d.items():
            i=min((q-1)//360,3);h=(q-1)//60
            totals[i]+=mm
            if mm>=0.4:
                wet[i]+=1;hours[h]+=1;rainq+=1
                o=delay(q,OLD);new=delay(q,NEW)
                oldwait+=o;newwait+=new
                oldlong+=o>180;newlong+=new>180
            if mm>=5:heavy[i]+=1
    return {"days":n,"wet_days":wetdays,"wet_quarters":rainq,"volume_6h_pct":[round(100*x/sum(totals),1) for x in totals] if sum(totals) else [],
        "wet_6h_pct":[round(100*x/rainq,1) for x in wet] if rainq else [],"heavy_quarters_6h":heavy,
        "days_with_at_least_1mm_after_16":lateDays,
        "observed_rain_delay_minutes_old3_vs_new5_all_slots":[round(oldwait/rainq,1),round(newwait/rainq,1)] if rainq else [],
        "rain_intervals_delay_over_3h_old_vs_new_pct":[round(oldlong/rainq*100,1),round(newlong/rainq*100,1)] if rainq else [],
        "top_wet_hours":[h for h in sorted(range(24),key=lambda h:hours[h],reverse=True)[:5]]}
report={}
for st,name in STATIONS.items():
    report[name]={"wet_season_oct_apr":calc(st,True),"dry_season_may_sep":calc(st,False),"duplicate_rows":duplicates[st],"bad_rows":bad[st]}
print("RESULT",json.dumps(report,ensure_ascii=False),flush=True)
assert report["Tijuca/Muda"]["wet_season_oct_apr"]["days"]>100, "insufficient coverage"
pathlib.Path("hourly_audit.json").write_text(json.dumps(report,ensure_ascii=False,indent=2))
