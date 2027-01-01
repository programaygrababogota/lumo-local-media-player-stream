// SPDX-License-Identifier: GPL-3.0-or-later
#include "portadas.h"
#include "decodificador.h"
#include "duplicados.h"
#include "registro.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSqlQuery>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>

static QString direccion(const char *variable, const char *normal) { const QString v = qEnvironmentVariable(variable); return v.isEmpty() ? QString::fromLatin1(normal) : v; }
static bool esNumero(const QString &s) { static const QRegularExpression r("^[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}$"); return r.match(s).hasMatch(); }
static bool esVarios(const QString &a) { static const QSet<QString> s{"varios artistas", "varios", "various artists", "various", "va", "v a", "artistas varios"}; return s.contains(claveArtista(a)); }
static bool sinNombre(const QString &s) { return s.trimmed().isEmpty() || s.startsWith("Álbum desconocido") || s.startsWith("Artista desconocido"); }

MusicBrainz::MusicBrainz(const std::atomic<bool> *parar) : m_parar(parar), m_red(std::make_unique<QNetworkAccessManager>()) {}
MusicBrainz::~MusicBrainz() = default;

void MusicBrainz::esperar(int ms) const {
    QElapsedTimer t; t.start();
    while (!*m_parar && t.elapsed() < ms) QThread::msleep(std::min<qint64>(50, std::max<qint64>(1, ms - t.elapsed())));
}

QByteArray MusicBrainz::traer(const QUrl &pedida, qint64 tope, int &codigo) {
    QUrl u = pedida;
    for (int intento = 0, saltos = 0;;) {
        codigo = 0;
        if (*m_parar) return {};
        QNetworkRequest q(u);
        q.setHeader(QNetworkRequest::UserAgentHeader, "Lumo/" LUMO_VERSION " ( https://github.com/programaygrababogota/lumo-local-media-player-stream )");
        q.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        std::unique_ptr<QNetworkReply> r(m_red->get(q));
        QEventLoop e;
        QByteArray b;
        bool grande = false;
        QElapsedTimer quieto; quieto.start();
        QTimer t; t.setInterval(100);
        QObject::connect(&t, &QTimer::timeout, &e, [&] { if (*m_parar || quieto.elapsed() > 30000) r->abort(); });
        QObject::connect(r.get(), &QNetworkReply::readyRead, &e, [&] { quieto.restart(); b += r->readAll(); if (b.size() > tope) { grande = true; r->abort(); } });
        QObject::connect(r.get(), &QNetworkReply::finished, &e, &QEventLoop::quit);
        t.start();
        if (!r->isFinished()) e.exec();
        if (*m_parar) return {};
        codigo = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (grande) { codigo = 413; return {}; }
        if (codigo >= 301 && codigo <= 308 && codigo != 304) {
            QUrl n = u.resolved(r->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl());
            // El archivo a veces responde con direcciones sin cifrar: se pide siempre la cifrada.
            if (pedida.scheme() == "https" && n.scheme() == "http") { n.setScheme("https"); n.setPort(-1); }
            if (++saltos > 6 || !n.isValid() || n.scheme() != pedida.scheme()) return {};
            u = n;
            continue;
        }
        if (codigo == 200 && r->error() == QNetworkReply::NoError) { b += r->readAll(); return b; }
        if (codigo >= 400 && codigo < 500 && codigo != 429) return {};
        if (++intento >= 3) throw SinServicio(codigo ? QString("El servicio respondió con el error %1").arg(codigo).toStdString() : ("No hay conexión: " + r->errorString()).toStdString());
        esperar(intento * 2500); // ocupado o sin conexión: se insiste con calma
    }
}

static QString entreComillas(QString s) { return '"' + s.replace('\\', "\\\\").replace('"', "\\\"") + '"'; }

QVector<Hallazgo> MusicBrainz::buscar(const QString &artista, const QString &album) {
    // Una consulta por segundo en todo el programa, aunque haya dos búsquedas a la vez.
    static QMutex turno; static QElapsedTimer ultima;
    QVector<Hallazgo> v;
    QUrl u(direccion("LUMO_MUSICBRAINZ", "https://musicbrainz.org/ws/2") + "/release/");
    QString q = "release:" + entreComillas(album);
    if (!sinNombre(artista)) { const QString a = entreComillas(esVarios(artista) ? QString("Various Artists") : artista); q += " AND (artist:" + a + " OR artistname:" + a + ")"; }
    QUrlQuery c;
    c.addQueryItem("query", QString::fromLatin1(QUrl::toPercentEncoding(q)));
    c.addQueryItem("fmt", "json"); c.addQueryItem("limit", "25");
    u.setQuery(c);
    QByteArray b; int codigo = 0;
    {
        while (!turno.tryLock(50)) if (*m_parar) return v; // sin bloquear a quien cierra la ventana
        struct Suelta { ~Suelta() { turno.unlock(); } } suelta;
        if (ultima.isValid() && ultima.elapsed() < 1100) esperar(int(1100 - ultima.elapsed()));
        struct Marca { ~Marca() { ultima.start(); } } marca;
        b = traer(u, 8 * 1024 * 1024, codigo);
    }
    if (codigo != 200) return v;
    for (const auto &x : QJsonDocument::fromJson(b).object().value("releases").toArray()) {
        const QJsonObject o = x.toObject(), g = o.value("release-group").toObject();
        Hallazgo h;
        h.lanzamiento = o.value("id").toString(); h.grupo = g.value("id").toString(); h.titulo = o.value("title").toString(); h.fecha = o.value("date").toString();
        h.puntos = o.value("score").toVariant().toInt(); h.canciones = o.value("track-count").toInt();
        for (const auto &y : o.value("artist-credit").toArray()) {
            const QJsonObject a = y.toObject();
            if (h.nombres.isEmpty()) { // el primero del crédito, con sus otros nombres
                const QJsonObject ar = a.value("artist").toObject();
                h.nombres << a.value("name").toString() << ar.value("name").toString();
                for (const auto &z : ar.value("aliases").toArray()) h.nombres << z.toObject().value("name").toString();
            }
            h.artista += (a.contains("name") ? a : a.value("artist").toObject()).value("name").toString() + a.value("joinphrase").toString();
        }
        if (esNumero(h.lanzamiento)) { if (!esNumero(h.grupo)) h.grupo.clear(); v << h; }
    }
    std::stable_sort(v.begin(), v.end(), [](const Hallazgo &x, const Hallazgo &y) { return x.puntos > y.puntos; });
    return v;
}

QByteArray MusicBrainz::portada(const QString &clase, const QString &id, int lado) {
    if (!esNumero(id)) return {};
    int c = 0;
    const QByteArray b = traer(QUrl(QString("%1/%2/%3/front-%4").arg(direccion("LUMO_CARATULAS", "https://coverartarchive.org"), clase, id).arg(lado)), 20 * 1024 * 1024, c);
    if (c != 200 || b.isEmpty()) return {};
    QByteArray x = b; QBuffer f(&x);
    return QImageReader(&f).canRead() ? b : QByteArray();
}

QString MusicBrainz::sinEdicion(const QString &album) {
    static const QRegularExpression par(R"(\s*[\(\[][^\)\]]*[\)\]])"), disco(R"([\s,:\-–]+(cd|disc|disco|disk|volumen|vol\.?)\s*\d+\s*$)", QRegularExpression::CaseInsensitiveOption), ep(R"(\s+-\s+(ep|single|sencillo)\s*$)", QRegularExpression::CaseInsensitiveOption);
    QString s = album; s.remove(par); s.remove(ep); s.remove(disco);
    return s.trimmed().isEmpty() ? album.trimmed() : s.simplified();
}
static QString letras(const QString &s) { QString r; for (QChar c : normalizar(s)) if (c.isLetterOrNumber()) r += c; return r.isEmpty() ? s.trimmed().toLower() : r; }
bool MusicBrainz::coincide(const Hallazgo &h, const QString &artista, const QString &album) {
    const NombreAnalizado a = analizarNombre(album, true), b = analizarNombre(h.titulo, true);
    // El mismo álbum en vivo y en estudio no llevan la misma carátula.
    if (letras(h.titulo) != letras(album) && !(a == b) && !(letras(sinEdicion(h.titulo)) == letras(sinEdicion(album)) && a.versiones == b.versiones)) return false;
    if (esVarios(artista)) return esVarios(h.artista);
    const QString x = claveArtista(artista);
    return x == claveArtista(h.artista) || std::any_of(h.nombres.begin(), h.nombres.end(), [&](const QString &n) { return !n.isEmpty() && claveArtista(n) == x; });
}

QByteArray MusicBrainz::paraAlbum(const Pista &p, int canciones) {
    // Los archivos etiquetados con MusicBrainz ya dicen exactamente cuál es.
    try {
        const QString l = Decodificador::etiqueta(p.ruta, {"musicbrainz_albumid", "musicbrainz album id"}), g = Decodificador::etiqueta(p.ruta, {"musicbrainz_releasegroupid", "musicbrainz release group id"});
        if (QByteArray b = portada("release", l, 1200); !b.isEmpty()) return b;
        if (QByteArray b = portada("release-group", g, 1200); !b.isEmpty()) return b;
    } catch (const SinServicio &) { throw; } catch (const std::exception &) { /* el archivo no se pudo leer: se busca por nombre */ }
    if (sinNombre(p.album) || sinNombre(p.albumArtista)) return {};
    const QString corto = sinEdicion(p.album);
    const bool edicion = letras(corto) != letras(p.album);
    for (const QString &t : edicion ? QStringList{p.album, corto} : QStringList{p.album}) {
        if (*m_parar) return {};
        QVector<Hallazgo> v;
        // En las recopilaciones los nombres se repiten mucho: se exige la misma cantidad de canciones.
        for (const auto &h : buscar(p.albumArtista, t)) if (coincide(h, p.albumArtista, p.album) && (!esVarios(p.albumArtista) || h.canciones == canciones)) v << h;
        if (v.isEmpty()) continue;
        QSet<QString> vistos;
        // Una edición especial suele tener su propia carátula; si no, sirve la del álbum.
        if (edicion) { int n = 0; for (const auto &h : v) if (letras(h.titulo) == letras(p.album) && n++ < 3) if (QByteArray b = portada("release", h.lanzamiento, 1200); !b.isEmpty()) return b; }
        for (const auto &h : v) if (!h.grupo.isEmpty() && !vistos.contains(h.grupo) && vistos.size() < 3) { vistos << h.grupo; if (QByteArray b = portada("release-group", h.grupo, 1200); !b.isEmpty()) return b; }
    }
    return {};
}

// ---------------------------------------------------------------- guardar y quitar

static QVector<Pista> delAlbum(Biblioteca &b, const QString &album, const QString &artista) { return b.pistas(b.idsDeAlbum(album, artista)); }
static QString huellaDe(const QByteArray &b) { return QCryptographicHash::hash(b, QCryptographicHash::Sha1).toHex(); }
static bool carpetaPropia(Biblioteca &b, const QString &carpeta, const QString &album, const QString &artista) {
    const QString d = carpeta + '/';
    QSqlQuery q(b.base());
    q.prepare("SELECT count(*) FROM pistas WHERE substr(ruta,1,?)=? AND instr(substr(ruta,?),'/')=0 AND (album<>? OR albumartista<>?)");
    q.addBindValue(d.size()); q.addBindValue(d); q.addBindValue(d.size() + 1); q.addBindValue(album); q.addBindValue(artista);
    return q.exec() && q.next() && q.value(0).toInt() == 0;
}
static bool escribir(const QString &ruta, const QByteArray &b) { QSaveFile f(ruta); return f.open(QIODevice::WriteOnly) && f.write(b) == b.size() && f.commit(); }

bool Portadas::guardar(Biblioteca &b, const QString &album, const QString &artista, const QByteArray &imagen, bool elegida, bool enCarpeta) {
    QByteArray x = imagen; QBuffer bu(&x); bu.open(QIODevice::ReadOnly);
    QImageReader lector(&bu);
    const QByteArray formato = lector.format();
    if (!lector.canRead() || lector.size().width() > 12000 || lector.size().height() > 12000) return false;
    const auto v = delAlbum(b, album, artista);
    if (v.isEmpty()) return false;
    bool escrita = false;
    const QString ext = formato == "jpeg" || formato == "jpg" ? "jpg" : formato == "png" ? "png" : QString();
    if (enCarpeta && !ext.isEmpty() && !sinNombre(album)) {
        QSet<QString> dirs;
        for (const auto &p : v) dirs << QFileInfo(p.ruta).absolutePath();
        for (const QString &d : dirs) {
            // Nunca se reemplaza una imagen que ya esté ahí, ni se deja una en una carpeta con varios álbumes.
            if (!QDir(d).entryList({"*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp"}, QDir::Files).isEmpty() || !carpetaPropia(b, d, album, artista)) continue;
            if (escribir(d + "/cover." + ext, imagen)) escrita = true;
        }
    }
    const QString base = Caratulas::propia(v[0]);
    if (elegida) { if (!escribir(base + ".elegida", imagen)) return false; }
    else if (!escrita && !escribir(base + ".descargada", imagen)) return false;
    if (escrita) escribir(base + ".huella", huellaDe(imagen).toLatin1()); // para reconocerla si después se quita
    Caratulas::olvidar(v);
    return true;
}
bool Portadas::quitar(Biblioteca &b, const QString &album, const QString &artista) {
    const auto v = delAlbum(b, album, artista);
    if (v.isEmpty()) return false;
    const QString base = Caratulas::propia(v[0]);
    bool algo = false;
    QString h; { QFile f(base + ".huella"); if (f.open(QIODevice::ReadOnly)) h = QString::fromLatin1(f.readAll()).trimmed(); }
    for (const char *e : {".elegida", ".descargada"}) algo |= QFile::remove(base + e);
    if (!h.isEmpty()) {
        QSet<QString> dirs;
        for (const auto &p : v) dirs << QFileInfo(p.ruta).absolutePath();
        for (const QString &d : dirs) for (const char *n : {"/cover.jpg", "/cover.png"}) {
            QFile f(d + n);
            if (!f.open(QIODevice::ReadOnly) || huellaDe(f.readAll()) != h) continue;
            f.close();
            algo |= QFile::moveToTrash(d + n) || QFile::remove(d + n); // la puso Lumo, tal cual
        }
        QFile::remove(base + ".huella");
    }
    Caratulas::olvidar(v);
    return algo;
}

// ---------------------------------------------------------------- recorrido

void Portadas::run() {
    ResultadoPortadas r;
    if (!protegido("Carátulas", [&] { recorrer(r); }) && r.error.isEmpty()) r.error = "Algo falló al buscar carátulas; el detalle quedó en el registro";
    r.detenida = m_parar;
    emit terminado(r);
}
void Portadas::recorrer(ResultadoPortadas &r) {
    Biblioteca b(m_base);
    MusicBrainz mb(&m_parar);
    const auto albumes = b.albumes();
    int fallas = 0;
    for (const Grupo &g : albumes) {
        if (m_parar) return;
        emit avance(r.revisados++, int(albumes.size()), g.nombre + " · " + g.detalle, r.puestas);
        const Pista p = b.pista(g.ejemplo);
        if (!p.id || sinNombre(g.nombre) || !Caratulas::miniatura(p).isEmpty()) continue;
        // Lo que no apareció hace poco no se vuelve a preguntar.
        const QString marca = Caratulas::carpetaMiniaturas() + '/' + QFileInfo(Caratulas::propia(p)).fileName() + ".buscada";
        if (const QFileInfo f(marca); f.exists() && f.lastModified().daysTo(QDateTime::currentDateTime()) < 30) { ++r.antes; continue; }
        try {
            const QByteArray im = mb.paraAlbum(p, g.cantidad);
            if (m_parar) return;
            fallas = 0;
            if (!im.isEmpty() && guardar(b, g.nombre, g.detalle, im, false, m_enCarpeta)) { ++r.puestas; emit puesta(b.idsDeAlbum(g.nombre, g.detalle)); }
            else { ++r.sin; QFile f(marca); if (f.open(QIODevice::WriteOnly)) f.write("-"); }
        } catch (const SinServicio &e) {
            Registro::aviso("Carátulas", g.nombre + ": " + QString::fromUtf8(e.what()));
            if (++fallas >= 3) { r.error = QString::fromUtf8(e.what()); return; }
        }
    }
}

void Candidatas::run() {
    QString error; int n = 0;
    protegido("Carátulas", [&] {
        try {
            MusicBrainz mb(&m_parar);
            if (!m_clase.isEmpty()) {
                const QByteArray b = mb.portada(m_clase, m_id, 1200);
                if (m_parar) return;
                if (b.isEmpty()) error = "Esa imagen ya no está disponible"; else emit imagen(b);
                return;
            }
            auto v = mb.buscar(m_artista, m_album);
            if (const QString c = MusicBrainz::sinEdicion(m_album); c != m_album.trimmed() && v.size() < 8) v += mb.buscar(m_artista, c);
            struct Pedido { Hallazgo h; QString clase, id; };
            QVector<Pedido> q; QSet<QString> vistos;
            for (const auto &h : v) if (!h.grupo.isEmpty() && !vistos.contains(h.grupo)) { vistos << h.grupo; q.append({h, "release-group", h.grupo}); }
            for (const auto &h : v) if (!vistos.contains(h.lanzamiento)) { vistos << h.lanzamiento; q.append({h, "release", h.lanzamiento}); }
            QSet<QString> imagenes;
            for (const auto &x : q) {
                if (m_parar || n >= 24) return;
                const QByteArray b = mb.portada(x.clase, x.id, 250);
                if (b.isEmpty() || m_parar || imagenes.contains(huellaDe(b))) continue;
                imagenes << huellaDe(b); ++n;
                emit candidata(x.h, x.clase, x.id, b);
            }
        } catch (const SinServicio &e) { error = QString::fromUtf8(e.what()); }
    });
    if (!m_parar) emit fin(error, n);
}
