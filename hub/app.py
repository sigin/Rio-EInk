"""Rio E-Ink Hub: local-only, device-initiated management."""
import contextlib
import hashlib
import hmac
import json
import os
import re
import secrets
import sqlite3
import time
from pathlib import Path

from fastapi import FastAPI, HTTPException, Request, Depends
from fastapi.responses import FileResponse, Response
from fastapi.security import HTTPBasic, HTTPBasicCredentials

DATA = Path(os.environ.get("RIO_DATA", "/data"))
MASK = 4095
MAX_BODY = 8192
DEVICE_ID = re.compile(r"[0-9a-f]{16}")
HEX32 = re.compile(r"[0-9a-f]{32}")
HEX64 = re.compile(r"[0-9a-f]{64}")
COMMANDS = {"full", "redraw", "diagnostic"}
STATIC = Path(__file__).parent / "static"
basic = HTTPBasic()


def now():
    return int(time.time())


def signature(key, nonce, body):
    return hmac.new(key.encode("ascii"), nonce.encode("ascii") + b"\n" + body, hashlib.sha256).hexdigest()


def compact(obj):
    return json.dumps(obj, separators=(",", ":"), ensure_ascii=True, allow_nan=False).encode("ascii")


@contextlib.contextmanager
def db():
    conn = sqlite3.connect(DATA / "hub.sqlite3", timeout=5)
    conn.row_factory = sqlite3.Row
    conn.execute("PRAGMA foreign_keys=ON")
    try:
        yield conn
    finally:
        conn.close()


def startup():
    DATA.mkdir(parents=True, exist_ok=True)
    pwfile = DATA / "admin.secret"
    if not pwfile.exists():
        password = os.environ.get("RIO_ADMIN_PASSWORD") or secrets.token_urlsafe(18)
        if len(password) < 12:
            raise RuntimeError("RIO_ADMIN_PASSWORD deve ter pelo menos 12 caracteres.")
        try:
            fd = os.open(pwfile, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            with os.fdopen(fd, "w") as f:
                f.write(password)
        except FileExistsError:
            pass
    with db() as c:
        c.executescript("""
        PRAGMA journal_mode=WAL;
        CREATE TABLE IF NOT EXISTS devices (
          id TEXT PRIMARY KEY,name TEXT NOT NULL,secret TEXT NOT NULL,
          created INTEGER NOT NULL,last_seen INTEGER,last_check INTEGER,last_report INTEGER,
          revision INTEGER NOT NULL DEFAULT 0,mask INTEGER NOT NULL DEFAULT 4095,
          adaptive INTEGER NOT NULL DEFAULT 1,applied_rev INTEGER NOT NULL DEFAULT 0,
          applied_mask INTEGER,applied_adaptive INTEGER,firmware TEXT,battery INTEGER,
          ack INTEGER NOT NULL DEFAULT 0,revoked INTEGER NOT NULL DEFAULT 0
        );
        CREATE TABLE IF NOT EXISTS nonces (
          device TEXT NOT NULL REFERENCES devices(id),nonce TEXT NOT NULL,
          PRIMARY KEY(device,nonce)
        );
        CREATE TABLE IF NOT EXISTS commands (
          id INTEGER PRIMARY KEY AUTOINCREMENT,device TEXT NOT NULL REFERENCES devices(id),
          kind TEXT NOT NULL,created INTEGER NOT NULL,state TEXT NOT NULL DEFAULT 'pending',
          delivered INTEGER,finished INTEGER,result TEXT
        );
        CREATE TABLE IF NOT EXISTS reports (
          id INTEGER PRIMARY KEY AUTOINCREMENT,device TEXT NOT NULL REFERENCES devices(id),
          ts INTEGER NOT NULL,report TEXT NOT NULL
        );
        CREATE INDEX IF NOT EXISTS reports_device_ts ON reports(device,ts DESC);
        CREATE TABLE IF NOT EXISTS revisions (
          device TEXT NOT NULL REFERENCES devices(id),rev INTEGER NOT NULL,ts INTEGER NOT NULL,
          mask INTEGER NOT NULL,adaptive INTEGER NOT NULL,PRIMARY KEY(device,rev)
        );
        """)
    os.chmod(DATA / "hub.sqlite3", 0o600)
    print("Rio E-Ink Hub inicializado. Senha administrativa em /data/admin.secret.", flush=True)


@contextlib.asynccontextmanager
async def lifespan(app):
    startup()
    yield


app = FastAPI(title="Rio E-Ink Hub", lifespan=lifespan, docs_url=None, redoc_url=None, openapi_url=None)


def admin(credentials: HTTPBasicCredentials = Depends(basic)):
    secret = (DATA / "admin.secret").read_text()
    if not (hmac.compare_digest(credentials.username.encode(), b"admin") and
            hmac.compare_digest(credentials.password.encode(), secret.encode())):
        raise HTTPException(401, "Credenciais inválidas", headers={"WWW-Authenticate": "Basic"})
    return True


def write_admin(request: Request, _: bool = Depends(admin)):
    # A cross-origin page cannot set this header without preflight; CORS is disabled.
    if request.headers.get("x-rio-admin") != "1":
        raise HTTPException(403, "Cabeçalho administrativo ausente")
    if request.headers.get("content-type", "").split(";")[0] != "application/json":
        raise HTTPException(415, "JSON obrigatório")
    return True


@app.middleware("http")
async def security_headers(request, call_next):
    response = await call_next(request)
    response.headers["Cache-Control"] = "no-store"
    response.headers["X-Content-Type-Options"] = "nosniff"
    response.headers["X-Frame-Options"] = "DENY"
    response.headers["Referrer-Policy"] = "no-referrer"
    response.headers["Content-Security-Policy"] = "default-src 'self'; script-src 'self'; style-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'"
    return response


@app.get("/health")
def health():
    return {"ok": True}


@app.get("/")
def index(_: bool = Depends(admin)):
    return FileResponse(STATIC / "index.html")


@app.get("/app.js")
def javascript(_: bool = Depends(admin)):
    return FileResponse(STATIC / "app.js", media_type="application/javascript")


@app.get("/style.css")
def css(_: bool = Depends(admin)):
    return FileResponse(STATIC / "style.css", media_type="text/css")


def public_device(row):
    return {k: row[k] for k in row.keys() if k != "secret"}


def get_device(c, device):
    row = c.execute("SELECT * FROM devices WHERE id=?", (device,)).fetchone()
    if row is None:
        raise HTTPException(404, "Painel não encontrado")
    return row


def int_field(obj, key, lo, hi):
    val = obj.get(key)
    if type(val) is not int or not lo <= val <= hi:
        raise HTTPException(400, "Campo inválido: " + key)
    return val


def bool_field(obj, key):
    value = obj.get(key)
    if type(value) is not bool:
        raise HTTPException(400, "Campo inválido: " + key)
    return value


async def bounded_json(request):
    raw = bytearray()
    async for chunk in request.stream():
        raw.extend(chunk)
        if len(raw) > MAX_BODY:
            raise HTTPException(413, "Mensagem grande demais")
    try:
        value = json.loads(raw, parse_constant=lambda _: (_ for _ in ()).throw(ValueError()))
    except (ValueError, RecursionError, UnicodeDecodeError):
        raise HTTPException(400, "JSON inválido")
    if not isinstance(value, dict):
        raise HTTPException(400, "Objeto JSON obrigatório")
    return bytes(raw), value


@app.get("/api/devices")
def devices(_: bool = Depends(admin)):
    with db() as c:
        return [public_device(r) for r in c.execute("SELECT * FROM devices ORDER BY created DESC")]


@app.post("/api/devices")
async def create_device(request: Request, _: bool = Depends(write_admin)):
    _, body = await bounded_json(request)
    name = body.get("name")
    if not isinstance(name, str) or not 1 <= len(name.strip()) <= 60:
        raise HTTPException(400, "Nome inválido")
    ident, secret = secrets.token_hex(8), secrets.token_hex(32)
    with db() as c, c:
        c.execute("INSERT INTO devices(id,name,secret,created) VALUES (?,?,?,?)",
                  (ident, name.strip(), secret, now()))
    # Pairing credential is shown only once; a newly created device can be revoked.
    return {"id": ident, "key": secret, "name": name.strip()}


@app.get("/api/devices/{device}")
def detail(device: str, _: bool = Depends(admin)):
    with db() as c:
        row = get_device(c, device)
        reports = c.execute("SELECT ts,report FROM reports WHERE device=? ORDER BY id DESC LIMIT 120", (device,)).fetchall()
        cmds = c.execute("SELECT * FROM commands WHERE device=? ORDER BY id DESC LIMIT 30", (device,)).fetchall()
        revisions = c.execute("SELECT rev,ts,mask,adaptive FROM revisions WHERE device=? ORDER BY rev DESC LIMIT 30", (device,)).fetchall()
        return {"device": public_device(row), "reports": [{"ts": r["ts"], **json.loads(r["report"])} for r in reports],
                "commands": [dict(r) for r in cmds], "revisions": [dict(r) for r in revisions]}


@app.post("/api/devices/{device}/config")
async def set_config(device: str, request: Request, _: bool = Depends(write_admin)):
    _, obj = await bounded_json(request)
    mask, adaptive = int_field(obj, "alert_mask", 0, MASK), bool_field(obj, "adaptive")
    expected = int_field(obj, "expected_revision", 0, 2147483646)
    with db() as c, c:
        c.execute("BEGIN IMMEDIATE")
        r = get_device(c, device)
        if r["revoked"] or not r["last_seen"]:
            raise HTTPException(409, "Aguarde o primeiro contato do painel ou verifique o pareamento")
        if r["revision"] != expected:
            raise HTTPException(409, "Configuração já mudou; recarregue a página")
        rev = expected + 1
        c.execute("UPDATE devices SET revision=?,mask=?,adaptive=? WHERE id=?", (rev, mask, adaptive, device))
        c.execute("INSERT INTO revisions VALUES (?,?,?,?,?)", (device, rev, now(), mask, adaptive))
    return {"revision": rev}


@app.post("/api/devices/{device}/command")
async def queue_command(device: str, request: Request, _: bool = Depends(write_admin)):
    _, obj = await bounded_json(request)
    kind = obj.get("kind")
    if not isinstance(kind, str) or kind not in COMMANDS:
        raise HTTPException(400, "Comando não permitido")
    with db() as c, c:
        c.execute("BEGIN IMMEDIATE")
        r = get_device(c, device)
        if r["revoked"] or not r["last_seen"]:
            raise HTTPException(409, "Painel ainda não conectado ou revogado")
        if c.execute("SELECT 1 FROM commands WHERE device=? AND state IN ('pending','delivered')", (device,)).fetchone():
            raise HTTPException(409, "Já existe comando pendente")
        cur = c.execute("INSERT INTO commands(device,kind,created) VALUES (?,?,?)", (device, kind, now()))
    return {"id": cur.lastrowid, "state": "pending"}


@app.post("/api/devices/{device}/cancel")
async def cancel_command(device: str, request: Request, _: bool = Depends(write_admin)):
    _, obj = await bounded_json(request)
    ident = int_field(obj, "id", 1, 2147483647)
    with db() as c, c:
        cur = c.execute("UPDATE commands SET state='cancelled',finished=? WHERE device=? AND id=? AND state='pending'", (now(), device, ident))
        if not cur.rowcount:
            raise HTTPException(409, "Só um comando ainda não entregue pode ser cancelado")
    return {"ok": True}


@app.post("/api/devices/{device}/revoke")
async def revoke(device: str, _: bool = Depends(write_admin)):
    with db() as c, c:
        get_device(c, device)
        c.execute("UPDATE devices SET revoked=1 WHERE id=?", (device,))
        c.execute("UPDATE commands SET state='cancelled',finished=? WHERE device=? AND state IN ('pending','delivered')", (now(), device))
    return {"ok": True}


def valid_report(obj):
    # Store only known fields: no arbitrary logs, credentials or URLs.
    allowed = {"weather_ok", "full", "clock_ok", "display_ok", "refreshed", "match",
               "stale", "cached_days", "base_area", "issue", "detail", "next_epoch",
               "next_slot", "next_full", "awake_ms", "recent10", "observed10",
               "remaining10", "remaining_probability", "services", "days", "alerts",
               "command_result", "command_id", "frame_hash", "forecast_date", "forecast_time"}
    if set(obj) - allowed:
        raise HTTPException(400, "Campo de relatório desconhecido")
    for key in ("services", "days", "alerts"):
        if not isinstance(obj.get(key, []), list):
            raise HTTPException(400, "Lista inválida: " + key)
    if len(obj.get("services", []))>20 or len(obj.get("days", []))>7 or len(obj.get("alerts", []))>24:
        raise HTTPException(400, "Relatório excede limite")
    # Data is untrusted even with device auth; the UI never injects HTML from it.
    return obj


@app.post("/api/device/sync")
async def sync(request: Request):
    ident, nonce, sig = (request.headers.get(f"x-rio-{k}", "") for k in ("id", "nonce", "signature"))
    if not (DEVICE_ID.fullmatch(ident) and HEX32.fullmatch(nonce) and HEX64.fullmatch(sig)):
        raise HTTPException(401, "Autenticação do painel inválida")
    raw, obj = await bounded_json(request)
    phase = obj.get("phase")
    if phase not in ("check", "report"):
        raise HTTPException(400, "Fase inválida")
    revision = int_field(obj, "revision", 0, 2147483647)
    mask = int_field(obj, "alert_mask", 0, MASK)
    adaptive = bool_field(obj, "adaptive")
    ack = int_field(obj, "command_ack", 0, 2147483647)
    battery = int_field(obj, "battery_pct", -1, 100)
    firmware = obj.get("firmware")
    if not isinstance(firmware, str) or not re.fullmatch(r"[0-9.]{3,20}", firmware):
        raise HTTPException(400, "Versão inválida")
    if phase == "report":
        report = obj.get("report")
        if not isinstance(report, dict):
            raise HTTPException(400, "Relatório inválido")
        valid_report(report)
    with db() as c, c:
        c.execute("BEGIN IMMEDIATE")
        r = c.execute("SELECT * FROM devices WHERE id=? AND revoked=0", (ident,)).fetchone()
        if r is None or not hmac.compare_digest(signature(r["secret"], nonce, raw), sig):
            raise HTTPException(401, "Autenticação do painel inválida")
        try:
            c.execute("INSERT INTO nonces VALUES (?,?)", (ident, nonce))
        except sqlite3.IntegrityError:
            raise HTTPException(409, "Nonce já utilizado")
        ts = now()
        if r["revision"] == 0:
            # First contact uses the existing local settings, rather than overriding them.
            c.execute("UPDATE devices SET revision=1,mask=?,adaptive=? WHERE id=?", (mask, adaptive, ident))
            c.execute("INSERT INTO revisions VALUES (?,?,?,?,?)", (ident, 1, ts, mask, adaptive))
        c.execute("UPDATE devices SET last_seen=?,applied_rev=?,applied_mask=?,applied_adaptive=?,firmware=?,battery=?,ack=? WHERE id=?",
                  (ts, revision, mask, adaptive, firmware, battery, ack, ident))
        out = {"ok": True}
        if phase == "report":
            report.update({"firmware": firmware, "battery_pct": battery,
                           "battery_mv": int_field(obj,"battery_mv",0,6000),
                           "rssi": int_field(obj,"rssi",-128,0),
                           "heap": int_field(obj,"heap",0,10000000),
                           "psram": int_field(obj,"psram",0,20000000),
                           "revision": revision})
            c.execute("INSERT INTO reports(device,ts,report) VALUES (?,?,?)", (ident, ts, compact(report).decode()))
            c.execute("UPDATE devices SET last_report=? WHERE id=?", (ts, ident))
            # Explicit report acknowledgement, not simply successful delivery.
            cid = report.get("command_id")
            outcome = report.get("command_result")
            if type(cid) is int and cid == ack and outcome in ("ok", "failed"):
                c.execute("UPDATE commands SET state=?,finished=?,result=? WHERE device=? AND id=? AND state='delivered'",
                          ("done" if outcome == "ok" else "failed", ts, outcome, ident, cid))
            # Retain a year of telemetry; replay nonces are retained separately.
            c.execute("DELETE FROM reports WHERE device=? AND ts<?", (ident, ts-366*86400))
        else:
            c.execute("UPDATE devices SET last_check=? WHERE id=?", (ts, ident))
            # An ack persisted on the device may survive a lost report.
            c.execute("UPDATE commands SET state='acknowledged',finished=?,result='ack sem relatório' WHERE device=? AND id=? AND state='delivered'", (ts, ident, ack))
            r = get_device(c, ident)
            out.update({"revision": r["revision"], "alert_mask": r["mask"], "adaptive": bool(r["adaptive"]),
                        "command_id": 0, "command": ""})
            cmd = c.execute("SELECT * FROM commands WHERE device=? AND state IN ('pending','delivered') ORDER BY id LIMIT 1", (ident,)).fetchone()
            if cmd:
                out.update({"command_id": cmd["id"], "command": cmd["kind"]})
                c.execute("UPDATE commands SET state='delivered',delivered=coalesce(delivered,?) WHERE id=?", (ts, cmd["id"]))
        key = r["secret"]
    data = compact(out)
    return Response(data, media_type="application/json", headers={"X-Rio-Signature": signature(key, nonce, data)})
