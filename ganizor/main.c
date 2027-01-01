#include "comun.h"
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char AYUDA[] =
"Uso: " PROGRAMA " CARPETA [opciones]\n"
"     " PROGRAMA " --deshacer [REGISTRO]\n\n"
"Ordena música en Artista/Álbum (Año)/01 - Canción con los metadatos de los archivos\n"
"y los nombres de las carpetas. Trabaja solo en este equipo: no usa la red.\n"
"Sin --aplicar solo simula y no toca ningún archivo.\n"
"Nunca borra ni sobrescribe. Lo dudoso va a \"" CARPETA_MANUAL "\"\n"
"dentro de su propia carpeta de origen.\n\n"
"  --aplicar                    mover de verdad\n"
"  --destino CARPETA            ordenar hacia otra carpeta del mismo disco\n"
"  --detalle                    mostrar cada movimiento\n"
"  --incluir-manual             volver a intentar lo que está en \"" CARPETA_MANUAL "\"\n"
"  --dejar-carpetas-vacias      no reunir en \"" CARPETA_VACIAS "\" las carpetas que queden vacías\n"
"  --escribir-etiquetas         corregir también las etiquetas internas (se puede deshacer)\n"
"  --sin-caratulas              no guardar como archivo la carátula incluida en las canciones\n"
"  --reserva MEBIBYTES          espacio libre que siempre se conserva (1024)\n"
"  --hilos N                    lecturas simultáneas (4)\n"
"  --deshacer [REGISTRO]        revertir la última organización, o la del registro indicado\n"
"  --si                         no pedir confirmación al deshacer\n"
"  --version, --ayuda\n";
/* Una vuelta completa: leer, decidir, informar y, si corresponde, mover. */
static void organizar(const Opciones *op, const char *sello, Sesion *s, Mapa *artistas) {
  Biblioteca b = { .op = *op };
  Opciones *o = &b.op;
  Plan p = {0};
  explorar(&b);
  leer_etiquetas(&b);
  if (g_interrumpido) goto fin;
  agrupar(&b);
  resolver(&b);
  planear(&b, &p);
  size_t n[3] = {0}, quietas = 0;
  for (size_t i = 0; i < b.c.n; i++) {
    const Cancion *c = &b.c.v[i];
    n[c->res]++;
    char *de = *c->dir ? fmt("%s/%s/%s", o->raiz, c->dir, c->nombre) : fmt("%s/%s", o->raiz, c->nombre);
    if (!c->destino || !strcmp(de, c->destino)) quietas++;
  }
  char *rep = escribir_reporte(&b, &p, sello);
  printf("  Canciones: %zu. Otros archivos: %zu.\n  Ordenadas con metadatos:       %zu\n", b.c.n, b.otros.n, n[E_ORDENADA]);
  printf("  Requieren organización manual: %zu\n", n[E_MANUAL]);
  printf("  Ya estaban en su sitio:        %zu\n  Archivos por mover:            %zu\n\n", quietas, p.n);
  size_t raiz_n = strlen(o->raiz) + 1, dest_n = strlen(o->destino) + 1, tope = o->detalle ? p.n : p.n < 8 ? p.n : 8;
  for (size_t i = 0; i < tope; i++) printf("  %s\n    -> %s\n", p.v[i].de + raiz_n, strncmp(p.v[i].a, o->destino, dest_n - 1) ? p.v[i].a + raiz_n : p.v[i].a + dest_n);
  if (tope < p.n) printf("  ... y %zu más en el reporte.\n", p.n - tope);
  if (rep) printf("Reporte: %s\n", rep);
  fflush(stdout);
  if (s) aplicar(&b, &p, s);
  for (size_t i = 0; i < b.g.n; i++) if (b.g.v[i].dir_destino && strlen(b.g.v[i].dir_destino) > dest_n) {
    const char *a = b.g.v[i].dir_destino + dest_n;
    mapa_poner(artistas, caso_minimo(dup_n(a, strcspn(a, "/"))), 1);
  }
fin:
  free(p.v); free(b.c.v); free(b.otros.v); free(b.g.v); mapa_liberar(&b.artistas); mapa_liberar(&b.conocidos);
}

int main(int argc, char **argv) {
  setlocale(LC_CTYPE, "");
  preparar_plataforma();
  Opciones op = { .vacias = true, .caratulas = true, .reserva = 1024ll << 20 }, *o = &op;
  o->hilos = nucleos() < 4 ? nucleos() : 4;
  const char *raiz = NULL, *dest = NULL; bool deshace = false;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
#define VALOR() (i + 1 < argc ? argv[++i] : (fatal("falta el valor de %s", a), ""))
    if (!strcmp(a, "--aplicar")) o->aplicar = true;
    else if (!strcmp(a, "--sin-caratulas")) o->caratulas = false;
    else if (!strcmp(a, "--si")) o->sin_preguntar = true;
    else if (!strcmp(a, "--detalle")) o->detalle = true;
    else if (!strcmp(a, "--incluir-manual")) o->incluir_manual = true;
    else if (!strcmp(a, "--escribir-etiquetas")) o->etiquetas = true;
    else if (!strcmp(a, "--dejar-carpetas-vacias")) o->vacias = false;
    else if (!strcmp(a, "--destino")) dest = VALOR();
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
  if (!raiz && !deshace) { fputs(AYUDA, stderr); return 1; }
  if (!tomar_cerrojo()) fatal("ya hay otra copia de " PROGRAMA " en marcha");
  if (deshace) { int r = deshacer(raiz, o->sin_preguntar); mem_liberar_todo(); return r; }

  o->raiz = ruta_absoluta(raiz);
  if (!o->raiz || estado_ruta(o->raiz).tipo != T_CARPETA) fatal("no existe la carpeta %s", raiz);
  if (es_carpeta_peligrosa(o->raiz)) fatal("%s es una carpeta del sistema o su carpeta personal; indique solo la carpeta de música", o->raiz);
  o->destino = dest ? ruta_absoluta(dest) : o->raiz;
  if (!o->destino || estado_ruta(o->destino).tipo != T_CARPETA) fatal("la carpeta de destino no existe: %s", dest);
  if (dest && es_carpeta_peligrosa(o->destino)) fatal("%s no puede ser el destino", o->destino);
  if (estado_ruta(o->raiz).disp != estado_ruta(o->destino).disp)
    fatal("el destino está en otro disco o subvolumen. Pasar música de uno a otro exige copiar y borrar el original, y este programa nunca borra.");
  int64_t libre = espacio_libre(o->destino);
  printf("Carpeta: %s\nEspacio libre: %.1f gibibytes (reserva intocable: %.1f gibibytes)\n", o->raiz, (double)libre / (1 << 30), (double)o->reserva / (1 << 30));
  if (o->aplicar && libre >= 0 && libre < o->reserva)
    fatal("queda menos espacio libre que la reserva; libere espacio o baje --reserva");

  time_t ahora = time(NULL); char sello[32];
  strftime(sello, sizeof sello, "%Y%m%d-%H%M%S", localtime(&ahora));
  Sesion s; Mapa artistas = {0};
  if (o->aplicar) sesion_abrir(&s, sello, "organizar");

  puts("\nOrdenar con los metadatos y los nombres de las carpetas");
  organizar(o, sello, o->aplicar ? &s : NULL, &artistas);
  if (o->aplicar && o->vacias && !g_interrumpido) agrupar_vacias(o->raiz, &s);
  if (o->aplicar && !g_interrumpido && !strcmp(o->raiz, o->destino)) contar_restos(o->raiz, &artistas);
  mapa_liberar(&artistas);

  int r = 0;
  if (o->aplicar) {
    sesion_cerrar(&s);
    if (g_interrumpido) puts("\nInterrumpido. Lo ya movido se conserva; repita la misma orden para continuar.");
    printf("Registro para deshacer: %s\n", s.ruta);
    r = g_interrumpido ? 130 : s.errores ? 2 : 0;
  } else if (g_interrumpido) { puts("Interrumpido; no se movió nada."); r = 130; }
  else puts("\nSimulación: no se movió nada. Repita con --aplicar para hacerlo.");
  mem_liberar_todo();
  return r;
}
