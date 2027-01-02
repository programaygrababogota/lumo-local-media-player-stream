// SPDX-License-Identifier: GPL-3.0-or-later
#include "biblioteca.h"
#include "decodificador.h"
#include "registro.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QLocale>
#include <QSaveFile>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>
#include <stdexcept>

static std::runtime_error falla(const QString &que, const QSqlError &e) { return std::runtime_error((que + ": " + e.text()).toStdString()); }

QString normalizar(const QString &s) {
    QString r;
    r.reserve(s.size());
    for (const QChar c : s.normalized(QString::NormalizationForm_KD))
        if (c.category() != QChar::Mark_NonSpacing) r += c.toLower();
    return r;
}

QString tamanoTexto(qint64 b) {
    if (b >= 1000000000) return QString("%1 gigabytes").arg(QLocale(QLocale::Spanish).toString(double(b) / 1e9, 'f', 1));
    if (b >= 1000000) return QString("%1 megabytes").arg(QLocale(QLocale::Spanish).toString(double(b) / 1e6, 'f', b < 10000000 ? 1 : 0));
    return QString("%1 kilobytes").arg(std::max<qint64>(1, b / 1000));
}
QString duracionTexto(qint64 ms) {
    if (ms <= 0) return QStringLiteral("–:––");
    const qint64 s = ms / 1000;
    if (s >= 3600) return QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

QString artistaCompleto(const Pista &p) { return p.colaboradores.isEmpty() ? p.artista : p.artista + " con " + QString(p.colaboradores).replace("; ", ", "); }

const QStringList &extensionesAudio() {
    static const QStringList e{"mp3", "mp2", "mp1", "mpa", "mpga", "flac", "ogg", "oga", "opus", "spx", "m4a", "m4b", "m4r", "f4a", "f4b", "aac", "adts", "alac", "wav", "wave", "w64", "rf64", "bwf",
        "aif", "aiff", "aifc", "aiffc", "wma", "asf", "ape", "wv", "tta", "tak", "mpc", "mp+", "mpp", "ofr", "shn", "dsf", "dff", "ac3", "eac3", "ec3", "dts", "dtshd", "thd", "truehd", "mlp",
        "mka", "webm", "weba", "caf", "au", "snd", "amr", "awb", "3ga", "ra", "rax", "rm", "voc", "gsm", "qcp", "oma", "aa3", "at3", "at9", "xwma", "vqf", "vox", "adx", "hca", "brstm", "bcstm", "bfstm",
        "mod", "xm", "it", "s3m", "stm", "mptm", "mtm", "669", "nsf", "spc", "gbs", "vgm", "vgz", "mp4", "m4v", "mkv", "mov", "avi", "flv", "wmv", "mpg", "mpeg", "ts", "3gp", "ogv"};
    return e;
}
static const QSet<QString> &conjuntoAudio() {
    static const QSet<QString> s(extensionesAudio().begin(), extensionesAudio().end());
    return s;
}
// En la biblioteca no se incluyen videos; esos se abren a mano y se oye su audio.
static bool esVideo(const QString &e) {
    static const QSet<QString> v{"mp4", "m4v", "mkv", "mov", "avi", "flv", "wmv", "mpg", "mpeg", "ts", "3gp", "ogv", "webm", "rm", "asf"};
    return v.contains(e);
}
bool esAudio(const QString &ruta) { return conjuntoAudio().contains(QFileInfo(ruta).suffix().toLower()); }

QString Biblioteca::archivoPredeterminado() {
    const QString d = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lumo";
    QDir().mkpath(d);
    return d + "/biblioteca.db";
}

bool Biblioteca::repararSiHaceFalta(const QString &archivo) {
    if (!QFile::exists(archivo)) return false;
    const QString con = "revision-" + QUuid::createUuid().toString(QUuid::Id128);
    QString resultado;
    {
        QSqlDatabase d = QSqlDatabase::addDatabase("QSQLITE", con);
        d.setDatabaseName(archivo);
        d.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
        if (d.open()) {
            QSqlQuery q(d);
            if (q.exec("PRAGMA quick_check(1)") && q.next()) resultado = q.value(0).toString();
            else if (q.lastError().nativeErrorCode() == "5") resultado = "ok"; // ocupada por otra copia, no dañada
        }
        d.close();
    }
    QSqlDatabase::removeDatabase(con);
    if (resultado == "ok") return false;
    const QString destino = archivo + ".danada-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    QFile::rename(archivo, destino);
    QFile::remove(archivo + "-wal");
    QFile::remove(archivo + "-shm");
    Registro::error("Biblioteca", "La base de datos estaba dañada. Se guardó en " + destino + " y se creó una nueva");
    return true;
}

Biblioteca::Biblioteca(const QString &archivo) : m_conexion("lumo-" + QUuid::createUuid().toString(QUuid::Id128)) {
    m_db = QSqlDatabase::addDatabase("QSQLITE", m_conexion);
    m_db.setDatabaseName(archivo);
    m_db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=8000");
    if (!m_db.open()) throw falla("No se pudo abrir la biblioteca", m_db.lastError());
    ejecutar("PRAGMA journal_mode=WAL");
    ejecutar("PRAGMA synchronous=NORMAL");
    ejecutar("PRAGMA foreign_keys=ON");
    ejecutar("PRAGMA cache_size=-4096");
    ejecutar("CREATE TABLE IF NOT EXISTS carpetas(ruta TEXT PRIMARY KEY)");
    ejecutar("CREATE TABLE IF NOT EXISTS pistas(id INTEGER PRIMARY KEY AUTOINCREMENT, ruta TEXT UNIQUE NOT NULL, mtime INTEGER, tamano INTEGER, "
             "titulo TEXT, artista TEXT, albumartista TEXT, album TEXT, genero TEXT, formato TEXT, anio INTEGER, disco INTEGER, numero INTEGER, "
             "canales INTEGER, frecuencia INTEGER, bits INTEGER, tasa INTEGER, duracion INTEGER, suelta INTEGER DEFAULT 0, "
             "ntitulo TEXT, nartista TEXT, nalbum TEXT, clave TEXT)");
    {   // Las bibliotecas anteriores a la versión 1.3 no tienen esta columna.
        const auto falta = [this] { QSqlQuery q(m_db); return q.exec("SELECT count(*) FROM pragma_table_info('pistas') WHERE name='colaboradores'") && q.next() && q.value(0).toInt() == 0; };
        if (falta()) { QSqlQuery q(m_db); if (!q.exec("ALTER TABLE pistas ADD COLUMN colaboradores TEXT") && falta()) throw falla("No se pudo actualizar la biblioteca", q.lastError()); }
    }
    ejecutar("CREATE INDEX IF NOT EXISTS i_artista ON pistas(nartista, nalbum, disco, numero)");
    ejecutar("CREATE INDEX IF NOT EXISTS i_album ON pistas(album, albumartista)");
    ejecutar("CREATE INDEX IF NOT EXISTS i_titulo ON pistas(ntitulo)");
    ejecutar("CREATE TABLE IF NOT EXISTS listas(id INTEGER PRIMARY KEY AUTOINCREMENT, nombre TEXT NOT NULL)");
    ejecutar("CREATE TABLE IF NOT EXISTS lista_pistas(lista INTEGER NOT NULL REFERENCES listas(id) ON DELETE CASCADE, orden INTEGER NOT NULL, pista INTEGER NOT NULL)");
    ejecutar("CREATE INDEX IF NOT EXISTS i_lista ON lista_pistas(lista, orden)");
    ejecutar("CREATE TABLE IF NOT EXISTS dispositivos(id INTEGER PRIMARY KEY AUTOINCREMENT, nombre TEXT, huella BLOB UNIQUE, ultimo TEXT)");
    ejecutar("CREATE TABLE IF NOT EXISTS borradas(n INTEGER PRIMARY KEY AUTOINCREMENT, pista INTEGER NOT NULL, titulo TEXT, artista TEXT, ruta TEXT, fecha TEXT, reemplazo INTEGER DEFAULT 0, hecho INTEGER DEFAULT 0)");
    ejecutar("CREATE TABLE IF NOT EXISTS datos(clave TEXT PRIMARY KEY, valor TEXT)");
    ejecutar("CREATE TABLE IF NOT EXISTS perfiles(aparato TEXT PRIMARY KEY, dispositivo INTEGER NOT NULL, datos BLOB NOT NULL, fecha TEXT)");
    ejecutar("CREATE TABLE IF NOT EXISTS escuchas(n INTEGER PRIMARY KEY AUTOINCREMENT, pista INTEGER NOT NULL, titulo TEXT, artista TEXT, fecha INTEGER NOT NULL)");
    ejecutar("CREATE INDEX IF NOT EXISTS i_escuchas ON escuchas(pista, fecha)");
    ejecutar("CREATE TABLE IF NOT EXISTS duplicados_ignorados(firma TEXT PRIMARY KEY)");
}

Biblioteca::~Biblioteca() {
    m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_conexion);
}

void Biblioteca::ejecutar(const QString &sql) const {
    QSqlQuery q(m_db);
    if (!q.exec(sql)) throw falla("Error de la biblioteca", q.lastError());
}

static void correr(QSqlQuery &q, const QString &sql, const QVariantList &v = {}) {
    if (!q.prepare(sql)) throw falla("Consulta no válida", q.lastError());
    for (const auto &x : v) q.addBindValue(x);
    if (!q.exec()) throw falla("Error al consultar la biblioteca", q.lastError());
}

QVector<qint64> Biblioteca::consultarIds(const QString &sql, const QVariantList &v) const {
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    correr(q, sql, v);
    QVector<qint64> r;
    while (q.next()) r.append(q.value(0).toLongLong());
    return r;
}

QStringList Biblioteca::carpetas() const {
    QSqlQuery q(m_db);
    correr(q, "SELECT ruta FROM carpetas ORDER BY ruta");
    QStringList r;
    while (q.next()) r << q.value(0).toString();
    return r;
}
void Biblioteca::agregarCarpeta(const QString &c) {
    QSqlQuery q(m_db);
    correr(q, "INSERT OR IGNORE INTO carpetas VALUES(?)", {QDir(c).absolutePath()});
}
void Biblioteca::quitarCarpeta(const QString &c) {
    QSqlQuery q(m_db);
    correr(q, "DELETE FROM carpetas WHERE ruta=?", {c});
}

int Biblioteca::total() const {
    QSqlQuery q(m_db);
    correr(q, "SELECT count(*) FROM pistas WHERE suelta=0");
    return q.next() ? q.value(0).toInt() : 0;
}

static QString filtro(const QString &busqueda, const QString &columna, QVariantList &v) {
    QString r;
    for (QString p : normalizar(busqueda).split(' ', Qt::SkipEmptyParts)) {
        p.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
        r += QString(" AND %1 LIKE ? ESCAPE '\\'").arg(columna);
        v << "%" + p + "%";
    }
    return r;
}

QVector<qint64> Biblioteca::ids(const QString &busqueda, Orden orden, bool desc) const {
    QVariantList v;
    const QString f = filtro(busqueda, "clave", v), d = desc ? " DESC" : "";
    const QString resto = ", nartista, nalbum, disco, numero, ntitulo";
    QString o;
    switch (orden) {
    case PorArtista: o = "nartista" + d + ", nalbum, disco, numero, ntitulo"; break;
    case PorTitulo: o = "ntitulo" + d + resto; break;
    case PorAlbum: o = "nalbum" + d + ", disco, numero, ntitulo"; break;
    case PorDuracion: o = "duracion" + d + resto; break;
    case PorAnio: o = "anio" + d + resto; break;
    case PorFormato: o = "formato" + d + resto; break;
    }
    return consultarIds("SELECT id FROM pistas WHERE suelta=0" + f + " ORDER BY " + o, v);
}
QVector<qint64> Biblioteca::idsDeArtista(const QString &a) const {
    return consultarIds("SELECT id FROM pistas WHERE suelta=0 AND albumartista=? ORDER BY max(anio) OVER (PARTITION BY album), nalbum, disco, numero, ntitulo", {a});
}
QVector<qint64> Biblioteca::idsDeAlbum(const QString &al, const QString &ar) const {
    return consultarIds("SELECT id FROM pistas WHERE suelta=0 AND album=? AND albumartista=? ORDER BY disco, numero, ntitulo", {al, ar});
}
QVector<qint64> Biblioteca::idsDeGenero(const QString &g) const {
    return consultarIds("SELECT id FROM pistas WHERE suelta=0 AND genero=? ORDER BY nartista, nalbum, disco, numero", {g});
}
QVector<qint64> Biblioteca::idsDeLista(qint64 l) const {
    return consultarIds("SELECT pista FROM lista_pistas JOIN pistas ON pistas.id=pista WHERE lista=? ORDER BY orden", {l});
}

static const char *COLUMNAS = "id,ruta,titulo,artista,albumartista,album,genero,formato,anio,disco,numero,canales,frecuencia,bits,tasa,duracion,tamano,colaboradores";
static Pista leerFila(const QSqlQuery &q) {
    Pista p;
    p.id = q.value(0).toLongLong(); p.ruta = q.value(1).toString(); p.titulo = q.value(2).toString(); p.artista = q.value(3).toString();
    p.albumArtista = q.value(4).toString(); p.album = q.value(5).toString(); p.genero = q.value(6).toString(); p.formato = q.value(7).toString();
    p.anio = q.value(8).toInt(); p.disco = q.value(9).toInt(); p.numero = q.value(10).toInt(); p.canales = q.value(11).toInt();
    p.frecuencia = q.value(12).toInt(); p.bits = q.value(13).toInt(); p.tasa = q.value(14).toLongLong(); p.duracionMs = q.value(15).toLongLong(); p.tamano = q.value(16).toLongLong();
    p.colaboradores = q.value(17).toString();
    return p;
}
QVector<Pista> Biblioteca::pistas(const QVector<qint64> &ids) const {
    QHash<qint64, Pista> h;
    for (int i = 0; i < ids.size(); i += 400) {
        QStringList n;
        for (int j = i; j < std::min<int>(i + 400, int(ids.size())); ++j) n << QString::number(ids[j]);
        QSqlQuery q(m_db);
        q.setForwardOnly(true);
        correr(q, QString("SELECT %1 FROM pistas WHERE id IN (").arg(COLUMNAS) + n.join(',') + ")");
        while (q.next()) { const Pista p = leerFila(q); h.insert(p.id, p); }
    }
    QVector<Pista> r;
    r.reserve(ids.size());
    for (qint64 id : ids) r.append(h.value(id));
    return r;
}
QVector<Pista> Biblioteca::todas() const {
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    correr(q, QString("SELECT %1 FROM pistas WHERE suelta=0 ORDER BY id").arg(COLUMNAS));
    QVector<Pista> r;
    while (q.next()) r.append(leerFila(q));
    return r;
}
Pista Biblioteca::pista(qint64 id) const { return pistas({id}).value(0); }
qint64 Biblioteca::idDeRuta(const QString &ruta) const { return consultarIds("SELECT id FROM pistas WHERE ruta=?", {ruta}).value(0); }

QVector<Grupo> Biblioteca::artistas(const QString &b) const {
    QVariantList v;
    const QString f = filtro(b, "nartista", v);
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    correr(q, "SELECT albumartista, count(*), count(DISTINCT album), min(id) FROM pistas WHERE suelta=0" + f + " GROUP BY albumartista ORDER BY nartista", v);
    QVector<Grupo> r;
    while (q.next()) {
        const int a = q.value(2).toInt(), c = q.value(1).toInt();
        r.append({q.value(0).toString(), QString("%1 %2 · %3 %4").arg(a).arg(a == 1 ? "álbum" : "álbumes").arg(c).arg(c == 1 ? "canción" : "canciones"), c, q.value(3).toLongLong(), 0, {}});
    }
    // Una canción de cada álbum, hasta cuatro, empezando por los más recientes.
    QHash<QString, int> donde;
    for (int i = 0; i < r.size(); ++i) donde.insert(r[i].nombre, i);
    QSqlQuery x(m_db);
    x.setForwardOnly(true);
    correr(x, "SELECT albumartista, min(id) FROM pistas WHERE suelta=0 GROUP BY albumartista, album ORDER BY max(anio) DESC");
    while (x.next()) if (const auto i = donde.constFind(x.value(0).toString()); i != donde.constEnd() && r[*i].otros.size() < 4) r[*i].otros << x.value(1).toLongLong();
    return r;
}
QVector<Grupo> Biblioteca::generos(const QString &b) const {
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    correr(q, "SELECT genero, count(*), min(id) FROM pistas WHERE suelta=0 GROUP BY genero ORDER BY genero COLLATE NOCASE");
    QVector<Grupo> r;
    const QString n = normalizar(b);
    while (q.next()) {
        if (!normalizar(q.value(0).toString()).contains(n)) continue;
        const int c = q.value(1).toInt();
        r.append({q.value(0).toString(), QString("%1 %2").arg(c).arg(c == 1 ? "canción" : "canciones"), c, q.value(2).toLongLong(), 0, {}});
    }
    return r;
}
QVector<Grupo> Biblioteca::albumes(const QString &b, const QString &artista) const {
    QVariantList v;
    QString f = filtro(b, "(nalbum || ' ' || nartista)", v);
    if (!artista.isNull()) { f += " AND albumartista=?"; v << artista; }
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    correr(q, "SELECT album, albumartista, count(*), min(id), max(anio) FROM pistas WHERE suelta=0" + f + " GROUP BY album, albumartista ORDER BY " + (artista.isNull() ? "nartista, max(anio), nalbum" : "max(anio), nalbum"), v);
    QVector<Grupo> r;
    while (q.next()) r.append({q.value(0).toString(), q.value(1).toString(), q.value(2).toInt(), q.value(3).toLongLong(), q.value(4).toLongLong(), {}});
    return r;
}

// ---------------------------------------------------------------- escuchas

void Biblioteca::anotarEscucha(const Pista &p) {
    if (!p.id) return;
    QSqlQuery q(m_db);
    correr(q, "INSERT INTO escuchas(pista,titulo,artista,fecha) VALUES(?,?,?,?)", {p.id, normalizar(p.titulo), normalizar(p.albumArtista), QDateTime::currentSecsSinceEpoch()});
}
static qint64 desdeHace(int dias) { return dias > 0 ? QDateTime::currentSecsSinceEpoch() - qint64(dias) * 86400 : 0; }
// Si una canción se reemplazó por otra copia (otro formato, otra carpeta), sus escuchas pasan a la que quedó.
static const char *VIVAS = "WITH v AS (SELECT COALESCE((SELECT p.id FROM pistas p WHERE p.id=e.pista AND p.suelta=0), (SELECT p.id FROM pistas p WHERE p.suelta=0 AND p.ntitulo=e.titulo AND p.nartista=e.artista LIMIT 1)) AS id, count(*) AS n, max(e.fecha) AS f FROM escuchas e WHERE e.fecha>=? GROUP BY e.pista, e.titulo, e.artista) ";
QVector<Grupo> Biblioteca::masEscuchadas(int dias, int tope) const {
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    correr(q, QString(VIVAS) + "SELECT p.titulo, p.artista, p.album, sum(v.n) AS t, p.id FROM v JOIN pistas p ON p.id=v.id GROUP BY p.id ORDER BY t DESC, max(v.f) DESC LIMIT ?", {desdeHace(dias), tope});
    QVector<Grupo> r;
    while (q.next()) r.append({q.value(0).toString(), q.value(1).toString() + " · " + q.value(2).toString(), q.value(3).toInt(), q.value(4).toLongLong(), q.value(4).toLongLong(), {}});
    return r;
}
QVector<Grupo> Biblioteca::artistasMasEscuchados(int dias, int tope) const {
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    correr(q, QString(VIVAS) + "SELECT p.albumartista, sum(v.n) AS t, count(DISTINCT p.id), min(p.id) FROM v JOIN pistas p ON p.id=v.id GROUP BY p.albumartista ORDER BY t DESC, max(v.f) DESC LIMIT ?", {desdeHace(dias), tope});
    QVector<Grupo> r;
    while (q.next()) { const int c = q.value(2).toInt(); r.append({q.value(0).toString(), QString("%L1 %2").arg(c).arg(c == 1 ? "canción distinta" : "canciones distintas"), q.value(1).toInt(), q.value(3).toLongLong(), 0, {}}); }
    for (auto &g : r) for (const auto &a : albumes({}, g.nombre)) if (g.otros.size() < 4) g.otros << a.ejemplo;
    return r;
}
void Biblioteca::olvidarEscuchas() { ejecutar("DELETE FROM escuchas"); }

QVector<Grupo> Biblioteca::listas() const {
    QSqlQuery q(m_db);
    correr(q, "SELECT l.nombre, count(p.pista), l.id FROM listas l LEFT JOIN lista_pistas p ON p.lista=l.id GROUP BY l.id ORDER BY l.nombre COLLATE NOCASE");
    QVector<Grupo> r;
    while (q.next()) { const int c = q.value(1).toInt(); r.append({q.value(0).toString(), QString("%1 %2").arg(c).arg(c == 1 ? "canción" : "canciones"), c, 0, q.value(2).toLongLong(), {}}); }
    return r;
}
qint64 Biblioteca::crearLista(const QString &n) { QSqlQuery q(m_db); correr(q, "INSERT INTO listas(nombre) VALUES(?)", {n}); return q.lastInsertId().toLongLong(); }
void Biblioteca::renombrarLista(qint64 id, const QString &n) { QSqlQuery q(m_db); correr(q, "UPDATE listas SET nombre=? WHERE id=?", {n, id}); }
void Biblioteca::borrarLista(qint64 id) { QSqlQuery q(m_db); correr(q, "DELETE FROM listas WHERE id=?", {id}); }

namespace {
struct Transaccion {
    QSqlDatabase &d;
    bool hecha = false;
    explicit Transaccion(QSqlDatabase &x) : d(x) { if (!d.transaction()) throw falla("No se pudo iniciar la escritura", d.lastError()); }
    void confirmar() { if (!d.commit()) throw falla("No se pudo guardar", d.lastError()); hecha = true; }
    ~Transaccion() { if (!hecha) d.rollback(); }
};
}

void Biblioteca::agregarALista(qint64 id, const QVector<qint64> &ps) {
    Transaccion t(m_db);
    QSqlQuery q(m_db);
    correr(q, "SELECT coalesce(max(orden),0) FROM lista_pistas WHERE lista=?", {id});
    int o = q.next() ? q.value(0).toInt() : 0;
    for (qint64 p : ps) correr(q, "INSERT INTO lista_pistas VALUES(?,?,?)", {id, ++o, p});
    t.confirmar();
}
void Biblioteca::quitarDeLista(qint64 id, const QVector<int> &pos) {
    Transaccion t(m_db);
    QSqlQuery q(m_db);
    correr(q, "SELECT lista_pistas.rowid FROM lista_pistas JOIN pistas ON pistas.id=pista WHERE lista=? ORDER BY orden", {id});
    QVector<qint64> filas;
    while (q.next()) filas << q.value(0).toLongLong();
    for (int p : pos) if (p >= 0 && p < filas.size()) correr(q, "DELETE FROM lista_pistas WHERE rowid=?", {filas[p]});
    t.confirmar();
}

Pista Biblioteca::leerArchivo(const QString &ruta) {
    const Etiquetas e = Decodificador::leerEtiquetas(ruta);
    const QFileInfo fi(ruta);
    Pista p;
    p.ruta = ruta;
    p.titulo = e.titulo.isEmpty() ? fi.completeBaseName() : e.titulo;
    p.artista = e.artista.isEmpty() ? (e.albumArtista.isEmpty() ? "Artista desconocido" : e.albumArtista) : e.artista;
    p.albumArtista = e.albumArtista.isEmpty() ? p.artista : e.albumArtista;
    p.album = e.album.isEmpty() ? "Álbum desconocido" : e.album;
    p.genero = e.genero.isEmpty() ? "Sin género" : e.genero;
    p.colaboradores = e.colaboradores;
    p.anio = e.anio; p.disco = e.disco; p.numero = e.numero;
    p.formato = e.info.formato; p.canales = e.info.canales; p.frecuencia = e.info.frecuencia; p.bits = e.info.bits;
    p.tasa = e.info.tasa; p.duracionMs = e.info.duracionMs; p.tamano = fi.size();
    return p;
}

void Biblioteca::guardar(const Pista &p, qint64 mtime, bool suelta) {
    QSqlQuery q(m_db);
    correr(q, "INSERT INTO pistas(ruta,mtime,tamano,titulo,artista,albumartista,album,genero,formato,anio,disco,numero,canales,frecuencia,bits,tasa,duracion,suelta,ntitulo,nartista,nalbum,clave,colaboradores) "
              "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) ON CONFLICT(ruta) DO UPDATE SET mtime=excluded.mtime,tamano=excluded.tamano,titulo=excluded.titulo,artista=excluded.artista,"
              "albumartista=excluded.albumartista,album=excluded.album,genero=excluded.genero,formato=excluded.formato,anio=excluded.anio,disco=excluded.disco,numero=excluded.numero,"
              "canales=excluded.canales,frecuencia=excluded.frecuencia,bits=excluded.bits,tasa=excluded.tasa,duracion=excluded.duracion,suelta=min(pistas.suelta,excluded.suelta),"
              "ntitulo=excluded.ntitulo,nartista=excluded.nartista,nalbum=excluded.nalbum,clave=excluded.clave,colaboradores=excluded.colaboradores",
           {p.ruta, mtime, p.tamano, p.titulo, p.artista, p.albumArtista, p.album, p.genero, p.formato, p.anio, p.disco, p.numero, p.canales, p.frecuencia, p.bits, p.tasa, p.duracionMs, suelta ? 1 : 0,
            normalizar(p.titulo), normalizar(p.albumArtista), normalizar(p.album), normalizar(p.titulo + ' ' + p.artista + ' ' + p.albumArtista + ' ' + p.album + ' ' + p.genero + ' ' + p.colaboradores), p.colaboradores});
}

qint64 Biblioteca::registrarSuelto(const QString &r) {
    const QString ruta = QFileInfo(r).absoluteFilePath();
    if (const qint64 id = idDeRuta(ruta)) return id;
    Pista p;
    try { p = leerArchivo(ruta); }
    catch (const std::exception &e) {
        // Se registra igual: el motor informará el problema al intentar reproducirlo.
        Registro::aviso("Etiquetas", ruta + ": " + QString::fromUtf8(e.what()));
        p.ruta = ruta; p.titulo = QFileInfo(ruta).fileName();
        p.artista = p.albumArtista = "Artista desconocido"; p.album = "Álbum desconocido"; p.genero = "Sin género";
    }
    guardar(p, QFileInfo(ruta).lastModified().toSecsSinceEpoch(), true);
    return idDeRuta(ruta);
}

void Biblioteca::agregarDispositivo(const QString &n, const QByteArray &h) { QSqlQuery q(m_db); correr(q, "INSERT INTO dispositivos(nombre,huella,ultimo) VALUES(?,?,?)", {n, h, QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm")}); }
qint64 Biblioteca::dispositivoPorHuella(const QByteArray &h) const { return consultarIds("SELECT id FROM dispositivos WHERE huella=?", {h}).value(0); }
QByteArray Biblioteca::huellaPorResumen(const QByteArray &r) const {
    QSqlQuery q(m_db);
    correr(q, "SELECT huella FROM dispositivos");
    while (q.next()) if (const QByteArray h = q.value(0).toByteArray(); QCryptographicHash::hash(h, QCryptographicHash::Sha256) == r) return h;
    return {};
}
void Biblioteca::tocarDispositivo(qint64 id) { QSqlQuery q(m_db); correr(q, "UPDATE dispositivos SET ultimo=? WHERE id=?", {QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm"), id}); }
QVector<Biblioteca::Dispositivo> Biblioteca::dispositivos() const {
    QSqlQuery q(m_db);
    correr(q, "SELECT id,nombre,ultimo FROM dispositivos ORDER BY id");
    QVector<Dispositivo> r;
    while (q.next()) r.append({q.value(0).toLongLong(), q.value(1).toString(), q.value(2).toString()});
    return r;
}
void Biblioteca::quitarDispositivo(qint64 id) { QSqlQuery q(m_db); correr(q, "DELETE FROM dispositivos WHERE id=?", {id}); }

// ---------------------------------------------------------------- borrado y cambios de lugar

QByteArray Biblioteca::perfil(const QString &aparato) const {
    QSqlQuery q(m_db);
    correr(q, "SELECT datos FROM perfiles WHERE aparato=?", {aparato});
    return q.next() ? qUncompress(q.value(0).toByteArray()) : QByteArray();
}
void Biblioteca::guardarPerfil(const QString &aparato, qint64 dispositivo, const QByteArray &datos) {
    Transaccion t(m_db);
    QSqlQuery q(m_db);
    // El mismo celular con otra llave: se reinstaló la aplicación, y la llave anterior ya no existe.
    correr(q, "DELETE FROM dispositivos WHERE id<>? AND id IN (SELECT dispositivo FROM perfiles WHERE aparato=?)", {dispositivo, aparato});
    correr(q, "INSERT OR REPLACE INTO perfiles(aparato,dispositivo,datos,fecha) VALUES(?,?,?,?)", {aparato, dispositivo, qCompress(datos), QDateTime::currentDateTime().toString(Qt::ISODate)});
    t.confirmar();
}
QString Biblioteca::identidad() {
    QSqlQuery q(m_db);
    correr(q, "INSERT OR IGNORE INTO datos VALUES('identidad',?)", {QUuid::createUuid().toString(QUuid::Id128)});
    correr(q, "SELECT valor FROM datos WHERE clave='identidad'");
    return q.next() ? q.value(0).toString() : QString();
}
qint64 Biblioteca::anunciarBorrado(const Pista &p, qint64 reemplazo) {
    QSqlQuery q(m_db);
    correr(q, "INSERT INTO borradas(pista,titulo,artista,ruta,fecha,reemplazo,hecho) VALUES(?,?,?,?,?,?,0)", {p.id, p.titulo, p.artista, p.ruta, QDateTime::currentDateTime().toString(Qt::ISODate), reemplazo});
    return q.lastInsertId().toLongLong();
}
void Biblioteca::confirmarBorrado(qint64 n) {
    Transaccion t(m_db);
    QSqlQuery q(m_db);
    correr(q, "SELECT pista,reemplazo FROM borradas WHERE n=?", {n});
    if (!q.next()) return;
    const qint64 id = q.value(0).toLongLong(), nuevo = q.value(1).toLongLong();
    // En las listas propias, la copia conservada toma el lugar de la borrada.
    if (nuevo) correr(q, "UPDATE lista_pistas SET pista=? WHERE pista=?", {nuevo, id});
    else correr(q, "DELETE FROM lista_pistas WHERE pista=?", {id});
    correr(q, "UPDATE borradas SET reemplazo=? WHERE reemplazo=?", {nuevo, id});
    correr(q, "DELETE FROM pistas WHERE id=?", {id});
    correr(q, "UPDATE borradas SET hecho=1 WHERE n=?", {n});
    t.confirmar();
}
void Biblioteca::cancelarBorrado(qint64 n) { QSqlQuery q(m_db); correr(q, "DELETE FROM borradas WHERE n=? AND hecho=0", {n}); }
void Biblioteca::conciliarBorrados() {
    QSqlQuery q(m_db);
    correr(q, "SELECT n,ruta FROM borradas WHERE hecho=0");
    QVector<QPair<qint64, QString>> v;
    while (q.next()) v.append({q.value(0).toLongLong(), q.value(1).toString()});
    for (const auto &[n, ruta] : v) {
        // Si la carpeta tampoco está, puede ser un disco sin montar: no se da por borrada.
        if (!QFile::exists(ruta) && QFileInfo(ruta).absoluteDir().exists()) confirmarBorrado(n);
        else cancelarBorrado(n);
    }
}
QVector<Biblioteca::Borrada> Biblioteca::borradasDesde(qint64 n, int cuantas) const {
    QSqlQuery q(m_db);
    correr(q, "SELECT n,pista,titulo,artista,reemplazo FROM borradas WHERE hecho=1 AND n>? ORDER BY n LIMIT ?", {n, cuantas});
    QVector<Borrada> r;
    while (q.next()) r.append({q.value(0).toLongLong(), q.value(1).toLongLong(), q.value(2).toString(), q.value(3).toString(), q.value(4).toLongLong()});
    return r;
}
int Biblioteca::cambiarRutas(const QVector<QPair<QString, QString>> &movidas) {
    Transaccion t(m_db);
    QSqlQuery q(m_db);
    QVector<QPair<qint64, QString>> v;
    for (const auto &[de, a] : movidas) if (const qint64 id = idDeRuta(de)) v.append({id, a});
    // Dos pasos, porque dos archivos pueden haber intercambiado sus nombres.
    for (const auto &[id, a] : v) correr(q, "UPDATE pistas SET ruta=? WHERE id=?", {QString("\x01%1").arg(id), id});
    for (const auto &[id, a] : v) {
        correr(q, "DELETE FROM pistas WHERE ruta=?", {a}); // registro viejo de un archivo que ya no estaba ahí
        correr(q, "UPDATE pistas SET ruta=? WHERE id=?", {a, id});
    }
    t.confirmar();
    return int(v.size());
}
void Biblioteca::ignorarDuplicado(const QString &f) { QSqlQuery q(m_db); correr(q, "INSERT OR IGNORE INTO duplicados_ignorados VALUES(?)", {f}); }
void Biblioteca::olvidarIgnorados() { ejecutar("DELETE FROM duplicados_ignorados"); }
QSet<QString> Biblioteca::ignorados() const {
    QSqlQuery q(m_db);
    correr(q, "SELECT firma FROM duplicados_ignorados");
    QSet<QString> r;
    while (q.next()) r.insert(q.value(0).toString());
    return r;
}

// ---------------------------------------------------------------- exploración

void Explorador::run() {
    m_parar = false;
    m_fallidos = 0;
    if (!protegido("Exploración de carpetas", [this] { explorar(); })) emit terminado(0, 0, 0, m_fallidos);
}

void Explorador::explorar() {
    Biblioteca b(m_base);
    struct Previo { qint64 id, mtime, tam; bool suelta; };
    QHash<QString, Previo> previos;
    {
        QSqlQuery q(b.base());
        q.setForwardOnly(true);
        correr(q, "SELECT ruta,id,mtime,tamano,suelta FROM pistas");
        while (q.next()) previos.insert(q.value(0).toString(), {q.value(1).toLongLong(), q.value(2).toLongLong(), q.value(3).toLongLong(), q.value(4).toInt() != 0});
    }
    int revisados = 0, nuevos = 0, quitados = 0;
    QSet<qint64> vistos;
    QStringList ausentes; // carpetas no montadas: sus canciones no se borran
    // Se leen los archivos primero y se escribe en ráfagas cortas, para no bloquear a la interfaz ni al servidor.
    struct Pendiente { Pista p; qint64 mt; };
    QVector<Pendiente> pendientes;
    QElapsedTimer reloj;
    reloj.start();
    const auto escribir = [&](bool ya) {
        if (pendientes.isEmpty() || (!ya && pendientes.size() < 200 && reloj.elapsed() < 1500)) return;
        Transaccion t(b.base());
        for (const auto &x : pendientes) b.guardar(x.p, x.mt, false);
        t.confirmar();
        pendientes.clear();
        reloj.restart();
        emit hayCambios();
    };
    // Un archivo movido (por ejemplo por Ganizor) conserva su identidad y su lugar en las listas.
    QMultiHash<QPair<qint64, qint64>, QString> huellas;
    for (auto i = previos.constBegin(); i != previos.constEnd(); ++i) huellas.insert({i->mtime, i->tam}, i.key());
    const auto reubicar = [&](const QString &ruta, qint64 mt, qint64 tam) {
        const QString nombre = QFileInfo(ruta).fileName();
        QString elegido;
        for (const QString &v : huellas.values({mt, tam})) {
            if (vistos.contains(previos.value(v).id) || QFile::exists(v)) continue;
            if (elegido.isEmpty() || QFileInfo(v).fileName() == nombre) elegido = v;
        }
        if (elegido.isEmpty()) return;
        QSqlQuery q(b.base());
        correr(q, "UPDATE pistas SET ruta=? WHERE id=?", {ruta, previos.value(elegido).id});
        vistos.insert(previos.value(elegido).id);
    };
    for (const QString &c : b.carpetas()) {
        const QFileInfo fc(c);
        // Una carpeta vacía o ausente suele ser un disco sin montar.
        if (!fc.isDir() || !fc.isReadable() || QDir(c).isEmpty()) {
            ausentes << c;
            Registro::aviso("Exploración de carpetas", "La carpeta no está disponible y se conserva su contenido: " + c);
            continue;
        }
        QDirIterator it(c, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            if (m_parar) { escribir(true); return; }
            const QString ruta = it.next();
            const QFileInfo fi = it.fileInfo();
            const QString ext = fi.suffix().toLower();
            if (!conjuntoAudio().contains(ext) || esVideo(ext) || fi.fileName().startsWith("._")) continue;
            if (++revisados % 100 == 0) emit avance(revisados, nuevos, fi.absolutePath());
            const qint64 mt = fi.lastModified().toSecsSinceEpoch();
            const auto pr = previos.constFind(ruta);
            if (pr != previos.constEnd() && pr->mtime == mt && pr->tam == fi.size() && !pr->suelta) { vistos.insert(pr->id); continue; }
            if (pr != previos.constEnd()) vistos.insert(pr->id);
            else reubicar(ruta, mt, fi.size());
            // Un archivo defectuoso no detiene la exploración.
            try {
                pendientes.append({Biblioteca::leerArchivo(ruta), mt});
                ++nuevos;
            } catch (const std::exception &e) {
                ++m_fallidos;
                Registro::aviso("Archivo omitido", ruta + ": " + QString::fromUtf8(e.what()));
            }
            escribir(false);
        }
    }
    escribir(true);
    const auto dentro = [](const QString &r, const QStringList &cs) {
        for (const auto &c : cs) if (r.startsWith(c + '/')) return true;
        return false;
    };
    {
        Transaccion t(b.base());
        QSqlQuery q(b.base());
        for (auto i = previos.constBegin(); i != previos.constEnd(); ++i) {
            if (i->suelta || vistos.contains(i->id) || dentro(i.key(), ausentes)) continue;
            correr(q, "DELETE FROM pistas WHERE id=?", {i->id});
            ++quitados;
        }
        t.confirmar();
    }
    emit hayCambios();
    emit terminado(b.total(), nuevos, quitados, m_fallidos);
}

// ---------------------------------------------------------------- carátulas

static QByteArray leerImagen(const QString &ruta) {
    QFile f(ruta);
    if (f.size() > 40 * 1024 * 1024 || !f.open(QIODevice::ReadOnly) || !QImageReader(&f).canRead()) return {};
    f.seek(0);
    return f.readAll();
}
QString Caratulas::carpetaMiniaturas() { const QString d = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/lumo/caratulas"; QDir().mkpath(d); return d; }
QString Caratulas::propia(const Pista &p) {
    const QString d = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lumo/caratulas";
    QDir().mkpath(d);
    // Sin la carpeta: la imagen sigue al álbum aunque se organice la música.
    return d + '/' + QCryptographicHash::hash((p.album == "Álbum desconocido" ? p.ruta : p.album + '\n' + p.albumArtista).toUtf8(), QCryptographicHash::Sha1).toHex();
}
QString Caratulas::clave(const Pista &p) {
    const QString c = p.album == "Álbum desconocido" ? p.ruta : p.album + '\n' + p.albumArtista + '\n' + QFileInfo(p.ruta).absolutePath();
    return carpetaMiniaturas() + '/' + QCryptographicHash::hash(c.toUtf8(), QCryptographicHash::Sha1).toHex();
}
void Caratulas::olvidar(const QVector<Pista> &album) {
    QSet<QString> v;
    for (const auto &p : album) v << clave(p);
    for (const QString &b : v) { QFile::remove(b + ".jpg"); QFile::remove(b + ".nada"); }
}
QByteArray Caratulas::original(const Pista &p) {
    const QString mia = propia(p);
    QByteArray b = leerImagen(mia + ".elegida");
    if (!b.isEmpty()) return b;
    try { b = Decodificador::leerCaratula(p.ruta); } catch (const std::exception &) { /* sin imagen incrustada */ }
    if (!b.isEmpty()) return b;
    const QDir d = QFileInfo(p.ruta).absoluteDir();
    QStringList cand = d.entryList({"cover.*", "folder.*", "front.*", "caratula.*", "carátula.*", "albumart*", "portada.*"}, QDir::Files);
    if (cand.isEmpty()) cand = d.entryList({"*.jpg", "*.jpeg", "*.png"}, QDir::Files, QDir::Size | QDir::Reversed);
    for (const auto &n : cand) {
        QFile f(d.filePath(n));
        if (f.size() < 40 * 1024 * 1024 && f.open(QIODevice::ReadOnly)) {
            QImageReader r(&f);
            if (r.canRead()) { f.seek(0); return f.readAll(); }
        }
    }
    return leerImagen(mia + ".descargada");
}

QString Caratulas::miniatura(const Pista &p) {
    const QString base = clave(p);
    if (QFile::exists(base + ".jpg")) return base + ".jpg";
    const QFileInfo nada(base + ".nada");
    if (nada.exists() && nada.lastModified().daysTo(QDateTime::currentDateTime()) < 7) return {};
    QImage im;
    if (QByteArray b = original(p); !b.isEmpty()) {
        QBuffer bu(&b);
        QImageReader r(&bu);
        r.setAutoTransform(true);
        QSize t = r.size();
        if (t.isValid()) { t.scale(500, 500, Qt::KeepAspectRatio); r.setScaledSize(t); }
        im = r.read();
    }
    if (im.isNull()) { QFile f(base + ".nada"); if (f.open(QIODevice::WriteOnly)) f.write("-"); return {}; }
    if (im.width() > 500 || im.height() > 500) im = im.scaled(500, 500, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QSaveFile s(base + ".jpg");
    if (!s.open(QIODevice::WriteOnly) || !im.convertToFormat(QImage::Format_RGB32).save(&s, "JPG", 88) || !s.commit()) return {};
    return base + ".jpg";
}

QImage Caratulas::cargar(const Pista &p, int lado) {
    const QString r = miniatura(p);
    if (r.isEmpty()) return {};
    QImage im(r);
    if (im.isNull()) return {};
    return im.scaled(lado, lado, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
}
