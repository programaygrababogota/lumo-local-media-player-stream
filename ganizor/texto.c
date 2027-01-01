/* Normalizacion y comparacion de nombres. */
#include "comun.h"
#include "tabla_plegado.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Lee un punto de codigo; devuelve los bytes usados o 0 si la secuencia es invalida. */
static int leer(const unsigned char *s, uint32_t *c) {
  if (s[0] < 0x80) { *c = s[0]; return 1; }
  int n = s[0] >= 0xF0 && s[0] <= 0xF4 ? 4 : s[0] >= 0xE0 ? 3 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : 0;
  if (!n || s[0] > 0xF4) return 0;
  uint32_t v = s[0] & (0xFF >> (n + 1));
  for (int i = 1; i < n; i++) {
    if ((s[i] & 0xC0) != 0x80) return 0;
    v = v << 6 | (s[i] & 0x3F);
  }
  if ((n == 3 && v < 0x800) || (n == 4 && (v < 0x10000 || v > 0x10FFFF)) || (v >= 0xD800 && v < 0xE000))
    return 0;
  *c = v;
  return n;
}
static int escribir(char *o, uint32_t c) {
  if (c < 0x80) { o[0] = (char)c; return 1; }
  if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; }
  if (c < 0x10000) {
    o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63));
    return 3;
  }
  o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63));
  o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63));
  return 4;
}

char *a_utf8(const char *s) {
  if (!s) return NULL;
  char *o = mem(strlen(s) * 2 + 1), *p = o;
  for (const unsigned char *u = (const unsigned char *)s; *u;) {
    uint32_t c; int n = leer(u, &c);
    if (!n) { c = *u; n = 1; }             /* se interpreta como Latin-1 */
    p += escribir(p, c); u += n;
  }
  return o;
}

static uint32_t minuscula(uint32_t c) {
  if (c < 128) return (uint32_t)tolower((int)c);
  if ((c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
  if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return c | 1;
  if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return c & 1 ? c + 1 : c;
  if (c == 0x178) return 0xFF;
  if (c >= 0x1E00 && c <= 0x1EFF && !(c >= 0x1E95 && c <= 0x1E9F)) return c | 1;
  if (c >= 0x391 && c <= 0x3A9) return c + 32;
  if (c >= 0x410 && c <= 0x42F) return c + 32;
  if (c >= 0x400 && c <= 0x40F) return c + 80;
  return c;
}
static uint32_t mayuscula(uint32_t c) {
  if (c < 128) return (uint32_t)toupper((int)c);
  if ((c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) ||
      (c >= 0x430 && c <= 0x44F)) return c - 32;
  if (c >= 0x450 && c <= 0x45F) return c - 80;
  return c;
}

char *plegar(const char *s) {
  if (!s) return dup_txt("");
  char *o = mem(strlen(s) * 3 + 8), *p = o;
  bool esp = false;
#define SEP() do { esp = p > o; } while (0)
#define ESP() do { if (esp) { *p++ = ' '; esp = false; } } while (0)
  for (const unsigned char *u = (const unsigned char *)s; *u;) {
    uint32_t c; int n = leer(u, &c);
    if (!n) { c = *u; n = 1; }
    u += n;
    if (c >= 0x300 && c <= 0x36F) continue;                     /* diacriticos combinados */
    if (c == '\'' || c == '.' || c == '`' || c == 0xB4 || c == 0x2018 || c == 0x2019 || c == 0x2BC) continue;
    if (c == '&' || c == '+') { SEP(); ESP(); memcpy(p, "and", 3); p += 3; SEP(); continue; }
    if (c < 128) {
      if (isalnum((int)c)) { ESP(); *p++ = (char)tolower((int)c); } else SEP();
      continue;
    }
    const char *t = c >= 0xC0 && c <= 0x24F ? PLEGADO_A[c - 0xC0]
                  : c >= 0x1E00 && c <= 0x1EFF ? PLEGADO_B[c - 0x1E00] : NULL;
    if (t && *t) { ESP(); size_t l = strlen(t); memcpy(p, t, l); p += l; continue; }
    if (c < 0xC0 || c == 0xD7 || c == 0xF7 || (c >= 0x2000 && c <= 0x2BFF) || (c >= 0x3000 && c <= 0x303F)) {
      SEP(); continue;
    }
    ESP(); p += escribir(p, minuscula(c));
  }
  *p = 0;
  if (p == o) {                                 /* solo signos, como "!!!" */
    for (const char *q = s; *q; q++) if (!isspace((unsigned char)*q)) *p++ = *q;
    *p = 0;
  }
  return o;
}

static char *sin_espacios(char *s) {
  char *p = s;
  for (const char *q = s; *q; q++) if (*q != ' ') *p++ = *q;
  *p = 0;
  return s;
}
char *clave_artista(const char *s) {
  char *k = plegar(s);
  size_t n = strlen(k);
  if (n > 4 && !strcmp(k + n - 4, " the")) k[n - 4] = 0;       /* "Beatles, The" */
  if (!strncmp(k, "the ", 4) && k[4]) k += 4;
  return sin_espacios(k);
}

bool igual_sin_caso(const char *a, const char *b) {
  for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
  return *a == *b;
}
bool contiene_sin_caso(const char *s, const char *sub) {
  size_t n = strlen(sub);
  for (; *s; s++) {
    size_t i = 0;
    while (i < n && s[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)sub[i])) i++;
    if (i == n) return true;
  }
  return n == 0;
}

/* Contiene la palabra completa en un texto ya plegado. */
static bool palabra(const char *plegado, const char *w) {
  size_t n = strlen(w);
  for (const char *p = plegado; (p = strstr(p, w)); p++)
    if ((p == plegado || p[-1] == ' ') && (p[n] == ' ' || !p[n])) return true;
  return false;
}

static const char *const PUBLICIDAD[] = { "official video", "official audio", "official music video",
  "official lyric video", "lyric video", "lyrics video", "official visualizer", "visualizer", "video oficial",
  "audio oficial", "videoclip oficial", "video clip oficial", "video lyric", "con letra", "lyrics", "letra", "320kbps", "320 kbps",
  "128kbps", "128 kbps", "192 kbps", "192kbps", "256 kbps", "256kbps", "320", "flac", "mp3", "hq", "hd", "full album", "album completo",
  "web", "cd rip", "cdrip", "vinyl rip", "24bit", "16bit", "24 bit", "16 bit", "lossless", NULL };
static const char *const EDICION[] = { "remaster", "remastered", "remasterizado", "remasterizada", "remastering",
  "feat", "ft", "featuring", "explicit", "album version", "bonus track", "deluxe", "deluxe edition", "expanded", "expanded edition",
  "anniversary edition", "special edition", "limited edition", "edicion especial", "edicion de lujo", "bonus", NULL };

static bool es_publicidad(const char *txt) {
  char *k = plegar(txt);
  if (contiene_sin_caso(txt, "www.") || contiene_sin_caso(txt, "http")) return true;
  static const char *const DOM[] = { ".com", ".net", ".org", ".ru", ".info", NULL };
  for (int i = 0; DOM[i]; i++) if (!strchr(txt, ' ') && contiene_sin_caso(txt, DOM[i])) return true;
  for (int i = 0; PUBLICIDAD[i]; i++) if (!strcmp(k, PUBLICIDAD[i])) return true;
  return false;
}
static bool es_edicion(const char *txt) {
  char *k = plegar(txt);
  for (int i = 0; EDICION[i]; i++) if (palabra(k, EDICION[i])) return true;
  return false;
}

/* Quita los grupos entre parentesis o corchetes que cumplan el criterio. */
static char *quitar_grupos(const char *s, bool (*quitar)(const char *)) {
  char *o = mem(strlen(s) + 1), *p = o;
  for (const char *q = s; *q;) {
    char cierre = *q == '(' ? ')' : *q == '[' ? ']' : *q == '{' ? '}' : 0;
    const char *f = cierre ? strchr(q + 1, cierre) : NULL;
    if (f && quitar(dup_n(q + 1, (size_t)(f - q - 1)))) { q = f + 1; continue; }
    *p++ = *q++;
  }
  *p = 0;
  return o;
}

static char *recortar(char *s) {
  while (isspace((unsigned char)*s)) s++;
  size_t n = strlen(s);
  while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
  return s;
}

char *limpiar(const char *s) {
  if (!s) return NULL;
  char *t = a_utf8(s), *o = t, *p = t;
  bool con_espacio = strchr(t, ' ') != NULL, esp = false;
  for (const char *q = t; *q;) {
    unsigned char ch = (unsigned char)*q;
    bool nbsp = ch == 0xC2 && (unsigned char)q[1] == 0xA0;
    if (nbsp || isspace(ch) || ch < 32 || ch == 127 || (ch == '_' && !con_espacio)) {
      esp = p > o; q += nbsp ? 2 : 1; continue;
    }
    if (!strncmp(q, "\xEF\xBB\xBF", 3)) { q += 3; continue; }
    if (esp && p < q) *p++ = ' ';
    esp = false;
    *p++ = *q++;
  }
  *p = 0;
  return recortar(quitar_grupos(o, es_publicidad));
}

char *limpiar_titulo(const char *s) {
  char *t = limpiar(s);
  if (!t || !*t) return NULL;
  return t;
}

static char *para_comparar(const char *s) {
  char *t = quitar_grupos(s, es_edicion);
  for (char *p = t; (p = strstr(p, " - ")); p += 3)       /* "Titulo - 2011 Remaster" */
    if (es_edicion(p + 3)) { *p = 0; break; }
  char *a = artista_principal(t);                         /* corta "feat. X" */
  char *k = plegar(a && *a ? a : t);
  return *k ? k : plegar(s);
}

static bool es_romano(const char *w, size_t n) {
  static const char *const R[] = { "ii", "iii", "iv", "v", "vi", "vii", "viii", "ix", "x", "xi", "xii", NULL };
  for (int i = 0; R[i]; i++) if (strlen(R[i]) == n && !strncmp(R[i], w, n)) return true;
  return false;
}
/* Extrae los numeros de un texto plegado: "vol 1" y "vol 2" jamas son lo mismo. */
static char *numeros(const char *k) {
  char *o = mem(strlen(k) * 2 + 2), *p = o;
  for (const char *q = k; *q;) {
    size_t n = strcspn(q, " ");
    bool dig = n > 0;
    for (size_t i = 0; i < n; i++) if (!isdigit((unsigned char)q[i])) dig = false;
    if (dig || es_romano(q, n)) {
      const char *w = q; size_t l = n;
      while (dig && l > 1 && *w == '0') { w++; l--; }
      memcpy(p, w, l); p += l; *p++ = ',';
    }
    q += n; while (*q == ' ') q++;
  }
  *p = 0;
  return o;
}

static double similitud_plegada(const char *a, const char *b) {
  if (!*a || !*b) return 0;
  if (!strcmp(a, b)) return 1;
  enum { MAX = 256 };
  uint32_t x[MAX], y[MAX]; int n = 0, m = 0;
  for (const unsigned char *u = (const unsigned char *)a; *u && n < MAX;) {
    int l = leer(u, &x[n]); if (!l) { x[n] = *u; l = 1; } u += l; if (x[n] != ' ') n++;
  }
  for (const unsigned char *u = (const unsigned char *)b; *u && m < MAX;) {
    int l = leer(u, &y[m]); if (!l) { y[m] = *u; l = 1; } u += l; if (y[m] != ' ') m++;
  }
  if (!n || !m) return 0;
  int f[MAX + 1];
  for (int j = 0; j <= m; j++) f[j] = j;
  for (int i = 1; i <= n; i++) {
    int diag = f[0]; f[0] = i;
    for (int j = 1; j <= m; j++) {
      int t = f[j], v = diag + (x[i - 1] != y[j - 1]);
      if (f[j] + 1 < v) v = f[j] + 1;
      if (f[j - 1] + 1 < v) v = f[j - 1] + 1;
      f[j] = v; diag = t;
    }
  }
  double r = 1.0 - (double)f[m] / (n > m ? n : m);
  if (strcmp(numeros(a), numeros(b)) && r > 0.5) r = 0.5;
  return r;
}
double similitud(const char *a, const char *b) { return similitud_plegada(plegar(a), plegar(b)); }
double similitud_titulo(const char *a, const char *b) {
  double x = similitud(a, b);
  if (x >= 0.999) return x;
  double y = 0.97 * similitud_plegada(para_comparar(a), para_comparar(b));
  return x > y ? x : y;
}
char *clave_album(const char *s) {
  char *k = plegar(quitar_grupos(s ? s : "", es_publicidad));
  if (!strncmp(k, "the ", 4) && k[4]) k += 4;
  return sin_espacios(k);
}

static int anio_valido(const char *s) {
  for (int i = 0; i < 4; i++) if (!isdigit((unsigned char)s[i])) return 0;
  if (isdigit((unsigned char)s[4])) return 0;
  int a = atoi(s);
  return a >= 1900 && a <= 2100 ? a : 0;
}
static bool solo_anio(const char *t) {
  while (*t == ' ') t++;
  return anio_valido(t) && (!t[4] || strspn(t + 4, " -0123456789") == strlen(t + 4));
}
char *limpiar_album(const char *s, int *anio) {
  char *t = limpiar(s);
  if (!t) return NULL;
  int a = 0;
  for (char *p = t; *p; p++)
    if ((*p == '(' || *p == '[') && (a = anio_valido(p + 1)) && strchr(") ]-", p[5])) break; else a = 0;
  char *sin = recortar(quitar_grupos(t, solo_anio));
  if (!*sin) sin = t;
  int b = anio_valido(sin);                               /* "1997 - Album" */
  if (b && !strncmp(sin + 4, " - ", 3) && sin[7]) { a = b; sin += 7; }
  if (anio && a && !*anio) *anio = a;
  return recortar(sin);
}

char *artista_principal(const char *s) {
  if (!s) return NULL;
  char *t = dup_txt(s);
  static const char *const CORTE[] = { " feat. ", " feat ", " ft. ", " ft ", " featuring ", " (feat", " [feat",
    " (ft", " [ft", " f/ ", "; ", ";", NULL };
  for (int i = 0; CORTE[i]; i++) {
    size_t n = strlen(CORTE[i]);
    for (char *p = t; *p; p++) {
      size_t j = 0;
      while (j < n && tolower((unsigned char)p[j]) == CORTE[i][j]) j++;
      if (j == n && p > t) { *p = 0; break; }
    }
  }
  return recortar(t);
}

/* Articulos y preposiciones que van en minuscula dentro de un nombre. */
static bool es_menor(const unsigned char *u) {
  static const char *const W[] = { "de", "del", "la", "las", "el", "los", "y", "e", "o", "en", "a", "al", "con", "por",
    "para", "un", "una", "of", "the", "and", "in", "to", "an", "or", "for", "on", "at", "da", "do", "dos", NULL };
  size_t n = strcspn((const char *)u, " ");
  if (!u[n]) return false;                                 /* la ultima palabra lleva mayuscula */
  for (int i = 0; W[i]; i++) {
    size_t k = 0;
    while (k < n && W[i][k] && tolower(u[k]) == W[i][k]) k++;
    if (k == n && !W[i][k]) return true;
  }
  return false;
}
char *mejorar_mayusculas(const char *s) {
  if (!s) return NULL;
  int may = 0, min = 0;
  for (const unsigned char *u = (const unsigned char *)s; *u;) {
    uint32_t c; int n = leer(u, &c); if (!n) { n = 1; c = *u; } u += n;
    if (mayuscula(c) != c) min++; else if (minuscula(c) != c) may++;
  }
  if ((may && min) || (may && may <= 4) || !(may + min)) return dup_txt(s);
  char *o = mem(strlen(s) * 2 + 4), *p = o;
  bool inicio = true;
  for (const unsigned char *u = (const unsigned char *)s; *u;) {
    uint32_t c; int n = leer(u, &c); if (!n) { n = 1; c = *u; } u += n;
    p += escribir(p, inicio ? mayuscula(c) : minuscula(c));
    inicio = (c == ' ' && !es_menor(u)) || c == '(' || c == '[' || c == '-' || c == '/' || c == '"';
  }
  *p = 0;
  return o;
}

char *sanear(const char *s, size_t max) {
  char *t = a_utf8(s ? s : ""), *o = mem(strlen(t) * 2 + 8), *p = o;
  for (const char *q = t; *q; q++) {
    unsigned char c = (unsigned char)*q;
    if (c < 32 || c == 127) continue;
    if (c == ':') {
      if (q[1] == ' ' && p > o && p[-1] != ' ') { *p++ = ' '; *p++ = '-'; } else *p++ = '-';
    } else if (strchr("/\\|", c)) *p++ = '-';
    else if (c == '"') *p++ = '\'';
    else if (c == '<') *p++ = '(';
    else if (c == '>') *p++ = ')';
    else if (c == '?' || c == '*') continue;
    else *p++ = (char)c;
  }
  *p = 0;
  o = recortar(o);
  size_t n = strlen(o);
  if (n > max) { n = max; while (n && ((unsigned char)o[n] & 0xC0) == 0x80) n--; o[n] = 0; }
  while (n && (o[n - 1] == ' ' || o[n - 1] == '.')) o[--n] = 0;   /* no validos al final en Windows */
  while (*o == '.') *o++ = '_';
  while (*o == '_' && o[1] == '_') o++;
  if (!*o || !strcmp(o, "_")) {                                     /* "???" y similares */
    char *q = o = mem(strlen(t) + 2);
    for (const char *r = t; *r; r++) *q++ = strchr("?*./\\<>:|\" ", *r) ? '_' : *r;
    if (q == o) *q++ = '_';
    *q = 0;
    if (strlen(o) > max) o[max] = 0;
  }
  static const char *const RES[] = { "con", "prn", "aux", "nul", NULL };
  for (int i = 0; RES[i]; i++) if (igual_sin_caso(o, RES[i])) return fmt("%s_", o);
  if ((!strncmp(plegar(o), "com", 3) || !strncmp(plegar(o), "lpt", 3)) && strlen(o) == 4 && isdigit((unsigned char)o[3]))
    return fmt("%s_", o);
  return o;
}

bool es_varios(const char *s) {
  if (!s) return false;
  char *k = plegar(s);
  static const char *const V[] = { "various artists", "various", "va", "varios", "varios artistas",
    "varios interpretes", "v a", "various artist", NULL };
  for (int i = 0; V[i]; i++) if (!strcmp(k, V[i])) return true;
  return false;
}

bool es_generico(const char *s) {
  static const char *const G[] = { "music", "musica", "my music", "mi musica", "descargas", "downloads", "download", "varios", "varias",
    "nueva carpeta", "new folder", "albums", "albumes", "album", "discos", "disco", "discografia", "discography", "canciones", "songs",
    "mp3", "flac", "wav", "ogg", "playlist", "playlists", "lista", "listas", "mix", "mixes", "random", "otros", "otras", "other", "misc",
    "sin clasificar", "por organizar", "organizar", "nuevo", "nueva", "nuevas", "new", "temp", "tmp", "torrents", "compartido", "shared",
    "soundtrack", "soundtracks", "ost", "bandas sonoras", "favoritas", "favoritos", "singles", "sencillos", "rock", "rock en espanol", "pop",
    "metal", "salsa", "merengue", "vallenato", "vallenatos", "cumbia", "reggaeton", "reggae", "rap", "hip hop", "jazz", "blues", "clasica",
    "classical", "electronica", "electronic", "house", "techno", "trance", "indie", "punk", "latina", "baladas", "boleros", "rancheras",
    "bachata", "tropical", "folk", "country", "funk", "soul", "disco music", "navidad", "infantil", "youtube", "spotify", "audio", "media",
    "canciones sueltas", "organizacion manual requerida", "carpetas vacias", NULL };
  char *k = plegar(s ? s : "");
  if (strlen(k) < 2 || strspn(k, "0123456789 ") == strlen(k)) return true;
  for (int i = 0; G[i]; i++) if (!strcmp(k, G[i])) return true;
  return false;
}

bool es_relleno(const char *s) {
  if (!s) return true;
  char *k = plegar(s);
  if (!*k) return true;
  static const char *const R[] = { "unknown", "unknown artist", "unknown album", "unknown title", "desconocido",
    "artista desconocido", "album desconocido", "titulo desconocido", "untitled album", "no artist", "no title",
    "no album", "sin titulo", "sin album", "sin artista", "null", "none", "n a", NULL };
  for (int i = 0; R[i]; i++) if (!strcmp(k, R[i])) return true;
  static const char *const P[] = { "track", "pista", "audiotrack", "audio track", "cancion", "titel", NULL };
  for (int i = 0; P[i]; i++) {
    size_t n = strlen(P[i]);
    if (!strncmp(k, P[i], n) && k[n] && strspn(k + n, " 0123456789") == strlen(k + n)) return true;
  }
  return false;
}

int numero_disco(const char *carpeta) {
  char *k = plegar(carpeta);
  static const char *const P[] = { "cd", "disc", "disk", "disco", NULL };
  for (int i = 3; i >= 0; i--) {
    size_t n = strlen(P[i]);
    if (strncmp(k, P[i], n)) continue;
    const char *q = k + n; while (*q == ' ') q++;
    if (isdigit((unsigned char)*q)) {
      int d = atoi(q);
      while (isdigit((unsigned char)*q)) q++;
      if ((!*q || *q == ' ') && d > 0 && d < 100) return d;
    }
  }
  return 0;
}

char *caso_minimo(const char *ruta) {
  char *o = mem(strlen(ruta) * 2 + 1), *p = o;
  for (const unsigned char *u = (const unsigned char *)ruta; *u;) {
    uint32_t c; int n = leer(u, &c);
    if (!n) { *p++ = (char)*u++; continue; }
    u += n; p += escribir(p, minuscula(c));
  }
  *p = 0;
  return o;
}
