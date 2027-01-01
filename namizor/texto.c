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
  mem_recortar(o, (size_t)(p - o) + 1);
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
  mem_recortar(o, (size_t)(p - o) + 1);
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
  for (char *p = k; (p = strchr(p, ' ')); ) {                  /* "Chino & Nacho" y "Chino y Nacho" son el mismo */
    size_t l = !strncmp(p, " and ", 5) ? 4 : !strncmp(p, " y ", 3) ? 2 : 0;
    if (l) memmove(p, p + l, strlen(p + l) + 1); else p++;
  }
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
bool es_edicion(const char *txt) {
  char *k = plegar(txt);
  for (int i = 0; EDICION[i]; i++) if (palabra(k, EDICION[i])) return true;
  return false;
}

/* Quita los grupos entre parentesis o corchetes que cumplan el criterio. */
char *quitar_grupos(const char *s, bool (*quitar)(const char *)) {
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

char *recortar(char *s) {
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
  if (!strchr(s, ' ') && !strpbrk(plegar(s), "aeiouy")) return dup_txt(s);   /* "KSHMR" es una sigla */
  char *o = mem(strlen(s) * 2 + 4), *p = o;
  bool inicio = true;
  for (const unsigned char *u = (const unsigned char *)s; *u;) {
    uint32_t c; int n = leer(u, &c); if (!n) { n = 1; c = *u; } u += n;
    p += escribir(p, inicio ? mayuscula(c) : minuscula(c));
    inicio = (c == ' ' && !es_menor(u)) || c == '(' || c == '[' || c == '-' || c == '/' || c == '"';
  }
  *p = 0;
  mem_recortar(o, (size_t)(p - o) + 1);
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
  mem_recortar(o, (size_t)(p - o) + 1);
  return o;
}

/* ---- reparaciones de texto ---- */
static int byte_1252(uint32_t c) {                       /* caracter -> byte de Windows-1252, o -1 */
  static const uint16_t T[32] = { 0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152,
    0x8D, 0x17D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178 };
  if (c < 256) return (int)c;
  for (int i = 0; i < 32; i++) if (T[i] == c) return 0x80 + i;
  return -1;
}
char *reparar(const char *s) {
  if (!s) return NULL;
  char *t = a_utf8(s), *o = mem(strlen(t) + 1), *p = o;
  bool bien = true, varios = false;
  for (const unsigned char *u = (const unsigned char *)t; *u && bien;) {
    uint32_t c; int n = leer(u, &c); u += n ? n : 1;
    int x = n ? byte_1252(c) : -1;
    if (x < 0) bien = false; else *p++ = (char)x;
  }
  *p = 0;
  for (const unsigned char *u = (const unsigned char *)o; *u && bien;) {
    uint32_t c; int n = leer(u, &c);
    if (!n) bien = false; else { if (n > 1) varios = true; u += n; }
  }
  if (bien && varios) t = o;                             /* estaba codificado dos veces */
  static const char *const E[][2] = { { "&amp;", "&" }, { "&#39;", "'" }, { "&#039;", "'" }, { "&apos;", "'" }, { "&quot;", "\"" }, { NULL, NULL } };
  for (int i = 0; E[i][0]; i++) for (char *q; (q = strstr(t, E[i][0]));) { *q = *E[i][1]; memmove(q + 1, q + strlen(E[i][0]), strlen(q + strlen(E[i][0])) + 1); }
  return t;
}
char *quitar_cola_publicidad(char *s) {
  static const char *const C[] = { "official music video", "official lyric video", "official lyrics video", "official video", "official audio",
    "official visualizer", "lyric video", "video oficial", "audio oficial", "videoclip oficial", "video clip oficial", "video lyric", NULL };
  for (bool otra = true; otra;) {
    otra = false;
    size_t n = strlen(s);
    for (int i = 0; C[i] && !otra; i++) {
      size_t l = strlen(C[i]);
      if (n > l + 1 && igual_sin_caso(s + n - l, C[i]) && s[n - l - 1] == ' ') {
        size_t m = n - l - 1;
        while (m && strchr(" -|", s[m - 1])) m--;
        if (m) { s[m] = 0; otra = true; }
      }
    }
  }
  return s;
}
