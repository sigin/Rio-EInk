"""Check a running container over real HTTP (no physical ESP32)."""
import os, sys, urllib.request, urllib.error, json, base64, hmac, hashlib, secrets
url=sys.argv[1] if len(sys.argv)>1 else "http://127.0.0.1:8787"
password=os.environ["RIO_SMOKE_PASSWORD"]
admin="Basic "+base64.b64encode(("admin:"+password).encode()).decode()
def request(path, obj=None, headers=None):
    data=json.dumps(obj,separators=(",",":")).encode() if obj is not None else None
    req=urllib.request.Request(url+path,data=data,headers=headers or {})
    with urllib.request.urlopen(req,timeout=5) as r:
        return r.read(),r.headers
body,_=request("/health")
assert json.loads(body)["ok"]
try:
    request("/")
    raise AssertionError("Admin missing auth")
except urllib.error.HTTPError as e:
    assert e.code==401
body,_=request("/",headers={"Authorization":admin})
assert b"Rio E-Ink Hub" in body
h={"Authorization":admin,"X-Rio-Admin":"1","Content-Type":"application/json"}
pair=json.loads(request("/api/devices",{"name":"CI ESP32 simulator"},h)[0])
payload={"phase":"check","firmware":"1.6.0","revision":0,"alert_mask":4095,"adaptive":True,"command_ack":0,"battery_pct":70,"battery_mv":3970,"rssi":-45,"heap":250000,"psram":8000000}
nonce=secrets.token_hex(16)
body=json.dumps(payload,separators=(",",":")).encode()
def sign(data):return hmac.new(pair["key"].encode(),nonce.encode()+b"\n"+data,hashlib.sha256).hexdigest()
headers={"Content-Type":"application/json","X-Rio-ID":pair["id"],"X-Rio-Nonce":nonce,"X-Rio-Signature":sign(body)}
answer,resp=request("/api/device/sync",payload,headers)
assert resp["Content-Length"]==str(len(answer))
assert resp["X-Rio-Signature"]==sign(answer)
assert json.loads(answer)["revision"]==1
try:
    request("/api/device/sync",payload,headers)
    raise AssertionError("replay accepted")
except urllib.error.HTTPError as e:
    assert e.code==409
print("HTTP real: admin authenticated, pairing, signed Content-Length and replay denial OK")
