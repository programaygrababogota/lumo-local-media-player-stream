// SPDX-License-Identifier: GPL-3.0-or-later
#include "registro.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>

static char g_rutaCierre[1024] = {0};

// Dentro de un manejador de señal solo se usan funciones seguras.
static void escribirCierre(const char *motivo) {
    if (!g_rutaCierre[0]) return;
    int fd = ::open(g_rutaCierre, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd < 0) return;
    ssize_t r = ::write(fd, motivo, strlen(motivo));
    r = ::write(fd, "\n", 1);
    (void)r;
    void *pila[48];
    int n = backtrace(pila, 48);
    backtrace_symbols_fd(pila, n, fd);
    ::close(fd);
}

[[maybe_unused]] static void alRecibirSenal(int s) {
    const char *m = "Cierre inesperado";
    switch (s) {
    case SIGSEGV: m = "Acceso a memoria no válido"; break;
    case SIGABRT: m = "Cierre forzado por un error interno"; break;
    case SIGFPE: m = "Operación aritmética no válida"; break;
    case SIGILL: m = "Instrucción no válida"; break;
    case SIGBUS: m = "Error de acceso al bus de memoria"; break;
    }
    escribirCierre(m);
    std::signal(s, SIG_DFL);
    std::raise(s);
}

static void mensajesDeQt(QtMsgType t, const QMessageLogContext &, const QString &m) {
    // Avisos inofensivos y repetitivos del entorno gráfico.
    if (m.contains("Wayland does not support") || m.contains("propagateSizeHints")) return;
    if (t == QtDebugMsg || t == QtInfoMsg) Registro::informacion("Qt", m);
    else if (t == QtWarningMsg) Registro::aviso("Qt", m);
    else Registro::error("Qt", m);
}

Registro &Registro::unico() {
    static Registro r;
    return r;
}

void Registro::instalar(const QString &carpeta, bool aConsola) {
    QDir().mkpath(carpeta);
    {
        QMutexLocker l(&m_m);
        m_archivo = carpeta + "/registro.txt";
        m_consola = aConsola;
        // Rotación: el archivo nunca pasa de un mebibyte y se conserva uno anterior.
        if (QFileInfo(m_archivo).size() > 1024 * 1024) {
            QFile::remove(m_archivo + ".anterior");
            QFile::rename(m_archivo, m_archivo + ".anterior");
        }
    }
    const QByteArray c = QFile::encodeName(carpeta + "/cierre-inesperado.txt");
    if (c.size() < int(sizeof g_rutaCierre)) std::memcpy(g_rutaCierre, c.constData(), size_t(c.size()) + 1);
    void *precarga[2];
    backtrace(precarga, 2); // carga la biblioteca antes de que haga falta
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
    for (int s : {SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS}) std::signal(s, alRecibirSenal);
#endif
    std::signal(SIGPIPE, SIG_IGN);
    qInstallMessageHandler(mensajesDeQt);
}

QString Registro::informeAnterior() {
    const QString r = QFile::decodeName(g_rutaCierre);
    QFile f(r);
    if (r.isEmpty() || !f.open(QIODevice::ReadOnly)) return {};
    const QString texto = QString::fromUtf8(f.readAll());
    f.close();
    QFile::remove(r + ".anterior");
    QFile::rename(r, r + ".anterior");
    return texto;
}

QVector<Suceso> Registro::recientes() const {
    QMutexLocker l(&m_m);
    return m_recientes;
}

void Registro::anotar(Suceso::Nivel n, const QString &contexto, const QString &detalle) {
    Suceso s{QDateTime::currentDateTime(), n, contexto, detalle};
    static const char *nombre[] = {"INFORMACIÓN", "AVISO", "ERROR"};
    const QString linea = QString("%1 [%2] %3: %4\n").arg(s.fecha.toString(Qt::ISODate), nombre[n], contexto, detalle);
    {
        QMutexLocker l(&m_m);
        m_recientes.append(s);
        if (m_recientes.size() > 400) m_recientes.remove(0, 100);
        if (!m_archivo.isEmpty()) {
            QFile f(m_archivo);
            if (f.open(QIODevice::Append)) f.write(linea.toUtf8());
        }
        if (m_consola && n != Suceso::Informacion) std::fputs(linea.toUtf8().constData(), stderr);
    }
    emit nuevo(s);
}
