// SPDX-License-Identifier: GPL-3.0-or-later
#include "servidor.h"
#include "duplicados.h"
#include "registro.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QNetworkInterface>
#include <QProcess>
#include <malloc.h>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QSysInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

// ---------------------------------------------------------------- direcciones

bool esDireccionPrivada(const QHostAddress &d) {
    bool v4 = false;
    const quint32 a = d.toIPv4Address(&v4);
    if (v4) {
        return (a >> 24) == 10 || (a >> 24) == 127 || (a >> 20) == 0xAC1 || (a >> 16) == 0xC0A8 || (a >> 16) == 0xA9FE
            || (a >> 22) == (0x64400000u >> 22); // 100.64.0.0/10: redes privadas virtuales como Tailscale
    }
    return d.isLoopback() || d.isLinkLocal() || d.isInSubnet(QHostAddress("fc00::"), 7);
}

QVector<DireccionLocal> direccionesLocales() {
    QVector<DireccionLocal> r;
    for (const auto &i : QNetworkInterface::allInterfaces()) {
        const QString n = i.name();
        if (!(i.flags() & QNetworkInterface::IsUp) || (i.flags() & QNetworkInterface::IsLoopBack)) continue;
        if (n.startsWith("docker") || n.startsWith("virbr") || n.startsWith("br-") || n.startsWith("veth")) continue;
        for (const auto &e : i.addressEntries()) {
            bool v4 = false;
            const quint32 a = e.ip().toIPv4Address(&v4);
            if (!v4 || (a >> 16) == 0xA9FE) continue;
            const bool virtualP = (a >> 22) == (0x64400000u >> 22) || n.startsWith("tailscale") || n.startsWith("wg") || n.startsWith("tun") || n.startsWith("zt");
            r.append({e.ip().toString(), n, virtualP});
        }
    }
    std::stable_sort(r.begin(), r.end(), [](const auto &a, const auto &b) { return a.remota < b.remota; });
    return r;
}

// ---------------------------------------------------------------- conversión

Convertidor::~Convertidor() {
    for (auto &t : m_tareas) if (t->proceso) { t->proceso->disconnect(); t->proceso->kill(); t->proceso->waitForFinished(1000); QFile::remove(t->final + ".parcial"); }
}

Convertidor::Destino Convertidor::destinoPara(const Pista &p, bool liviana) {
    if (liviana && !(p.tasa > 0 && p.tasa <= 200000 && !destinoPara(p, false).convertir)) return {"opus", "audio/ogg", true, "liviana"};
    const QString e = QFileInfo(p.ruta).suffix().toLower();
    static const QHash<QString, QPair<QStringList, QString>> nativos{
        {"mp3", {{"mp3"}, "audio/mpeg"}}, {"flac", {{"flac"}, "audio/flac"}}, {"ogg", {{"vorbis", "opus"}, "audio/ogg"}}, {"oga", {{"vorbis", "opus"}, "audio/ogg"}},
        {"opus", {{"opus"}, "audio/ogg"}}, {"m4a", {{"aac"}, "audio/mp4"}}, {"aac", {{"aac"}, "audio/aac"}}, {"wav", {{"pcm"}, "audio/x-wav"}}};
    if (const auto i = nativos.constFind(e); i != nativos.constEnd() && i->first.contains(p.formato) && p.canales <= 8 && p.frecuencia <= 192000) return {e, i->second, false, {}};
    static const QStringList sinPerdida{"pcm", "dsd", "alac", "ape", "wavpack", "tta", "tak", "flac", "shorten", "mlp", "truehd", "als", "optimfrog"};
    if (sinPerdida.contains(p.formato)) return {"flac", "audio/flac", true, "completa"};
    return {"opus", "audio/ogg", true, "alta"};
}

void Convertidor::pedir(const Pista &p, const Destino &d, Aviso a) {
    QDir().mkpath(m_carpeta);
    const QFileInfo fi(p.ruta);
    const QString huella = QCryptographicHash::hash((p.ruta + '|' + QString::number(fi.lastModified().toSecsSinceEpoch()) + '|' + QString::number(fi.size()) + '|' + d.clase).toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString final = m_carpeta + '/' + huella + '.' + d.extension;
    if (QFile::exists(final)) {
        QFile f(final);
        if (f.open(QIODevice::ReadWrite)) f.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
        a(final, {});
        return;
    }
    auto &t = m_tareas[final];
    if (!t) {
        t = std::make_shared<Tarea>();
        t->p = p; t->d = d; t->final = final;
        m_espera << final;
    }
    t->avisos << std::move(a);
    avanzar();
}

void Convertidor::avanzar() {
    while (m_activas < 2 && !m_espera.isEmpty()) {
        const QString k = m_espera.takeFirst();
        const auto t = m_tareas.value(k);
        if (!t) continue;
        const auto terminar = [this, k](const QString &error) {
            const auto t = m_tareas.take(k);
            if (!t) return;
            --m_activas;
            if (t->proceso) t->proceso->deleteLater();
            QString e = error;
            if (e.isEmpty() && !QFile::rename(k + ".parcial", k)) e = "No se pudo guardar la conversión";
            if (!e.isEmpty()) { QFile::remove(k + ".parcial"); Registro::error("Conversión para el celular", t->p.ruta + ": " + e); }
            for (const auto &a : t->avisos) protegido("Entrega de conversión", [&] { a(e.isEmpty() ? k : QString(), e); });
            podar();
            avanzar();
        };
        ++m_activas;
        const QString ff = QStandardPaths::findExecutable("ffmpeg");
        if (ff.isEmpty()) { terminar("Falta el programa «ffmpeg», necesario para convertir este formato"); continue; }
        QStringList a{"-nostdin", "-v", "error", "-y", "-i", "file:" + t->p.ruta, "-map", "0:a:0", "-map_metadata", "0", "-vn", "-sn", "-dn"};
        if (t->d.clase == "completa") {
            a << "-c:a" << "flac" << "-compression_level" << "4";
            if (t->p.frecuencia > 192000) a << "-ar" << "96000";
            a << "-f" << "flac";
        } else a << "-c:a" << "libopus" << "-b:a" << (t->d.clase == "alta" ? "224k" : "160k") << "-ac" << "2" << "-ar" << "48000" << "-f" << "ogg";
        a << "file:" + k + ".parcial";
        auto *p = new QProcess(this);
        t->proceso = p;
        p->setStandardOutputFile(QProcess::nullDevice());
        connect(p, &QProcess::finished, this, [p, terminar](int c, QProcess::ExitStatus s) {
            const QString e = QString::fromUtf8(p->readAllStandardError()).trimmed().section('\n', -1).left(300);
            terminar(s == QProcess::NormalExit && c == 0 ? QString() : "Falló la conversión: " + (e.isEmpty() ? QString("código %1").arg(c) : e));
        });
        connect(p, &QProcess::errorOccurred, this, [terminar](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) terminar("No se pudo iniciar «ffmpeg»"); });
        QTimer::singleShot(20 * 60 * 1000, p, [p] { p->kill(); });
        p->start(ff, a);
    }
}

void Convertidor::podar() {
    // Las conversiones guardadas no pasan de tres gibibytes: salen primero las menos usadas.
    qint64 total = 0;
    for (const auto &f : QDir(m_carpeta).entryInfoList(QDir::Files, QDir::Time)) {
        total += f.size();
        if (total > 3LL * 1024 * 1024 * 1024 && !m_tareas.contains(f.absoluteFilePath())) QFile::remove(f.absoluteFilePath());
    }
}

// ---------------------------------------------------------------- conexión

class Conexion : public QObject {
public:
    Conexion(QTcpSocket *s, Servidor *srv) : QObject(s), m_s(s), m_srv(srv) {
        ++srv->m_conexiones;
        s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        s->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
        m_limite.setSingleShot(true);
        connect(&m_limite, &QTimer::timeout, s, [s] { s->abort(); });
        connect(s, &QTcpSocket::readyRead, this, [this] { protegido("Servidor", [this] { leer(); }); });
        connect(s, &QTcpSocket::bytesWritten, this, [this] { protegido("Servidor", [this] { enviarMas(); }); });
        connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
        m_limite.start(30000);
    }
    ~Conexion() override { if (m_srv) --m_srv->m_conexiones; }

private:
    struct Peticion { QByteArray metodo, camino, cuerpo; QUrlQuery q; QHash<QByteArray, QByteArray> cab; };

    void leer() {
        if (m_ocupada) { // peticiones en fila: se atienden al terminar la actual
            if (m_s->bytesAvailable() > 256 * 1024) m_s->abort();
            return;
        }
        if (m_cerrar) { m_s->readAll(); return; } // ya se respondió y se está cerrando
        m_b += m_s->read(512 * 1024);
        // Si quedó algo sin leer no habrá otro aviso de la red: se vuelve por ello.
        if (m_s->bytesAvailable()) QMetaObject::invokeMethod(this, [this] { protegido("Servidor", [this] { leer(); }); }, Qt::QueuedConnection);
        const int fin = int(m_b.indexOf("\r\n\r\n"));
        if (fin < 0) {
            if (m_b.size() > 16384) { m_cerrar = true; fallo(431, "Encabezado demasiado largo"); }
            return;
        }
        if (fin > 16384) { m_cerrar = true; fallo(431, "Encabezado demasiado largo"); return; }
        Peticion p;
        const auto lineas = m_b.left(fin).split('\n');
        const auto l0 = lineas[0].trimmed().split(' ');
        if (l0.size() != 3 || !l0[2].startsWith("HTTP/1.") || !l0[1].startsWith('/')) { m_cerrar = true; fallo(400, "Petición no válida"); return; }
        for (int i = 1; i < lineas.size(); ++i) {
            const int d = int(lineas[i].indexOf(':'));
            if (d > 0) p.cab.insert(lineas[i].left(d).trimmed().toLower(), lineas[i].mid(d + 1).trimmed());
        }
        bool ok = true;
        const qint64 largo = p.cab.contains("content-length") ? p.cab["content-length"].toLongLong(&ok) : 0;
        // Solo un celular emparejado puede enviar algo grande: la lista de la música que ya tiene.
        const qint64 tope = largo > 65536 && (l0[1] == "/api/coincidencias" || l0[1].startsWith("/api/perfil?")) && dispositivo(p) ? 4 * 1024 * 1024 : 65536;
        if (!ok || largo < 0 || largo > tope || p.cab.contains("transfer-encoding")) { m_cerrar = true; fallo(413, "Contenido no admitido"); return; }
        if (m_b.size() < fin + 4 + largo) return;
        p.cuerpo = m_b.mid(fin + 4, largo);
        m_b.remove(0, fin + 4 + largo);
        p.metodo = l0[0];
        const QUrl u = QUrl::fromEncoded(l0[1]);
        p.camino = u.path().toUtf8();
        QString crudo = u.query(QUrl::FullyEncoded);
        crudo.replace('+', "%20");
        p.q = QUrlQuery(crudo);
        m_cerrar = p.cab.value("connection").toLower() == "close" || l0[2] == "HTTP/1.0";
        m_soloCabeza = p.metodo == "HEAD";
        m_rango = p.cab.value("range");
        m_ocupada = true;
        m_limite.start(10 * 60 * 1000);
        try { atender(p); }
        catch (const std::exception &e) { Registro::error("Servidor", QString::fromUtf8(p.camino) + ": " + QString::fromUtf8(e.what())); fallo(500, "Error interno del servidor"); }
    }

    qint64 dispositivo(const Peticion &p) const {
        const QByteArray au = p.cab.value("authorization");
        return au.startsWith("Bearer ") && au.size() > 20 ? m_srv->m_bib->dispositivoPorHuella(QCryptographicHash::hash(au.mid(7), QCryptographicHash::Sha256)) : 0;
    }
    static QString valor(const Peticion &p, const char *k) { return p.q.queryItemValue(k, QUrl::FullyDecoded); }

    void atender(const Peticion &p) {
        if (p.camino == "/api/emparejar") { if (p.metodo != "POST") return fallo(405, "Método no permitido"); return emparejar(p); }
        if (p.camino == "/" || p.camino == "/lumo-movil.apk") return portada(p);
        if (p.camino == "/api/hola") return hola(p);
        const qint64 disp = dispositivo(p);
        if (!disp) return fallo(401, "Este dispositivo no está emparejado");
        if (p.camino == "/api/coincidencias") { if (p.metodo != "POST") return fallo(405, "Método no permitido"); return coincidencias(p); }
        if (p.camino == "/api/perfil") return perfil(p, disp);
        if (p.metodo != "GET" && p.metodo != "HEAD") return fallo(405, "Método no permitido");
        Biblioteca &b = *m_srv->m_bib;
        const int desde = std::max(0, valor(p, "desde").toInt());
        const int cuantos = std::clamp(valor(p, "cuantos").isEmpty() ? 200 : valor(p, "cuantos").toInt(), 1, 500);
        const auto grupos = [&](const QVector<Grupo> &g, const char *k, bool album) {
            QJsonArray a;
            for (int i = desde; i < std::min<int>(desde + cuantos, int(g.size())); ++i) {
                QJsonObject o{{"nombre", g[i].nombre}, {"detalle", g[i].detalle}, {"cantidad", g[i].cantidad}, {"ejemplo", g[i].ejemplo}};
                if (album) o["anio"] = g[i].id;
                else if (g[i].id) o["id"] = g[i].id;
                a.append(o);
            }
            json({{k, a}, {"total", g.size()}});
        };
        if (p.camino == "/api/estado") {
            b.tocarDispositivo(disp);
            emit m_srv->dispositivosCambiados();
            return json({{"nombre", m_srv->nombreEquipo()}, {"version", LUMO_VERSION}, {"canciones", b.total()}, {"direcciones", direcciones()}, {"biblioteca", b.identidad()}});
        }
        // Lo que se borró a propósito en el computador; el celular retira su copia.
        if (p.camino == "/api/borradas") {
            QJsonArray a;
            const qint64 d0 = valor(p, "desde").toLongLong();
            qint64 ultimo = d0;
            const auto v = b.borradasDesde(d0, 500);
            for (const auto &x : v) {
                QJsonObject o{{"n", x.n}, {"id", x.id}, {"titulo", x.titulo}, {"artista", x.artista}};
                if (const Pista t = x.reemplazo ? b.pista(x.reemplazo) : Pista{}; t.id) {
                    o["reemplazo"] = ficha(t);
                }
                a.append(o);
                ultimo = x.n;
            }
            return json({{"biblioteca", b.identidad()}, {"borradas", a}, {"ultimo", ultimo}, {"hayMas", v.size() == 500}});
        }
        // Cómo figuran hoy unas canciones que el celular ya conoce. Las que no vuelven ya no están en la biblioteca.
        if (p.camino == "/api/fichas") {
            QVector<qint64> ids;
            for (const QString &x : valor(p, "ids").split(',', Qt::SkipEmptyParts)) if (const qint64 id = x.toLongLong(); id > 0 && ids.size() < 500) ids << id;
            QJsonArray a;
            for (const Pista &t : b.pistas(ids)) if (t.id) a.append(ficha(t));
            return json({{"canciones", a}, {"total", b.total()}});
        }
        if (p.camino == "/api/artistas") return grupos(b.artistas(valor(p, "buscar")), "artistas", false);
        if (p.camino == "/api/albumes") return grupos(b.albumes(valor(p, "buscar"), p.q.hasQueryItem("artista") ? valor(p, "artista") + QString("") : QString()), "albumes", true);
        if (p.camino == "/api/listas") return grupos(b.listas(), "listas", false);
        if (p.camino == "/api/canciones") {
            QVector<qint64> ids;
            if (p.q.hasQueryItem("album")) ids = b.idsDeAlbum(valor(p, "album"), valor(p, "artista"));
            else if (p.q.hasQueryItem("artista")) ids = b.idsDeArtista(valor(p, "artista"));
            else if (p.q.hasQueryItem("lista")) ids = b.idsDeLista(valor(p, "lista").toLongLong());
            else ids = b.ids(valor(p, "buscar"), Biblioteca::PorArtista);
            QJsonArray a;
            for (const Pista &t : b.pistas(ids.mid(desde, cuantos))) {
                a.append(ficha(t));
            }
            return json({{"canciones", a}, {"total", ids.size()}});
        }
        if (p.camino.startsWith("/api/caratula/")) {
            const Pista t = b.pista(p.camino.mid(14).toLongLong());
            const QString r = t.id ? Caratulas::miniatura(t) : QString();
            if (r.isEmpty()) return fallo(404, "Sin carátula");
            return archivo(r, "image/jpeg");
        }
        if (p.camino.startsWith("/api/audio/")) {
            const Pista t = b.pista(p.camino.mid(11).toLongLong());
            if (!t.id) return fallo(404, "La canción ya no está en la biblioteca");
            if (!QFile::exists(t.ruta)) return fallo(410, "El archivo no está disponible en el computador");
            const bool liviana = valor(p, "calidad") == "liviana";
            const auto d = Convertidor::destinoPara(t, liviana);
            if (m_rango.isEmpty() || m_rango.startsWith("bytes=0-")) emit m_srv->actividad(QString("%1 · %2").arg(t.artista, t.titulo));
            if (!d.convertir) return archivo(t.ruta, d.tipo.toUtf8(), d.extension);
            QPointer<Conexion> yo(this);
            m_srv->m_conv->pedir(t, d, [yo, d](const QString &r, const QString &e) {
                if (!yo) return;
                if (r.isEmpty()) yo->fallo(500, e);
                else yo->archivo(r, d.tipo.toUtf8(), d.extension);
            });
            return;
        }
        fallo(404, "Dirección desconocida");
    }

    // Página para instalar la aplicación desde el navegador del celular; no muestra nada de la biblioteca.
    void portada(const Peticion &p) {
        QString apk;
        for (const QString &r : {QCoreApplication::applicationDirPath() + "/../share/lumo/lumo-movil.apk", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lumo/lumo-movil.apk", QString("/usr/share/lumo/lumo-movil.apk")})
            if (QFile::exists(r)) { apk = r; break; }
        if (p.metodo != "GET" && p.metodo != "HEAD") return fallo(405, "Método no permitido");
        if (p.camino != "/") {
            if (apk.isEmpty()) return fallo(404, "La aplicación no está junto a Lumo en este computador");
            return archivo(apk, "application/vnd.android.package-archive");
        }
        const QByteArray b = QString("<!doctype html><html lang=es><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Lumo Móvil</title>"
            "<style>body{margin:0;min-height:100vh;font:16px/1.5 Verdana,sans-serif;color:#fff;background:linear-gradient(#5f93e0,#2a56b0 30%%,#122a63);display:flex;align-items:center;justify-content:center;text-align:center}main{padding:28px;max-width:420px}"
            "a{display:inline-block;margin:18px 0;padding:14px 30px;border-radius:28px;color:#fff;font-weight:bold;text-decoration:none;border:1px solid #081433;background:linear-gradient(#a9cfff,#3d8bff 48%%,#1d5fc4 50%%,#4f9bff)}</style>"
            "<main><h1>Lumo Móvil</h1><p>Tu música de <b>%1</b> en el celular.</p>%2<p>Android preguntará si confías en esta fuente, porque la aplicación no viene de una tienda. Después ábrela y escribe el código que muestra Lumo.</p></main></html>")
            .arg(m_srv->nombreEquipo().toHtmlEscaped(), apk.isEmpty() ? QString("<p>Falta el instalador en este computador.</p>") : QString("<a href='/lumo-movil.apk' download>Descargar la aplicación</a>")).replace("%%", "%").toUtf8();
        cabeza(200, "text/html; charset=utf-8", b.size(), "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'\r\n");
        if (!m_soloCabeza) m_s->write(b);
        fin();
    }

    static QJsonArray direcciones() {
        QJsonArray a;
        for (const auto &d : direccionesLocales()) a.append(QJsonObject{{"direccion", d.direccion}, {"remota", d.remota}});
        return a;
    }

    static QJsonObject ficha(const Pista &t) {
        const auto d = Convertidor::destinoPara(t, false);
        return {{"id", t.id}, {"titulo", t.titulo}, {"artista", t.artista}, {"albumArtista", t.albumArtista}, {"album", t.album}, {"numero", t.numero}, {"disco", t.disco}, {"duracion", t.duracionMs}, {"tamano", t.tamano},
            {"formato", t.formato}, {"frecuencia", t.frecuencia}, {"bits", t.bits}, {"tasa", t.tasa}, {"canales", t.canales}, {"extension", d.extension}, {"convertida", d.convertir}};
    }
    void perfil(const Peticion &p, qint64 disp) {
        static const QRegularExpression forma("^[0-9a-f]{64}$");
        const QString aparato = valor(p, "aparato");
        if (!forma.match(aparato).hasMatch()) return fallo(400, "Falta identificar el celular");
        if (p.metodo == "POST") {
            QJsonParseError e;
            const auto d = QJsonDocument::fromJson(p.cuerpo, &e);
            if (e.error != QJsonParseError::NoError || !d.isObject()) return fallo(400, "Datos no válidos");
            m_srv->m_bib->guardarPerfil(aparato, disp, p.cuerpo);
            emit m_srv->dispositivosCambiados();
            return json({{"guardado", true}});
        }
        if (p.metodo != "GET") return fallo(405, "Método no permitido");
        const auto d = QJsonDocument::fromJson(m_srv->m_bib->perfil(aparato));
        json({{"perfil", d.isObject() ? QJsonValue(d.object()) : QJsonValue()}});
    }
    // El celular describe la música que ya tiene y se le responde a qué canción corresponde cada archivo.
    void coincidencias(const Peticion &p) {
        Biblioteca &b = *m_srv->m_bib;
        const QJsonArray a = QJsonDocument::fromJson(p.cuerpo).object()["archivos"].toArray();
        QVector<ArchivoCelular> l;
        for (const auto &v : a) { const auto o = v.toObject(); l.append({o["titulo"].toString(), o["artista"].toString(), o["album"].toString(), o["archivo"].toString(), o["tamano"].toInteger(), o["duracion"].toInteger(), o["numero"].toInt()}); }
        const auto ids = l.isEmpty() ? QVector<qint64>() : reconocer(b.todas(), l);
        QVector<qint64> hay;
        for (qint64 id : ids) if (id) hay << id;
        QHash<qint64, Pista> h;
        for (const Pista &t : b.pistas(hay)) h.insert(t.id, t);
        QJsonArray r;
        for (int i = 0; i < ids.size(); ++i) if (ids[i] && h.contains(ids[i])) r.append(QJsonObject{{"archivo", i}, {"cancion", ficha(h[ids[i]])}});
        malloc_trim(0);
        json({{"biblioteca", b.identidad()}, {"encontradas", r}});
    }

    // El celular comprueba con quién habla antes de mostrar su llave: solo el computador emparejado puede firmar el reto.
    void hola(const Peticion &p) {
        QJsonObject o{{"programa", "lumo"}, {"nombre", m_srv->nombreEquipo()}, {"puerto", m_srv->m_puerto}, {"version", LUMO_VERSION}};
        const QByteArray quien = QByteArray::fromHex(valor(p, "quien").toLatin1()), reto = QByteArray::fromHex(valor(p, "reto").toLatin1());
        if (quien.size() == 32 && reto.size() >= 16 && reto.size() <= 64) {
            const QByteArray h = m_srv->m_bib->huellaPorResumen(quien);
            o["conocido"] = !h.isEmpty();
            if (!h.isEmpty()) o["firma"] = QString::fromLatin1(QMessageAuthenticationCode::hash(reto, h, QCryptographicHash::Sha256).toHex());
        }
        json(o);
    }
    void emparejar(const Peticion &p) {
        const QJsonObject o = QJsonDocument::fromJson(p.cuerpo).object();
        if (m_srv->m_codigo.isEmpty()) return fallo(403, "El emparejamiento está cerrado. Ábrelo en Lumo, en la página «Mi celular»");
        if (o["codigo"].toString().trimmed() != m_srv->m_codigo) {
            // Cinco intentos y el código deja de servir.
            if (++m_srv->m_fallos >= 5) { m_srv->cerrarEmparejamiento(); Registro::aviso("Emparejamiento", "Cinco códigos incorrectos seguidos desde " + m_s->peerAddress().toString() + "; se cerró"); }
            return fallo(403, "El código no coincide");
        }
        QString nombre = o["nombre"].toString().simplified().left(60);
        if (nombre.isEmpty()) nombre = "Celular";
        QByteArray azar(32, 0);
        QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(azar.data()), azar.size() / 4);
        const QByteArray llave = azar.toHex();
        m_srv->m_bib->agregarDispositivo(nombre, QCryptographicHash::hash(llave, QCryptographicHash::Sha256)); // nunca se guarda la llave
        m_srv->cerrarEmparejamiento();
        emit m_srv->dispositivosCambiados();
        Registro::informacion("Emparejamiento", "Dispositivo agregado: " + nombre);
        json({{"llave", QString::fromLatin1(llave)}, {"nombre", m_srv->nombreEquipo()}, {"puerto", m_srv->m_puerto}, {"direcciones", direcciones()}});
    }

    void cabeza(int c, const QByteArray &tipo, qint64 largo, const QByteArray &extra = {}) {
        static const QHash<int, QByteArray> m{{200, "OK"}, {206, "Partial Content"}, {400, "Bad Request"}, {401, "Unauthorized"}, {403, "Forbidden"}, {404, "Not Found"}, {405, "Method Not Allowed"},
            {410, "Gone"}, {413, "Payload Too Large"}, {416, "Range Not Satisfiable"}, {431, "Request Header Fields Too Large"}, {500, "Internal Server Error"}, {503, "Service Unavailable"}};
        m_s->write("HTTP/1.1 " + QByteArray::number(c) + ' ' + m.value(c, "Error") + "\r\nServer: Lumo\r\nContent-Type: " + tipo + "\r\nContent-Length: " + QByteArray::number(largo)
                   + "\r\nX-Content-Type-Options: nosniff\r\nConnection: " + (m_cerrar ? "close" : "keep-alive") + "\r\n" + extra + "\r\n");
    }
    void json(const QJsonObject &o, int c = 200) {
        const QByteArray b = QJsonDocument(o).toJson(QJsonDocument::Compact);
        cabeza(c, "application/json; charset=utf-8", b.size(), "Cache-Control: no-store\r\n");
        if (!m_soloCabeza) m_s->write(b);
        fin();
    }
    void fallo(int c, const QString &t) { json({{"error", t}}, c); }

    void archivo(const QString &ruta, const QByteArray &tipo, const QString &ext = {}) {
        m_f.close();
        m_f.setFileName(ruta);
        if (!m_f.open(QIODevice::ReadOnly)) return fallo(410, "El archivo no se puede leer");
        const qint64 n = m_f.size();
        qint64 a = 0, z = n - 1;
        bool parcial = false;
        if (m_rango.startsWith("bytes=") && !m_rango.contains(',')) {
            const QByteArray r = m_rango.mid(6);
            const int g = int(r.indexOf('-'));
            bool o1 = true, o2 = true;
            const QByteArray i = r.left(g), f = r.mid(g + 1);
            if (g >= 0 && !(i.isEmpty() && f.isEmpty())) {
                if (i.isEmpty()) a = std::max<qint64>(0, n - f.toLongLong(&o1));
                else { a = i.toLongLong(&o1); if (!f.isEmpty()) z = std::min(n - 1, f.toLongLong(&o2)); }
                if (o1 && o2) {
                    if (a >= n || a > z || a < 0) {
                        m_f.close();
                        cabeza(416, "text/plain", 0, "Content-Range: bytes */" + QByteArray::number(n) + "\r\n");
                        return fin();
                    }
                    parcial = true;
                } else { a = 0; z = n - 1; }
            }
        }
        QByteArray extra = "Accept-Ranges: bytes\r\n";
        if (parcial) extra += "Content-Range: bytes " + QByteArray::number(a) + '-' + QByteArray::number(z) + '/' + QByteArray::number(n) + "\r\n";
        if (!ext.isEmpty()) extra += "X-Lumo-Extension: " + ext.toUtf8() + "\r\n";
        cabeza(parcial ? 206 : 200, tipo, n ? z - a + 1 : 0, extra);
        if (m_soloCabeza || !n) { m_f.close(); return fin(); }
        m_f.seek(a);
        m_faltan = z - a + 1;
        enviarMas();
    }

    void enviarMas() {
        if (m_faltan <= 0) return;
        m_limite.start(10 * 60 * 1000);
        // Nunca hay más de 512 kibibytes en memoria por conexión.
        while (m_faltan > 0 && m_s->bytesToWrite() < 512 * 1024) {
            const QByteArray t = m_f.read(std::min<qint64>(m_faltan, 128 * 1024));
            if (t.isEmpty()) { Registro::error("Servidor", "Se interrumpió la lectura de " + m_f.fileName()); m_faltan = 0; m_f.close(); m_s->abort(); return; }
            m_s->write(t);
            m_faltan -= t.size();
        }
        if (m_faltan == 0) { m_f.close(); fin(); }
    }

    void fin() {
        m_ocupada = false;
        if (m_cerrar) { m_s->disconnectFromHost(); return; }
        m_limite.start(60000);
        if (!m_b.isEmpty() || m_s->bytesAvailable()) QMetaObject::invokeMethod(this, [this] { protegido("Servidor", [this] { leer(); }); }, Qt::QueuedConnection);
    }

    QTcpSocket *m_s;
    QPointer<Servidor> m_srv;
    QTimer m_limite;
    QByteArray m_b, m_rango;
    QFile m_f;
    qint64 m_faltan = 0;
    bool m_ocupada = false, m_cerrar = false, m_soloCabeza = false;
};

// ---------------------------------------------------------------- servidor

Servidor::~Servidor() { detener(); }
QString Servidor::nombreEquipo() const { return QSysInfo::machineHostName(); }

void Servidor::iniciar(int puerto) {
    protegido("Servidor", [&] {
        detener();
        try {
            m_bib = std::make_unique<Biblioteca>(m_archivoBase);
            m_conv = std::make_unique<Convertidor>(m_cache);
            m_tcp = std::make_unique<QTcpServer>();
            connect(m_tcp.get(), &QTcpServer::newConnection, this, [this] {
                protegido("Servidor", [this] {
                    while (QTcpSocket *s = m_tcp->nextPendingConnection()) {
                        // Solo se atienden la red local y las redes privadas virtuales, nunca internet abierta.
                        if (!esDireccionPrivada(s->peerAddress()) || m_conexiones >= 100) { s->abort(); s->deleteLater(); continue; }
                        new Conexion(s, this);
                    }
                });
            });
            if (!m_tcp->listen(QHostAddress::Any, quint16(puerto))) {
                const QString m = m_tcp->serverError() == QAbstractSocket::AddressInUseError ? QString("El puerto %1 ya está en uso; puede que haya otra copia de Lumo abierta").arg(puerto) : m_tcp->errorString();
                throw std::runtime_error(m.toStdString());
            }
            m_puerto = m_tcp->serverPort();
            m_udp = std::make_unique<QUdpSocket>();
            connect(m_udp.get(), &QUdpSocket::readyRead, this, [this] { protegido("Detección en la red", [this] { descubrir(); }); });
            if (!m_udp->bind(QHostAddress::AnyIPv4, quint16(m_puerto + 1), QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
                Registro::aviso("Servidor", "La detección automática no está disponible; en el celular se puede escribir la dirección a mano");
            emit estado(true, QString::number(m_puerto));
        } catch (const std::exception &e) {
            const QString m = QString::fromUtf8(e.what());
            detener();
            emit estado(false, m);
            throw;
        }
    });
}

void Servidor::detener() {
    const bool estaba = bool(m_tcp);
    cerrarEmparejamiento();
    m_udp.reset();
    m_tcp.reset();
    m_conv.reset();
    m_bib.reset();
    m_conexiones = 0;
    if (estaba) emit estado(false, {});
}

void Servidor::abrirEmparejamiento() {
    if (!m_tcp) return;
    m_codigo = QString("%1").arg(QRandomGenerator::system()->bounded(1000000), 6, 10, QChar('0'));
    m_fallos = 0;
    m_vence = std::make_unique<QTimer>();
    m_vence->setSingleShot(true);
    connect(m_vence.get(), &QTimer::timeout, this, &Servidor::cerrarEmparejamiento, Qt::QueuedConnection);
    m_vence->start(5 * 60 * 1000);
    emit codigo(m_codigo);
}

void Servidor::cerrarEmparejamiento() {
    if (m_codigo.isEmpty()) return;
    m_codigo.clear();
    m_vence.reset();
    emit codigo({});
}

void Servidor::quitarDispositivo(qint64 id) {
    protegido("Dispositivos", [&] {
        if (m_bib) m_bib->quitarDispositivo(id);
        else Biblioteca(m_archivoBase).quitarDispositivo(id);
        emit dispositivosCambiados();
    });
}

void Servidor::descubrir() {
    while (m_udp->hasPendingDatagrams()) {
        QByteArray d(int(std::min<qint64>(m_udp->pendingDatagramSize(), 64)), 0);
        QHostAddress de;
        quint16 p = 0;
        if (m_udp->readDatagram(d.data(), d.size(), &de, &p) < 0 || d != "LUMO?1" || !esDireccionPrivada(de)) continue;
        m_udp->writeDatagram(QJsonDocument(QJsonObject{{"programa", "lumo"}, {"nombre", nombreEquipo()}, {"puerto", m_puerto}}).toJson(QJsonDocument::Compact), de, p);
    }
}
