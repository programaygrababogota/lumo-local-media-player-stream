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
  if (!b->op.mover) {                                     /* solo etiquetas: cada archivo en su sitio */
    for (size_t i = 0; i < b->g.n; i++) {
      Grupo *g = &b->g.v[i];
      if (g->res != E_ORDENADA) continue;
      g->dir_destino = fmt("%s/%s", b->op.raiz, g->dir);
      for (size_t j = 0; j < g->n; j++) { Cancion *c = &b->c.v[g->canciones[j]]; if (c->res == E_ORDENADA) c->destino = origen_abs(b, c->dir, c->nombre); }
    }
    return;
  }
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
    char *d = fmt("%s/%s/%s", b->op.raiz, sanear(g->artista, 180),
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
  for (size_t i = 0; i < nt; i++) {                       /* una suelta que ya esta en su sitio no cede el nombre */
    Grupo *g = &b->g.v[t[i].i];
    if (!g->suelta) continue;
    Cancion *c = &b->c.v[g->canciones[0]];
    if (c->res == E_MANUAL) continue;
    char *base = fmt("%s/%s", g->dir_destino, nombre_final(g, c)), *dst = fmt("%s%s", base, c->ext);
    if (strcmp(dst, origen_abs(b, c->dir, c->nombre)) || mapa_buscar(&pistas, caso_minimo(base))) continue;
    mapa_poner(&pistas, caso_minimo(base), g->canciones[0]); c->destino = dst;
  }
  for (size_t i = 0; i < nt; i++) {
    Grupo *g = &b->g.v[t[i].i];
    bool choca = false;
    const char *ext = b->c.v[g->canciones[0]].ext;
    for (size_t j = 0; j < g->n && !choca && !g->suelta; j++) {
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
      if (o) {                                            /* mismo nombre: se reune al lado, con un numero */
        c->motivo = fmt("posible repetida de: %s", origen_abs(b, b->c.v[*o].dir, b->c.v[*o].nombre));
        char *yo = origen_abs(b, c->dir, c->nombre);
        for (int n = 2;; n++) {
          char *otro = fmt("%s (%d)", base, n);
          k = caso_minimo(otro); dst = fmt("%s%s", otro, c->ext);
          if (!mapa_buscar(&pistas, k) && (!strcmp(dst, yo) || estado_ruta(dst).tipo == T_NADA)) break;
        }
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
    c->motivo = "en el destino ya existe otro archivo con ese nombre";
    c->destino = nombre_libre(&r, ruta_padre(c->destino), strrchr(c->destino, '/') + 1, yo);
  }
  for (size_t i = 0; i < b->c.n; i++) if (b->c.v[i].res == E_MANUAL) b->c.v[i].destino = NULL;   /* lo dudoso se queda donde esta */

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
static FILE *abrir_reporte(const char *nombre, const char *sello, char **ruta) {
  *ruta = fmt("%s/%s-%s.csv", carpeta_datos(), nombre, sello);
  FILE *f = fopen(*ruta, "wb");
  if (!f) { aviso("no se pudo escribir el reporte %s", *ruta); *ruta = NULL; }
  return f;
}
static void cerrar_reporte(FILE *f, char **ruta) {
  bool mal = ferror(f);
  if (fclose(f) || mal) { aviso("un reporte quedó incompleto"); *ruta = NULL; }
}
static char *legible(const char *s) {                     /* valores multiples como "A; B" */
  char *r = dup_txt("");
  for (const char *p = s ? s : ""; *p;) { size_t n = strcspn(p, "\x1f"); r = fmt("%s%s%s", r, *r ? "; " : "", dup_n(p, n)); p += n; if (*p) p++; }
  return r;
}
typedef struct { char *antes, *despues; Mapa colab; VEC(char *) nombres; int canciones, ultima; const char *duda, *duda_nombre; } Cambio;
static int por_cantidad(const void *a, const void *b) {
  const Cambio *x = *(Cambio *const *)a, *y = *(Cambio *const *)b;
  if (!x->duda != !y->duda) return x->duda ? -1 : 1;       /* lo que pide una decision, primero */
  return x->canciones != y->canciones ? y->canciones - x->canciones : strcmp(x->antes, y->antes);
}
/* Dos reportes: los nombres de artista que cambian y las canciones que cambian. */
Resumen escribir_reportes(const Biblioteca *b, const Plan *p, const char *sello) {
  Resumen r = {0};
  FILE *f = abrir_reporte("canciones", sello, &r.canciones);
  if (f) fputs("estado,motivo,origen,destino,artista antes,artista,colaboradores,álbum antes,álbum,título antes,título\n", f);
  int *de = calloc(b->c.n + 1, sizeof *de);
  if (!de) fatal("memoria insuficiente");
  for (size_t i = 0; i < b->g.n; i++) for (size_t j = 0; j < b->g.v[i].n; j++) de[b->g.v[i].canciones[j]] = (int)i + 1;
  Mapa canciones = {0}, antes = {0}, despues = {0}, pares = {0};
  VEC(Cambio *) v = {0};
  for (size_t i = 0; i < b->c.n; i++) {
    const Cancion *c = &b->c.v[i];
    const Grupo *g = de[i] ? &b->g.v[de[i] - 1] : NULL;
    char *o = origen_abs(b, c->dir, c->nombre);
    mapa_poner(&canciones, o, 1);
    const char *oa = legible(c->o_artista), *oaa = legible(c->o_artista_album);
    Par pares_[8]; size_t n = g ? etiquetas_deseadas(c, g, pares_) : 0;
    bool movida = c->destino && strcmp(c->destino, o), manual = c->res == E_MANUAL;
    if (*oa || *oaa) mapa_poner(&antes, *oaa ? oaa : oa, 1);
    if (*oa || *oaa) mapa_poner(&despues, manual || !g || c->fija ? (*oaa ? oaa : oa) : g->artista, 1);
    if (manual) r.revisar++; else if (n || movida) r.corregidas++;
    if (f && (manual || n || movida || c->motivo)) {
      campo(f, manual ? "por revisar" : n ? movida ? "corregida y movida" : "corregida" : movida ? "movida" : "sin cambios", ',');
      campo(f, c->motivo, ','); campo(f, o, ','); campo(f, c->destino ? c->destino : o, ',');
      campo(f, oa, ','); campo(f, manual ? oa : c->n_artista ? c->n_artista : c->artista, ','); campo(f, manual ? "" : legible(c->colaboradores), ',');
      campo(f, legible(c->o_album), ','); campo(f, manual ? legible(c->o_album) : g && !g->suelta ? g->album : "", ',');
      campo(f, legible(c->o_titulo), ','); campo(f, manual ? legible(c->o_titulo) : c->n_titulo ? c->n_titulo : c->titulo, '\n');
    }
    if (manual || !g || c->fija) continue;
    for (int k = 0; k < 2; k++) {                          /* nombre en la cancion y nombre en el album */
      const char *x = k ? oaa : oa, *y = k ? g->artista : c->n_artista;
      if (!*x || (!strcmp(x, y) && !c->duda) || (k && es_varios(x) && g->varios)) continue;
      char *kp = fmt("%s\x1f%s", x, y);
      intptr_t *q = mapa_buscar(&pares, kp);
      Cambio *m = q ? (Cambio *)*q : NULL;
      if (!m) { m = mem(sizeof *m); *m = (Cambio){ .antes = dup_txt(x), .despues = dup_txt(y), .ultima = -1 }; mapa_poner(&pares, kp, (intptr_t)m); VEC_PUSH(v, m); }
      if (c->duda) { m->duda = c->duda; m->duda_nombre = c->duda_nombre; }
      if (m->ultima == (int)i) continue;
      m->ultima = (int)i; m->canciones++;
      for (const char *s = c->colaboradores; s && *s;) {
        size_t l = strcspn(s, "\x1f"); char *w = dup_n(s, l);
        if (contiene_sin_caso(plegar(x), plegar(w)) && !mapa_buscar(&m->colab, w)) { mapa_poner(&m->colab, w, 1); VEC_PUSH(m->nombres, w); }
        s += l; if (*s) s++;
      }
    }
  }
  if (f) {
    for (size_t i = 0; i < p->n; i++) if (!mapa_buscar(&canciones, p->v[i].de)) {
      campo(f, "archivo acompañante", ','); campo(f, "", ','); campo(f, p->v[i].de, ','); campo(f, p->v[i].a, ',');
      fputs("\"\",\"\",\"\",\"\",\"\",\"\",\"\"\n", f);
    }
    cerrar_reporte(f, &r.canciones);
  }
  if (v.n) qsort(v.v, v.n, sizeof *v.v, por_cantidad);
  f = abrir_reporte("artistas", sello, &r.artistas);
  if (f) fputs("estado,nombre anterior,artista,colaboradores,canciones,motivo,nombre por decidir\n", f);
  for (size_t i = 0; i < v.n; i++) {
    Cambio *m = v.v[i];
    if (f) {
      char *l = dup_txt("");
      for (size_t j = 0; j < m->nombres.n; j++) l = fmt("%s%s%s", l, j ? "; " : "", m->nombres.v[j]);
      campo(f, m->duda ? "por decidir" : *l ? "separado" : "unido", ',');
      campo(f, m->antes, ','); campo(f, m->despues, ','); campo(f, l, ','); campo(f, fmt("%d", m->canciones), ','); campo(f, m->duda, ','); campo(f, m->duda ? m->duda_nombre : m->antes, '\n');
    }
    free(m->nombres.v); mapa_liberar(&m->colab);
  }
  if (f) cerrar_reporte(f, &r.artistas);
  r.antes = antes.n; r.despues = despues.n;
  free(v.v); free(de); mapa_liberar(&canciones); mapa_liberar(&antes); mapa_liberar(&despues); mapa_liberar(&pares);
  return r;
}
