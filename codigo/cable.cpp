// SPDX-License-Identifier: GPL-3.0-or-later
#include "cable.h"
#include "duplicados.h"
#include "registro.h"
#include "servidor.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <unistd.h>

// ---------------------------------------------------------------- servicio de KDE Plasma (kio-extras)

static const char *SERVICIO = "org.kde.kmtpd5", *RAIZ = "/modules/kmtpd";

namespace {
// Cada hilo usa su propia conexión y la cierra al terminar.
struct Bus {
    QString nombre = QString("lumo-cable-%1").arg(quintptr(QThread::currentThreadId())) + QString::number(++cuenta);
    QDBusConnection c = QDBusConnection::connectToBus(QDBusConnection::SessionBus, nombre);
    ~Bus() { QDBusConnection::disconnectFromBus(nombre); }
    static std::atomic<int> cuenta;
    QDBusMessage pedir(const QString &ruta, const char *interfaz, const char *metodo, const QVariantList &a = {}, int espera = 60000) const {
        auto m = QDBusMessage::createMethodCall(SERVICIO, ruta, QString("org.kde.kmtp.") + interfaz, metodo);
        m.setArguments(a);
        return c.call(m, QDBus::Block, espera);
    }
    QVariant propiedad(const QString &ruta, const char *interfaz, const char *cual) const {
        auto m = QDBusMessage::createMethodCall(SERVICIO, ruta, "org.freedesktop.DBus.Properties", "Get");
        m << QString("org.kde.kmtp.") + interfaz << QString(cual);
        const auto r = c.call(m, QDBus::Block, 30000);
        return r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty() ? r.arguments()[0].value<QDBusVariant>().variant() : QVariant();
    }
    QStringList rutas(const QString &ruta, const char *interfaz, const char *metodo) const {
        const auto r = pedir(ruta, interfaz, metodo);
        QStringList l;
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) for (const auto &o : qdbus_cast<QList<QDBusObjectPath>>(r.arguments()[0])) l << o.path();
        return l;
    }
};
std::atomic<int> Bus::cuenta{0};
}

class DestinoKde : public QObject, public DestinoCable {
    Q_OBJECT
public:
    explicit DestinoKde(const QString &objeto) : m_o(objeto) {
        m_b.c.connect(SERVICIO, m_o, "org.kde.kmtp.Storage", "copyProgress", this, SLOT(alAvanzar(qulonglong, qulonglong)));
        m_b.c.connect(SERVICIO, m_o, "org.kde.kmtp.Storage", "copyFinished", this, SLOT(alTerminar(int)));
    }
    bool listar(const QString &dir, QVector<Entrada> &v) override {
        // Una carpeta con miles de archivos puede tardar varios minutos en el celular.
        const auto r = m_b.pedir(m_o, "Storage", "getFilesAndFolders", {'/' + dir}, 30 * 60 * 1000);
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 2 || r.arguments()[1].toInt() != 0) return false;
        const auto a = r.arguments()[0].value<QDBusArgument>();
        a.beginArray();
        while (!a.atEnd()) {
            uint id, padre, almacen; QString nombre, tipo; qulonglong tam; qlonglong fecha;
            a.beginStructure(); a >> id >> padre >> almacen >> nombre >> tam >> fecha >> tipo; a.endStructure();
            v.append({nombre, tipo == "inode/directory", qint64(tam)});
        }
        a.endArray();
        return true;
    }
    bool crear(const QString &dir) override {
        const auto r = m_b.pedir(m_o, "Storage", "createFolder", {'/' + dir});
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) return false;
        const int n = r.arguments()[0].toInt();
        return n != 0 && n != -2;
    }
    bool enviar(const QString &local, const QString &destino, const std::function<void(qint64)> &avance, QString &error) override {
        QFile f(local);
        if (!f.open(QIODevice::ReadOnly)) { error = "no se pudo leer: " + f.errorString(); return false; }
        m_fin = -100; m_avance = avance;
        QElapsedTimer t; t.start(); m_vivo = 0; m_reloj = &t;
        const auto r = m_b.pedir(m_o, "Storage", "sendFileFromFileDescriptor", {QVariant::fromValue(QDBusUnixFileDescriptor(f.handle())), '/' + destino}, 5 * 60 * 1000);
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) { error = "el celular dejó de responder"; m_reloj = nullptr; return false; }
        if (r.arguments()[0].toInt() != 0) { error = "el celular no aceptó el archivo"; m_reloj = nullptr; return false; }
        QEventLoop l; m_bucle = &l;
        QTimer v; v.setInterval(3000);
        connect(&v, &QTimer::timeout, &l, [&] {
            // Sin noticias durante dos minutos, o si el servicio murió, se da por perdido.
            if (t.elapsed() - m_vivo > 120000 || !m_b.c.interface()->isServiceRegistered(SERVICIO)) { m_fin = -101; l.quit(); }
        });
        v.start();
        if (m_fin == -100) l.exec();
        m_bucle = nullptr; m_avance = nullptr; m_reloj = nullptr;
        if (m_fin == 0) return true;
        error = m_fin == -101 ? "el celular dejó de responder" : "el envío no terminó: revisa el cable y que la pantalla esté desbloqueada";
        return false;
    }
    void retirar(const QString &destino) override { m_b.pedir(m_o, "Storage", "deleteObject", {'/' + destino}, 15000); }
    qint64 libre() override { const auto v = m_b.propiedad(m_o, "Storage", "freeSpaceInBytes"); return v.isValid() ? v.toLongLong() : -1; }
private slots:
    void alAvanzar(qulonglong n, qulonglong) { if (m_reloj) m_vivo = m_reloj->elapsed(); if (m_avance) m_avance(qint64(n)); }
    void alTerminar(int r) { m_fin = r; if (m_bucle) m_bucle->quit(); }
private:
    Bus m_b;
    QString m_o;
    std::function<void(qint64)> m_avance;
    QEventLoop *m_bucle = nullptr;
    QElapsedTimer *m_reloj = nullptr;
    qint64 m_vivo = 0;
    int m_fin = -100;
};

// ---------------------------------------------------------------- carpeta montada

class DestinoCarpeta : public DestinoCable {
public:
    explicit DestinoCarpeta(const QString &r) : m_r(r) {}
    bool listar(const QString &dir, QVector<Entrada> &v) override {
        const QDir d(m_r + '/' + dir);
        if (!d.exists()) return false;
        for (const auto &f : d.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot)) v.append({f.fileName(), f.isDir(), f.size()});
        return true;
    }
    bool crear(const QString &dir) override { return QDir().mkdir(m_r + '/' + dir); }
    bool enviar(const QString &local, const QString &destino, const std::function<void(qint64)> &avance, QString &error) override {
        QFile o(local), d(m_r + '/' + destino + ".parcial");
        if (!o.open(QIODevice::ReadOnly)) { error = "no se pudo leer: " + o.errorString(); return false; }
        bool bien = d.open(QIODevice::WriteOnly | QIODevice::Truncate);
        QByteArray b(1024 * 1024, 0);
        qint64 total = 0;
        while (bien) {
            const qint64 n = o.read(b.data(), b.size());
            if (n < 0) { error = "no se pudo leer: " + o.errorString(); d.close(); d.remove(); return false; }
            if (n == 0) break;
            bien = d.write(b.constData(), n) == n;
            avance(total += n);
        }
        bien = bien && d.flush();
        if (bien) ::fsync(d.handle());
        const QString e = d.errorString();
        d.close();
        bien = bien && QFileInfo(d.fileName()).size() == o.size() && d.rename(m_r + '/' + destino);
        if (!bien) { error = "no se pudo escribir en el celular: " + e; QFile::remove(m_r + '/' + destino + ".parcial"); }
        return bien;
    }
    void retirar(const QString &) override {} // los envíos a medias ya se limpian al fallar
    qint64 libre() override { const QStorageInfo s(m_r); return s.isValid() ? s.bytesAvailable() : -1; }
private:
    QString m_r;
};

std::unique_ptr<DestinoCable> DestinoCable::abrir(const Celular &c) {
    if (c.clase == Celular::Escritorio) return std::make_unique<DestinoKde>(c.ruta);
    return std::make_unique<DestinoCarpeta>(c.ruta);
}

QVector<Celular> buscarCelulares() {
    QVector<Celular> v;
    protegido("Buscar celulares", [&] {
        const Bus b;
        if (!b.c.isConnected()) return;
        for (const QString &d : b.rutas(RAIZ, "Daemon", "listDevices")) {
            QString nombre = b.propiedad(d, "Device", "friendlyName").toString();
            if (nombre.isEmpty()) nombre = "Celular";
            const auto almacenes = b.rutas(d, "Device", "listStorages");
            if (almacenes.isEmpty()) v.append({Celular::Escritorio, nombre, {}, d, -1, true});
            for (const QString &a : almacenes) {
                const auto l = b.propiedad(a, "Storage", "freeSpaceInBytes");
                v.append({Celular::Escritorio, nombre, b.propiedad(a, "Storage", "description").toString(), a, l.isValid() ? l.toLongLong() : -1, false});
            }
        }
    });
    // GNOME, XFCE, Cinnamon y otros montan el celular como carpeta.
    protegido("Buscar celulares", [&] {
        QString base = QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR"));
        if (base.isEmpty()) base = QString("/run/user/%1").arg(getuid());
        for (const auto &m : QDir(base + "/gvfs").entryInfoList({"mtp:*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString nombre = m.fileName().section("host=", 1).replace('_', ' ').simplified();
            const auto al = QDir(m.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
            if (al.isEmpty()) v.append({Celular::Carpeta, nombre, {}, m.absoluteFilePath(), -1, true});
            for (const auto &a : al) { const QStorageInfo s(a.absoluteFilePath()); v.append({Celular::Carpeta, nombre, a.fileName(), a.absoluteFilePath(), s.isValid() && s.bytesTotal() > 0 ? s.bytesAvailable() : -1, false}); }
        }
    });
    return v;
}

// ---------------------------------------------------------------- copia

void Copiador::run() {
    ResultadoCopia r;
    r.celular = m_c.nombre;
    if (!protegido("Copiar al celular", [&] { copiar(r); })) r.errores << "La copia se interrumpió; el detalle está en «Diagnóstico»";
    emit terminado(r);
}

void Copiador::copiar(ResultadoCopia &r) {
    Biblioteca b(m_base);
    QVector<Pista> v;
    qint64 total = 0;
    for (const Pista &p : b.pistas(m_ids)) if (p.id) { v << p; total += p.tamano; }
    const auto d = DestinoCable::abrir(m_c);
    QTemporaryDir tmp;
    Convertidor conv(tmp.path());

    // El celular no distingue mayúsculas: «ABBA» y «Abba» son la misma carpeta, y se usa la que ya exista.
    QHash<QString, QHash<QString, DestinoCable::Entrada>> leidas;
    const auto leer = [&](const QString &dir) -> QHash<QString, DestinoCable::Entrada> & {
        auto i = leidas.find(dir);
        if (i != leidas.end()) return *i;
        QVector<DestinoCable::Entrada> e;
        if (!d->listar(dir, e)) throw std::runtime_error("no se pudo leer la carpeta del celular. Desbloquéalo y elige «Transferir archivos»");
        auto &h = leidas[dir];
        for (const auto &x : e) h.insert(x.nombre.toCaseFolded(), x);
        return h;
    };
    const auto asegurar = [&](const QString &ruta) {
        QString real;
        for (const QString &n : ruta.split('/')) {
            auto &h = leer(real);
            const auto i = h.constFind(n.toCaseFolded());
            if (i != h.constEnd()) { if (!i->carpeta) throw std::runtime_error(("en el celular hay un archivo llamado «" + n + "» donde debe ir una carpeta").toStdString()); real += (real.isEmpty() ? "" : "/") + i->nombre; continue; }
            const QString nueva = real + (real.isEmpty() ? "" : "/") + n;
            if (!d->crear(nueva)) throw std::runtime_error(("el celular no permitió crear la carpeta «" + n + "»").toStdString());
            h.insert(n.toCaseFolded(), {n, true, 0});
            leidas.insert(nueva, {});
            real = nueva;
        }
        return real;
    };

    qint64 hecho = 0;
    int n = 0, seguidos = 0;
    QElapsedTimer t; t.start();
    for (const Pista &p : v) {
        if (m_parar) { r.detenida = true; break; }
        emit avance(n, int(v.size()), p.titulo, hecho, total);
        try {
            if (!QFileInfo(p.ruta).isFile()) throw std::runtime_error("el archivo no está disponible en el computador");
            const auto dest = Convertidor::destinoPara(p, false);
            const QString ruta = rutaEnCelular(p, dest.extension), nombre = ruta.section('/', -1);
            const QString dir = asegurar("Music/Lumo/" + ruta.section('/', 0, 1));
            auto &h = leer(dir);
            const auto ya = h.constFind(nombre.toCaseFolded());
            QString local = p.ruta;
            if (ya != h.constEnd()) {
                // Convertidas no se comparan por tamaño: con el mismo nombre se dan por buenas.
                if (dest.convertir || ya->tamano == QFileInfo(p.ruta).size()) ++r.estaban; else ++r.distintas;
            } else {
                if (dest.convertir) {
                    QEventLoop l; bool listo = false; QString e;
                    conv.pedir(p, dest, [&](const QString &x, const QString &er) { local = x; e = er; listo = true; l.quit(); });
                    if (!listo) l.exec();
                    if (local.isEmpty()) throw std::runtime_error(e.toStdString());
                }
                const qint64 tam = QFileInfo(local).size();
                const qint64 libre = d->libre();
                if (libre >= 0 && libre < tam + 50LL * 1024 * 1024) { r.errores << "El celular se quedó sin espacio"; r.detenida = true; break; }
                QString e;
                qint64 ultimo = 0;
                const bool bien = d->enviar(local, dir + '/' + nombre, [&](qint64 k) { if (t.elapsed() - ultimo > 150) { ultimo = t.elapsed(); emit avance(n, int(v.size()), p.titulo, hecho + std::min(k, p.tamano), total); } }, e);
                if (dest.convertir) QFile::remove(local);
                if (!bien) { d->retirar(dir + '/' + nombre); throw std::runtime_error(e.toStdString()); }
                h.insert(nombre.toCaseFolded(), {nombre, false, tam});
                ++r.copiadas; r.bytes += tam;
            }
            seguidos = 0;
        } catch (const std::exception &e) {
            r.errores << p.titulo + ": " + QString::fromUtf8(e.what());
            Registro::error("Copiar al celular", p.ruta + ": " + QString::fromUtf8(e.what()));
            if (++seguidos >= 3) { r.errores << "Se detuvo después de tres fallos seguidos. Revisa el cable y que el celular esté desbloqueado"; r.detenida = true; break; }
        }
        hecho += p.tamano; ++n;
    }
    emit avance(n, int(v.size()), {}, hecho, total);
}

#include "cable.moc"
