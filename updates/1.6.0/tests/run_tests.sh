#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Argument: path to ArduinoJson/src (ArduinoJson 7.4.2+).
AJ="${1:-$HOME/Arduino/libraries/ArduinoJson/src}"
test -f "$AJ/ArduinoJson.h"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
g++ -std=c++17 -O2 -I"$AJ" forecast_test.cpp -lz -o "$TMP/forecast-test"
"$TMP/forecast-test" sample_weather.json sample_espn.json
g++ -std=c++17 -O2 -I"$AJ" adaptive_test.cpp -lz -o "$TMP/adaptive-test"
"$TMP/adaptive-test" sample_multiloc.json
g++ -std=c++17 -O2 preview.cpp -lz -o "$TMP/preview"
"$TMP/preview" "$TMP/preview.pgm"
g++ -std=c++17 -O2 variants.cpp -lz -o "$TMP/variants"
"$TMP/variants" "$TMP"
g++ -std=c++17 -O2 collections.cpp -lz -o "$TMP/collections"
"$TMP/collections"
g++ -std=c++17 -O2 -I"$AJ" diagnostic_test.cpp -lz -o "$TMP/diagnostic-test"
"$TMP/diagnostic-test" sample_multiloc.json
g++ -std=c++17 -O2 visual_test.cpp -lz -o "$TMP/visual-test"
"$TMP/visual-test"
echo "Testes OK: parser, lógica adaptativa, desenho, 108 cenas e rotação diária."
g++ -std=c++17 -O2 -I"$AJ" local_weather_test.cpp -lz -o "$TMP/local-weather-test"
"$TMP/local-weather-test" sample_multiloc.json
g++ -std=c++17 -O2 -I"$AJ" live_parse_test.cpp -lz -o "$TMP/live-parse-test"
"$TMP/live-parse-test"


g++ -std=c++17 -O2 adaptive_v144_test.cpp -o "$TMP/adaptive-v144-test"
"$TMP/adaptive-v144-test"

g++ -std=c++17 -O2 -I"$AJ" alerts_test.cpp -lz -o "$TMP/alerts-test"
"$TMP/alerts-test"
# PNG without external dependencies: convert the tested, native 4-level frame.
python3 - <<'PY'
import struct,zlib,pathlib
def chunk(t,data):return struct.pack(">I",len(data))+t+data+struct.pack(">I",zlib.crc32(t+data)&0xffffffff)
for src,dest in [("alerts-preview.pgm","PREVIA_AVISOS.png"),("alerts-preview-icons.pgm","PREVIA_AVISOS_COM_ICONES.png")]:
    raw=pathlib.Path(src).read_bytes().split(b'\n',3)[3]
    assert len(raw)==800*480
    png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",800,480,8,0,0,0,0))+chunk(b"IDAT",zlib.compress(b"".join(b"\x00"+raw[y*800:(y+1)*800] for y in range(480))))+chunk(b"IEND",b"")
    pathlib.Path("../Windows",dest).write_bytes(png)
PY
g++ -std=c++17 -O2 -I"$AJ" hub_protocol_test.cpp -o "$TMP/hub-protocol"
"$TMP/hub-protocol"
