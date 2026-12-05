import concurrent.futures,datetime,json,urllib.request,urllib.error,re,pathlib
from html.parser import HTMLParser
today=datetime.datetime.now(datetime.timezone(datetime.timedelta(hours=-3))).date()
d=today.strftime('%Y%m%d'); yesterday=(today-datetime.timedelta(days=1)).strftime('%Y%m%d')
root="https://site.api.espn.com/apis/site/v2/sports/soccer/"
urls={
"climatempo":"https://www.climatempo.com.br/previsao-do-tempo/cidade/321/rio-de-janeiro",
"climatempo15":"https://www.climatempo.com.br/previsao-do-tempo/15-dias/cidade/321/rio-de-janeiro",
"climatempo_robots":"https://www.climatempo.com.br/robots.txt",
"previsaoia":"https://previsaoia.com.br/api/forecast?lat=-22.93278&lon=-43.24333&municipio=Rio%20de%20Janeiro&uf=RJ",
"nowcast":"https://previsaoia.com.br/api/nowcast?lat=-22.93278&lon=-43.24333",
"climabr":"https://climabr.app/api/rj/rio-de-janeiro.json",
"cptec":"https://brasilapi.com.br/api/cptec/v1/clima/previsao/semana/-22.93278/-43.24333",
"inmet":"https://apiprevmet3.inmet.gov.br/previsao/3304557",
"schedule":root+"all/teams/819/schedule?season="+str(today.year),
"scoreboard":root+"all/scoreboard?dates="+d,
"scoreboard_bra":root+"bra.1/scoreboard?dates="+d,
"scoreboard_history":root+"all/scoreboard?dates=20261118",
"scoreboard_history_bra":root+"bra.1/scoreboard?dates=20261118",
"cor":"https://cor.rio/wp-json/wp/v2/posts?search=Alerta%20Rio&per_page=12&_fields=date,title,excerpt,content",
"cor_rain":"https://appcor.cor-rio.work/map/radar/",
"impa":"https://chuvas.impa.br/",
"rnc":"https://rnc.dados.rio/",
}
P=pathlib.Path('probe'); P.mkdir(exist_ok=True)
def summarize(name,x):
 if isinstance(x,list):return str(x[:1])[:500]
 if not isinstance(x,dict):return str(x)[:500]
 if name.startswith('scoreboard') or name=='schedule':
  events=x.get('events',[]); relevant=[]
  for e in events:
   for c in e.get('competitions',[]):
    if any(str(t.get('team',{}).get('id'))=='819' for t in c.get('competitors',[])):
     relevant.append((e.get('date'),e.get('name'),c.get('venue'),c.get('status'),c.get('competitors',[{}])[0].get('team',{}).get('id')))
  return 'keys='+str(list(x))+' events='+str(len(events))+' Flamengo='+str(relevant)[:2400]
 if name=='previsaoia':return 'keys='+str(list(x))+' daily='+str(x.get('diaria',[])[:1])[:3000]+' fontes='+str(x.get('fontesOk'))[:1500]+' fail='+str(x.get('fontesFalha'))[:1000]
 return str(x)[:1500]
def go(i):
 k,u=i
 try:
  req=urllib.request.Request(u,headers={'User-Agent':'RioEink/1.4.3 (personal weather display)','Accept':'application/json,text/html;q=0.9,*/*;q=0.8','Accept-Encoding':'identity'})
  with urllib.request.urlopen(req,timeout=22) as r:
   data=r.read(3*1024*1024+1); ct=r.headers.get('Content-Type',''); code=r.status; final=r.url
  (P/(k+'.raw')).write_bytes(data)
  if 'json' in ct or data[:1] in (b'{',b'['):
   x=json.loads(data); summary=summarize(k,x)
  else:
   s=data.decode('utf-8','replace')
   summary='scripts='+str(re.findall(r'<script[^>]+src=["\']([^"\']+)',s,re.I)[:16])+' rain='+str([s[max(0,m.start()-80):m.end()+90] for m in list(re.finditer(r'precipitation|precipitacao|25\.0mm|chance de chuva|precipitação|chuva_estacoes',s,re.I))[:15]])[:1500]
  print(k,code,len(data),ct,final,summary,flush=True)
 except Exception as e:print(k,'ERROR',str(e),flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=6) as ex:list(ex.map(go,urls.items()))
