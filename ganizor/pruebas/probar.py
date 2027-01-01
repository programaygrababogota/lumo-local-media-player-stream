#!/usr/bin/env python3
"""Prueba completa: ordena con metadatos y carpetas, y comprueba que nada se pierda. Necesita ffmpeg."""
import hashlib, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path
BIN = os.path.abspath(sys.argv[1]); MAN = "organizacion manual requerida"
T = Path(tempfile.mkdtemp(prefix="ganizor-")); MUS = T/"Music"; fallos = 0
def ver(c, t):
    global fallos
    print(("  bien  " if c else "  MAL   ") + t); fallos += not c
n = [200]
def crear(ruta, **tags):
    p = MUS/ruta; p.parent.mkdir(parents=True, exist_ok=True); n[0] += 1
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", f"sine=frequency={n[0]}:duration=2"] +
                   sum((["-metadata", f"{k}={v}"] for k, v in tags.items()), []) + [str(p)], check=True)
def foto(): return {os.path.relpath(os.path.join(d, f), MUS): hashlib.sha256(open(os.path.join(d, f), "rb").read()).hexdigest() for d, _, fs in os.walk(MUS) for f in fs}
ENV = dict(os.environ, HOME=str(T/"casa"), XDG_DATA_HOME=str(T/"datos"), XDG_CACHE_HOME=str(T/"cache"), XDG_CONFIG_HOME=str(T/"conf")); (T/"casa").mkdir()
def correr(*a, bien=0):
    r = subprocess.run([BIN, *map(str, a)], capture_output=True, env=ENV, stdin=subprocess.DEVNULL, timeout=60); s = (r.stdout + r.stderr).decode("utf-8", "replace")
    if r.returncode != bien or "Sanitizer" in s or "runtime error" in s: ver(False, f"codigo {r.returncode} en {a}\n{s}")
    return s
for i in (1, 2, 3): crear(f"QUEEN - Jazz (1978) [320]/{i}.mp3", title=f"tema {i}", artist="QUEEN", album="Jazz", track=i, date=1978)
(MUS/"QUEEN - Jazz (1978) [320]/folder.jpg").write_bytes(b"foto"); (MUS/"QUEEN - Jazz (1978) [320]/.directory").write_text("[Dolphin]")
for i in (1, 2, 3, 4): crear(f"A Night at the Opera/{i:02d}.flac", title=f"Opera {i}", artist="Queen", album="A Night at the Opera", track=i)
for i in (1, 2): crear(f"Queen - Innuendo (1991)/{i:02d} - Pista sin etiqueta {'ab'[i-1]}.mp3")                         # artista conocido, sin etiquetas
for i in (1, 2, 3): crear(f"Banda Nueva/Primer Disco/{i:02d} - Tema {'xyz'[i-1]}.mp3")                                   # disco numerado, sin etiquetas
for i in (1, 2, 3): crear(f"Descargas/Rock/{i:02d} - Algo {'xyz'[i-1]}.mp3")                                             # carpetas genericas
crear("Descargas/varias/bohemian.mp3", title="Bohemian Rhapsody", artist="Queen")                                       # sin album
crear("Descargas/varias/Queen - Radio Ga Ga.mp3"); crear("Descargas/varias/Nadie Sabe - Que Es.mp3"); crear("audio0001.mp3")
crear("Descargas/varias/a.mp3", title="Uno", artist="Artista Uno", album="Exitos", track=1); crear("Descargas/varias/b.mp3", title="Dos", artist="Artista Dos", album="Exitos", track=2)
for i, a in enumerate("ABCD"): crear(f"Verano/{i}.mp3", title=f"Hit {a}", artist=f"Grupo {a}", album="Verano 2010", track=i+1)
for i in (1, 2): crear(f"dup{i}/x.mp3", title="Igual", artist="Queen", album="Repes", track=1)
(MUS/"rota.mp3").write_bytes(b"")
antes = foto()
s = correr(MUS); ver(foto() == antes and "no se movió nada" in s, "simular no cambia nada")
s = correr(MUS, "--aplicar"); print(s); d = foto()
for x in ["QUEEN/Jazz (1978)/01 - Tema 1.mp3", "QUEEN/Jazz (1978)/folder.jpg", "QUEEN/A Night At the Opera/04 - Opera 4.flac",
          "QUEEN/Innuendo (1991)/02 - Pista sin etiqueta b.mp3", "Banda Nueva/Primer Disco/03 - Tema z.mp3",
          "QUEEN/Canciones sueltas/Bohemian Rhapsody.mp3", "QUEEN/Canciones sueltas/Radio Ga Ga.mp3",
          "Artista Uno/Exitos/01 - Uno.mp3", "Artista Dos/Exitos/02 - Dos.mp3", "Varios artistas/Verano 2010/01 - Grupo A - Hit A.mp3",
          "QUEEN/Repes/01 - Igual.mp3", f"dup2/{MAN}/x.mp3", f"{MAN}/rota.mp3", f"{MAN}/audio0001.mp3",
          f"Descargas/Rock/{MAN}/01 - Algo x.mp3", f"Descargas/varias/{MAN}/Nadie Sabe - Que Es.mp3", "carpetas vacías/QUEEN - Jazz (1978) [320]/.directory"]:
    ver(x.lower() in {k.lower() for k in d}, x)
ver(sorted(d.values()) == sorted(antes.values()), "todos los archivos siguen existiendo, identicos")
ver(not (MUS/"QUEEN - Jazz (1978) [320]").exists() and not (MUS/"demo").exists(), "no quedan carpetas vacias a la vista")
s = correr(MUS, "--aplicar"); ver(foto() == d and "Archivos por mover:            0" in s, "repetir no cambia nada")
s = correr(MUS, "--aplicar", "--incluir-manual"); ver(foto() == d, "reintentar lo manual es estable")
correr("--deshacer"); ver(foto() == antes, "deshacer devuelve todo a su sitio")
crear("Jazz otra vez/9.mp3", title="Extra", artist="queen", album="JAZZ", track=9)
(T/"datos/ordenamusica").mkdir(); correr(MUS, "--aplicar"); ver((MUS/"Queen/Jazz (1978)/09 - Extra.mp3").exists(), "un album sin anio se une al mismo album con anio")
reg = max((T/"datos/ganizor").glob("registro-*.txt"), key=lambda p: (p.stat().st_mtime, p.name)); shutil.move(reg, T/"datos/ordenamusica"/reg.name)
correr("--deshacer"); ver((MUS/"Jazz otra vez/9.mp3").exists(), "deshace lo hecho con el nombre anterior del programa")
r = subprocess.run(["ldd", BIN], capture_output=True, text=True).stdout; ver("curl" not in r and "ssl" not in r, "el ejecutable no incluye biblioteca de red")
src = Path(__file__).parent.parent
malas = [f"{p.name}: {m}" for p in src.glob("*.c") for m in re.findall(r"\b(?:unlink|unlinkat|remove|rmdir|_unlink|_rmdir|DeleteFile\w*|RemoveDirectory\w*|truncate|ftruncate|system|exec\w+)\s*\(", p.read_text())]
ver(not malas, f"no existe ninguna llamada de borrado {malas or ''}")
shutil.rmtree(T); print("\nTODO BIEN" if not fallos else f"\n{fallos} FALLOS"); sys.exit(bool(fallos))
