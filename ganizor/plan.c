/* Calcula a donde va cada archivo. No toca el disco: solo consulta. */
#include "comun.h"
#include <stdlib.h>
#include <string.h>

static char *origen_abs(const Biblioteca *b, const char *dir, const char *nombre) {
  return *dir ? fmt("%s/%s/%s", b->op.raiz, dir, nombre) : fmt("%s/%s", b->op.raiz, nombre);
}
static bool sin_perdida(const char *e) {
  static const char *const L[] = { ".flac", ".wav", ".aif", ".aiff", ".ape", ".wv", ".tta", ".dsf", ".dff", ".alac", NULL };
  for (int i = 0; L[i]; i++) if (!strcmp(e, L[i])) return true;
  return false;
}
/* Nombre final sin extension: "01 - Titulo", "2-01 - Titulo" o "01 - Artista - Titulo". */
static char *nombre_final(const Grupo *g, const Cancion *c) {
  if (c->fija) return dup_n(c->nombre, strlen(c->nombre) - strlen(c->ext));
  char *t = c->n_titulo;
  if (g->varios && c->n_artista) t = fmt("%s - %s", c->n_artista, t);
  if (c->n_pista) {
    int d = c->n_disco ? c->n_disco : 1;
    t = g->discos > 1 ? fmt("%d-%02d - %s", d, c->n_pista, t) : fmt("%02d - %s", c->n_pista, t);
  }
  return sanear(t, 200);
}

typedef struct { int i, orden; bool fijo, lossless; size_t en_sitio; double tasa; } Turno;
static int por_turno(const void *a, const void *b) {
  const Turno *x = a, *y = b;
  if (x->fijo != y->fijo) return x->fijo ? -1 : 1;
  if (x->lossless != y->lossless) return x->lossless ? -1 : 1;
  if (x->en_sitio != y->en_sitio) return x->en_sitio > y->en_sitio ? -1 : 1;
  if (x->tasa != y->tasa) return x->tasa > y->tasa ? -1 : 1;
  return x->orden - y->orden;
}

typedef struct { Mapa usados; } Reserva;
static bool libre(Reserva *r, const char *ruta) { return !mapa_buscar(&r->usados, caso_minimo(ruta)); }
static void ocupar(Reserva *r, const char *ruta) { mapa_poner(&r->usados, caso_minimo(ruta), 1); }

/* Primer nombre libre en el plan y en el disco: "nombre", "nombre (2)", ... */
static char *nombre_libre(Reserva *r, const char *dir, const char *nombre, const char *propio) {
  const char *p = strrchr(nombre, '.');
  if (!p || p == nombre) p = nombre + strlen(nombre);
  for (int i = 1;; i++) {
    char *x = i == 1 ? fmt("%s/%s", dir, nombre) : fmt("%s/%s (%d)%s", dir, dup_n(nombre, (size_t)(p - nombre)), i, p);
    if (!strcmp(x, propio) || (libre(r, x) && estado_ruta(x).tipo == T_NADA)) { ocupar(r, x); return x; }
  }
}

static void a_manual(Biblioteca *b, Reserva *r, Cancion *c) {
  c->res = E_MANUAL;
  char *de = origen_abs(b, c->dir, c->nombre);
  const char *ult = strrchr(c->dir, '/') ? strrchr(c->dir, '/') + 1 : c->dir;
  if (igual_sin_caso(ult, CARPETA_MANUAL)) { c->destino = NULL; return; }    /* ya estaba alli */
  char *dir = *c->dir ? fmt("%s/%s/" CARPETA_MANUAL, b->op.raiz, c->dir) : fmt("%s/" CARPETA_MANUAL, b->op.raiz);
  c->destino = nombre_libre(r, dir, c->nombre, de);
}

static void mover(Plan *p, char *de, char *a) {
  if (!strcmp(de, a)) return;
  Movimiento m = { .de = de, .a = a };
  VEC_PUSH(*p, m);
}

#define VARIOS_DESTINOS ((intptr_t)-1)
static void destino_carpeta(Mapa *m, const char *dir, char *dest) {
  intptr_t *p = mapa_buscar(m, dir);
  if (!p) mapa_poner(m, dir, (intptr_t)dest);
  else if (*p != VARIOS_DESTINOS && strcmp((char *)*p, dest)) *p = VARIOS_DESTINOS;
}
static bool carpeta_de_arte(const char *n) {
  char *k = plegar(n);
  static const char *const A[] = { "scans", "scan", "artwork", "art", "covers", "cover", "booklet", "caratulas", "caratula",
    "portadas", "portada", "logs", "images", "imagenes", "extras", "folder", NULL };
  for (int i = 0; A[i]; i++) if (!strcmp(k, A[i])) return true;
  return false;
}

void planear(Biblioteca *b, Plan *p) {
  Reserva r = {0};
  Mapa origen = {0}, origen_min = {0};
  for (size_t i = 0; i < b->c.n; i++) {
    char *o = origen_abs(b, b->c.v[i].dir, b->c.v[i].nombre);
    mapa_poner(&origen, o, (intptr_t)i); mapa_poner(&origen_min, caso_minimo(o), (intptr_t)i);
  }
  /* 1. Carpeta de cada album y orden de prioridad ante repetidos. */
  Turno *t = calloc(b->g.n + 1, sizeof *t);
  if (!t) fatal("memoria insuficiente");
  size_t nt = 0;
  Mapa carpetas = {0};                       /* una sola escritura por carpeta, sin variar mayusculas */
  for (size_t i = 0; i < b->g.n; i++) {
    Grupo *g = &b->g.v[i];
    if (g->res != E_ORDENADA) continue;
    char *d = fmt("%s/%s/%s", b->op.destino, sanear(g->artista, 180),
                  sanear(g->anio ? fmt("%s (%d)", sanear(g->album, 180), g->anio) : g->album, 200));
    intptr_t *x = mapa_buscar(&carpetas, caso_minimo(d));
    if (g->fijo) d = fmt("%s/%s", b->op.raiz, g->dir);
    else if (x) d = (char *)*x; else mapa_poner(&carpetas, caso_minimo(d), (intptr_t)d);
    g->dir_destino = d;
    Turno u = { .fijo = g->fijo, .i = (int)i, .orden = (int)i };
    size_t sp = 0;
    for (size_t j = 0; j < g->n; j++) {
      Cancion *c = &b->c.v[g->canciones[j]];
      sp += sin_perdida(c->ext); u.tasa += c->tasa;
      if (!strcmp(origen_abs(b, c->dir, ""), fmt("%s/", d))) u.en_sitio++;
    }
    u.lossless = sp * 2 > g->n; u.tasa /= (double)g->n;
    t[nt++] = u;
  }
  if (nt) qsort(t, nt, sizeof *t, por_turno);

  /* 2. Nombre de cada cancion; los repetidos se detectan sin importar la extension. */
  Mapa pistas = {0};
  for (size_t i = 0; i < nt; i++) {
    Grupo *g = &b->g.v[t[i].i];
    bool choca = false;
    const char *ext = b->c.v[g->canciones[0]].ext;
    for (size_t j = 0; j < g->n && !choca; j++) {
      Cancion *c = &b->c.v[g->canciones[j]];
      if (c->res == E_MANUAL) continue;
      intptr_t *o = mapa_buscar(&pistas, caso_minimo(fmt("%s/%s", g->dir_destino, nombre_final(g, c))));
      if (o && strcmp(b->c.v[*o].ext, c->ext)) { choca = true; ext = c->ext; }
    }
    if (choca && !g->fijo) {                              /* mismo album en otro formato: carpeta hermana */
      char *e = dup_txt(ext + 1);
      for (char *q = e; *q; q++) if (*q >= 'a' && *q <= 'z') *q -= 32;
      g->dir_destino = fmt("%s [%s]", g->dir_destino, e);
    }
    for (int v = 0; v < 2; v++) for (size_t j = 0; j < g->n; j++) {   /* primero las que ya estan en su sitio */
      Cancion *c = &b->c.v[g->canciones[j]];
      if (c->res == E_MANUAL || c->destino) continue;
      char *base = fmt("%s/%s", g->dir_destino, nombre_final(g, c)), *k = caso_minimo(base);
      char *dst = fmt("%s%s", base, c->ext);
      if (!v && strcmp(dst, origen_abs(b, c->dir, c->nombre))) continue;
      intptr_t *o = mapa_buscar(&pistas, k);
      if (o) {
        c->res = E_MANUAL;
        c->motivo = fmt("posible repetida de: %s", origen_abs(b, b->c.v[*o].dir, b->c.v[*o].nombre));
        continue;
      }
      mapa_poner(&pistas, k, g->canciones[j]);
      c->destino = dst;
    }
  }
  /* 3. Nada puede caer sobre un archivo que ya existe y no se va a mover. */
  for (size_t i = 0; i < b->c.n; i++) {
    Cancion *c = &b->c.v[i];
    if (!c->destino) continue;
    char *yo = origen_abs(b, c->dir, c->nombre);
    if (!strcmp(yo, c->destino) || !strcmp(caso_minimo(yo), caso_minimo(c->destino)) || estado_ruta(c->destino).tipo == T_NADA) {
      ocupar(&r, c->destino); continue;
    }
    intptr_t *o = mapa_buscar(&origen, c->destino);
    if (!o) o = mapa_buscar(&origen_min, caso_minimo(c->destino));
    const Cancion *x = o ? &b->c.v[*o] : NULL;
    bool se_va = x && (x->res == E_MANUAL || (x->destino && strcmp(x->destino, c->destino)));
    if (se_va) { ocupar(&r, c->destino); continue; }
    c->motivo = "en el destino ya existe otro archivo con ese nombre"; c->res = E_MANUAL; c->destino = NULL;
  }
  for (size_t i = 0; i < b->c.n; i++) if (b->c.v[i].res == E_MANUAL) a_manual(b, &r, &b->c.v[i]);

  for (size_t i = 0; i < b->c.n; i++)
    if (b->c.v[i].destino) mover(p, origen_abs(b, b->c.v[i].dir, b->c.v[i].nombre), b->c.v[i].destino);

  /* 4. Archivos acompanantes: letras y hojas siguen a su cancion; imagenes y notas, a su album. */
  Mapa raices = {0}, por_dir = {0};
  for (size_t i = 0; i < b->c.n; i++) {
    Cancion *c = &b->c.v[i];
    char *k = fmt("%s/%s", c->dir, dup_n(c->nombre, strlen(c->nombre) - strlen(c->ext)));
    if (!mapa_buscar(&raices, k)) mapa_poner(&raices, k, (intptr_t)i);
  }
  for (size_t i = 0; i < b->g.n; i++) {
    Grupo *g = &b->g.v[i];
    if (!g->dir_destino) continue;
    bool alguna = false;
    for (size_t j = 0; j < g->n; j++) if (b->c.v[g->canciones[j]].destino && b->c.v[g->canciones[j]].res != E_MANUAL) {
      alguna = true; destino_carpeta(&por_dir, b->c.v[g->canciones[j]].dir, g->dir_destino);
    }
    if (alguna) destino_carpeta(&por_dir, g->dir, g->dir_destino);
  }
  for (size_t i = 0; i < b->otros.n; i++) {
    Otro *o = &b->otros.v[i];
    char *de = origen_abs(b, o->dir, o->nombre), *corte = dup_txt(o->nombre), *q;
    const Cancion *c = NULL;
    while (!c && (q = strrchr(corte, '.')) && q != corte) {
      *q = 0;
      intptr_t *x = mapa_buscar(&raices, fmt("%s/%s", o->dir, corte));
      if (x) c = &b->c.v[*x];
    }
    if (c) {
      if (!c->destino) continue;
      char *d = ruta_padre(c->destino), *cola = o->nombre + strlen(corte), *n;
      if (c->res == E_MANUAL) n = o->nombre;
      else { char *f = strrchr(c->destino, '/') + 1; n = fmt("%s%s", dup_n(f, strlen(f) - strlen(c->ext)), cola); }
      if (strcmp(fmt("%s/%s", d, n), de)) mover(p, de, nombre_libre(&r, d, n, de));
      continue;
    }
    if (!*o->dir) continue;                            /* lo suelto en la raiz se queda */
    char *dir = o->dir, *sub = dup_txt("");
    intptr_t *x = mapa_buscar(&por_dir, dir);
    const char *ult = strrchr(dir, '/') ? strrchr(dir, '/') + 1 : NULL;
    if (!x && ult && carpeta_de_arte(ult)) { sub = fmt("/%s", ult); dir = ruta_padre(dir); x = mapa_buscar(&por_dir, dir); }
    if (!x || *x == VARIOS_DESTINOS || !*(char *)*x || !*dir) continue;
    char *d = fmt("%s%s", (char *)*x, sub);
    if (strcmp(fmt("%s/%s", d, o->nombre), de)) mover(p, de, nombre_libre(&r, d, o->nombre, de));
  }
  mapa_liberar(&origen); mapa_liberar(&origen_min); mapa_liberar(&pistas); mapa_liberar(&raices);
  mapa_liberar(&por_dir); mapa_liberar(&carpetas); mapa_liberar(&r.usados);
  free(t);
}

static void campo(FILE *f, const char *s, char fin) {
  fputc('"', f);
  for (; s && *s; s++) { if (*s == '"') fputc('"', f); fputc(*s, f); }
  fputc('"', f); fputc(fin, f);
}
char *escribir_reporte(const Biblioteca *b, const Plan *p, const char *sello) {
  char *ruta = fmt("%s/reporte-%s.csv", carpeta_datos(), sello);
  FILE *f = fopen(ruta, "wb");
  if (!f) { aviso("no se pudo escribir el reporte %s", ruta); return NULL; }
  static const char *const N[] = { "sin procesar", "ordenada", "requiere organización manual" };
  fputs("estado,motivo,origen,destino,artista del álbum,álbum,artista,título\n", f);
  int *de = calloc(b->c.n + 1, sizeof *de);
  if (!de) fatal("memoria insuficiente");
  for (size_t i = 0; i < b->g.n; i++) for (size_t j = 0; j < b->g.v[i].n; j++) de[b->g.v[i].canciones[j]] = (int)i + 1;
  Mapa canciones = {0};
  for (size_t i = 0; i < b->c.n; i++) {
    const Cancion *c = &b->c.v[i];
    const Grupo *g = de[i] ? &b->g.v[de[i] - 1] : NULL;
    char *o = origen_abs(b, c->dir, c->nombre);
    mapa_poner(&canciones, o, 1);
    campo(f, N[c->res], ','); campo(f, c->motivo, ','); campo(f, o, ','); campo(f, c->destino ? c->destino : o, ',');
    campo(f, g ? g->artista : "", ','); campo(f, g ? g->album : "", ',');
    campo(f, c->n_artista ? c->n_artista : c->artista, ','); campo(f, c->n_titulo ? c->n_titulo : c->titulo, '\n');
  }
  for (size_t i = 0; i < p->n; i++) if (!mapa_buscar(&canciones, p->v[i].de)) {
    campo(f, "archivo acompañante", ','); campo(f, "", ','); campo(f, p->v[i].de, ','); campo(f, p->v[i].a, ',');
    fputs("\"\",\"\",\"\",\"\"\n", f);
  }
  mapa_liberar(&canciones); free(de);
  bool mal = ferror(f);
  if (fclose(f) || mal) { aviso("el reporte quedó incompleto"); return NULL; }
  return ruta;
}
