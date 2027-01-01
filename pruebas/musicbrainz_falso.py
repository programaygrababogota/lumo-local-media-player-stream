#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Imita MusicBrainz y Cover Art Archive para las pruebas: mismas direcciones, mismo JSON, redirecciones y límites.
Uso: musicbrainz_falso.py PUERTO ARCHIVO_DE_REGISTRO"""
import json, struct, sys, time, urllib.parse, zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

def ident(n): return "%08d-0000-4000-8000-%012d" % (n, n)
def png(lado, color):
    def trozo(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    fila = b"\0" + b"".join(bytes(min(255, c * (x + 40) // (lado + 40)) for c in color) for x in range(lado))
    return b"\x89PNG\r\n\x1a\n" + trozo(b"IHDR", struct.pack(">IIBBBBB", lado, lado, 8, 2, 0, 0, 0)) + trozo(b"IDAT", zlib.compress(fila * lado)) + trozo(b"IEND", b"")

# lanzamiento, grupo, título, artista, otros nombres, canciones
L = [(1, 101, "Primero", "Banda Uno", [], 10), (2, 101, "Primero (Deluxe Edition)", "Banda Uno", [], 14), (3, 103, "Greatest Hits", "Various Artists", [], 40),
     (4, 104, "Alias", "Бета", ["Banda Beta"], 9), (5, 105, "Mezclado", "Banda Gama", [], 2), (6, 106, "Mezclado Dos", "Banda Gama", [], 2), (7, 107, "Primero", "Banda Uno y Medio", [], 10)]
IMAGENES = {("release", 2): (200, 60, 60), ("release", 9): (90, 200, 90), ("release-group", 101): (60, 90, 220), ("release-group", 103): (1, 1, 1), ("release-group", 104): (220, 180, 40), ("release-group", 105): (160, 60, 200), ("release-group", 106): (40, 200, 200), ("release-group", 107): (9, 9, 9)}
registro = open(sys.argv[2], "a", buffering=1)
pedidos = {"n": 0}

class M(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def dar(self, codigo, tipo=b"text/plain", cuerpo=b"", **c):
        self.send_response(codigo); self.send_header("Content-Type", tipo if isinstance(tipo, str) else tipo.decode()); self.send_header("Content-Length", str(len(cuerpo)))
        for k, v in c.items(): self.send_header(k, v)
        self.end_headers(); self.wfile.write(cuerpo)
    def do_GET(self):
        u = urllib.parse.urlparse(self.path); p = u.path.strip("/").split("/")
        registro.write("%.3f %s %s\n" % (time.time(), urllib.parse.unquote(self.path), self.headers.get("User-Agent")))
        if p[0] == "ws":
            pedidos["n"] += 1
            if pedidos["n"] == 1: return self.dar(503, cuerpo=b'{"error":"Your requests are exceeding the allowable rate limit."}')
            q = urllib.parse.parse_qs(u.query)["query"][0].lower()
            r = []
            for l, g, t, a, otros, n in L:
                # como el buscador real: aparece cualquier cosa parecida
                if any(x in q for x in t.lower().split()[:1]) or a.lower() in q:
                    r.append({"id": ident(l), "score": 100 - len(r), "title": t, "status": "Official", "date": "20%02d-03-01" % l, "track-count": n,
                              "artist-credit": [{"name": a, "artist": {"id": ident(900 + l), "name": a, "sort-name": a, "aliases": [{"name": x} for x in otros]}}], "release-group": {"id": ident(g), "title": t, "primary-type": "Album"}})
            return self.dar(200, "application/json; charset=utf-8", json.dumps({"created": "2027-01-01T00:00:00Z", "count": len(r), "offset": 0, "releases": r}).encode())
        if p[0] in ("release", "release-group") and len(p) == 3:
            k = (p[0], int(p[1][:8]))
            if k not in IMAGENES: return self.dar(404, cuerpo=b"<!doctype html>Not Found")
            return self.dar(307, cuerpo=b"", Location="/download/%s/%d/%s.png" % (k[0], k[1], p[2].split("-")[1]))
        if p[0] == "download": return self.dar(200, "image/png", png(int(p[3].split(".")[0]), IMAGENES[(p[1], int(p[2]))]))
        self.dar(404)

ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), M).serve_forever()
