/* Mueve archivos con un registro previo que permite deshacer. Nunca borra. */
#include "comun.h"
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void escapado(FILE *o, const char *s) {
  for (; *s; s++) switch (*s) {
    case '\\': fputs("\\\\", o); break;
    case '\t': fputs("\\t", o); break;
    case '\n': fputs("\\n", o); break;
    case '\r': fputs("\\r", o); break;
    default: fputc(*s, o);
  }
}
static char *sin_escape(const char *s) {
  char *r = mem(strlen(s) + 1), *p = r;
  for (; *s; s++) {
    if (*s == '\\' && s[1]) { s++; *p++ = *s == 't' ? '\t' : *s == 'n' ? '\n' : *s == 'r' ? '\r' : *s; }
    else *p++ = *s;
  }
  return r;
}

/* Primero se guarda el plan completo en disco; solo despues se mueve algo. */
static bool anotar_plan(Sesion *s, const Plan *p) {
  for (size_t i = 0; i < p->n; i++) {
    fprintf(s->f, "P\t%zu\t", s->base + i); escapado(s->f, p->v[i].de);
    fputc('\t', s->f); escapado(s->f, p->v[i].a); fputc('\n', s->f);
  }
  return !ferror(s->f) && !sincronizar(s->f);
}

static void ejecutar(Sesion *s, Plan *p) {
  if (!p->n) return;
  if (!anotar_plan(s, p)) fatal("no se pudo guardar el registro de movimientos; no se movió nada más");
  Mapa ocupa = {0};                                   /* origen -> movimiento pendiente */
  for (size_t i = 0; i < p->n; i++) mapa_poner(&ocupa, p->v[i].de, (intptr_t)i);
  size_t *cola = calloc(p->n, sizeof *cola), n = p->n, vueltas = 0;
  if (!cola) fatal("memoria insuficiente");
  for (size_t i = 0; i < n; i++) cola[i] = i;
  while (n && !g_interrumpido) {
    size_t quedan = 0; bool avance = false;
    for (size_t k = 0; k < n; k++) {
      size_t i = cola[k]; Movimiento *m = &p->v[i];
      if (g_interrumpido) { cola[quedan++] = i; continue; }
      intptr_t *q = mapa_buscar(&ocupa, m->a);
      if (q && *q >= 0 && (size_t)*q != i) { cola[quedan++] = i; continue; }   /* su lugar aun esta ocupado */
      avance = true;
      const char *de = m->temporal ? m->temporal : m->de;
      int e = estado_ruta(de).tipo == T_NADA ? ENOENT : crear_carpetas(ruta_padre(m->a));
      if (!e) e = mover_sin_reemplazar(de, m->a);
      mapa_poner(&ocupa, m->de, -1);
      if (e) {
        s->errores++;
        aviso("no se movió %s: %s", de, e == EEXIST ? "el destino ya existe" : e == EXDEV ? "el destino está en otro disco o subvolumen" : strerror(e));
        if (e == ENOSPC || e == EROFS) { aviso("se detiene: el disco no admite más cambios"); n = 0; quedan = 0; goto fin; }
        continue;
      }
      m->hecho = true; s->hechos++;
      fprintf(s->f, "H\t%zu\n", s->base + i); fflush(s->f);
      if (s->hechos % 100 == 0) progreso("Moviendo: %d de %zu", s->hechos, p->n);
    }
    n = quedan;
    if (!avance && n) {                               /* ciclo: A va al sitio de B y B al de A */
      Movimiento *m = &p->v[cola[0]];
      char *t = NULL;
      for (int j = 0; !t || estado_ruta(t).tipo != T_NADA; j++) t = fmt("%s.%s-%zu-%d", m->de, PROGRAMA, vueltas, j);
      vueltas++;
      fprintf(s->f, "T\t%zu\t", s->base + cola[0]); escapado(s->f, t); fputc('\n', s->f); fflush(s->f);
      int e = mover_sin_reemplazar(m->de, t);
      if (e) { s->errores++; aviso("no se movió %s: %s", m->de, strerror(e)); cola[0] = cola[--n]; }
      else m->temporal = t;
      mapa_poner(&ocupa, m->de, -1);
    }
  }
  /* Interrupcion en medio de un ciclo: lo que quedo con nombre temporal vuelve a su sitio. */
  for (size_t i = 0; i < p->n; i++) if (p->v[i].temporal && !p->v[i].hecho)
    if (mover_sin_reemplazar(p->v[i].temporal, p->v[i].de)) aviso("quedó con nombre temporal: %s", p->v[i].temporal);
fin:
  progreso_fin();
  s->base += p->n;
  free(cola); mapa_liberar(&ocupa);
}

void sesion_abrir(Sesion *s, const char *sello, const char *tipo) {
  *s = (Sesion){0};
  int64_t libre = espacio_libre(carpeta_datos());
  if (libre >= 0 && libre < (int64_t)(50u << 20)) fatal("queda muy poco espacio en %s para guardar el registro", carpeta_datos());
  char *r = NULL;
  for (int i = 0; i < 100 && !s->f; i++) {
    r = i ? fmt("%s/registro-%s-%d.txt", carpeta_datos(), sello, i) : fmt("%s/registro-%s.txt", carpeta_datos(), sello);
    s->f = crear_exclusivo(r);
  }
  if (!s->f) fatal("no se pudo crear el registro de movimientos en %s", carpeta_datos());
  fprintf(s->f, "V\t1\t%s\n", tipo);
  s->ruta = r;
}
void sesion_cerrar(Sesion *s) {
  if (sincronizar(s->f)) aviso("el registro %s pudo quedar incompleto", s->ruta);
  fclose(s->f);
  sincronizar_disco();
}

/* ---- etiquetas ---- */
static void actualizar_etiquetas(Biblioteca *b, Sesion *s, const Mapa *movidas) {
  int n = 0;
  for (size_t i = 0; i < b->g.n && !g_interrumpido; i++) {
    Grupo *g = &b->g.v[i];
    for (size_t j = 0; g->dir_destino && j < g->n && !g_interrumpido; j++) {
      Cancion *c = &b->c.v[g->canciones[j]];
      if (!c->destino || mapa_buscar(movidas, c->destino)) continue;
      Par p[8]; size_t np = etiquetas_deseadas(c, g, p);
      if (!np) continue;
      int64_t libre = espacio_libre(g->dir_destino);
      if (libre >= 0 && libre - c->tam < b->op.reserva) { aviso("se detiene la corrección de etiquetas para conservar la reserva de espacio"); return; }
      int e = escribir_etiquetas(c->destino, p, np, s->f);
      if (e < 0) { s->errores++; aviso("no se pudieron escribir las etiquetas de %s", c->destino); }
      else if (e) n++;
      if (n % 20 == 0) progreso("Canciones corregidas: %d", n);
    }
  }
  progreso_fin();
  printf("Canciones con etiquetas corregidas: %d.\n", n);
}

/* ---- carpetas vacias ---- */
static bool vacias(const char *raiz, const char *rel, Plan *p) {   /* true si no contiene nada */
  char *abs = *rel ? fmt("%s/%s", raiz, rel) : dup_txt(raiz);
  DIR *d = opendir(abs);
  if (!d) return false;
  bool vacia = true; size_t antes = p->n;
  struct dirent *e;
  VEC(char *) subs = {0};
  while ((e = readdir(d))) {
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    char *r = *rel ? fmt("%s/%s", rel, e->d_name) : dup_txt(e->d_name);
    static const char *const BASURA[] = { ".directory", ".DS_Store", "Thumbs.db", "desktop.ini", NULL };
    bool sobra = false;                               /* archivos que crean los exploradores: viajan con su carpeta */
    for (int i = 0; BASURA[i]; i++) if (igual_sin_caso(e->d_name, BASURA[i])) sobra = true;
    if (sobra) continue;
    if (e->d_name[0] == '.' || estado_ruta(fmt("%s/%s", raiz, r)).tipo != T_CARPETA ||
        (!*rel && !strcmp(e->d_name, CARPETA_VACIAS))) vacia = false;
    else VEC_PUSH(subs, r);
  }
  closedir(d);
  for (size_t i = 0; i < subs.n; i++) if (!vacias(raiz, subs.v[i], p)) vacia = false;
  free(subs.v);
  if (vacia && *rel) {                               /* se mueve entera, no hija por hija */
    p->n = antes;
    char *a = fmt("%s/" CARPETA_VACIAS "/%s", raiz, rel), *q = a;
    for (int i = 2; estado_ruta(q).tipo != T_NADA; i++) q = fmt("%s (%d)", a, i);
    Movimiento m = { .de = abs, .a = q };
    VEC_PUSH(*p, m);
  }
  return vacia;
}

void aplicar(Biblioteca *b, Plan *p, Sesion *s) {
  int antes = s->hechos;
  ejecutar(s, p);
  printf("Archivos movidos: %d de %zu.\n", s->hechos - antes, p->n);
  fflush(stdout);
  if (!g_interrumpido) {
    Mapa fallidas = {0};
    for (size_t i = 0; i < p->n; i++) if (!p->v[i].hecho) mapa_poner(&fallidas, p->v[i].a, 1);
    actualizar_etiquetas(b, s, &fallidas);
    mapa_liberar(&fallidas);
  }
  fflush(stdout);
}
void agrupar_vacias(const char *raiz, Sesion *s) {
  Plan v = {0}; int antes = s->hechos;
  vacias(raiz, "", &v);
  ejecutar(s, &v);
  printf("Carpetas que quedaron vacías, reunidas en \"" CARPETA_VACIAS "\": %d.\n", s->hechos - antes);
  free(v.v);
}
static char *ultimo_registro(void) {
  const char *carpeta = carpeta_datos(); char *mejor = NULL;
  DIR *d = opendir(carpeta);
  struct dirent *e;
  while (d && (e = readdir(d))) {
    if (strncmp(e->d_name, "registro-", 9)) continue;
    char *r = fmt("%s/%s", carpeta, e->d_name);
    FILE *f = fopen(r, "rb"); char l[64] = "";
    bool sirve = f && fgets(l, sizeof l, f) && strstr(l, "corregir");
    if (f) {
      int c, ini = 1; bool cambios = false;          /* una linea "D" indica que ya se deshizo */
      while ((c = fgetc(f)) != EOF) {
        if (ini && c == 'D') sirve = false;
        if (ini && (c == 'H' || c == 'E' || c == 'T')) cambios = true;
        ini = c == '\n';
      }
      if (!cambios) sirve = false;                    /* una pasada que no movio nada */
      fclose(f);
    }
    if (sirve && (!mejor || estado_ruta(r).mod > estado_ruta(mejor).mod ||
        (estado_ruta(r).mod == estado_ruta(mejor).mod && strcmp(r, mejor) > 0))) mejor = r;
  }
  if (d) closedir(d);
  return mejor;
}
int deshacer(const char *registro, bool sin_preguntar) {
  char *reg = registro ? dup_txt(registro) : ultimo_registro();
  if (!reg) fatal("no hay ningún registro por deshacer");
  FILE *f = fopen(reg, "rb");
  if (!f) fatal("no se pudo abrir %s: %s", reg, strerror(errno));
  Plan p = {0};
  VEC(char *) et = {0};
  char *l = NULL; size_t cap = 0, n = 0; int c; bool cabecera = false;
  do {
    c = fgetc(f);
    if (n + 2 > cap) { cap = cap ? cap * 2 : 4096; l = realloc(l, cap); if (!l) fatal("memoria insuficiente"); }
    if (c != '\n' && c != EOF) { l[n++] = (char)c; continue; }
    l[n] = 0;
    if (c == EOF) break;                              /* una linea cortada no se usa */
    if (!cabecera) { if (strncmp(l, "V\t1\t", 4)) fatal("%s no es un registro de " PROGRAMA, reg); cabecera = true; }
    else if (l[0] == 'E') VEC_PUSH(et, dup_txt(l));
    else if (l[0] == 'P' || l[0] == 'H' || l[0] == 'T') {
      char *x = dup_txt(l) + 2, *t1 = strchr(x, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
      size_t i = strtoull(x, NULL, 10);
      if (l[0] == 'P' && t2 && i == p.n) {
        *t1 = *t2 = 0;
        Movimiento m = { .de = sin_escape(t1 + 1), .a = sin_escape(t2 + 1) };
        VEC_PUSH(p, m);
      } else if (l[0] == 'H' && i < p.n) p.v[i].hecho = true;
      else if (l[0] == 'T' && t1 && i < p.n) p.v[i].temporal = sin_escape(t1 + 1);
    }
    n = 0;
  } while (c != EOF);
  free(l); fclose(f);

  size_t van = 0, faltan = 0;
  for (size_t i = 0; i < p.n; i++) if (p.v[i].hecho) { van++; if (estado_ruta(p.v[i].a).tipo == T_NADA) faltan++; }
  if (van && faltan * 2 > van) fatal("la música cambió de lugar después de esta corrección. Si la ordenó con Ganizor, deshaga eso primero");
  if (!sin_preguntar && hay_persona()) {              /* evita deshacer por pegar varias ordenes juntas */
    printf("Se devolverán %zu archivos a su sitio y se restaurarán sus etiquetas, según %s.\nEscriba si y pulse Entrar para continuar: ", van, reg);
    fflush(stdout);
    char l[16] = "";
    if (!fgets(l, sizeof l, stdin) || (strncmp(l, "si", 2) && strncmp(l, "sí", 3))) {
      puts("No se deshizo nada."); free(p.v); free(et.v); return 1;
    }
  }
  Sesion s;
  time_t ahora = time(NULL); char sello[32];
  strftime(sello, sizeof sello, "%Y%m%d-%H%M%S", localtime(&ahora));
  sesion_abrir(&s, sello, "deshacer");
  int ne = 0;
  for (size_t i = et.n; i-- > 0 && !g_interrumpido;) {
    char *x = dup_txt(et.v[i]) + 2, *a = strchr(x, '\t'), *b = a ? strchr(a + 1, '\t') : NULL;
    if (!b) continue;
    *a = *b = 0;
    if (restaurar_etiqueta(sin_escape(x), a + 1, sin_escape(b + 1))) { s.errores++; aviso("no se restauró una etiqueta de %s", sin_escape(x)); }
    else ne++;
  }
  Plan inv = {0};
  for (size_t i = p.n; i-- > 0;) {
    Movimiento *m = &p.v[i], x = { .de = m->a, .a = m->de };
    if (!m->hecho) {                                  /* corte de energia: se decide por lo que hay en disco */
      bool falta = estado_ruta(m->de).tipo == T_NADA;
      if (falta && m->temporal && estado_ruta(m->temporal).tipo != T_NADA) x.de = m->temporal;
      else if (!falta || estado_ruta(m->a).tipo == T_NADA) continue;
    }
    VEC_PUSH(inv, x);
  }
  ejecutar(&s, &inv);
  printf("Archivos devueltos a su sitio original: %d de %zu.", s.hechos, inv.n);
  if (ne) printf(" Etiquetas restauradas: %d.", ne);
  puts("\nLas carpetas nuevas que queden vacías se conservan: el programa nunca borra.");
  if (!s.errores && !g_interrumpido) {
    FILE *w = fopen(reg, "ab");
    if (w) { fputs("D\n", w); fclose(w); }
  }
  sesion_cerrar(&s);
  free(p.v); free(inv.v); free(et.v);
  return s.errores ? 2 : 0;
}
