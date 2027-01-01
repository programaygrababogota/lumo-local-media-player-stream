/* Exploracion de carpetas, agrupacion en albumes y resolucion de nombres. */
#include "comun.h"
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static const char *const AUDIO[] = { ".mp3", ".flac", ".ogg", ".oga", ".opus", ".m4a", ".aac", ".wma", ".wav", ".aif",
  ".aiff", ".ape", ".wv", ".mpc", ".tta", ".spx", ".dsf", ".dff", ".mp2", ".alac", NULL };
static bool es_audio(const char *ext) {
  for (int i = 0; AUDIO[i]; i++) if (!strcmp(ext, AUDIO[i])) return true;
  return false;
}
static int por_nombre(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static void recorrer(Biblioteca *b, const char *dir, uint64_t disp, int hondo) {
  char *abs = *dir ? fmt("%s/%s", b->op.raiz, dir) : b->op.raiz;
  DIR *d = opendir(abs);
  if (!d) { aviso("no se pudo leer la carpeta %s: %s", abs, strerror(errno)); return; }
  VEC(char *) n = {0};
  struct dirent *e;
  while ((e = readdir(d))) if (e->d_name[0] != '.') VEC_PUSH(n, dup_txt(e->d_name));   /* ocultos: no se tocan */
  closedir(d);
  if (n.n) qsort(n.v, n.n, sizeof *n.v, por_nombre);
  for (size_t i = 0; i < n.n && !g_interrumpido; i++) {
    char *nom = n.v[i], *rel = *dir ? fmt("%s/%s", dir, nom) : nom;
    Estado_ruta s = estado_ruta(fmt("%s/%s", b->op.raiz, rel));
    if (s.tipo == T_CARPETA) {
      if (igual_sin_caso(nom, CARPETA_MANUAL)) continue;   /* lo que Ganizor aparto lo revisa una persona */
      if (igual_sin_caso(nom, "lost+found") || nom[0] == '$' || igual_sin_caso(nom, "System Volume Information") ||
          (!*dir && !strcmp(nom, CARPETA_VACIAS))) continue;
      if (s.disp != disp) { b->otros_discos++; aviso("se omite %s: es otro disco o subvolumen", rel); continue; }
      if (hondo < 100) recorrer(b, rel, disp, hondo + 1);
    } else if (s.tipo == T_ARCHIVO) {
      const char *p = strrchr(nom, '.');
      char *ext = dup_txt(p && p != nom ? p : "");
      for (char *q = ext; *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 32;
      if (es_audio(ext)) {
        Cancion c = { .dir = dup_txt(dir), .nombre = nom, .ext = ext, .tam = s.tam };
        VEC_PUSH(b->c, c);
        if (b->c.n % 500 == 0) progreso("Explorando: %zu canciones", b->c.n);
      } else {
        Otro o = { dup_txt(dir), nom };
        VEC_PUSH(b->otros, o);
      }
    } else b->enlaces++;
  }
  free(n.v);
}
void explorar(Biblioteca *b) {
  recorrer(b, "", estado_ruta(b->op.raiz).disp, 0);
  progreso_fin();
}

static const char *artista_de(const Cancion *c) {
  return c->artista_album ? c->artista_album : c->artista ? artista_principal(c->artista) : NULL;
}

/* Valor mas repetido entre las canciones de un grupo. */
static char *mayoria(const Biblioteca *b, const Grupo *g, char *(*de)(const Cancion *)) {
  char *mejor = NULL; int mn = 0;
  Mapa m = {0};
  for (size_t i = 0; i < g->n; i++) {
    char *v = de(&b->c.v[g->canciones[i]]);
    if (!v) continue;
    intptr_t *p = mapa_buscar(&m, v);
    int k = p ? (int)*p + 1 : 1;
    mapa_poner(&m, v, k);
    if (k > mn) { mn = k; mejor = v; }
  }
  mapa_liberar(&m);
  return mejor;
}
static char *de_album(const Cancion *c) { return c->album; }
static char *de_artista_album(const Cancion *c) { return c->artista_album; }
static char *de_principal(const Cancion *c) { return c->artista ? artista_principal(c->artista) : NULL; }

static char *clave_o_vacia(const char *s) { return s ? es_varios(s) ? dup_txt("varios") : clave_artista(s) : dup_txt(""); }

static void anadir_grupo(Biblioteca *b, const char *dir, int *v, size_t n, bool suelta) {
  Grupo g = { .dir = dup_txt(dir), .n = n, .suelta = suelta };
  g.canciones = mem(n * sizeof(int));
  memcpy(g.canciones, v, n * sizeof(int));
  g.album = mayoria(b, &g, de_album);
  g.artista = mayoria(b, &g, de_artista_album);
  Mapa art = {0}, princ = {0};
  int anio = 0, inf = 0;
  for (size_t i = 0; i < n; i++) {
    const Cancion *c = &b->c.v[v[i]];
    if (c->artista) { mapa_poner(&art, clave_o_vacia(c->artista), 1); mapa_poner(&princ, clave_o_vacia(artista_principal(c->artista)), 1); }
    if (c->anio && (!anio || c->anio < anio)) anio = c->anio;
    if (c->inf_album || (c->inf_artista && !c->artista_album)) inf++;
    if (c->disco > g.discos) g.discos = c->disco;
  }
  g.anio = anio; g.inferido = inf * 2 > (int)n;
  if (!g.artista) {
    if (princ.n <= 1) g.artista = mayoria(b, &g, de_principal);
    else {                                        /* invitados escritos como "A, B" o "A & B" */
      char *m = mayoria(b, &g, de_principal); size_t con = 0;
      const char *km = plegar(m);
      for (size_t i = 0; i < n; i++) {
        const char *a = b->c.v[v[i]].artista;
        if (a && !strncmp(plegar(a), km, strlen(km))) con++;
      }
      if (con * 10 >= n * 8) g.artista = m; else g.varios = true;
    }
  }
  if (g.artista && es_varios(g.artista)) g.varios = true;
  if (g.varios) g.artista = dup_txt(VARIOS_ARTISTAS);
  mapa_liberar(&art); mapa_liberar(&princ);
  VEC_PUSH(b->g, g);
}

typedef struct { char *clave; int i; } Orden;
static int por_clave(const void *a, const void *b) {
  const Orden *x = a, *y = b;
  int r = strcmp(x->clave, y->clave);
  return r ? r : x->i - y->i;
}

/* ---- decisiones sin base de datos ---- */
static bool conocido(const Biblioteca *b, const char *a) { return a && mapa_buscar(&b->conocidos, clave_artista(a)); }

/* Un album deducido de la carpeta se acepta con indicios; si no, la cancion queda como suelta de su artista. */
static void filtrar_deducidos(Biblioteca *b) {
  Mapa total = {0}, numeradas = {0}, pos = {0}, art = {0};
  for (size_t i = 0; i < b->c.n; i++) {
    const Cancion *c = &b->c.v[i];
    if (!c->legible) continue;
    if (!c->inf_artista && artista_de(c) && !es_varios(artista_de(c))) mapa_poner(&b->conocidos, clave_artista(artista_de(c)), 1);
    intptr_t *t = mapa_buscar(&total, c->dir), *n = mapa_buscar(&numeradas, c->dir), *a = mapa_buscar(&art, c->dir);
    mapa_poner(&total, c->dir, t ? *t + 1 : 1);
    char *k = fmt("%s\x1f%d", c->dir, c->pista), *ka = clave_o_vacia(artista_de(c));
    if (c->pista && !mapa_buscar(&pos, k)) { mapa_poner(&pos, k, 1); mapa_poner(&numeradas, c->dir, n ? *n + 1 : 1); }
    if (!a) mapa_poner(&art, c->dir, (intptr_t)ka); else if (*a && strcmp((char *)*a, ka)) *a = 0;
  }
  for (size_t i = 0; i < b->c.n; i++) {
    Cancion *c = &b->c.v[i];
    if (!c->legible || !c->album || !c->inf_album || c->fija) continue;
    const char *a = artista_de(c);
    bool ok = false;
    if (a && !es_generico(c->album)) {
      bool confiable = !c->inf_artista || conocido(b, a);
      if (confiable && c->dir_artista && !strcmp(clave_artista(c->dir_artista), clave_artista(a))) ok = true;   /* Artista/Album o Artista - Album */
      intptr_t *t = mapa_buscar(&total, c->dir), *n = mapa_buscar(&numeradas, c->dir), *u = mapa_buscar(&art, c->dir);
      if (!ok && *t >= 3 && n && *n == *t && *u && (confiable || !es_generico(a))) ok = true;       /* disco numerado completo */
    }
    if (!ok) { c->album = NULL; c->inf_album = false; }
  }
  mapa_liberar(&total); mapa_liberar(&numeradas); mapa_liberar(&pos); mapa_liberar(&art);
}

void agrupar(Biblioteca *b) {
  Orden *o = calloc(b->c.n + 1, sizeof *o);
  int *v = calloc(b->c.n + 1, sizeof *v), *w = calloc(b->c.n + 1, sizeof *w);
  if (!o || !v || !w) fatal("memoria insuficiente");
  size_t n = 0;
  Mapa hojas = {0};                               /* hojas .cue: discos enteros en un solo archivo */
  for (size_t i = 0; i < b->otros.n; i++) {
    const char *nom = b->otros.v[i].nombre, *p = strrchr(nom, '.');
    if (p && igual_sin_caso(p, ".cue")) mapa_poner(&hojas, fmt("%s/%s", b->otros.v[i].dir, dup_n(nom, (size_t)(p - nom))), 1);
  }
  /* Una cancion sin album dentro de la carpeta de un unico album pertenece a ese album. */
  Mapa unico = {0}, cuantas = {0};
  for (size_t i = 0; i < b->c.n; i++) {
    const Cancion *c = &b->c.v[i];
    if (!c->legible || !*c->dir || !c->album || c->inf_album || c->inf_artista || !artista_de(c)) continue;
    intptr_t *u = mapa_buscar(&unico, c->dir), *n0 = mapa_buscar(&cuantas, c->dir);
    if (!u) mapa_poner(&unico, c->dir, (intptr_t)i);
    else if (*u >= 0 && (strcmp(clave_album(b->c.v[*u].album), clave_album(c->album)) ||
             strcmp(clave_o_vacia(artista_de(&b->c.v[*u])), clave_o_vacia(artista_de(c))))) *u = -1;
    mapa_poner(&cuantas, c->dir, n0 ? *n0 + 1 : 1);
  }
  for (size_t i = 0; i < b->c.n; i++) {
    Cancion *c = &b->c.v[i];
    if (!c->legible || (c->album && !c->inf_album)) continue;
    intptr_t *u = mapa_buscar(&unico, c->dir), *k = mapa_buscar(&cuantas, c->dir);
    if (!u || *u < 0 || *k < 3) continue;
    const Cancion *m = &b->c.v[*u];
    bool sin_artista = !artista_de(c) || c->inf_artista;
    if (!sin_artista && strcmp(clave_o_vacia(artista_de(c)), clave_o_vacia(artista_de(m)))) continue;
    c->album = m->album; c->inf_album = false; c->artista_album = m->artista_album;
    if (sin_artista) { c->artista = m->artista; c->inf_artista = false; }
  }
  mapa_liberar(&unico); mapa_liberar(&cuantas);
  filtrar_deducidos(b);
  for (size_t i = 0; i < b->c.n; i++) {
    Cancion *c = &b->c.v[i];
    if (c->legible && c->dur_ms > 20 * 60000 &&
        (mapa_buscar(&hojas, fmt("%s/%s", c->dir, dup_n(c->nombre, strlen(c->nombre) - strlen(c->ext)))) ||
         mapa_buscar(&hojas, fmt("%s/%s", c->dir, c->nombre)))) {
      c->res = E_MANUAL; c->motivo = "disco completo en un solo archivo con hoja de índice (.cue)"; continue;
    }
    if (!c->legible) { c->res = E_MANUAL; c->motivo = "archivo vacío, dañado o en un formato que no se pudo leer"; continue; }
    char *ult = strrchr(c->dir, '/') ? strrchr(c->dir, '/') + 1 : c->dir;
    char *dir = !numero_disco(ult) ? c->dir : strrchr(c->dir, '/') ? ruta_padre(c->dir) : dup_txt("");
    if (!c->album) { anadir_grupo(b, dir, &(int){ (int)i }, 1, true); continue; }
    o[n++] = (Orden){ fmt("%s\x1f%s", dir, clave_album(c->album)), (int)i };
  }
  if (n) qsort(o, n, sizeof *o, por_clave);
  for (size_t a = 0, z; a < n; a = z) {
    for (z = a; z < n && !strcmp(o[z].clave, o[a].clave);) z++;
    size_t m = z - a;
    char *dir = dup_n(o[a].clave, strcspn(o[a].clave, "\x1f"));
    /* Dos discos homonimos en la misma carpeta se separan por artista. */
    Mapa aa = {0}, pos = {0}; bool choque = false, formatos = false;
    for (size_t i = 0; i < m; i++) {
      Cancion *c = &b->c.v[v[i] = o[a + i].i];
      if (c->artista_album) mapa_poner(&aa, clave_o_vacia(c->artista_album), 1);
      if (c->pista) {
        char *k = fmt("%d-%d", c->disco, c->pista);
        intptr_t *p = mapa_buscar(&pos, k);
        const char *ka = clave_o_vacia(artista_de(c));
        if (p && strcmp((char *)*p, ka)) choque = true;
        if (!p) mapa_poner(&pos, k, (intptr_t)ka);
        char *kx = fmt("%s=", k);                 /* la misma pista en dos formatos */
        intptr_t *x = mapa_buscar(&pos, kx);
        if (x && strcmp((char *)*x, c->ext)) formatos = true;
        if (!x) mapa_poner(&pos, kx, (intptr_t)c->ext);
      }
    }
    bool por_artista = aa.n > 1 || (choque && !aa.n);
    if (!por_artista && !aa.n && m > 1 && m < 4) {   /* pocas canciones de artistas distintos: cada una con el suyo */
      const char *corto = NULL;
      for (size_t i = 0; i < m; i++) { const char *a = artista_de(&b->c.v[v[i]]); if (a && (!corto || strlen(plegar(a)) < strlen(corto))) corto = plegar(a); }
      for (size_t i = 0; i < m; i++) { const char *a = artista_de(&b->c.v[v[i]]); if (a && corto && strncmp(plegar(a), corto, strlen(corto))) por_artista = true; }
    }
    if (por_artista || formatos) {
#define SUBCLAVE(i) fmt("%s|%s", por_artista ? clave_o_vacia(artista_de(&b->c.v[v[i]])) : "", formatos ? b->c.v[v[i]].ext : "")
      char *hecho = calloc(m, 1);
      if (!hecho) fatal("memoria insuficiente");
      for (size_t i = 0; i < m; i++) if (!hecho[i]) {
        const char *k = SUBCLAVE(i); size_t nw = 0;
        for (size_t j = i; j < m; j++) if (!hecho[j] && !strcmp(k, SUBCLAVE(j))) { hecho[j] = 1; w[nw++] = v[j]; }
        anadir_grupo(b, dir, w, nw, false);
      }
      free(hecho);
    } else anadir_grupo(b, dir, v, m, false);
    mapa_liberar(&aa); mapa_liberar(&pos);
  }
  mapa_liberar(&hojas);
  free(o); free(v); free(w);
}

static void decidir(const Biblioteca *b, Grupo *g) {
  const Cancion *c = &b->c.v[g->canciones[0]];
  g->res = E_MANUAL;
  if (!g->artista) g->motivo = "sin artista en las etiquetas, en el nombre ni en las carpetas";
  else if (g->suelta && !c->titulo) g->motivo = "sin título ni álbum";
  else if (g->suelta && c->inf_artista && !conocido(b, g->artista)) g->motivo = "sin etiquetas; el artista del nombre no aparece en el resto de la música";
  else {
    g->res = E_ORDENADA;
    if (g->suelta) { g->album = dup_txt(CARPETA_SUELTAS); g->anio = 0; g->discos = 0; }
    else g->album = mejorar_mayusculas(g->album);
  }
}

/* Sin etiquetas, pero ya en Artista/Album (1999)/01 - Titulo y con el artista bien escrito: no hay nada que corregir. */
static bool ya_ordenado(const Biblioteca *b, const Grupo *g) {
  if (!g->inferido || !g->album || !g->artista) return false;
  for (size_t i = 0; i < g->n; i++) {
    const Cancion *c = &b->c.v[g->canciones[i]];
    const char *barra = strchr(c->dir, '/');
    size_t n = strlen(c->dir);
    if (!barra || strchr(barra + 1, '/') || n < 8 || c->dir[n - 1] != ')' || c->dir[n - 6] != '(' ||
        strspn(c->dir + n - 5, "0123456789") != 4) return false;
    if (strcmp(dup_n(c->dir, (size_t)(barra - c->dir)), sanear(g->artista, 180))) return false;
    const char *p = c->nombre;
    if (p[0] >= '1' && p[0] <= '9' && p[1] == '-') p += 2;
    if (strspn(p, "0123456789") < 2 || strncmp(p + strspn(p, "0123456789"), " - ", 3)) return false;
  }
  return true;
}

static void resolver_grupo(Biblioteca *b, Grupo *g) {
  if (ya_ordenado(b, g)) { g->res = E_ORDENADA; g->fijo = true; }
  else decidir(b, g);
  for (size_t i = 0; i < g->n; i++) {
    Cancion *c = &b->c.v[g->canciones[i]];
    c->res = g->res; c->motivo = g->motivo;
    if (g->res == E_MANUAL) continue;
    if (g->fijo) { c->fija = true; continue; }
    if (!c->titulo) { c->res = E_MANUAL; c->motivo = "sin título en las etiquetas ni en el nombre"; continue; }
    c->n_titulo = mejorar_mayusculas(c->titulo);
    c->n_artista = c->artista ? c->artista : g->artista;
    c->n_pista = g->suelta ? 0 : c->pista; c->n_disco = c->disco;
  }
}

/* Un solo nombre por artista: la forma mas usada en las etiquetas. */
static void unificar_artistas(Biblioteca *b) {
  Mapa cuenta = {0}, forma = {0};
  for (size_t i = 0; i < b->g.n; i++) {
    Grupo *g = &b->g.v[i];
    if (g->res != E_ORDENADA || g->varios) continue;
    char *k = clave_artista(g->artista), *kf = fmt("%s\x1f%s", k, g->artista);
    intptr_t *p = mapa_buscar(&cuenta, kf); int n = (p ? (int)*p : 0) + (int)g->n;
    mapa_poner(&cuenta, kf, n);
    intptr_t *f = mapa_buscar(&forma, k);
    if (!f || *mapa_buscar(&cuenta, fmt("%s\x1f%s", k, (char *)*f)) < n) mapa_poner(&forma, k, (intptr_t)g->artista);
  }
  for (size_t i = 0; i < forma.cap; i++)
    if (forma.clave[i]) mapa_poner(&b->artistas, forma.clave[i], forma.valor[i]);
  for (size_t i = 0; i < b->g.n; i++) {
    Grupo *g = &b->g.v[i];
    if (g->res != E_ORDENADA || g->varios || g->fijo) continue;
    intptr_t *p = mapa_buscar(&b->artistas, clave_artista(g->artista));
    if (p) g->artista = (char *)*p;
  }
  mapa_liberar(&cuenta); mapa_liberar(&forma);
}

/* El mismo album en dos carpetas, una con anio y otra sin el, es un solo album. */
static void unificar_albumes(Biblioteca *b) {
  Mapa alb = {0};
#define CLAVE_ALBUM(g) fmt("%s\x1f%s", clave_o_vacia((g)->artista), clave_album((g)->album))
  for (size_t i = 0; i < b->g.n; i++) {
    Grupo *g = &b->g.v[i];
    if (g->res != E_ORDENADA || g->suelta || !g->album) continue;
    char *k = CLAVE_ALBUM(g);
    intptr_t *p = mapa_buscar(&alb, k);
    if (!p || (!((Grupo *)*p)->anio && g->anio)) mapa_poner(&alb, k, (intptr_t)g);
  }
  for (size_t i = 0; i < b->g.n; i++) {
    Grupo *g = &b->g.v[i];
    if (g->res != E_ORDENADA || g->suelta || g->fijo || !g->album) continue;
    const Grupo *r = (Grupo *)*mapa_buscar(&alb, CLAVE_ALBUM(g));
    if (r == g || (g->anio && g->anio != r->anio)) continue;
    g->album = r->album; g->anio = r->anio;
    if (r->discos > g->discos) g->discos = r->discos;
  }
  mapa_liberar(&alb);
}

void resolver(Biblioteca *b) {
  for (size_t i = 0; i < b->g.n; i++) resolver_grupo(b, &b->g.v[i]);
  unificar_artistas(b);
  unificar_albumes(b);
}
