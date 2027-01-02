// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb.h"
#include "registro.h"
#include "servidor.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <memory>

static QString carpeta(const char *variable, const char *normal) { const QString v = qEnvironmentVariable(variable); return v.isEmpty() ? QString::fromLatin1(normal) : v; }
static QByteArray leer(const QString &r) { QFile f(r); return f.open(QIODevice::ReadOnly) ? f.read(64).trimmed() : QByteArray(); }

bool PuenteUsb::hayDepuracion() {
    // La depuración de Android se anuncia con una interfaz de clase ff, subclase 42, protocolo 01.
    const QDir d(carpeta("LUMO_SYSFS", "/sys/bus/usb/devices"));
    for (const QString &n : d.entryList({"*:*"}, QDir::Dirs | QDir::NoDotAndDotDot))
        if (leer(d.filePath(n) + "/bInterfaceClass") == "ff" && leer(d.filePath(n) + "/bInterfaceSubClass") == "42" && leer(d.filePath(n) + "/bInterfaceProtocol") == "01") return true;
    return false;
}

PuenteUsb::PuenteUsb(QObject *p) : QObject(p) {
    m_t.setSingleShot(true);
    connect(&m_t, &QTimer::timeout, this, [this] { protegido("Conexión por cable", [this] { revisar(); }); });
    // El sistema avisa al conectar o desconectar algo; no hace falta preguntar a cada rato.
    connect(&m_v, &QFileSystemWatcher::directoryChanged, this, [this] { protegido("Conexión por cable", [this] { vigilar(); m_intentos = 0; if (m_e != Apagado) m_t.start(1200); }); });
}
void PuenteUsb::vigilar() {
    const QString raiz = carpeta("LUMO_DEVUSB", "/dev/bus/usb");
    QStringList l;
    if (QFileInfo(raiz).isDir()) { l << raiz; for (const QString &n : QDir(raiz).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) l << raiz + '/' + n; }
    const QStringList ya = m_v.directories();
    for (const QString &x : l) if (!ya.contains(x)) m_v.addPath(x);
}
void PuenteUsb::iniciar(int puerto) {
    m_puerto = puerto; m_intentos = 0; m_listos.clear();
    vigilar();
    poner(SinCelular);
    m_t.start(0);
}
void PuenteUsb::detener() {
    if (m_e == Apagado) return;
    m_t.stop(); ++m_turno; m_corre = m_otra = false;
    if (!m_v.directories().isEmpty()) m_v.removePaths(m_v.directories());
    const QString adb = QStandardPaths::findExecutable("adb");
    if (!adb.isEmpty()) for (const QString &s : m_listos) QProcess::startDetached(adb, {"-s", s, "reverse", "--remove", QString("tcp:%1").arg(PUERTO_PREDETERMINADO)});
    m_listos.clear();
    poner(Apagado);
}
void PuenteUsb::poner(Estado e) { if (e != m_e || e == Listo) { m_e = e; emit cambio(); } }
QString PuenteUsb::detalle() const {
    switch (m_e) {
    case Apagado: return {};
    case SinCelular: return "Por cable: ningún celular con depuración por USB";
    case SinPrograma: return "Por cable: falta el programa «adb». Instálalo con: sudo pacman -S android-tools";
    case PorAutorizar: return "Por cable: acepta en el celular el aviso de depuración por USB";
    case Listo: return m_listos.size() == 1 ? QString("Por cable: listo. Pulsa «Conectar» en Lumo Móvil") : QString("Por cable: %1 celulares listos. Pulsa «Conectar» en Lumo Móvil").arg(m_listos.size());
    case Fallo: return "Por cable: " + m_error;
    }
    return {};
}
void PuenteUsb::correr(const QStringList &args, std::function<void(int, const QByteArray &)> fin) {
    auto *p = new QProcess(this);
    const int turno = m_turno;
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [this, p, fin, turno](int c, QProcess::ExitStatus s) { p->deleteLater(); if (turno == m_turno) protegido("Conexión por cable", [&] { fin(s == QProcess::NormalExit ? c : -1, p->readAll()); }); });
    connect(p, &QProcess::errorOccurred, this, [this, p, fin, turno](QProcess::ProcessError e) { if (e != QProcess::FailedToStart) return; p->deleteLater(); if (turno == m_turno) fin(-1, "no se pudo iniciar adb"); });
    QTimer::singleShot(15000, p, [p] { p->kill(); });
    p->start(QStandardPaths::findExecutable("adb"), args);
}
void PuenteUsb::revisar() {
    if (m_e == Apagado) return;
    if (m_corre) { m_otra = true; return; }
    // Sin un aparato que lo necesite no se toca adb: así no queda su servicio abierto porque sí.
    if (!hayDepuracion()) { m_listos.clear(); poner(SinCelular); return; }
    if (QStandardPaths::findExecutable("adb").isEmpty()) { m_listos.clear(); poner(SinPrograma); return; }
    m_corre = true;
    correr({"devices"}, [this](int c, const QByteArray &b) {
        m_corre = false;
        if (c != 0) { m_error = "adb no respondió"; Registro::aviso("Conexión por cable", QString::fromUtf8(b).left(300)); poner(Fallo); return; }
        listar(b);
    });
}
void PuenteUsb::listar(const QByteArray &b) {
    QStringList listos; bool esperan = false;
    for (const QByteArray &l : b.split('\n')) {
        const auto p = l.trimmed().split('\t');
        if (p.size() < 2 || p[0].isEmpty() || p[0].startsWith("emulator-")) continue;
        if (p[1].startsWith("device")) listos << QString::fromUtf8(p[0]);
        else if (p[1].startsWith("unauthorized") || p[1].startsWith("authorizing") || p[1].startsWith("offline")) esperan = true;
    }
    if (!listos.isEmpty()) { abrir(listos); return; }
    m_listos.clear();
    poner(esperan ? PorAutorizar : SinCelular);
    // Mientras se acepta el aviso en el celular, se vuelve a mirar durante un par de minutos.
    if (++m_intentos < 30) m_t.start(4000);
}
void PuenteUsb::abrir(const QStringList &series) {
    m_corre = true;
    auto faltan = std::make_shared<int>(int(series.size())); auto bien = std::make_shared<QStringList>();
    for (const QString &s : series) correr({"-s", s, "reverse", QString("tcp:%1").arg(PUERTO_PREDETERMINADO), QString("tcp:%1").arg(m_puerto)}, [this, s, faltan, bien](int c, const QByteArray &b) {
        if (c == 0) *bien << s; else { m_error = "el celular no aceptó la conexión"; Registro::aviso("Conexión por cable", QString::fromUtf8(b).left(300)); }
        if (--*faltan) return;
        m_corre = false; m_listos = *bien;
        if (m_listos.isEmpty()) { poner(Fallo); if (++m_intentos < 10) m_t.start(5000); } else { m_intentos = 0; poner(Listo); }
        if (m_otra) { m_otra = false; m_t.start(500); }
    });
}
