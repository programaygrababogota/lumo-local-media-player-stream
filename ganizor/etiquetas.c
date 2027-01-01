/* Lectura en paralelo y escritura opcional de etiquetas con TagLib. */
#include "comun.h"
#include <ctype.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <tag_c.h>

static char *propiedad(TagLib_File *f, const char *k) {
  char **v = taglib_property_get(f, k);
  char *r = v && v[0] && v[0][0] ? limpiar(v[0]) : NULL;
  if (v) taglib_property_free(v);
  return r && *r ? r : NULL;
}
static char *no_relleno(char *s) { return s && !es_relleno(s) ? s : NULL; }

/* ---- deduccion a partir de los nombres ---- */
static int prefijo_pista(const char *s, int *disco, const char **resto) {
  const char *p = s; int a = 0, na = 0, b = 0, nb = 0;
  while (isdigit((unsigned char)*p) && na < 4) { a = a * 10 + *p++ - '0'; na++; }
  if (!na || na > 3) return 0;
  if ((*p == '-' || *p == '.') && isdigit((unsigned char)p[1]) && na <= 2) {   /* "1-05 Titulo" */
    const char *q = p + 1;
    while (isdigit((unsigned char)*q) && nb < 3) { b = b * 10 + *q++ - '0'; nb++; }
    if (nb == 2 && strchr(" .-_", *q) && *q) {
      while (*q && strchr(" .-_)", *q)) q++;
      if (*q) { *disco = a; *resto = q; return b; }
    }
  }
  if (na == 1 && *p == ' ' && p[1] != '-') return 0;       /* "7 Rings" no es la pista 7 */
  if (!*p || !strchr(" .-_)", *p)) return 0;
  while (*p && strchr(" .-_)", *p)) p++;
  if (!*p) return 0;
  *resto = p;
  return a;
}

static void deducir(Cancion *c) {
  char *t = a_utf8(c->nombre);
  if (strlen(t) > strlen(c->ext)) t[strlen(t) - strlen(c->ext)] = 0;
  char *raiz = limpiar(t);
  if (!raiz || !*raiz) return;
  int disco = 0; const char *resto = raiz;
  int pista = prefijo_pista(raiz, &disco, &resto);
  char *partes[6]; int n = 0;
  for (char *p = dup_txt(resto), *s; n < 6; p = s + 3) {
    s = strstr(p, " - "); partes[n++] = p;
    if (!s) break;
    *s = 0;
  }
  if (!c->pista && pista) c->pista = pista;
  if (!c->disco && disco) c->disco = disco;
  char *dir = c->dir, *carpeta = strrchr(dir, '/') ? strrchr(dir, '/') + 1 : dir;
  if (igual_sin_caso(carpeta, CARPETA_MANUAL)) {
    dir = strrchr(dir, '/') ? ruta_padre(dir) : dup_txt("");
    carpeta = strrchr(dir, '/') ? strrchr(dir, '/') + 1 : dir;
  }
  char *arriba = !numero_disco(carpeta) ? dir : strrchr(dir, '/') ? ruta_padre(dir) : dup_txt("");
  if (numero_disco(carpeta) && !c->disco) c->disco = numero_disco(carpeta);

  char *art = NULL, *alb = NULL, *tit = partes[n - 1];
  if (n == 2) art = partes[0];
  else if (n >= 3) {
    art = partes[0];
    int d2 = 0; const char *r2 = NULL;
    int medio = 0;
    if (strspn(partes[n - 2], "0123456789") == strlen(partes[n - 2])) medio = atoi(partes[n - 2]);
    if (!medio) medio = prefijo_pista(tit, &d2, &r2);
    if (medio) { if (!c->pista) c->pista = medio; if (r2) tit = (char *)r2; if (n >= 4 || r2) alb = partes[1]; }
    else tit = fmt("%s - %s", partes[1], partes[2]);
  }
  size_t ns = strlen(CARPETA_SUELTAS);
  const char *fin = strrchr(arriba, '/');
  if (fin && !strncmp(fin + 1, CARPETA_SUELTAS, ns) && (!fin[1 + ns] || fin[1 + ns] == ' ')) {
    alb = NULL;                                            /* carpeta creada por este programa */
    char *pa = ruta_padre(arriba);
    art = c->dir_artista = a_utf8(strrchr(pa, '/') ? strrchr(pa, '/') + 1 : pa);
    tit = raiz;
  } else if (*arriba) {
    char *nom = strrchr(arriba, '/') ? strrchr(arriba, '/') + 1 : arriba;
    char *padre = strrchr(arriba, '/') ? ruta_padre(arriba) : NULL;
    char *l = limpiar_album(nom, &c->anio), *g = l ? strstr(l, " - ") : NULL;
    if (g) {
      c->dir_artista = dup_n(l, (size_t)(g - l));
      if (!art) art = c->dir_artista;
      if (!alb) alb = limpiar_album(g + 3, &c->anio);
    } else {
      if (!alb && l && padre) alb = l;                     /* Artista/Album/cancion */
      if (padre) c->dir_artista = limpiar(strrchr(padre, '/') ? strrchr(padre, '/') + 1 : padre);
      if (!art && padre) art = limpiar(strrchr(padre, '/') ? strrchr(padre, '/') + 1 : padre);
    }
  }
  if (!c->titulo && !es_relleno(tit)) { c->titulo = limpiar_titulo(tit); c->inf_titulo = true; }
  if (!c->artista && !c->artista_album && no_relleno(art)) { c->artista = art; c->inf_artista = true; }
  if (!c->album && no_relleno(alb)) { c->album = alb; c->inf_album = true; }
}

static void leer_una(const Opciones *op, Cancion *c) {
  char *ruta = *c->dir ? fmt("%s/%s/%s", op->raiz, c->dir, c->nombre) : fmt("%s/%s", op->raiz, c->nombre);
  TagLib_File *f = c->tam > 0 ? taglib_file_new(ruta) : NULL;
  if (f && taglib_file_is_valid(f)) {
    const TagLib_AudioProperties *a = taglib_file_audioproperties(f);
    int seg = a ? taglib_audioproperties_length(a) : 0;
    c->tasa = a ? taglib_audioproperties_bitrate(a) : 0;
    c->dur_ms = seg > 0 ? seg * 1000 + 500 : 0;            /* TagLib trunca a segundos */
    c->legible = a != NULL && (seg > 0 || c->tasa > 0 || taglib_audioproperties_samplerate(a) > 0);
    c->titulo = no_relleno(propiedad(f, "TITLE"));
    c->artista = no_relleno(propiedad(f, "ARTIST"));
    c->artista_album = no_relleno(propiedad(f, "ALBUMARTIST"));
    char *al = propiedad(f, "ALBUM");
    c->album = no_relleno(al ? limpiar_album(al, &c->anio) : NULL);
    char *v;
    if ((v = propiedad(f, "TRACKNUMBER"))) c->pista = atoi(v);
    if ((v = propiedad(f, "DISCNUMBER"))) c->disco = atoi(v);
    if ((v = propiedad(f, "DATE")) && atoi(v) >= 1900 && atoi(v) <= 2100) c->anio = atoi(v);
    if (c->pista < 0 || c->pista > 999) c->pista = 0;
    if (c->disco < 0 || c->disco > 99) c->disco = 0;
  }
  if (f) taglib_file_free(f);
  if (c->legible) deducir(c);
}

typedef struct { Biblioteca *b; atomic_size_t sig; } Trabajo;
static void *obrero(void *x) {
  Trabajo *t = x;
  for (;;) {
    size_t i = atomic_fetch_add(&t->sig, 1);
    if (i >= t->b->c.n || g_interrumpido) return NULL;
    leer_una(&t->b->op, &t->b->c.v[i]);
    if (i % 200 == 0) progreso("Leyendo etiquetas: %zu de %zu", i, t->b->c.n);
  }
}
void leer_etiquetas(Biblioteca *b) {
  taglib_set_string_management_enabled(0);
  silenciar_taglib();
  Trabajo t = { .b = b };
  atomic_init(&t.sig, 0);
  pthread_t h[64]; int n = 0;
  for (; n < b->op.hilos && n < 64; n++) if (pthread_create(&h[n], NULL, obrero, &t)) break;
  if (!n) obrero(&t);
  for (int i = 0; i < n; i++) pthread_join(h[i], NULL);
  progreso_fin();
  for (size_t i = 0; i < b->c.n; i++) if (!b->c.v[i].legible) b->ilegibles++;
}

bool caratula_incrustada(const char *ruta, Cuerpo *c) {
  *c = (Cuerpo){0};
  TagLib_File *f = taglib_file_new(ruta);
  if (f && taglib_file_is_valid(f)) {
    TagLib_Complex_Property_Attribute ***p = taglib_complex_property_get(f, "PICTURE");
    TagLib_Complex_Property_Picture_Data d = {0};
    if (p) taglib_picture_from_complex_property(p, &d);
    if (d.data && d.size && d.size < (32u << 20) && (c->datos = malloc(d.size))) { memcpy(c->datos, d.data, d.size); c->n = d.size; }
    if (p) taglib_complex_property_free(p);
  }
  if (f) taglib_file_free(f);
  return c->n > 0;
}

/* ---- escritura ---- */
static void escapado(FILE *o, const char *s) {
  for (; *s; s++) switch (*s) {
    case '\\': fputs("\\\\", o); break;
    case '\t': fputs("\\t", o); break;
    case '\n': fputs("\\n", o); break;
    case '\r': fputs("\\r", o); break;
    default: fputc(*s, o);
  }
}
int escribir_etiquetas(const char *ruta, const Par *p, size_t n, FILE *registro) {
  TagLib_File *f = taglib_file_new(ruta);
  if (!f || !taglib_file_is_valid(f)) { if (f) taglib_file_free(f); return -1; }
  int cambios = 0;
  for (size_t i = 0; i < n; i++) {
    if (!p[i].valor || !*p[i].valor) continue;
    char **v = taglib_property_get(f, p[i].clave);
    bool num = !strcmp(p[i].clave, "TRACKNUMBER") || !strcmp(p[i].clave, "DISCNUMBER");
    bool igual = v && v[0] && (num ? atoi(v[0]) == atoi(p[i].valor) : !v[1] && !strcmp(v[0], p[i].valor));
    if (!igual) {
      fputs("E\t", registro); escapado(registro, ruta);
      fprintf(registro, "\t%s\t", p[i].clave);
      for (int j = 0; v && v[j]; j++) { if (j) fputc('\x1f', registro); escapado(registro, v[j]); }
      fputc('\n', registro);
      taglib_property_set(f, p[i].clave, p[i].valor);
      cambios++;
    }
    if (v) taglib_property_free(v);
  }
  int r = cambios;
  if (cambios && (fflush(registro) || !taglib_file_save(f))) r = -1;
  taglib_file_free(f);
  return r;
}
int restaurar_etiqueta(const char *ruta, const char *clave, char *valores) {
  TagLib_File *f = taglib_file_new(ruta);
  if (!f || !taglib_file_is_valid(f)) { if (f) taglib_file_free(f); return -1; }
  taglib_property_set(f, clave, NULL);
  for (char *p = valores, *s; *p; p = s + 1) {
    s = strchr(p, '\x1f');
    if (s) *s = 0;
    taglib_property_set_append(f, clave, p);
    if (!s) break;
  }
  int r = taglib_file_save(f) ? 0 : -1;
  taglib_file_free(f);
  return r;
}
