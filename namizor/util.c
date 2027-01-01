#include "comun.h"
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

typedef struct Bloque { struct Bloque *sig; size_t uso, cap; _Alignas(16) char d[]; } Bloque;
static Bloque *g_bloques;
static char *g_ultima;
static pthread_mutex_t g_cerrojo = PTHREAD_MUTEX_INITIALIZER;

void *mem(size_t n) {
  n = (n + 15) & ~(size_t)15;
  pthread_mutex_lock(&g_cerrojo);
  if (!g_bloques || g_bloques->cap - g_bloques->uso < n) {
    size_t cap = n > (1u << 20) ? n : (1u << 20);
    Bloque *b = calloc(1, sizeof *b + cap);
    if (!b) { fputs("memoria insuficiente\n", stderr); exit(1); }
    b->cap = cap; b->sig = g_bloques; g_bloques = b;
  }
  char *p = g_bloques->d + g_bloques->uso;
  g_ultima = p;
  g_bloques->uso += n;
  pthread_mutex_unlock(&g_cerrojo);
  return p;
}

/* Solo si "p" es la ultima peticion del hilo que la hizo y del bloque en uso. */
void mem_recortar(void *p, size_t usado) {
  char *c = p;
  usado = (usado + 15) & ~(size_t)15;
  pthread_mutex_lock(&g_cerrojo);
  if (g_bloques && g_ultima == c && c + usado <= g_bloques->d + g_bloques->uso) {
    size_t nuevo = (size_t)(c - g_bloques->d) + usado;
    memset(c + usado, 0, g_bloques->uso - nuevo);        /* la memoria se entrega siempre en cero */
    g_bloques->uso = nuevo;
  }
  pthread_mutex_unlock(&g_cerrojo);
}
void mem_soltar(void *p) { mem_recortar(p, 0); }

void mem_liberar_todo(void) {
  while (g_bloques) { Bloque *s = g_bloques->sig; free(g_bloques); g_bloques = s; }
}

char *dup_n(const char *s, size_t n) {
  char *p = mem(n + 1);
  memcpy(p, s, n);
  return p;
}
char *dup_txt(const char *s) { return s ? dup_n(s, strlen(s)) : NULL; }

char *fmt(const char *f, ...) {
  va_list a, b;
  va_start(a, f); va_copy(b, a);
  int n = vsnprintf(NULL, 0, f, a);
  va_end(a);
  if (n < 0) fatal("error de formato");
  char *p = mem((size_t)n + 1);
  vsnprintf(p, (size_t)n + 1, f, b);
  va_end(b);
  return p;
}

static bool g_linea;
static void limpiar_linea(void) {
  if (g_linea) { fputs("\r\033[K", stderr); g_linea = false; }
}
void fatal(const char *f, ...) {
  va_list a; va_start(a, f);
  limpiar_linea();
  fputs("Error: ", stderr); vfprintf(stderr, f, a); fputc('\n', stderr);
  va_end(a);
  exit(1);
}
void aviso(const char *f, ...) {
  va_list a; va_start(a, f);
  limpiar_linea();
  fputs("Aviso: ", stderr); vfprintf(stderr, f, a); fputc('\n', stderr);
  va_end(a);
}
void progreso(const char *f, ...) {
  if (getenv("NAMIZOR_PROGRESO")) {                      /* Lumo muestra el avance en su ventana */
    va_list v; va_start(v, f);
    fputs("@ ", stderr); vfprintf(stderr, f, v); fputc('\n', stderr); fflush(stderr);
    va_end(v);
    return;
  }
  if (!isatty(fileno(stderr))) return;
  va_list a; va_start(a, f);
  fputs("\r\033[K", stderr); vfprintf(stderr, f, a); fflush(stderr);
  va_end(a);
  g_linea = true;
}
void progreso_fin(void) { limpiar_linea(); }

static uint64_t dispersar(const char *s) {
  uint64_t h = 1469598103934665603ull;
  for (; *s; s++) { h ^= (unsigned char)*s; h *= 1099511628211ull; }
  return h;
}
static size_t ranura(const Mapa *m, const char *k) {
  size_t i = dispersar(k) & (m->cap - 1);
  while (m->clave[i] && strcmp(m->clave[i], k)) i = (i + 1) & (m->cap - 1);
  return i;
}
intptr_t *mapa_buscar(const Mapa *m, const char *k) {
  if (!m->cap) return NULL;
  size_t i = ranura(m, k);
  return m->clave[i] ? &m->valor[i] : NULL;
}
void mapa_poner(Mapa *m, const char *k, intptr_t v) {
  if (m->n * 2 >= m->cap) {
    Mapa nuevo = { .cap = m->cap ? m->cap * 2 : 256, .n = m->n };
    nuevo.clave = calloc(nuevo.cap, sizeof *nuevo.clave);
    nuevo.valor = calloc(nuevo.cap, sizeof *nuevo.valor);
    if (!nuevo.clave || !nuevo.valor) fatal("memoria insuficiente");
    for (size_t i = 0; i < m->cap; i++) if (m->clave[i]) {
      size_t j = ranura(&nuevo, m->clave[i]);
      nuevo.clave[j] = m->clave[i]; nuevo.valor[j] = m->valor[i];
    }
    free(m->clave); free(m->valor);
    *m = nuevo;
  }
  size_t i = ranura(m, k);
  if (!m->clave[i]) { m->clave[i] = dup_txt(k); m->n++; }
  m->valor[i] = v;
}
void mapa_liberar(Mapa *m) { free(m->clave); free(m->valor); *m = (Mapa){0}; }
