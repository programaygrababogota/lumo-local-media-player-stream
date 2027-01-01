#include "comun.h"
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char AYUDA[] =
"Uso: " PROGRAMA " CARPETA [opciones]\n"
"     " PROGRAMA " --deshacer [REGISTRO]\n\n"
"Corrige los nombres de artistas, álbumes y canciones. \"Calvin Harris ft. Rihanna\" pasa a ser\n"
"\"Calvin Harris\", con Rihanna como colaboradora en los metadatos, y toda la música de cada\n"
"artista queda en una sola carpeta: Artista/Álbum (Año)/01 - Canción.\n"
"Sin --aplicar solo muestra los cambios y no toca ningún archivo. Nunca borra ni sobrescribe.\n\n"
"  --aplicar                 corregir de verdad\n"
"  --solo-etiquetas          corregir los metadatos sin mover ni renombrar archivos\n"
"  --detalle                 mostrar todos los cambios en pantalla\n"
"  --dejar-carpetas-vacias   no reunir en \"" CARPETA_VACIAS "\" las carpetas que queden vacías\n"
"  --reserva MEBIBYTES       espacio libre que siempre se conserva (1024)\n"
"  --hilos N                 lecturas simultáneas (4)\n"
"  --deshacer [REGISTRO]     revertir la última corrección, o la del registro indicado\n"
"  --si                      no pedir confirmación al deshacer\n\n"
"Decisiones que se recuerdan:\n"
"  --junto NOMBRE            es un solo artista, no se divide: --junto \"Hall & Oates\"\n"
"  --separar NOMBRE          son varios artistas, siempre se divide\n"
"  --olvidar NOMBRE          volver a decidir de forma automática\n"
"  --decisiones              mostrar las decisiones guardadas\n"
"  --probar NOMBRE           mostrar cómo se entiende un nombre\n"
"  --version, --ayuda\n";

static void corregir(const Opciones *op, const char *sello, Sesion *s) {
  Biblioteca b = { .op = *op };
  Opciones *o = &b.op;
  Plan p = {0};
  explorar(&b);
  leer_etiquetas(&b);
  if (g_interrumpido) goto fin;
  progreso("Comparando los nombres de %zu canciones", b.c.n);
  corregir_nombres(&b);
  agrupar(&b);
  resolver(&b);
  planear(&b, &p);
  Resumen r = escribir_reportes(&b, &p, sello);
  progreso_fin();
  printf("  Canciones: %zu\n  Artistas: %zu ahora, %zu después\n", b.c.n, r.antes, r.despues);
  printf("  Canciones por corregir: %zu\n  Archivos por mover: %zu\n  Por revisar: %zu\n\n", r.corregidas, p.n, r.revisar);
  size_t raiz_n = strlen(o->raiz) + 1, vistas = 0, tope = o->detalle ? b.c.n : 8;
  for (size_t i = 0; i < b.g.n; i++) for (size_t j = 0; j < b.g.v[i].n; j++) {
    const Cancion *c = &b.c.v[b.g.v[i].canciones[j]];
    Par q[8]; size_t n = etiquetas_deseadas(c, &b.g.v[i], q);
    char *de = *c->dir ? fmt("%s/%s/%s", o->raiz, c->dir, c->nombre) : fmt("%s/%s", o->raiz, c->nombre);
    bool mueve = c->destino && strcmp(c->destino, de);
    if ((!n && !mueve) || vistas++ >= tope) continue;
    printf("  %s\n", de + raiz_n);
    if (mueve) printf("    -> %s\n", c->destino + raiz_n);
    for (size_t k = 0; k < n; k++) if (strcmp(q[k].clave, "COMMENT")) {
      static const char *const E[][2] = { { "TITLE", "título" }, { "ARTIST", "artista" }, { "ALBUM", "álbum" }, { "ALBUMARTIST", "artista del álbum" }, { "DATE", "año" }, { "ARTISTS", "créditos" } };
      for (size_t e = 0; e < sizeof E / sizeof *E; e++) if (!strcmp(E[e][0], q[k].clave)) {
        char *v = dup_txt(q[k].valor); for (char *x = v; *x; x++) if (*x == 0x1f) *x = ';';
        printf("       %s: %s\n", E[e][1], v);
      }
    }
  }
  if (vistas > tope) printf("  ... y %zu más en el reporte.\n", vistas - tope);
  if (r.artistas) printf("\nReporte de artistas: %s\n", r.artistas);
  if (r.canciones) printf("Reporte de canciones: %s\n", r.canciones);
  fflush(stdout);
  if (s) aplicar(&b, &p, s);
fin:
  free(p.v); free(b.c.v); free(b.otros.v); free(b.g.v); mapa_liberar(&b.artistas); mapa_liberar(&b.conocidos);
}

int main(int argc, char **argv) {
  setlocale(LC_CTYPE, "");
  preparar_plataforma();
  Opciones op = { .vacias = true, .mover = true, .reserva = 1024ll << 20 }, *o = &op;
  o->hilos = nucleos() < 4 ? nucleos() : 4;
  const char *raiz = NULL; bool deshace = false, decidio = false;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
#define VALOR() (i + 1 < argc ? argv[++i] : (fatal("falta el valor de %s", a), ""))
    if (!strcmp(a, "--aplicar")) o->aplicar = true;
    else if (!strcmp(a, "--solo-etiquetas")) o->mover = false;
    else if (!strcmp(a, "--si")) o->sin_preguntar = true;
    else if (!strcmp(a, "--detalle")) o->detalle = true;
    else if (!strcmp(a, "--dejar-carpetas-vacias")) o->vacias = false;
    else if (!strcmp(a, "--junto") || !strcmp(a, "--separar") || !strcmp(a, "--olvidar")) {
      const char *v = VALOR();
      if (!guardar_decision(a + 2, v)) fatal("no se pudo guardar la decisión sobre \"%s\"", v);
      decidio = true;
    }
    else if (!strcmp(a, "--decisiones")) { mostrar_decisiones(); mem_liberar_todo(); return 0; }
    else if (!strcmp(a, "--probar")) { int r = separar_para_ver(VALOR()); mem_liberar_todo(); return r; }
    else if (!strcmp(a, "--reserva") || !strcmp(a, "--hilos")) {
      const char *v = VALOR(); char *f; long long n = strtoll(v, &f, 10);
      if (*f || !*v || n < 0 || n > 100000000) fatal("valor no válido para %s: %s", a, v);
      if (a[2] == 'r') o->reserva = n << 20; else o->hilos = n < 1 ? 1 : n > 64 ? 64 : (int)n;
    }
    else if (!strcmp(a, "--deshacer")) deshace = true;
    else if (!strcmp(a, "--version")) { puts(PROGRAMA " " VERSION_PROGRAMA); return 0; }
    else if (!strcmp(a, "--ayuda") || !strcmp(a, "-h") || !strcmp(a, "--help")) { fputs(AYUDA, stdout); return 0; }
    else if (a[0] == '-' && a[1]) fatal("opción desconocida: %s (vea --ayuda)", a);
    else if (raiz) fatal("solo se admite una carpeta; sobra \"%s\". Si la ruta tiene espacios, use comillas.", a);
    else raiz = a;
  }
  if (!raiz && !deshace) { if (decidio) { puts("Decisión guardada."); mem_liberar_todo(); return 0; } fputs(AYUDA, stderr); return 1; }
  if (!tomar_cerrojo()) fatal("ya hay otra copia de " PROGRAMA " en marcha");
  if (deshace) { int r = deshacer(raiz, o->sin_preguntar); mem_liberar_todo(); return r; }

  o->raiz = ruta_absoluta(raiz);
  if (!o->raiz || estado_ruta(o->raiz).tipo != T_CARPETA) fatal("no existe la carpeta %s", raiz);
  if (es_carpeta_peligrosa(o->raiz)) fatal("%s es una carpeta del sistema o su carpeta personal; indique solo la carpeta de música", o->raiz);
  int64_t libre = espacio_libre(o->raiz);
  printf("Carpeta: %s\nEspacio libre: %.1f gibibytes (reserva intocable: %.1f gibibytes)\n\n", o->raiz, (double)libre / (1 << 30), (double)o->reserva / (1 << 30));
  if (o->aplicar && libre >= 0 && libre < o->reserva) fatal("queda menos espacio libre que la reserva; libere espacio o baje --reserva");

  time_t ahora = time(NULL); char sello[32];
  strftime(sello, sizeof sello, "%Y%m%d-%H%M%S", localtime(&ahora));
  Sesion s;
  if (o->aplicar) sesion_abrir(&s, sello, "corregir");
  corregir(o, sello, o->aplicar ? &s : NULL);
  if (o->aplicar && o->mover && o->vacias && !g_interrumpido) agrupar_vacias(o->raiz, &s);

  int r = 0;
  if (o->aplicar) {
    sesion_cerrar(&s);
    if (g_interrumpido) puts("\nInterrumpido. Lo ya corregido se conserva; repita la misma orden para continuar.");
    printf("Registro para deshacer: %s\n", s.ruta);
    r = g_interrumpido ? 130 : s.errores ? 2 : 0;
  } else if (g_interrumpido) { puts("Interrumpido; no se cambió nada."); r = 130; }
  else puts("\nVista previa: no se cambió nada. Repita con --aplicar para hacerlo.");
  mem_liberar_todo();
  return r;
}
