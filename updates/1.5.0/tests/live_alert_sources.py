"""Exact alert endpoints, real JSON/XML fixtures and firmware CA validation.
Failures are logged rather than breaking the weather-only build."""
import datetime as dt, json, ssl, pathlib, re, urllib.request, concurrent.futures
here=pathlib.Path(__file__).resolve().parent
today=dt.datetime.now(dt.timezone(dt.timedelta(hours=-3))).date()
tomorrow=today+dt.timedelta(days=1)
after=today-dt.timedelta(days=8)
root=(here.parent/"RioEink/Trust.h").read_text()
pem="\n".join(re.findall(r"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----",root,re.S))+"\n"
ctx=ssl.create_default_context(cadata=pem)
light="https://light.com.br/_api/Web/Lists/GetByTitle('Localizacoes')/Items?%24select=cityslug,surbubslug,data,timerange&%24top=100&%24filter=data%20ge%20datetime%27"
light+=str(today)+"T00%3A00%3A00%27%20and%20data%20lt%20datetime%27"+str(today+dt.timedelta(days=2))+"T00%3A00%3A00%27%20and%20cityslug%20eq%20%27rio-de-janeiro%27%20and%20(surbubslug%20eq%20%27tijuca%27%20or%20surbubslug%20eq%20%27vila-isabel%27%20or%20surbubslug%20eq%20%27centro%27%20or%20surbubslug%20eq%20%27urca%27%20or%20surbubslug%20eq%20%27maracana%27%20or%20surbubslug%20eq%20%27praca-da-bandeira%27)"
air="https://pgeo3.rio.rj.gov.br/arcgis/rest/services/Meio_Ambiente/Dados_di%C3%A1rios_do_%C3%8Dndice_de_Qualidade_do_ar_IQAR/MapServer/1/query?where=codnum%20IN%20(8,3)%20AND%20data%20IS%20NOT%20NULL%20AND%20iqar%20IS%20NOT%20NULL%20AND%20data%20%3E%3D%20date%20%27"+str(today)+"%27&outFields=data,codnum,iqar,poluente&returnGeometry=false&orderByFields=data%20DESC&resultRecordCount=40&f=json"
urls={
 "cor":("https://cor.rio/wp-json/wp/v2/posts?per_page=40&_fields=date,title,excerpt,categories&after="+str(after)+"T00%3A00%3A00",65536),
 "inmet":("https://apiprevmet3.inmet.gov.br/avisos/ativos",1536*1024),
 "water_t":("https://www.aguasdorio.com.br/?s=Tijuca&feed=rss2",160*1024),
 "water_v":("https://www.aguasdorio.com.br/?s=Vila+Isabel&feed=rss2",160*1024),
 "light":(light,65536),"air":(air,32768)
}
def check(item):
 name,(url,limit)=item
 try:
  accept="application/json; odata=verbose" if name=="light" else "application/rss+xml, application/xml" if name.startswith("water") else "application/json"
  req=urllib.request.Request(url,headers={"User-Agent":"RioEink/1.5.0 (personal display)","Accept":accept,"Accept-Encoding":"identity"})
  with urllib.request.urlopen(req,timeout=14,context=ctx) as r:
   raw=r.read(limit+1); assert r.status==200 and len(raw)<=limit
  if name.startswith("water"):
   import xml.etree.ElementTree as ET
   root=ET.fromstring(raw);assert root.tag=="rss"
   detail=f"items={len(root.findall('./channel/item'))}"
  else:
   data=json.loads(raw)
   if name=="cor":assert isinstance(data,list);detail=f"posts={len(data)}"
   elif name=="inmet":assert isinstance(data["hoje"],list) and isinstance(data["futuro"],list);detail=f"today={len(data['hoje'])} future={len(data['futuro'])}"
   elif name=="light":assert isinstance(data["d"]["results"],list) and not data["d"].get("__next");detail=f"scheduled={len(data['d']['results'])}"
   elif name=="air":assert isinstance(data["features"],list) and not data.get("error");detail=f"records_today={len(data['features'])}"
  (here/("live_alert_"+name+(".xml" if name.startswith("water") else ".json"))).write_bytes(raw)
  print(name,"HTTPS/firmware CA OK",len(raw),"bytes;",detail,flush=True)
 except Exception as e: print(name,"UNAVAILABLE",str(e),flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:list(pool.map(check,urls.items()))
(here/"live_alert_date.txt").write_text(str(today))
