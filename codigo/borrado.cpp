// SPDX-License-Identifier: GPL-3.0-or-later
#include "borrado.h"
#include "registro.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

static bool retirar(const QString &ruta, bool definitivo, QString &error) {
    QFile f(ruta);
    if (definitivo ? f.remove() : QFile::moveToTrash(ruta)) return true;
    if (!definitivo) error = "no se pudo mover a la papelera de ese disco. El archivo sigue en su sitio";
    else error = f.errorString();
    return false;
}

// Lo que suele acompañar a un álbum y no sirve sin él.
static bool acompanante(const QFileInfo &f) {
    static const QSet<QString> ext{"jpg", "jpeg", "png", "webp", "gif", "bmp", "lrc", "cue", "log", "m3u", "m3u8", "pls", "nfo", "sfv", "md5", "accurip"};
    static const QSet<QString> nombres{".directory", "thumbs.db", "desktop.ini", ".ds_store"};
    return ext.contains(f.suffix().toLower()) || nombres.contains(f.fileName().toLower());
}

// Retira carátulas y carpetas que quedaron sin música. Si hay cualquier otra cosa, la carpeta se respeta.
static void limpiarCarpeta(QString dir, const QStringList &raices, bool definitivo) {
    for (;;) {
        bool dentro = false;
        for (const QString &r : raices) dentro |= dir.startsWith(r + '/');
        if (!dentro || !QDir(dir).exists() || QFileInfo(dir).isSymLink()) return; // la carpeta principal nunca se toca
        const auto todo = QDir(dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const auto &f : todo) if (f.isDir() || f.isSymLink() || !acompanante(f)) return;
        // Muchas imágenes juntas ya no son la carátula de un disco: pueden ser fotos, y no se tocan.
        if (todo.size() > 15) return;
        for (const auto &f : todo) { QString e; if (!retirar(f.absoluteFilePath(), definitivo, e)) return; }
        if (!QDir().rmdir(dir)) return; // solo funciona con carpetas vacías
        dir = QFileInfo(dir).absolutePath();
    }
}

void Borrador::run() {
    ResultadoBorrado r;
    r.definitivo = m_p.definitivo;
    if (!protegido("Borrar canciones", [&] { borrar(r); })) r.errores << "El borrado se interrumpió; el detalle está en «Diagnóstico»";
    emit terminado(r);
}

void Borrador::borrar(ResultadoBorrado &r) {
    Biblioteca b(m_base);
    const QStringList raices = b.carpetas();
    QSet<QString> carpetas;
    int n = 0;
    const QSet<qint64> pedidas(m_p.ids.begin(), m_p.ids.end());
    for (const Pista &p : b.pistas(m_p.ids)) {
        if (m_parar) break;
        emit avance(++n, int(m_p.ids.size()));
        if (!p.id) continue;
        try {
            const QFileInfo f(p.ruta);
            // Comprobaciones: el archivo debe ser el mismo que el usuario vio en pantalla.
            if (!f.exists() && !f.isSymLink()) {
                if (!f.absoluteDir().exists()) throw std::runtime_error("su carpeta no está disponible (¿disco sin montar?)");
            } else if (!f.isFile() && !f.isSymLink()) throw std::runtime_error("no es un archivo");
            else if (f.size() != p.tamano) throw std::runtime_error("cambió desde la última exploración; vuelve a explorar y revísala antes de borrarla");
            // La copia que se conserva tiene que existir de verdad antes de borrar la otra.
            const qint64 queda = m_p.reemplazos.value(p.id);
            if (queda) {
                const Pista q = b.pista(queda);
                if (pedidas.contains(queda) || !q.id || !QFileInfo(q.ruta).isFile() || QFileInfo(q.ruta).size() == 0) throw std::runtime_error("no se encontró la copia que debía conservarse");
                if (QFileInfo(q.ruta).canonicalFilePath() == f.canonicalFilePath()) throw std::runtime_error("es el mismo archivo que la copia conservada");
            }
            const qint64 aviso = b.anunciarBorrado(p, queda);
            QString error;
            if (f.exists() || f.isSymLink()) {
                if (!retirar(p.ruta, m_p.definitivo, error)) { b.cancelarBorrado(aviso); throw std::runtime_error(error.toStdString()); }
                const QString letra = f.absolutePath() + '/' + f.completeBaseName() + ".lrc";
                if (QString e; QFile::exists(letra)) retirar(letra, m_p.definitivo, e);
            }
            b.confirmarBorrado(aviso);
            r.borradas << p.id;
            if (queda) r.reemplazos.insert(p.id, queda);
            r.bytes += p.tamano;
            carpetas.insert(f.absolutePath());
            Registro::informacion(m_p.definitivo ? "Borrado definitivo" : "A la papelera", p.ruta);
        } catch (const std::exception &e) {
            r.errores << QString("%1: %2").arg(p.ruta, QString::fromUtf8(e.what()));
            Registro::error("Borrar canciones", r.errores.last());
        }
    }
    for (const QString &c : carpetas) limpiarCarpeta(c, raices, m_p.definitivo);
}
