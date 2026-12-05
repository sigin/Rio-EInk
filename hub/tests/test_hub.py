import hashlib
import hmac
import json
import os
import secrets
import tempfile
import unittest
from pathlib import Path
from fastapi.testclient import TestClient
import app


class HubTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        app.DATA = Path(self.tmp.name)
        os.environ["RIO_ADMIN_PASSWORD"] = "test-local-password-123"
        self.client_ctx = TestClient(app.app)
        self.client = self.client_ctx.__enter__()
        self.auth = ("admin", "test-local-password-123")
        self.headers = {"X-Rio-Admin": "1"}
        self.pair = self.admin_post("/api/devices", {"name":"Tijuca"}).json()
        self.dev = self.pair["id"]
        self.url = "/api/devices/" + self.dev
        self.payload = {"phase":"check","firmware":"1.6.0","revision":0,"alert_mask":2047,"adaptive":True,"command_ack":0,"battery_pct":71,"battery_mv":3978,"rssi":-48,"heap":240000,"psram":8000000}

    def tearDown(self):
        self.client_ctx.__exit__(None,None,None)
        self.tmp.cleanup()

    def admin_post(self,path,body):
        return self.client.post(path,json=body,auth=self.auth,headers=self.headers)

    def report(self, **kwargs):
        result = dict(self.payload)
        result.update(kwargs)
        return result

    def send(self,obj,nonce=None,key=None):
        nonce=nonce or secrets.token_hex(16)
        body=json.dumps(obj,separators=(",",":")).encode()
        sig=hmac.new((key or self.pair["key"]).encode(),nonce.encode()+b"\n"+body,hashlib.sha256).hexdigest()
        response=self.client.post("/api/device/sync",content=body,headers={"X-Rio-ID":self.dev,"X-Rio-Nonce":nonce,"X-Rio-Signature":sig,"Content-Type":"application/json"})
        if response.status_code==200:
            self.assertEqual(response.headers["x-rio-signature"],hmac.new(self.pair["key"].encode(),nonce.encode()+b"\n"+response.content,hashlib.sha256).hexdigest())
        return response

    def detail(self):
        r=self.client.get(self.url,auth=self.auth)
        self.assertEqual(r.status_code,200)
        self.assertNotIn("secret",r.json()["device"])
        return r.json()

    def test_auth_and_first_sync(self):
        self.assertEqual(self.client.get("/").status_code,401)
        self.assertEqual(self.client.get("/api/devices",auth=self.auth).status_code,200)
        self.assertEqual(self.client.get("/",auth=self.auth).status_code,200)
        self.assertEqual(self.client.post("/api/devices",json={"name":"x"},auth=self.auth).status_code,403)
        self.assertEqual(self.send(self.payload,key="e"*64).status_code,401)
        nonce=secrets.token_hex(16)
        a=self.send(self.payload,nonce)
        self.assertEqual(a.status_code,200)
        self.assertEqual(a.json()["revision"],1)
        self.assertEqual(a.json()["alert_mask"],2047)
        self.assertEqual(self.send(self.payload,nonce).status_code,409)
        self.assertEqual(self.detail()["device"]["applied_rev"],0)

    def test_config_and_command(self):
        self.assertEqual(self.send(self.payload).status_code,200)
        self.assertEqual(self.admin_post(self.url+"/config",{"alert_mask":7,"adaptive":False,"expected_revision":1}).json()["revision"],2)
        self.assertEqual(self.admin_post(self.url+"/config",{"alert_mask":7,"adaptive":False,"expected_revision":1}).status_code,409)
        self.assertEqual(self.admin_post(self.url+"/config",{"alert_mask":4096,"adaptive":True,"expected_revision":2}).status_code,400)
        self.assertEqual(self.admin_post(self.url+"/command",{"kind":"ota"}).status_code,400)
        cid=self.admin_post(self.url+"/command",{"kind":"full"}).json()["id"]
        self.assertEqual(self.admin_post(self.url+"/command",{"kind":"redraw"}).status_code,409)
        a=self.send(self.payload).json()
        self.assertEqual((a["revision"],a["alert_mask"],a["adaptive"],a["command_id"]),(2,7,False,cid))
        self.assertEqual(self.detail()["commands"][0]["state"],"delivered")
        self.assertEqual(self.admin_post(self.url+"/cancel",{"id":cid}).status_code,409)
        p=self.report(phase="report",revision=2,alert_mask=7,adaptive=False,command_ack=cid,report={"weather_ok":True,"next_epoch":1900000000,"command_id":cid,"command_result":"ok","services":[],"days":[],"alerts":[]})
        self.assertEqual(self.send(p).status_code,200)
        d=self.detail()
        self.assertEqual(d["commands"][0]["state"],"done")
        self.assertEqual(d["device"]["applied_rev"],2)
        self.assertEqual(d["reports"][0]["battery_pct"],71)
        self.assertEqual(d["reports"][0]["next_epoch"],1900000000)
        self.assertEqual(self.send(self.report(revision=2,alert_mask=7,adaptive=False,command_ack=cid)).json()["command_id"],0)

    def test_cancel_revoke_and_ack_recovery(self):
        self.send(self.payload)
        cid=self.admin_post(self.url+"/command",{"kind":"redraw"}).json()["id"]
        self.assertEqual(self.admin_post(self.url+"/cancel",{"id":cid}).status_code,200)
        self.assertEqual(self.send(self.payload).json()["command_id"],0)
        cid=self.admin_post(self.url+"/command",{"kind":"diagnostic"}).json()["id"]
        self.assertEqual(self.send(self.payload).json()["command_id"],cid)
        self.assertEqual(self.send(self.report(command_ack=cid)).json()["command_id"],0)
        self.assertEqual(self.detail()["commands"][0]["state"],"acknowledged")
        self.assertEqual(self.admin_post(self.url+"/revoke",{}).status_code,200)
        self.assertEqual(self.send(self.payload).status_code,401)

    def test_no_sensitive_arbitrary_report(self):
        self.send(self.payload)
        self.assertEqual(self.send(self.report(phase="report",report={"password":"oops"})).status_code,400)
        self.assertEqual(self.send(self.report(phase="report",report={"days":[{}]*8})).status_code,400)
        self.assertEqual(self.send(self.report(phase="report",report={"days":[]},rssi=9999)).status_code,400)
        self.assertEqual(len(self.detail()["reports"]),0)


if __name__=="__main__":
    unittest.main()
