#!/usr/bin/env python3
"""Prueba completa de Namizor con archivos de audio reales. Necesita ffmpeg y ffprobe."""
import csv, hashlib, json, os, re, shutil, signal, subprocess, sys, tempfile, time
from pathlib import Path
BIN = os.path.abspath(sys.argv[1])
T = Path(tempfile.mkdtemp(prefix="namizor-")); MUS = T/"Music"; fallos = 0
ENV = dict(os.environ, HOME=str(T/"casa"), XDG_DATA_HOME=str(T/"datos")); (T/"casa").mkdir()
def ver(c, t):
    global fallos
    print(("  bien  " if c else "  MAL   ") + t); fallos += not c
n = [200]
def crear(ruta, **tags):
    p = MUS/ruta; p.parent.mkdir(parents=True, exist_ok=True); n[0] += 1
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-f", "lavfi", "-i", f"sine=frequency={n[0]}:duration=1"] +
                   sum((["-metadata", f"{k}={v}"] for k, v in tags.items()), []) + [str(p)], check=True)
def etiquetas(ruta):
    j = json.loads(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format_tags:stream_tags", "-of", "json", str(MUS/ruta)], capture_output=True).stdout)
    t = {}
    for d in [j.get("format", {})] + j.get("streams", []):
        for k, v in d.get("tags", {}).items(): t.setdefault(k.lower(), v)
    return t
def sonido(p): return subprocess.run(["ffmpeg", "-v", "error", "-i", str(p), "-map", "0:a", "-f", "md5", "-"], capture_output=True).stdout
def rutas(): return sorted(str(p.relative_to(MUS)) for p in MUS.rglob("*") if p.is_file())
def todo(): return {r: (etiquetas(r), sonido(MUS/r)) for r in rutas()}
def bytes_(): return {r: hashlib.sha256((MUS/r).read_bytes()).hexdigest() for r in rutas()}
def correr(*a, bien=0):
    r = subprocess.run([BIN, *map(str, a)], capture_output=True, env=ENV, stdin=subprocess.DEVNULL, timeout=120); s = (r.stdout + r.stderr).decode("utf-8", "replace")
    if r.returncode != bien or "Sanitizer" in s or "runtime error" in s: ver(False, f"codigo {r.returncode} en {a}\n{s}")
    return s
def reporte(tipo):
    f = max((T/"datos/namizor").glob(f"{tipo}-*.csv"), key=lambda p: p.stat().st_mtime_ns)
    return list(csv.DictReader(open(f, encoding="utf-8")))

# Calvin Harris tiene la mayor cantidad de canciones; Rihanna tiene un album propio.
for i in range(1, 7): crear(f"Calvin Harris/18 Months (2012)/{i:02d} - Tema {i}.mp3", title=f"Tema {i}", artist="Calvin Harris", album="18 Months", track=i, date=2012)
crear("Calvin Harris ft. Rihanna/18 Months (2012)/07 - We Found Love.mp3", title="We Found Love", artist="Calvin Harris ft. Rihanna", album="18 Months", track=7, date=2012)
crear("Calvin Harris feat. Ellie Goulding/18 months/08.mp3", title="I Need Your Love (feat. Ellie Goulding)", artist="Calvin Harris feat. Ellie Goulding", album="18 months", track=8)
crear("varios/one.flac", title="One Kiss", artist="Calvin Harris, Dua Lipa")
crear("varios/inverso.mp3", title="This Is What You Came For [Official Video]", artist="Rihanna & Calvin Harris")     # el padre es quien tiene mas archivos
crear("varios/slide.m4a", title="Slide (feat. Frank Ocean & Migos) [Official Audio]", artist="CALVIN HARRIS")
crear("varios/outside.wma", title="Outside (feat. Ellie Goulding)", artist="Calvin Harris ft. Ellie Goulding, Otra Voz")
crear("varios/vevo.ogg", title="Calvin Harris - Feel So Close (Official Video)", artist="CalvinHarrisVEVO")
crear("varios/Calvin Harris ft. Tom Grennan - By Your Side.mp3")                                                        # sin etiquetas
for i in range(1, 5): crear(f"Rihanna/Talk That Talk/{i:02d}.mp3", title=f"Talk {i}", artist="Rihanna" if i > 1 else "Rihanna feat. Calvin Harris", album="Talk That Talk", track=i)
# Grupos que no se dividen
for i in (1, 2): crear(f"ewf/{i}.mp3", title=f"September {i}", artist="Earth, Wind & Fire", album="Best Of", track=i)
crear("acdc/1.mp3", title="Thunderstruck", artist="AC/DC", album="The Razors Edge", track=1)
crear("tyler/1.mp3", title="See You Again", artist="Tyler, The Creator feat. Kali Uchis", album="Flower Boy", track=1)
for i in range(1, 6): crear(f"duo/{i}.mp3", title=f"Par {i}", artist="Nora & Lino", album="Juntos", track=i)
crear("duo2/1.mp3", title="Otra", artist="Zeta & Equis", album="Solo una", track=1)
for i in range(1, 6): crear(f"pareja/{i}.mp3", title=f"Dos {i}", artist="Mar Abierto & Sol", album="Costa", track=i, album_artist="Mar Abierto")   # el artista del album aclara la duda
# Recopilacion, escrituras distintas y texto mal codificado
for i, a in enumerate(["Artista A ft. B Uno", "Artista C", "Artista D", "Artista E"], 1): crear(f"verano/{i}.mp3", title=f"Hit {i}", artist=a, album="Verano 2010", track=i, album_artist="Various Artists")
for i in (1, 2, 3): crear(f"ros/{i}.mp3", title=f"Malamente {i}", artist="Rosalía Vila", album="El Mal Querer", track=i)
crear("ros2/4.mp3", title="CanciÃ³n Final.mp3", artist="ROSALIA VILA", album="EL MAL QUERER [320 kbps]", track=4, comment="nota mia")
crear("ros3/5.mp3", title="05 - Di mi nombre ft. J Balvin", artist="Rosalía Vila", album="El Mal Querer (2018)", track=5, comment="nota mia")
# Titulos que deben quedar intactos
crear("raros/1.mp3", title="Ten Ft. Tall", artist="Cantante", album="Medidas", track=1); crear("raros/2.mp3", title="Cantante - Live in Bogotá", artist="Cantante", album="Medidas", track=2)
crear("raros/3.mp3", title="Bolero (con orquesta)", artist="Cantante", album="Medidas", track=3)
# Dos archivos que terminan con el mismo nombre, letra, caratula, y algo sin artista
crear("rep/a.mp3", title="Doble", artist="Calvin Harris ft. Uno"); crear("rep/b.mp3", title="Doble (feat. Dos)", artist="Calvin Harris")
(MUS/"Calvin Harris ft. Rihanna/18 Months (2012)/07 - We Found Love.lrc").write_text("letra"); (MUS/"ros2/cover.jpg").write_bytes(b"foto")
crear("audio0001.mp3"); (MUS/"rota.mp3").write_bytes(b"")
apartada = "x/organizacion manual requerida/y.mp3"; crear(apartada, title="No tocar", artist="Calvin Harris ft. Alguien")

orig, antes = bytes_(), todo()
s = correr(MUS); ver(bytes_() == orig and "no se cambió nada" in s, "la vista previa no cambia nada")
rep = {(r["nombre anterior"], r["estado"]): r for r in reporte("artistas")}
ver(rep.get(("Calvin Harris ft. Rihanna", "separado"), {}).get("colaboradores") == "Rihanna", "el reporte explica cada nombre separado")
ver(rep.get(("Nora & Lino", "por decidir"), {}).get("nombre por decidir") == "Nora & Lino" and ("Zeta & Equis", "por decidir") in rep and not any("Earth" in k[0] or "AC/DC" in k[0] for k in rep), "los nombres dudosos piden una decisión y los grupos conocidos no")
s = correr(MUS, "--aplicar"); d = todo()
if os.environ.get("DETALLE"): print(s); [print("   ", r, {k: v for k, v in e[0].items() if k != "encoder"}) for r, e in d.items()]
CS = "Calvin Harris/Canciones sueltas/"
def caso(ruta, **t):
    e = d.get(ruta, ({}, 0))[0]; mal = {k: (e.get(k), v) for k, v in t.items() if e.get(k) != v}
    ver(ruta in d and not mal, f"{ruta} {mal or ''}")
caso("Calvin Harris/18 Months (2012)/07 - We Found Love.mp3", artist="Calvin Harris", title="We Found Love", comment="Colaboradores: Rihanna")
caso("Calvin Harris/18 Months (2012)/08 - I Need Your Love.mp3", artist="Calvin Harris", title="I Need Your Love", album="18 Months", comment="Colaboradores: Ellie Goulding")
caso(CS+"One Kiss.flac", artist="Calvin Harris", comment="Colaboradores: Dua Lipa", artists="Calvin Harris;Dua Lipa")
caso(CS+"This Is What You Came For.mp3", artist="Calvin Harris", comment="Colaboradores: Rihanna")
caso(CS+"Slide.m4a", artist="Calvin Harris", title="Slide", comment="Colaboradores: Frank Ocean; Migos")
caso(CS+"Outside.wma", artist="Calvin Harris", title="Outside", comment="Colaboradores: Ellie Goulding; Otra Voz")
caso(CS+"Feel So Close.ogg", artist="Calvin Harris", title="Feel So Close")
caso(CS+"By Your Side.mp3", artist="Calvin Harris", title="By Your Side", comment="Colaboradores: Tom Grennan")
caso("Rihanna/Talk That Talk/01 - Talk 1.mp3", artist="Rihanna", comment="Colaboradores: Calvin Harris")      # en su album manda ella
caso("Earth, Wind & Fire/Best Of/01 - September 1.mp3", artist="Earth, Wind & Fire"); caso("AC-DC/The Razors Edge/01 - Thunderstruck.mp3", artist="AC/DC")
caso("Tyler, The Creator/Flower Boy/01 - See You Again.mp3", artist="Tyler, The Creator", comment="Colaboradores: Kali Uchis")
caso("Nora & Lino/Juntos/01 - Par 1.mp3", artist="Nora & Lino")
caso("Mar Abierto/Costa/01 - Dos 1.mp3", artist="Mar Abierto", album_artist="Mar Abierto", comment="Colaboradores: Sol")
caso("Varios artistas/Verano 2010/01 - Artista A - Hit 1.mp3", artist="Artista A", album_artist="Various Artists", comment="Colaboradores: B Uno")
caso("Rosalía Vila/El Mal Querer (2018)/04 - Canción Final.mp3", artist="Rosalía Vila", album="El Mal Querer", title="Canción Final", comment="nota mia")
caso("Rosalía Vila/El Mal Querer (2018)/05 - Di mi nombre.mp3", title="Di mi nombre", comment="nota mia\nColaboradores: J Balvin", date="2018")
caso("Cantante/Medidas/01 - Ten Ft. Tall.mp3", title="Ten Ft. Tall"); caso("Cantante/Medidas/02 - Cantante - Live in Bogotá.mp3", title="Cantante - Live in Bogotá"); caso("Cantante/Medidas/03 - Bolero (con orquesta).mp3")
ver({CS+"Doble.mp3", CS+"Doble (2).mp3"} <= set(d), "dos canciones con el mismo nombre se conservan juntas")
ver("Calvin Harris/18 Months (2012)/07 - We Found Love.lrc" in d and "Rosalía Vila/El Mal Querer (2018)/cover.jpg" in d, "la letra y la carátula siguen a su música")
ver(orig["audio0001.mp3"] == bytes_().get("audio0001.mp3") and "rota.mp3" in d, "lo que no tiene artista se queda donde estaba")
ver(bytes_().get(apartada) == orig[apartada], "no toca lo apartado para revisión manual")
arriba = {p.name for p in MUS.iterdir() if p.is_dir()}
ver(len([x for x in arriba if "calvin" in x.lower()]) == 1 and len([x for x in arriba if "rihanna" in x.lower()]) == 1, "cada artista quedó en una sola carpeta")
ver(sorted(x[1] for x in d.values()) == sorted(x[1] for x in antes.values()), "el sonido de todos los archivos es idéntico")
final = bytes_(); s = correr(MUS, "--aplicar"); ver(bytes_() == final and "por corregir: 0" in s and "por mover: 0" in s, "repetir no cambia nada")
if "por corregir: 0" not in s or "por mover: 0" not in s: print(s)
correr("--deshacer"); ver(todo() == antes, "deshacer devuelve nombres, etiquetas y carpetas")
if todo() != antes: a = todo(); [print("   ", r, antes.get(r, ["-"])[0], a.get(r, ["-"])[0]) for r in [r for r in sorted(set(a) | set(antes)) if a.get(r) != antes.get(r)][:8]]
# Solo etiquetas
r0 = rutas(); correr(MUS, "--aplicar", "--solo-etiquetas"); ver(rutas() == r0 and etiquetas("varios/one.flac").get("artist") == "Calvin Harris", "«solo etiquetas» no mueve ni renombra")
correr("--deshacer"); ver(todo() == antes, "y también se deshace")
# Decisiones
correr("--separar", "Nora & Lino"); correr("--junto", "Calvin Harris ft. Rihanna"); correr(MUS, "--aplicar"); d = todo()
ver(d.get("Nora/Juntos/01 - Par 1.mp3", ({},))[0].get("comment") == "Colaboradores: Lino", "«separar» divide un nombre dudoso")
ver(any(x[0].get("artist") == "Calvin Harris ft. Rihanna" for x in d.values()), "«junto» respeta un nombre completo")
correr("--deshacer"); ver(todo() == antes, "deshacer de nuevo"); correr("--olvidar", "Nora & Lino"); ver("Nora" not in correr("--decisiones"), "una decisión se puede olvidar")
# Interrupcion a la mitad
correr("--olvidar", "Calvin Harris ft. Rihanna")
for espera in (0.02, 0.05, 0.1, 0.2):
    p = subprocess.Popen([BIN, str(MUS), "--aplicar"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(espera); p.send_signal(signal.SIGINT); p.wait(60)
correr(MUS, "--aplicar"); ver(bytes_().keys() == final.keys(), "tras varias interrupciones llega al mismo resultado")
if bytes_().keys() != final.keys(): print(sorted(set(bytes_()) ^ set(final)))
correr("/usr", bien=1)
src = Path(__file__).parent.parent
malas = [f"{p.name}: {m}" for p in src.glob("*.c") for m in re.findall(r"\b(?:unlink|unlinkat|remove|rmdir|_unlink|_rmdir|DeleteFile\w*|RemoveDirectory\w*|truncate|ftruncate|system|exec\w+)\s*\(", p.read_text(encoding="utf-8"))]
ver(not malas, f"no existe ninguna llamada de borrado {malas or ''}")
shutil.rmtree(T); print("\nTODO BIEN" if not fallos else f"\n{fallos} FALLOS"); sys.exit(bool(fallos))
