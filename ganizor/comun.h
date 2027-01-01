/* Ganizor: declaraciones compartidas. */
#ifndef COMUN_H
#define COMUN_H
#ifdef _WIN32
#define __USE_MINGW_ANSI_STDIO 1
#define FORMATO __attribute__((format(gnu_printf, 1, 2)))
#else
#define FORMATO __attribute__((format(printf, 1, 2)))
#endif
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define PROGRAMA "ganizor"
#define VERSION_PROGRAMA "1.0.0"
#define CARPETA_MANUAL "organizacion manual requerida"
#define CARPETA_VACIAS "carpetas vacías"
#define CARPETA_SUELTAS "Canciones sueltas"
#define VARIOS_ARTISTAS "Varios artistas"

/* ---------- util.c ---------- */
/* Memoria del programa: vive hasta el final, se pide con un cerrojo interno. */
void *mem(size_t n);                       /* inicializada en cero */
char *dup_txt(const char *s);              /* NULL -> NULL */
char *dup_n(const char *s, size_t n);
char *fmt(const char *f, ...) FORMATO;
void mem_liberar_todo(void);
_Noreturn void fatal(const char *f, ...) FORMATO;
void aviso(const char *f, ...) FORMATO;
void progreso(const char *f, ...) FORMATO;
void progreso_fin(void);

typedef struct { char **clave; intptr_t *valor; size_t cap, n; } Mapa;
intptr_t *mapa_buscar(const Mapa *m, const char *k);  /* NULL si no existe */
void mapa_poner(Mapa *m, const char *k, intptr_t v);
void mapa_liberar(Mapa *m);

#define VEC(T) struct { T *v; size_t n, cap; }
#define VEC_PUSH(vec, x) do { \
  if ((vec).n == (vec).cap) { \
    (vec).cap = (vec).cap ? (vec).cap * 2 : 64; \
    void *p_ = realloc((vec).v, (vec).cap * sizeof *(vec).v); \
    if (!p_) fatal("memoria insuficiente"); \
    (vec).v = p_; } \
  (vec).v[(vec).n++] = (x); } while (0)

/* ---------- texto.c ---------- */
char *a_utf8(const char *s);               /* repara texto que no sea UTF-8 valido */
char *plegar(const char *s);               /* minusculas, sin tildes ni signos */
char *clave_artista(const char *s);        /* clave de comparacion de artistas */
char *clave_album(const char *s);
double similitud(const char *a, const char *b);        /* 0..1 */
double similitud_titulo(const char *a, const char *b); /* ignora "remastered", "feat." */
char *limpiar(const char *s);              /* espacios, guiones bajos, publicidad */
char *limpiar_titulo(const char *s);
char *limpiar_album(const char *s, int *anio);
char *artista_principal(const char *s);    /* sin "feat. ..." */
char *mejorar_mayusculas(const char *s);
char *sanear(const char *s, size_t max);   /* apto como nombre en cualquier sistema */
bool es_varios(const char *s);
bool es_generico(const char *s);           /* "Descargas", "Rock", "Nueva carpeta"... */
bool es_relleno(const char *s);            /* "Unknown Artist", "Track 01"... */
int  numero_disco(const char *carpeta);    /* "CD2" -> 2; 0 si no aplica */
bool contiene_sin_caso(const char *s, const char *sub);
bool igual_sin_caso(const char *a, const char *b);
char *caso_minimo(const char *ruta);       /* clave de ruta sin distinguir mayusculas */

/* ---------- plataforma.c ---------- */
typedef enum { T_NADA, T_ARCHIVO, T_CARPETA, T_OTRO } TipoRuta;
typedef struct { TipoRuta tipo; int64_t tam; uint64_t disp, inodo; int64_t mod; } Estado_ruta;
Estado_ruta estado_ruta(const char *ruta);            /* no sigue enlaces simbolicos */
/* Renombra sin sobrescribir jamas. 0, o un errno. */
int mover_sin_reemplazar(const char *de, const char *a);
int crear_carpetas(const char *ruta);                 /* 0, o un errno */
int64_t espacio_libre(const char *ruta);              /* -1 si no se sabe */
char *ruta_absoluta(const char *ruta);                /* NULL si no existe */
char *ruta_padre(const char *ruta);
const char *carpeta_datos(void);
bool es_carpeta_peligrosa(const char *ruta);          /* raiz del sistema o carpeta personal */
int nucleos(void);
int sincronizar(FILE *f);
void sincronizar_disco(void);
bool tomar_cerrojo(void);
FILE *crear_exclusivo(const char *ruta);              /* falla si ya existe */
extern volatile int g_interrumpido;
void preparar_plataforma(void);
bool hay_persona(void);                               /* la entrada es una terminal */

/* ---------- modelo ---------- */
typedef enum { E_NADA, E_ORDENADA, E_MANUAL } Resultado;

typedef struct {
  char *dir, *nombre, *ext;    /* dir relativa a la raiz; "" es la raiz */
  int64_t tam;
  bool legible;
  char *titulo, *artista, *album, *artista_album;
  bool inf_titulo, inf_artista, inf_album;            /* deducido del nombre, no de etiquetas */
  bool fija;                                          /* ya esta en su sitio: no se renombra */
  int pista, disco, anio, dur_ms, tasa;
  char *dir_artista;           /* artista segun las carpetas */
  Resultado res;
  char *motivo;
  char *n_titulo, *n_artista;
  int n_pista, n_disco;
  char *destino;                                      /* ruta absoluta; NULL = no se mueve */
} Cancion;

typedef struct {
  char *dir;
  int *canciones; size_t n;
  bool suelta;                 /* cancion sin album */
  bool fijo;                   /* sin etiquetas, pero ya en Artista/Album (Anio)/NN - Titulo */
  char *artista, *album; bool varios, inferido;
  int anio;
  Resultado res;
  char *motivo;
  int discos;
  char *dir_destino;
} Grupo;

typedef struct { char *dir, *nombre; } Otro;          /* archivos que no son audio */

typedef struct {
  char *raiz, *destino;
  bool aplicar, caratulas, etiquetas, vacias, detalle, incluir_manual, sin_preguntar;
  int64_t reserva;
  int hilos;
} Opciones;

typedef struct {
  Opciones op;
  VEC(Cancion) c;
  VEC(Otro) otros;
  VEC(Grupo) g;
  Mapa conocidos;              /* artistas que aparecen en alguna etiqueta */
  Mapa artistas;               /* clave -> nombre canonico (char *) */
  size_t enlaces, ilegibles, otros_discos;
} Biblioteca;

typedef struct { char *datos; size_t n; } Cuerpo;

/* ---------- silencio.cpp ---------- */
void silenciar_taglib(void);

/* ---------- etiquetas.c ---------- */
bool caratula_incrustada(const char *ruta, Cuerpo *c);
void leer_etiquetas(Biblioteca *b);
typedef struct { const char *clave, *valor; } Par;
/* Cambia solo las propiedades distintas; anota los valores previos en el registro. */
int escribir_etiquetas(const char *ruta, const Par *p, size_t n, FILE *registro);
int restaurar_etiqueta(const char *ruta, const char *clave, char *valores);

/* ---------- biblioteca.c ---------- */
void explorar(Biblioteca *b);
void agrupar(Biblioteca *b);
void resolver(Biblioteca *b);

/* ---------- plan.c ---------- */
typedef struct { char *de, *a, *temporal; bool hecho; } Movimiento;
typedef VEC(Movimiento) Plan;
void planear(Biblioteca *b, Plan *p);
char *escribir_reporte(const Biblioteca *b, const Plan *p, const char *sello);

/* ---------- ejecucion.c ---------- */
typedef struct { FILE *f; char *ruta; size_t base; int hechos, errores; } Sesion;
void sesion_abrir(Sesion *s, const char *sello, const char *tipo);
void aplicar(Biblioteca *b, Plan *p, Sesion *s);
void agrupar_vacias(const char *raiz, Sesion *s);
void contar_restos(const char *raiz, const Mapa *artistas);
void sesion_cerrar(Sesion *s);
int deshacer(const char *registro, bool sin_preguntar);
#endif
