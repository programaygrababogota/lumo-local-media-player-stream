/* Corazon de Namizor: separa a los colaboradores del artista, elige el artista padre y corrige titulos y albumes.
 * No toca el disco: solo prepara lo que se escribira. */
#include "comun.h"
#include "grupos.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *nombre, *clave; } Nombre;
typedef struct { Nombre *v; size_t n; const char *duda, *duda_nombre; } Credito;
typedef enum { S_NADA, S_INVITADO, S_FUERTE, S_COMA, S_DEBIL, S_GUION } Separador;
typedef struct { size_t ini, fin; Separador antes; } Trozo;
typedef struct { char *t; Trozo *v; size_t n; } Trozos;

/* Lo que se sabe de la biblioteca completa. */
static Mapa g_juntos, g_separar;         /* nombres que nunca, o siempre, se dividen */
static Mapa g_solos;                     /* canciones en las que un nombre aparece sin nadie mas */
static Mapa g_nombres;                   /* nombres vistos como artista o invitado indudable */
static Mapa g_completos;                 /* canciones con un nombre compuesto escrito igual */
static Mapa g_cache;
static Mapa g_formas, g_mejor;           /* escrituras de cada nombre y la elegida */
static Mapa g_propias, g_albumes, g_apariciones, g_visto;

static int cuenta(const Mapa *m, const char *k) { intptr_t *p = mapa_buscar(m, k); return p ? (int)*p : 0; }
static void sumar(Mapa *m, const char *k, int n) { intptr_t *p = mapa_buscar(m, k); if (p) *p += n; else mapa_poner(m, k, n); }
/* Consulta "a<separador>b" sin gastar memoria del programa. */
static int cuenta2(const Mapa *m, const char *a, const char *b) {
  char l[512], *k = l; size_t x = strlen(a), y = strlen(b);
  if (x + y + 2 > sizeof l && !(k = malloc(x + y + 2))) fatal("memoria insuficiente");
  memcpy(k, a, x); k[x] = 0x1f; memcpy(k + x + 1, b, y + 1);
  int n = cuenta(m, k);
  if (k != l) free(k);
  return n;
}
static void sumar2(Mapa *m, const char *a, const char *b) { char *k = fmt("%s\x1f%s", a, b); sumar(m, k, 1); mem_soltar(k); }
static bool conocido(const char *k) { return cuenta(&g_solos, k) > 0 || mapa_buscar(&g_nombres, k); }

/* ---- decisiones de la persona ---- */
static char *archivo_decisiones(void) { return fmt("%s/decisiones.txt", carpeta_datos()); }
static void leer_decisiones(Mapa *m) {                   /* clave -> "junto\tNombre" o "separar\tNombre"; manda la ultima */
  FILE *f = fopen(archivo_decisiones(), "rb");
  if (!f) return;
  char l[4096];
  while (fgets(l, sizeof l, f)) {
    l[strcspn(l, "\r\n")] = 0;
    char *t = strchr(l, '\t');
    if (t && t[1]) mapa_poner(m, clave_artista(t + 1), (intptr_t)dup_txt(l));
  }
  fclose(f);
}
bool guardar_decision(const char *tipo, const char *nombre) {
  char *n = limpiar(nombre);
  if (!n || !*n || strchr(n, '\t')) return false;
  FILE *f = fopen(archivo_decisiones(), "ab");
  if (!f) return false;
  fprintf(f, "%s\t%s\n", tipo, n);
  return !fclose(f);
}
void mostrar_decisiones(void) {
  Mapa m = {0}; leer_decisiones(&m);
  int n = 0;
  for (size_t i = 0; i < m.cap; i++) if (m.clave[i] && strncmp((char *)m.valor[i], "olvidar", 7)) { puts((char *)m.valor[i]); n++; }
  if (!n) puts("No hay decisiones guardadas.");
  mapa_liberar(&m);
}
static void cargar_grupos(void) {
  for (int i = 0; GRUPOS[i]; i++) mapa_poner(&g_juntos, clave_artista(GRUPOS[i]), (intptr_t)GRUPOS[i]);
  Mapa m = {0}; leer_decisiones(&m);
  for (size_t i = 0; i < m.cap; i++) if (m.clave[i]) {
    const char *v = (char *)m.valor[i];
    if (!strncmp(v, "junto\t", 6)) mapa_poner(&g_juntos, m.clave[i], (intptr_t)(v + 6));
    else if (!strncmp(v, "separar\t", 8)) mapa_poner(&g_separar, m.clave[i], 1);
  }
  mapa_liberar(&m);
}
static bool va_junto(const char *k) { return mapa_buscar(&g_juntos, k) && !mapa_buscar(&g_separar, k); }

/* ---- separadores ---- */
/* "feat. X", "ft X", "featuring X", "f/ X". Devuelve lo que mide la palabra, o 0. */
static size_t palabra_invitado(const char *p) {
  static const char *const W[] = { "featuring", "feat", "ft", "f/", "con la participación de", "con la participacion de", NULL };
  for (int i = 0; W[i]; i++) {
    size_t n = strlen(W[i]), k = 0;
    while (k < n && tolower((unsigned char)p[k]) == (unsigned char)W[i][k]) k++;
    if (k < n) continue;
    bool punto = p[n] == '.' || p[n] == ':' || p[n - 1] == '/';
    if (p[n] == '.' || p[n] == ':') n++;
    size_t e = strspn(p + n, " ");
    if ((!punto && !e) || !p[n + e] || strchr(")]}", p[n + e])) continue;
    return n + e;
  }
  return 0;
}
static bool separador(const char *s, size_t i, size_t desde, size_t *len, Separador *tipo) {
  const char *p = s + i;
  size_t n = 0; Separador t = S_NADA;
  if (*p == ' ') {
    size_t e = strspn(p, " "), w = palabra_invitado(p + e);
    if (w && !(isdigit((unsigned char)s[i - 1]) && tolower((unsigned char)p[e + 1]) == 't')) { *len = e + w; *tipo = S_INVITADO; return true; }
    static const struct { const char *w; Separador t; } W[] = { { "& ", S_DEBIL }, { "+ ", S_DEBIL }, { "y ", S_DEBIL }, { "and ", S_DEBIL }, { "con ", S_DEBIL },
      { "with ", S_DEBIL }, { "x ", S_COMA }, { "× ", S_FUERTE }, { "vs ", S_FUERTE }, { "vs. ", S_FUERTE }, { "versus ", S_FUERTE }, { "junto a ", S_FUERTE },
      { "/ ", S_FUERTE }, { "| ", S_FUERTE }, { "- ", S_GUION }, { "– ", S_GUION }, { NULL, S_NADA } };
    for (int j = 0; W[j].w && !n; j++) {
      size_t l = strlen(W[j].w), k = 0;
      while (k < l && tolower((unsigned char)p[e + k]) == (W[j].w[k] & 0x80 ? tolower((unsigned char)W[j].w[k]) : W[j].w[k])) k++;
      if (k == l) { n = e + l; t = W[j].t; }
    }
  } else if (*p == ',' && !(isdigit((unsigned char)s[i - 1]) && isdigit((unsigned char)p[1]))) { n = 1; t = S_COMA; }
  else if (*p == ';') { n = 1; t = S_FUERTE; }
  else if ((*p == '/' || *p == '\\') && p[1] && p[1] != ' ') {
    /* "Calvin Harris/Dua Lipa" es una lista; "AC/DC" no */
    size_t f = i + 1 + strcspn(p + 1, "/\\;,");
    n = 1; t = memchr(s + desde, ' ', i - desde) && memchr(p + 1, ' ', f - i - 1) ? S_FUERTE : S_DEBIL;
  }
  if (!n) return false;
  n += strspn(p + n, " ");
  size_t l2; Separador t2;
  if (!p[n] || (p[n - 1] == ' ' && separador(s, i + n - 1, desde, &l2, &t2))) return false;   /* "Lil Nas X & Jack" */
  *len = n; *tipo = t;
  return true;
}
/* "(feat. X)" -> " feat. X " */
static char *abrir_parentesis(const char *s) {
  char *t = dup_txt(s);
  for (char *p = t; *p; p++) if ((*p == '(' || *p == '[' || *p == '{') && p > t && palabra_invitado(p + 1)) {
    char *f = strchr(p, *p == '(' ? ')' : *p == '[' ? ']' : '}');
    *p = ' '; if (f) *f = ' ';
  }
  return t;
}
static char *sub(const Trozos *t, size_t a, size_t b) { return dup_n(t->t + t->v[a].ini, t->v[b].fin - t->v[a].ini); }   /* [a, b] */

static Trozos trocear(const char *s) {
  Trozos r = { .t = abrir_parentesis(s) };
  VEC(Trozo) v = {0};
  size_t n = strlen(r.t), ini = strspn(r.t, " "); Separador antes = S_NADA;
  for (size_t i = ini + 1, l; i <= n; i++) {
    Separador t = S_NADA;
    if (i < n && !separador(r.t, i, ini, &l, &t)) continue;
    size_t a = ini, f = i;
    while (a < f && strchr(" ,;", r.t[a])) a++;
    while (f > a && (strchr(" ,;", r.t[f - 1]) || (f > a + 1 && strchr("&-", r.t[f - 1]) && r.t[f - 2] == ' '))) f--;
    if (f > a) { Trozo x = { a, f, antes }; VEC_PUSH(v, x); antes = t; }
    else if (t == S_INVITADO) antes = t;
    if (i >= n) break;
    ini = i + l; i = ini;
  }
  /* Los grupos conocidos se vuelven a unir, del mas largo al mas corto. "Beatles, The" es "The Beatles". */
  r.v = mem((v.n + 1) * sizeof(Trozo));
  for (size_t i = 0; i < v.n;) {
    size_t j = v.n - 1;
    for (; j > i; j--) {
      if (va_junto(clave_artista(dup_n(r.t + v.v[i].ini, v.v[j].fin - v.v[i].ini)))) break;
      if (j == i + 1 && v.v[j].antes == S_COMA) {
        const char *w = plegar(dup_n(r.t + v.v[j].ini, v.v[j].fin - v.v[j].ini));
        if (!strcmp(w, "the") || !strcmp(w, "los") || !strcmp(w, "las")) break;
      }
    }
    r.v[r.n++] = (Trozo){ v.v[i].ini, v.v[j].fin, v.v[i].antes };
    i = j + 1;
  }
  free(v.v);
  return r;
}

/* ---- limpieza de un nombre suelto ---- */
static char *limpiar_nombre(const char *s) {
  char *t = limpiar(reparar(s));
  size_t n = strlen(t);
  if (n > 8 && igual_sin_caso(t + n - 8, " - Topic")) t[n -= 8] = 0;        /* canales automaticos de YouTube */
  if (n > 4 && (!strcmp(t + n - 4, "VEVO") || !strcmp(t + n - 4, "Vevo"))) {
    t[n -= 4] = 0; t = recortar(t);
    if (!strchr(t, ' ')) {                                                 /* "CalvinHarris" -> "Calvin Harris" */
      char *o = mem(strlen(t) * 2 + 1), *p = o;
      for (const char *q = t; *q; q++) { if (q > t && isupper((unsigned char)*q) && islower((unsigned char)q[-1])) *p++ = ' '; *p++ = *q; }
      t = o;
    }
  }
  for (size_t m = strlen(t); m > 5;) {                                      /* "Beatles, The" */
    char *c = strrchr(t, ',');
    const char *w = c ? plegar(c + 1) : "";
    if (c && c > t && (!strcmp(w, "the") || !strcmp(w, "los") || !strcmp(w, "las"))) { char *art = recortar(dup_txt(c + 1)); *c = 0; t = fmt("%s %s", art, t); }
    break;
  }
  return recortar(t);
}
static bool tiene(const Credito *c, const char *k) { for (size_t i = 0; i < c->n; i++) if (!strcmp(c->v[i].clave, k)) return true; return false; }
static void anadir(Credito *c, const char *nombre) {
  char *n = limpiar_nombre(nombre), *k = clave_artista(n);
  if (!*n || tiene(c, k)) return;
  Nombre *v = mem((c->n + 1) * sizeof *v);
  if (c->n) memcpy(v, c->v, c->n * sizeof *v);
  v[c->n++] = (Nombre){ n, k };
  c->v = v;
}

/* ---- decisiones sobre "&", "y", "," ---- */
static const char DUDA_PAR[] = "ningún nombre aparece por separado: puede ser un dúo o grupo";
static const char DUDA_GRUPO[] = "aparece más veces junto que por separado: puede ser un dúo o grupo";
static const char DUDA_BANDA[] = "parece un artista con su grupo";

static bool empieza_grupo(const char *s) {                /* "& The Wailers", "y Su Orquesta" */
  const char *k = plegar(s);
  static const char *const W[] = { "the ", "los ", "las ", "his ", "her ", "su ", "sus ", "la orquesta", "orquesta", "friends", "amigos", NULL };
  for (int i = 0; W[i]; i++) if (!strncmp(k, W[i], strlen(W[i]))) return true;
  return false;
}
static void dividir_debiles(const Trozos *t, size_t a, size_t b, bool lista, Credito *c) {
  if (a == b) { anadir(c, sub(t, a, a)); return; }
  char *todo = sub(t, a, b), *k = clave_artista(todo);
  bool separar = mapa_buscar(&g_separar, k) != NULL;
  int solo = 0; bool alguno = false, con = false;          /* "con" nombra a un invitado, no a un duo */
  for (size_t i = a; i <= b; i++) {
    if (i > a) { const char *s = plegar(dup_n(t->t + t->v[i - 1].fin, t->v[i].ini - t->v[i - 1].fin)); if (!strcmp(s, "con") || !strcmp(s, "with")) con = true; }
    const char *ki = clave_artista(limpiar_nombre(sub(t, i, i))); int n = cuenta(&g_solos, ki);
    if (n > solo) solo = n;
    if (conocido(ki)) alguno = true;
  }
  const char *duda = NULL;
  if (!separar) {
    int completo = cuenta(&g_completos, k);
    const char *kb = clave_artista(sub(t, b, b));
    if (empieza_grupo(sub(t, b, b)) && !conocido(kb)) duda = DUDA_BANDA;
    else if (!lista && !(con && alguno) && completo >= 4 && completo > solo) duda = DUDA_GRUPO;
    else if (!lista && !alguno) duda = DUDA_PAR;
  }
  if (duda) { anadir(c, todo); c->duda = duda; c->duda_nombre = todo; return; }
  for (size_t i = a; i <= b; i++) anadir(c, sub(t, i, i));
}
static void dividir(const Trozos *t, size_t a, size_t b, bool invitado, Credito *c) {
  if (a == b) { anadir(c, sub(t, a, a)); return; }
  char *todo = sub(t, a, b), *k = clave_artista(todo);
  if (mapa_buscar(&g_separar, k)) { for (size_t i = a; i <= b; i++) anadir(c, sub(t, i, i)); return; }
  /* Un guion solo separa si los dos lados son artistas conocidos. */
  for (size_t i = a + 1; i <= b; i++) if (t->v[i].antes == S_GUION) {
    if (conocido(clave_artista(sub(t, i - 1, i - 1))) && conocido(clave_artista(sub(t, i, i)))) continue;
    anadir(c, todo); return;
  }
  size_t comas = 0; bool alguno = false;
  for (size_t i = a; i <= b; i++) { if (i > a && t->v[i].antes == S_COMA) comas++; if (conocido(clave_artista(sub(t, i, i)))) alguno = true; }
  if (!comas) { dividir_debiles(t, a, b, invitado, c); return; }
  if (b == a + 1) {                                         /* "Harris, Calvin" */
    char *vuelta = fmt("%s %s", sub(t, b, b), sub(t, a, a));
    if (cuenta(&g_solos, clave_artista(vuelta)) && !conocido(clave_artista(sub(t, a, a)))) { anadir(c, vuelta); return; }
  }
  if (!invitado && !alguno && cuenta(&g_completos, k) >= 3) { anadir(c, todo); c->duda = DUDA_PAR; c->duda_nombre = todo; return; }
  for (size_t i = a, j; i <= b; i = j + 1) {
    for (j = i; j < b && t->v[j + 1].antes != S_COMA; j++) {}
    dividir_debiles(t, i, j, invitado || j == b, c);         /* "A, B y C": la ultima "y" cierra la lista */
  }
}
static const Credito *resolver_credito(const char *s, bool invitado) {
  static const Credito vacio;
  if (!s || !*s) return &vacio;
  char *k = fmt("%d%s", invitado, s);
  intptr_t *p = mapa_buscar(&g_cache, k);
  if (p) { mem_soltar(k); return (const Credito *)*p; }
  Credito *c = mem(sizeof *c);
  Trozos t = trocear(s);
  for (size_t a = 0, b; a < t.n; a = b + 1) {
    if (t.v[a].antes == S_INVITADO) invitado = true;
    for (b = a; b + 1 < t.n && t.v[b + 1].antes != S_INVITADO && t.v[b + 1].antes != S_FUERTE; b++) {}
    dividir(&t, a, b, invitado, c);
  }
  if (c->n > 1) {                                           /* "Varios artistas" y rellenos no son colaboradores */
    size_t n = 0;
    for (size_t i = 0; i < c->n; i++) if (!es_varios(c->v[i].nombre) && !es_relleno(c->v[i].nombre)) c->v[n++] = c->v[i];
    if (n) c->n = n;
  }
  mapa_poner(&g_cache, k, (intptr_t)c);
  return c;
}
/* Primera vuelta: que nombres existen por si solos. */
static void anotar(const char *s, bool invitado, bool contar) {
  if (!s || !*s || es_varios(s)) return;
  Trozos t = trocear(s);
  for (size_t a = 0, b; a < t.n; a = b + 1) {
    if (t.v[a].antes == S_INVITADO) invitado = true;
    for (b = a; b + 1 < t.n && t.v[b + 1].antes != S_INVITADO && t.v[b + 1].antes != S_FUERTE; b++) {}
    char *k = clave_artista(a == b ? limpiar_nombre(sub(&t, a, a)) : sub(&t, a, b));
    if (a == b && !invitado && !a && contar) sumar(&g_solos, k, 1);
    else if (a == b) mapa_poner(&g_nombres, k, 1);
    else if (!invitado && contar) sumar(&g_completos, k, 1);
  }
}

/* ---- nombre final de cada artista: la escritura mas usada ---- */
static void votar_forma(const Credito *c, int peso) {
  for (size_t i = 0; i < c->n; i++) {
    const char *k = c->v[i].clave, *f = c->v[i].nombre;
    char *kf = fmt("%s\x1f%s", k, f);
    sumar(&g_formas, kf, peso); int y = cuenta(&g_formas, kf);
    mem_soltar(kf);
    intptr_t *m = mapa_buscar(&g_mejor, k);
    if (!m) mapa_poner(&g_mejor, k, (intptr_t)f);
    else {
      int x = cuenta2(&g_formas, k, (char *)*m);
      /* A igual uso se prefiere la que trae tildes o mezcla mayusculas y minusculas. */
      bool mejor = strlen(f) > strlen((char *)*m) || (strlen(f) == strlen((char *)*m) && !strcmp(mejorar_mayusculas(f), f) && strcmp(mejorar_mayusculas((char *)*m), (char *)*m));
      if (y > x || (y == x && f != (char *)*m && mejor)) *m = (intptr_t)f;
    }
  }
}
static char *canonico(const Nombre *n) {
  intptr_t *g = mapa_buscar(&g_juntos, n->clave), *m = mapa_buscar(&g_mejor, n->clave);
  if (g && *g) return dup_txt((char *)*g);                  /* los grupos conocidos llevan su escritura oficial */
  return mejorar_mayusculas(m ? (char *)*m : n->nombre);
}

/* ---- titulos ---- */
static bool es_bloque_invitado(const char *txt) { while (*txt == ' ') txt++; return palabra_invitado(txt) > 0; }
static char *unir_invitados(char *a, const char *b) { return a ? fmt("%s; %s", a, b) : dup_txt(b); }

/* Saca "(feat. X)", "[ft. X]" y "feat. X" del texto; los nombres quedan en *inv. */
static char *sacar_invitados(const char *s, char **inv) {
  for (const char *q = s; *q; q++) {
    char cierre = *q == '(' ? ')' : *q == '[' ? ']' : *q == '{' ? '}' : 0;
    const char *f = cierre && es_bloque_invitado(q + 1) ? strchr(q, cierre) : NULL;
    if (!f) continue;
    const char *x = q + 1 + strspn(q + 1, " ");
    *inv = unir_invitados(*inv, recortar(dup_n(x + palabra_invitado(x), (size_t)(f - x - (ptrdiff_t)palabra_invitado(x)))));
  }
  char *t = recortar(quitar_grupos(s, es_bloque_invitado));
  for (size_t i = 1; t[i]; i++) {
    size_t w;
    if (t[i - 1] != ' ' || !(w = palabra_invitado(t + i))) continue;
    bool corto = tolower((unsigned char)t[i]) == 'f' && tolower((unsigned char)t[i + 1]) == 't';
    if (corto) {                                            /* "Six Ft. Under" y "10 ft Tall" son medidas */
      size_t a = i - 1; while (a && t[a - 1] != ' ') a--;
      const char *ant = plegar(dup_n(t + a, i - 1 - a));
      static const char *const N[] = { "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "twenty", "hundred", "thousand", "few", "many", NULL };
      bool medida = isdigit((unsigned char)ant[strlen(ant) ? strlen(ant) - 1 : 0]);
      for (int j = 0; N[j]; j++) if (!strcmp(ant, N[j])) medida = true;
      if (medida || (t[i + 2] == ' ' && islower((unsigned char)t[i + w]))) continue;
    }
    size_t f = i + w;
    while (t[f] && !(t[f] == ' ' && (t[f + 1] == '(' || t[f + 1] == '[' || !strncmp(t + f, " - ", 3) || !strncmp(t + f, " | ", 3)))) f++;
    *inv = unir_invitados(*inv, recortar(dup_n(t + i + w, f - i - w)));
    size_t a = i - 1; while (a && strchr(" -,", t[a - 1])) a--;
    if (!a) continue;
    t = fmt("%s%s", dup_n(t, a), t + f);
    break;
  }
  return recortar(t);
}
/* "(with X)" y "(con X)" solo cuentan si X es un artista conocido: "(con orquesta)" se queda. */
static char *g_con;
static bool es_con_conocido(const char *txt) {
  while (*txt == ' ') txt++;
  size_t n = !strncmp(plegar(txt), "with ", 5) ? 5 : !strncmp(plegar(txt), "con ", 4) ? 4 : 0;
  if (!n) return false;
  const Credito *c = resolver_credito(recortar(dup_txt(txt + n)), true);
  for (size_t i = 0; i < c->n; i++) if (!conocido(c->v[i].clave)) return false;
  if (!c->n) return false;
  g_con = unir_invitados(g_con, recortar(dup_txt(txt + n)));
  return true;
}
static bool es_variante(const char *s) {                    /* "Queen - Live", "Artista - 2011 Remaster": no es un titulo */
  const char *k = plegar(s);
  static const char *const W[] = { "live", "en vivo", "en directo", "ao vivo", "acoustic", "acustico", "demo", "remix", "radio edit", "edit", "version", "mono",
    "stereo", "instrumental", "original mix", "extended", "intro", "outro", NULL };
  for (int i = 0; W[i]; i++) if (!strncmp(k, W[i], strlen(W[i])) || (strlen(k) > strlen(W[i]) && !strcmp(k + strlen(k) - strlen(W[i]), W[i]))) return true;
  return isdigit((unsigned char)*k) || es_edicion(s);
}
static bool acredita(const Cancion *c, const char *k) {
  return tiene(resolver_credito(c->artista, false), k) || tiene(resolver_credito(c->artista_album, false), k);
}
static char *quitar_artista(const Cancion *c, char *t, char **inv) {   /* "Calvin Harris - Tema" -> "Tema" */
  char *g = strstr(t, " - ");
  if (!g || g == t || !g[3] || es_variante(g + 3)) return t;
  const Credito *l = resolver_credito(dup_n(t, (size_t)(g - t)), false);
  if (!l->n) return t;
  for (size_t i = 0; i < l->n; i++) if (!i ? !acredita(c, l->v[i].clave) : !acredita(c, l->v[i].clave) && !conocido(l->v[i].clave)) return t;
  for (size_t i = 1; inv && i < l->n; i++) *inv = unir_invitados(*inv, l->v[i].nombre);
  return recortar(g + 3);
}
static void corregir_titulo(Cancion *c) {
  if (!c->titulo) return;
  char *t = quitar_cola_publicidad(limpiar(reparar(c->titulo)));
  size_t n = strlen(t), x = strlen(c->ext);
  if (n > x && igual_sin_caso(t + n - x, c->ext)) t[n - x] = 0;
  size_t d = strspn(t, "0123456789"), s = d + strspn(t + d, " ");        /* "01 - Tema" si es la pista 1 */
  if (d && d < 4 && c->pista && atoi(t) == c->pista && strchr(".-)", t[s]) && t[s] && t[s + 1] == ' ' && t[s + 2]) t = recortar(t + s + 1);
  g_con = NULL;
  t = recortar(quitar_grupos(t, es_con_conocido));
  if (g_con) c->invitados = unir_invitados(c->invitados, g_con);
  t = quitar_artista(c, t, &c->invitados);
  t = limpiar(quitar_cola_publicidad(t));
  if (t && *t) c->titulo = mejorar_mayusculas(t);
}
static char *corregir_album(const Cancion *c, char *a) {
  char *inv = NULL, *t = quitar_artista(c, sacar_invitados(a, &inv), NULL);
  size_t n = strlen(t);
  if (n > 9 && igual_sin_caso(t + n - 9, " - Single")) t[n - 9] = 0;
  t = recortar(t);
  return *t ? mejorar_mayusculas(t) : a;
}

/* ---- artista padre ---- */
static char *carpeta_de_album(const Cancion *c) {
  const char *u = strrchr(c->dir, '/') ? strrchr(c->dir, '/') + 1 : c->dir;
  return !numero_disco(u) ? c->dir : strrchr(c->dir, '/') ? ruta_padre(c->dir) : dup_txt("");
}
typedef struct { Mapa total, por_carpeta, por_album; } Votos;

/* Manda quien tiene mas archivos: primero en el mismo album, luego en toda la biblioteca. */
static const Nombre *elegir(const Votos *v, const Cancion *c, const Credito *cr) {
  const Nombre *m = NULL; int mejor[5] = {0};
  for (size_t i = 0; i < cr->n; i++) {
    const char *k = cr->v[i].clave;
    int p[5] = { c->album ? cuenta2(&v->por_carpeta, c->k_carpeta, k) : 0, c->album ? cuenta2(&v->por_album, c->k_album, k) : 0,
      cuenta(&g_propias, k), cuenta(&g_albumes, k), cuenta(&g_apariciones, k) };
    bool gana = !m;
    for (int j = 0; m && j < 5; j++) if (p[j] != mejor[j]) { gana = p[j] > mejor[j]; break; }
    if (gana) { m = &cr->v[i]; memcpy(mejor, p, sizeof p); }
  }
  return m;
}
static Credito sumar_creditos(const Credito *a, const Credito *b) {
  Credito r = {0};
  for (size_t i = 0; i < a->n; i++) if (!es_varios(a->v[i].nombre)) anadir(&r, a->v[i].nombre);
  for (size_t i = 0; i < b->n; i++) if (!es_varios(b->v[i].nombre)) anadir(&r, b->v[i].nombre);
  return r;
}
static void colaboradores_de(Cancion *c, const Credito *cr, const char *padre, Credito *fin) {
  for (size_t i = 0; i < cr->n; i++) {
    const Nombre *n = &cr->v[i];
    if (!strcmp(n->clave, padre) || tiene(fin, n->clave) || es_varios(n->nombre) || es_relleno(n->nombre)) continue;
    char *x = canonico(n);
    anadir(fin, x);
    c->colaboradores = c->colaboradores ? fmt("%s\x1f%s", c->colaboradores, x) : x;
  }
}

static void liberar(void) {
  Mapa *m[] = { &g_juntos, &g_separar, &g_solos, &g_nombres, &g_completos, &g_cache, &g_formas, &g_mejor, &g_propias, &g_albumes, &g_apariciones, &g_visto };
  for (size_t i = 0; i < sizeof m / sizeof *m; i++) mapa_liberar(m[i]);
}

void corregir_nombres(Biblioteca *b) {
  cargar_grupos();
#define CADA(c) for (size_t i_ = 0; i_ < b->c.n; i_++) for (Cancion *c = &b->c.v[i_]; c && c->legible; c = NULL)
  /* 1. Que nombres existen. Un archivo con el campo ARTISTS ya trae a sus artistas separados. */
  CADA(c) {
    if (c->titulo) { c->titulo = sacar_invitados(c->titulo, &c->invitados); if (!*c->titulo) c->titulo = NULL; }
    int n = 0;
    for (const char *p = c->o_artistas; p && *p; p += *p == 0x1f) { p += strcspn(p, "\x1f"); n++; }
    for (const char *p = c->o_artistas; n > 1 && *p;) {
      size_t l = strcspn(p, "\x1f"); char *x = limpiar(reparar(dup_n(p, l)));
      if (x && *x) { Trozos t = trocear(x); if (t.n > 1) { if (!mapa_buscar(&g_juntos, clave_artista(x))) mapa_poner(&g_juntos, clave_artista(x), 0); } else mapa_poner(&g_nombres, clave_artista(x), 1); }
      p += l; if (*p) p++;
    }
  }
  CADA(c) {
    anotar(c->artista, false, !c->inf_artista);
    if (!c->artista || (c->artista_album && strcmp(clave_artista(c->artista), clave_artista(c->artista_album)))) anotar(c->artista_album, false, true);
    anotar(c->invitados, true, false);
  }
  /* 2. Titulos y albumes; escritura mas usada de cada artista; cuantos archivos tiene cada uno. */
  Votos v = {0};
  CADA(c) {
    corregir_titulo(c);
    if (c->album) c->album = corregir_album(c, c->album);
    const Credito *a = resolver_credito(c->artista, false), *aa = resolver_credito(c->artista_album, false);
    c->duda = a->duda ? a->duda : aa->duda; c->duda_nombre = a->duda ? a->duda_nombre : aa->duda_nombre;
    votar_forma(a, c->inf_artista ? 1 : 1000); votar_forma(aa, 1000); votar_forma(resolver_credito(c->invitados, true), 1000);
    const Nombre *dueno = aa->n == 1 && !es_varios(aa->v[0].nombre) ? &aa->v[0] : a->n ? &a->v[0] : aa->n ? &aa->v[0] : NULL;
    if (dueno) {
      sumar(&g_propias, dueno->clave, 1);
      char *ka = fmt("%s\x1f%s", dueno->clave, c->album ? clave_album(c->album) : "");
      if (c->album && !mapa_buscar(&g_visto, ka)) { mapa_poner(&g_visto, ka, 1); sumar(&g_albumes, dueno->clave, 1); }
    }
    Credito todos = sumar_creditos(aa, a);
    if (c->album) { c->k_album = clave_album(c->album); c->k_carpeta = fmt("%s\x1f%s", carpeta_de_album(c), c->k_album); sumar(&v.total, c->k_carpeta, 1); }
    for (size_t i = 0; i < todos.n; i++) {
      sumar(&g_apariciones, todos.v[i].clave, 1);
      if (!c->album) continue;
      sumar2(&v.por_carpeta, c->k_carpeta, todos.v[i].clave);
      sumar2(&v.por_album, c->k_album, todos.v[i].clave);
    }
  }
  /* 3. Quien firma la mayor parte de cada album. */
  Mapa lider = {0};
  CADA(c) {
    if (!c->album) continue;
    Credito t = sumar_creditos(resolver_credito(c->artista_album, false), resolver_credito(c->artista, false));
    const Nombre *n = elegir(&v, c, &t);
    if (!n) continue;
    char *k = c->k_carpeta;
    intptr_t *p = mapa_buscar(&lider, k);
    if (!p) mapa_poner(&lider, k, (intptr_t)n->clave);
    else if (cuenta2(&v.por_carpeta, k, n->clave) > cuenta2(&v.por_carpeta, k, (char *)*p)) *p = (intptr_t)n->clave;
  }
  /* 4. Artista padre y colaboradores de cada cancion. */
  CADA(c) {
    const Credito *a = resolver_credito(c->artista, false), *aa = resolver_credito(c->artista_album, false);
    Credito t = sumar_creditos(aa, a), fin = {0};
    bool recopilacion = c->artista_album && es_varios(c->artista_album);
    const char *lk = NULL; int total = 0, suyas = 0;
    if (c->album) {
      intptr_t *p = mapa_buscar(&lider, c->k_carpeta);
      if (p) { lk = (char *)*p; total = cuenta(&v.total, c->k_carpeta); suyas = cuenta2(&v.por_carpeta, c->k_carpeta, lk); }
    }
    const Nombre *padre = lk && suyas * 2 > total && tiene(&t, lk) ? NULL : elegir(&v, c, &t);
    for (size_t i = 0; !padre && i < t.n; i++) if (!strcmp(t.v[i].clave, lk)) padre = &t.v[i];
    if (!padre) { if (c->dir_artista) { const Credito *d = resolver_credito(c->dir_artista, false); const Nombre *n = elegir(&v, c, d); if (n) c->dir_artista = canonico(n); } continue; }
    /* En una recopilacion cada cancion conserva su artista; si todas son de uno mismo, no es una recopilacion. */
    Nombre lid = { NULL, (char *)lk };
    const Nombre *propio = a->n && !tiene(a, padre->clave) ? elegir(&v, c, a) : padre;
    if (recopilacion && !(total >= 3 && suyas == total)) { c->artista_album = dup_txt(VARIOS_ARTISTAS); propio = a->n ? elegir(&v, c, a) : padre; }
    else if (!c->artista_album && lk && total >= 3 && suyas * 10 >= total * 8 && !tiene(&t, lk)) c->artista_album = canonico(&(Nombre){ lid.clave, lid.clave });
    else if (c->artista_album || (lk && suyas * 2 > total) || strcmp(propio->clave, padre->clave)) c->artista_album = canonico(padre);
    c->artista = canonico(propio);
    const char *linea = c->o_comentario ? strstr(c->o_comentario, MARCA_COLABORADORES) : NULL;   /* lo ya escrito conserva su orden */
    for (const char *p = linea ? linea + strlen(MARCA_COLABORADORES) : NULL, *z = p ? p + strcspn(p, "\n\x1f") : NULL; p && p < z;) {
      const char *q = strstr(p, "; "); if (!q || q > z) q = z;
      char *x = limpiar(dup_n(p, (size_t)(q - p)));
      if (x && *x) { Credito uno = {0}; anadir(&uno, x); colaboradores_de(c, &uno, propio->clave, &fin); }
      p = q + 2;
    }
    if (a->n) colaboradores_de(c, a, propio->clave, &fin);
    if (aa->n > 1) colaboradores_de(c, aa, propio->clave, &fin);
    colaboradores_de(c, resolver_credito(c->invitados, true), propio->clave, &fin);
    for (const char *p = c->o_artistas; p && *p;) {
      size_t l = strcspn(p, "\x1f"); char *x = limpiar(reparar(dup_n(p, l)));
      if (x && *x) colaboradores_de(c, resolver_credito(x, true), propio->clave, &fin);
      p += l; if (*p) p++;
    }
    if (c->dir_artista) { const Nombre *n = elegir(&v, c, resolver_credito(c->dir_artista, false)); if (n) c->dir_artista = canonico(n); }
  }
  /* 5. Una sola escritura por album de cada artista. */
  Mapa fa = {0}, ma = {0};
#define K_ALBUM(c) fmt("%s\x1f%s", clave_artista((c)->artista_album ? (c)->artista_album : (c)->artista ? (c)->artista : ""), clave_album((c)->album))
  CADA(c) if (c->album && !c->inf_album) {
    char *k = K_ALBUM(c), *kf = fmt("%s\x1f%s", k, c->album);
    sumar(&fa, kf, 1);
    intptr_t *m = mapa_buscar(&ma, k);
    if (!m) mapa_poner(&ma, k, (intptr_t)c->album);
    else if (cuenta(&fa, kf) > cuenta(&fa, fmt("%s\x1f%s", k, (char *)*m))) *m = (intptr_t)c->album;
  }
  CADA(c) if (c->album) { intptr_t *m = mapa_buscar(&ma, K_ALBUM(c)); if (m) c->album = (char *)*m; }
  mapa_liberar(&fa); mapa_liberar(&ma); mapa_liberar(&lider);
  mapa_liberar(&v.total); mapa_liberar(&v.por_carpeta); mapa_liberar(&v.por_album);
  liberar();
}

/* ---- lo que se escribira ---- */
static char *comentario_con(const Cancion *c) {
  char *l = dup_txt(MARCA_COLABORADORES);
  for (const char *p = c->colaboradores; *p;) { size_t n = strcspn(p, "\x1f"); l = fmt("%s%s%s", l, p == c->colaboradores ? "" : "; ", dup_n(p, n)); p += n; if (*p) p++; }
  if (!c->o_comentario) return l;
  /* Se respeta lo que ya decia: solo se cambia la linea propia. */
  size_t n1 = strcspn(c->o_comentario, "\x1f");
  const char *resto = c->o_comentario + n1; char *o = NULL;
  for (char *p = dup_n(c->o_comentario, n1), *s; p; p = s) {
    s = strchr(p, '\n'); if (s) *s++ = 0;
    if (strncmp(p, MARCA_COLABORADORES, strlen(MARCA_COLABORADORES))) o = o ? fmt("%s\n%s", o, p) : p;
  }
  return o && *o ? fmt("%s\n%s%s", o, l, resto) : fmt("%s%s", l, resto);
}
/* Los mismos valores en cualquier orden: los WMA no lo conservan. */
static bool mismos_valores(const char *a, const char *b) {
  if (!a || !b || strlen(a) != strlen(b)) return false;
  char *tb = fmt("\x1f%s\x1f", b); bool igual = true;
  for (const char *p = a; *p && igual;) {
    size_t n = strcspn(p, "\x1f"); char *v = fmt("\x1f%s\x1f", dup_n(p, n));
    igual = strstr(tb, v) != NULL;
    p += n; if (*p) p++;
  }
  return igual;
}
size_t etiquetas_deseadas(const Cancion *c, const Grupo *g, Par p[8]) {
  size_t n = 0;
  if (c->res != E_ORDENADA || c->fija) return 0;
#define PONER(k, v, o) do { const char *v_ = (v), *o_ = (o); if (v_ && *v_ && !(o_ && !strcmp(v_, o_))) p[n++] = (Par){ k, v_ }; } while (0)
  PONER("TITLE", c->n_titulo, c->o_titulo);
  PONER("ARTIST", c->n_artista, c->o_artista);
  if (!g->suelta) PONER("ALBUM", g->album, c->o_album);
  if (!(g->varios && c->o_artista_album && es_varios(c->o_artista_album)) && (c->o_artista_album || strcmp(g->artista, c->n_artista))) PONER("ALBUMARTIST", g->artista, c->o_artista_album);
  if (c->sin_fecha && c->anio && c->o_album && strstr(c->o_album, fmt("%d", c->anio)) && !g->suelta) PONER("DATE", fmt("%d", c->anio), NULL);
  if (c->colaboradores) {
    char *todos = fmt("%s\x1f%s", c->n_artista, c->colaboradores);
    if (!mismos_valores(todos, c->o_artistas)) PONER("ARTISTS", todos, c->o_artistas);
    PONER("COMMENT", comentario_con(c), c->o_comentario);
  }
  return n;
}

int separar_para_ver(const char *texto) {
  cargar_grupos();
  const Credito *c = resolver_credito(limpiar(reparar(texto)), false);
  for (size_t i = 0; i < c->n; i++) printf("%s%s\n", i ? "  + " : "", canonico(&c->v[i]));
  if (c->duda) printf("  (%s)\n", c->duda);
  liberar();
  return 0;
}
