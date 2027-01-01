/* Unica capa que toca el sistema de archivos con operaciones de cambio.
 * Regla del programa: aqui no existe ninguna llamada que borre o sobrescriba. */
#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#define _FILE_OFFSET_BITS 64
#include "comun.h"
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif
#ifdef __linux__
#include <sys/syscall.h>
#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE 1
#endif
#endif

volatile int g_interrumpido;
static void al_interrumpir(int s) { (void)s; g_interrumpido = 1; }

void preparar_plataforma(void) {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);
  signal(SIGINT, al_interrumpir);
#else
  struct sigaction a; memset(&a, 0, sizeof a);
  a.sa_handler = al_interrumpir; a.sa_flags = SA_RESTART;
  sigaction(SIGINT, &a, NULL); sigaction(SIGTERM, &a, NULL); sigaction(SIGHUP, &a, NULL);
#endif
}

#ifdef _WIN32
static int error_windows(void) {
  switch (GetLastError()) {
    case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: return EEXIST;
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: return ENOENT;
    case ERROR_ACCESS_DENIED: case ERROR_SHARING_VIOLATION: return EACCES;
    case ERROR_NOT_SAME_DEVICE: return EXDEV;
    case ERROR_DISK_FULL: return ENOSPC;
    default: return EIO;
  }
}
/* El manifiesto fija UTF-8 como pagina de codigos: las funciones "A" reciben UTF-8. */
Estado_ruta estado_ruta(const char *ruta) {
  Estado_ruta e = {0};
  DWORD at = GetFileAttributesA(ruta);
  if (at == INVALID_FILE_ATTRIBUTES) return e;
  if (at & FILE_ATTRIBUTE_REPARSE_POINT) { e.tipo = T_OTRO; return e; }
  e.tipo = at & FILE_ATTRIBUTE_DIRECTORY ? T_CARPETA : T_ARCHIVO;
  HANDLE h = CreateFileA(ruta, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                         OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  if (h != INVALID_HANDLE_VALUE) {
    BY_HANDLE_FILE_INFORMATION i;
    if (GetFileInformationByHandle(h, &i)) {
      e.disp = i.dwVolumeSerialNumber;
      e.inodo = (uint64_t)i.nFileIndexHigh << 32 | i.nFileIndexLow;
      e.tam = (int64_t)((uint64_t)i.nFileSizeHigh << 32 | i.nFileSizeLow);
      uint64_t t = (uint64_t)i.ftLastWriteTime.dwHighDateTime << 32 | i.ftLastWriteTime.dwLowDateTime;
      e.mod = (int64_t)(t / 10000000ull) - 11644473600ll;
    }
    CloseHandle(h);
  }
  return e;
}
#else
Estado_ruta estado_ruta(const char *ruta) {
  Estado_ruta e = {0};
  struct stat s;
  if (lstat(ruta, &s)) return e;
  e.tipo = S_ISREG(s.st_mode) ? T_ARCHIVO : S_ISDIR(s.st_mode) ? T_CARPETA : T_OTRO;
  e.tam = (int64_t)s.st_size; e.disp = (uint64_t)s.st_dev; e.inodo = (uint64_t)s.st_ino;
  e.mod = (int64_t)s.st_mtime;
  return e;
}
#endif

int mover_sin_reemplazar(const char *de, const char *a) {
  Estado_ruta d = estado_ruta(a);
  if (d.tipo != T_NADA) {
    /* En discos que no distinguen mayusculas el destino puede ser el mismo archivo. */
    Estado_ruta o = estado_ruta(de);
    if (!(strcmp(de, a) && igual_sin_caso(caso_minimo(de), caso_minimo(a)) &&
          o.inodo && o.inodo == d.inodo && o.disp == d.disp)) return EEXIST;
#ifdef _WIN32
    return MoveFileExA(de, a, 0) ? 0 : error_windows();
#else
    return rename(de, a) ? errno : 0;
#endif
  }
#if defined(_WIN32)
  return MoveFileExA(de, a, MOVEFILE_WRITE_THROUGH) ? 0 : error_windows();   /* sin REPLACE ni COPY */
#elif defined(__linux__)
  if (!syscall(SYS_renameat2, AT_FDCWD, de, AT_FDCWD, a, RENAME_NOREPLACE)) return 0;
  if (errno != EINVAL && errno != ENOSYS) return errno;
  /* El sistema de archivos no ofrece la variante atomica; ya se comprobo que el destino esta libre. */
  return rename(de, a) ? errno : 0;
#elif defined(__APPLE__)
  if (!renamex_np(de, a, RENAME_EXCL)) return 0;
  if (errno != ENOTSUP && errno != EINVAL) return errno;
  return rename(de, a) ? errno : 0;
#else
  return rename(de, a) ? errno : 0;
#endif
}

static bool es_separador(char c) {
#ifdef _WIN32
  return c == '/' || c == '\\';
#else
  return c == '/';
#endif
}

int crear_carpetas(const char *ruta) {
  char *t = dup_txt(ruta);
  for (char *p = t + 1;; p++) {
    if (*p && !es_separador(*p)) continue;
    char c = *p; *p = 0;
#ifdef _WIN32
    if (strlen(t) > 2 && _mkdir(t) && errno != EEXIST && errno != EACCES) return errno;
#else
    if (mkdir(t, 0777) && errno != EEXIST) {
      int e = errno;
      if (estado_ruta(t).tipo != T_CARPETA) return e;
    }
#endif
    if (!c) break;
    *p = c;
  }
  TipoRuta f = estado_ruta(t).tipo;
  return f == T_CARPETA || f == T_OTRO ? 0 : ENOTDIR;
}

int64_t espacio_libre(const char *ruta) {
#ifdef _WIN32
  ULARGE_INTEGER l;
  return GetDiskFreeSpaceExA(ruta, &l, NULL, NULL) ? (int64_t)l.QuadPart : -1;
#else
  struct statvfs s;
  return statvfs(ruta, &s) ? -1 : (int64_t)s.f_bavail * (int64_t)s.f_frsize;
#endif
}

char *ruta_absoluta(const char *ruta) {
#ifdef _WIN32
  char *r = _fullpath(NULL, ruta, 0);
  if (r && estado_ruta(r).tipo == T_NADA) { free(r); r = NULL; }
  if (r) for (char *p = r; *p; p++) if (*p == '\\') *p = '/';
#else
  char *r = realpath(ruta, NULL);
#endif
  char *d = dup_txt(r);
  free(r);
  size_t n = d ? strlen(d) : 0;
  if (n > 3 && d[n - 1] == '/') d[n - 1] = 0;
  return d;
}

char *ruta_padre(const char *ruta) {
  size_t n = strlen(ruta);
  while (n && !es_separador(ruta[n - 1])) n--;
  return n > 1 ? dup_n(ruta, n - 1) : dup_txt("/");
}

static const char *entorno(const char *n) { const char *v = getenv(n); return v && *v ? v : NULL; }
static char *personal(void) {
#ifdef _WIN32
  const char *h = entorno("USERPROFILE");
#else
  const char *h = entorno("HOME");
#endif
  if (!h) fatal("no se encontró la carpeta personal del usuario");
  return dup_txt(h);
}
static const char *base(const char *xdg, const char *rel) {
#ifdef _WIN32
  const char *l = entorno("LOCALAPPDATA");
  char *r = fmt("%s/" PROGRAMA "/%s", l ? l : personal(), strrchr(rel, '/') + 1);
#else
  const char *x = entorno(xdg);
  char *r = x && *x == '/' ? fmt("%s/" PROGRAMA, x) : fmt("%s/%s/" PROGRAMA, personal(), rel);
#endif
  (void)xdg;
  int e = crear_carpetas(r);
  if (e) fatal("no se pudo crear %s: %s", r, strerror(e));
  return r;
}
const char *carpeta_datos(void)  { static const char *r; return r ? r : (r = base("XDG_DATA_HOME", ".local/share")); }

bool es_carpeta_peligrosa(const char *ruta) {
  char *h = ruta_absoluta(personal());
  size_t n = strlen(ruta);
  if (n <= 3) return true;                                 /* "/", "C:/" */
  if (h && !strncmp(h, ruta, n) && (!h[n] || h[n] == '/')) return true;
  static const char *const S[] = { "/usr", "/etc", "/var", "/bin", "/boot", "/lib", "/opt", "/proc", "/sys", "/dev", "/run", NULL };
  for (int i = 0; S[i]; i++) if (!strcmp(ruta, S[i]) || !strncmp(ruta, "/usr/", 5) || !strncmp(ruta, "/proc/", 6)) return true;
  return false;
}

int nucleos(void) {
#ifdef _WIN32
  SYSTEM_INFO i; GetSystemInfo(&i); return (int)i.dwNumberOfProcessors;
#else
  long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (int)n : 1;
#endif
}
int sincronizar(FILE *f) {
  if (fflush(f)) return errno;
#ifdef _WIN32
  return _commit(_fileno(f)) ? errno : 0;
#else
  return fsync(fileno(f)) ? errno : 0;
#endif
}
void sincronizar_disco(void) {
#ifndef _WIN32
  sync();
#endif
}
bool hay_persona(void) {
#ifdef _WIN32
  return _isatty(0);
#else
  return isatty(0);
#endif
}
bool tomar_cerrojo(void) {
#ifndef _WIN32
  char *r = fmt("%s/en-uso", carpeta_datos());
  int fd = open(r, O_RDWR | O_CREAT | O_CLOEXEC, 0644);    /* queda abierto hasta terminar */
  if (fd < 0) return false;
  struct flock l = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
  return fcntl(fd, F_SETLK, &l) == 0;
#else
  HANDLE h = CreateMutexA(NULL, FALSE, "Local\\" PROGRAMA);
  return h && GetLastError() != ERROR_ALREADY_EXISTS;
#endif
}
FILE *crear_exclusivo(const char *ruta) {
#ifdef _WIN32
  int fd = _open(ruta, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
  return fd < 0 ? NULL : _fdopen(fd, "wb");
#else
  int fd = open(ruta, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
  return fd < 0 ? NULL : fdopen(fd, "wb");
#endif
}
