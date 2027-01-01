// SPDX-License-Identifier: GPL-3.0-or-later
#include "duplicados.h"
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <numeric>
#include <tuple>

// ---------------------------------------------------------------- nombres

// Minúsculas, sin tildes ni signos; «&», «and» e «y» valen lo mismo.
static QString plegar(const QString &s) {
    QString r;
    bool esp = false;
    for (const QChar c : normalizar(s)) {
        if (c.isLetterOrNumber()) { if (esp && !r.isEmpty()) r += ' '; esp = false; r += c; }
        else if (c == '&' || c == '+') { if (!r.isEmpty()) r += ' '; r += "y"; esp = true; }
        else if (c == '\'' || c == QChar(0x2019) || c == '`' || c == '.') continue; // don't → dont, R.E.M. → rem
        else esp = true;
    }
    QStringList p = r.split(' ', Qt::SkipEmptyParts);
    for (QString &x : p) if (x == "and" || x == "und" || x == "et") x = "y";
    return p.join(' ');
}
static QString sinVacio(const QString &plegado, const QString &original) { return plegado.isEmpty() ? original.trimmed().toLower() : plegado; } // «???», «!!!»

static const QRegularExpression &reVersion() {
    static const QRegularExpression r("\\b(live|en vivo|vivo|en directo|directo|en concierto|concert|acoustic|acustic[oa]s?|unplugged|desenchufad[oa]|remix(es|ed)?|rmx|mix|edit|radio|single version|demos?|maquetas?|instrumentals?|instrumentales|"
        "karaoke|cover|dub|reprise|sessions?|sesion(es)?|rehearsal|ensayo|outtakes?|alternat(e|ive)|take \\d+|stripped|orchestral|orquestal|sinfonic[oa]|symphonic|piano|a cappella|acapella|slowed|sped up|nightcore|8d|reverb|rework|bootleg|"
        "mashup|extended|club|taylors version|re ?recorded|regrabad[oa]|clean|censored|censurada|mono|medley|parod(y|ia)|lo ?fi|tribut[eo]|bbc|version|versions|ao vivo)\\b");
    return r;
}
// Rótulos que no cambian la grabación.
static const QRegularExpression &reNeutro() {
    static const QRegularExpression r("\\b(original mix|album mix|album version|original version|lp version|main version|explicit version|explicit|deluxe version|bonus track version|bonus version|version original|version (de|del) album|version album|album)\\b");
    return r;
}
static const QRegularExpression &reEdicion() {
    static const QRegularExpression r("\\b(super deluxe|super de ?lujo|deluxe|de ?lujo|lujo|expanded|expandida|extended|extendida|ampliada|special|especial|limited|limitada|(\\d+(st|nd|rd|th)? )?(anniversary|aniversario)|collectors?|coleccionistas?|"
        "complete|completa|bonus( tracks?| discs?)?|platinum|platino|legacy|remaster(ed|izad[oa]|ing)?|reissue|reedicion|tour|international|internacional|japan(ese)?|digipak|ultimate|definitive|definitiva|gold|ed|edition|edicion|version)\\b");
    return r;
}
static int rangoEdicion(const QString &p) {
    static const QVector<QPair<QRegularExpression, int>> t{
        {QRegularExpression("\\b(super deluxe|super de ?lujo|complete|completa|ultimate|definitive|definitiva)\\b"), 5},
        {QRegularExpression("\\b(deluxe|de ?lujo|lujo|collectors?|coleccionistas?|platinum|platino)\\b"), 4},
        {QRegularExpression("\\b(expanded|expandida|extended|extendida|ampliada|anniversary|aniversario|legacy)\\b"), 4},
        {QRegularExpression("\\b(special|especial|limited|limitada|gold)\\b"), 3},
        {QRegularExpression("\\b(bonus|tour|international|internacional|japan(ese)?)\\b"), 2},
        {QRegularExpression("\\b(remaster(ed|izad[oa]|ing)?|reissue|reedicion)\\b"), 1}};
    for (const auto &[re, n] : t) if (re.match(p).hasMatch()) return n;
    return 0;
}

NombreAnalizado analizarNombre(const QString &texto, bool album) {
    NombreAnalizado r;
    QString base = texto;
    // Devuelve verdadero si el rótulo se reconoce y debe salir del nombre.
    const auto rotulo = [&](const QString &crudo) {
        QString p = plegar(crudo);
        if (p.isEmpty()) return true;
        static const QRegularExpression invitado("^(feat|ft|featuring|con|with|prod|produced|produc\\w+)\\b"), anio("^((19|20)\\d\\d)( (19|20)\\d\\d)?$"),
            formato("^(flac|mp3|aac|m4a|ogg|opus|wav|alac|ape|wma|dsd|web|cd|cdda|vinyl|vinilo|lp|ep|hi ?res|lossless|320|256|192|128|\\d{2,3} ?k(bps|hz)?|(16|24|32) ?bits?( \\d+.*)?|\\d+ \\d+ ?k?hz)$");
        if (invitado.match(p).hasMatch()) return true;
        if (formato.match(p).hasMatch() && !(p == "ep" || p == "lp")) return true;
        if (album && anio.match(p).hasMatch()) return true;
        const QString neutro = QString(p).replace(reNeutro(), " ").simplified();
        const int ed = rangoEdicion(p);
        // «Extended» amplía un álbum, pero en una canción es otra grabación.
        QString v = neutro;
        if (album) v.replace(QRegularExpression("\\b(extended|extendida)\\b"), " ");
        if (ed) v.replace(QRegularExpression("\\bversion\\b"), " ");
        if (reVersion().match(v).hasMatch()) { r.versiones << p; return true; }
        if (ed) {
            // Solo si no queda nada más que palabras de edición, años o números.
            const QString resto = QString(neutro).replace(reEdicion(), " ").replace(QRegularExpression("\\b(the|la|el|de|digital|digitally|con|with|\\d+(st|nd|rd|th)?)\\b"), " ").simplified();
            if (resto.size() > 24) return false;
            if (ed >= r.edicion) { r.edicion = ed; r.textoEdicion = crudo.trimmed(); }
            return true;
        }
        return neutro.isEmpty();
    };
    static const QRegularExpression grupo("\\s*[\\(\\[\\{]([^\\(\\)\\[\\]\\{\\}]*)[\\)\\]\\}]");
    for (int desde = 0, i = 0; i < 12; ++i) {
        const auto m = grupo.match(base, desde);
        if (!m.hasMatch()) break;
        if (rotulo(m.captured(1))) base.remove(m.capturedStart(), m.capturedLength()); else desde = int(m.capturedEnd());
    }
    // «Título - Remastered 2011», «Título - En vivo»
    for (int i = 0; i < 4; ++i) {
        const int g = int(std::max(base.lastIndexOf(" - "), base.lastIndexOf(QString::fromUtf8(" – "))));
        if (g <= 0) break;
        const QString cola = base.mid(g + 3), p = plegar(cola);
        if (!(reVersion().match(p).hasMatch() || rangoEdicion(p) || reNeutro().match(p).hasMatch()) || !rotulo(cola)) break;
        base.truncate(g);
    }
    static const QRegularExpression invitadoSuelto("\\s+(feat\\.?|ft\\.?|featuring)\\s.*$", QRegularExpression::CaseInsensitiveOption);
    base.remove(invitadoSuelto);
    QString p = plegar(base);
    if (album) {
        // Ediciones escritas sin paréntesis: «Abbey Road Deluxe Edition»
        static const QRegularExpression cola("^(.+?) ((super )?(deluxe|expanded|extended|special|limited|collectors?|platinum|legacy|(\\d+(st|nd|rd|th) )?anniversary) (edition|version)|deluxe|edicion (especial|de ?lujo|limitada|aniversario|extendida)|(remaster(ed|izado)?)( \\d{4})?)$");
        for (int i = 0; i < 3; ++i) {
            const auto m = cola.match(p);
            if (!m.hasMatch()) break;
            if (const int ed = rangoEdicion(m.captured(2)); ed >= r.edicion) { r.edicion = ed; r.textoEdicion = m.captured(2); }
            p = m.captured(1);
        }
        // Álbumes que son en vivo, acústicos o de remezclas por su propio nombre
        static const QRegularExpression vivo("(\\blive (at|in|from|on)\\b|\\ben (vivo|directo|concierto)\\b|\\bao vivo\\b|\\bunplugged\\b|\\bin concert\\b|\\blive$|^live \\d|\\bacoustic$|\\bacustico$|\\bsessions?$|\\bdemos$|\\bremix(es|ed)$|\\binstrumentals?$|\\bkaraoke\\b)");
        if (const auto m = vivo.match(p); m.hasMatch() && r.versiones.isEmpty()) r.versiones << m.captured();
    }
    r.base = sinVacio(p, texto);
    r.versiones.removeDuplicates();
    r.versiones.sort();
    return r;
}

QString claveArtista(const QString &s) {
    static const QRegularExpression corte("\\s*(;|[\\(\\[]?\\b(feat|ft|featuring)\\b\\.?).*$", QRegularExpression::CaseInsensitiveOption);
    QString t = s;
    t.remove(corte);
    QString p = plegar(t.trimmed().isEmpty() ? s : t);
    if (p.startsWith("the ") && p.size() > 4) p.remove(0, 4);
    if (p.endsWith(" the") && p.size() > 4) p.chop(4);
    return sinVacio(p, s);
}

// ---------------------------------------------------------------- calidad

static bool sinPerdida(const QString &f) {
    static const QSet<QString> s{"flac", "alac", "pcm", "dsd", "ape", "wavpack", "tta", "tak", "shorten", "mlp", "truehd", "als"};
    return s.contains(f);
}
static double calidadDe(const Pista &p) {
    if (sinPerdida(p.formato)) return 10000 + std::max(16, p.bits) * 100 + std::min(p.frecuencia, 400000) / 1000.0;
    // Un códec moderno rinde más con la misma tasa.
    const double f = p.formato == "opus" ? 1.5 : p.formato == "aac" || p.formato == "vorbis" ? 1.25 : 1;
    return double(p.tasa) / 1000 * f;
}
// Escalones de calidad: una diferencia pequeña entre dos archivos comprimidos no decide nada.
static int nivel(double q) { return q >= 10000 ? int(q / 10) : q >= 240 ? 3 : q >= 150 ? 2 : 1; }
static QString formatoTexto(const QVector<Pista> &v) {
    QMap<QString, int> n;
    for (const auto &p : v) {
        QString f = p.formato == "vorbis" ? "Ogg Vorbis" : p.formato == "opus" ? "Opus" : p.formato == "wavpack" ? "WavPack" : p.formato == "pcm" ? "Sin comprimir" : p.formato.toUpper();
        if (sinPerdida(p.formato)) { if (p.bits > 16 || p.frecuencia > 48000) f += QString(" %1 bits, %2 kHz").arg(p.bits).arg(p.frecuencia / 1000.0, 0, 'g', 4); }
        else if (p.tasa) f += QString(" %1 kb/s").arg(int(std::round(double(p.tasa) / 32000)) * 32);
        ++n[f];
    }
    QString m;
    for (auto i = n.begin(); i != n.end(); ++i) if (m.isEmpty() || i.value() > n[m]) m = i.key();
    return n.size() > 1 ? m + " y otros" : m;
}

// ---------------------------------------------------------------- emparejar

static bool duracionParecida(qint64 a, qint64 b) { return a <= 0 || b <= 0 || std::abs(a - b) <= std::max<qint64>(4000, std::max(a, b) * 3 / 100); }

QVector<QPair<qint64, qint64>> emparejar(const QVector<Pista> &a, const QVector<Pista> &b) {
    struct Dato { NombreAnalizado n; bool usada = false; };
    QVector<Dato> db(b.size());
    QHash<QString, QVector<int>> porBase;
    for (int i = 0; i < b.size(); ++i) { db[i].n = analizarNombre(b[i].titulo, false); porBase[db[i].n.base].append(i); }
    QVector<QPair<qint64, qint64>> r;
    for (const Pista &p : a) {
        const auto n = analizarNombre(p.titulo, false);
        int mejor = -1; qint64 dif = 0;
        for (int i : porBase.value(n.base)) {
            if (db[i].usada || !(db[i].n == n) || !duracionParecida(p.duracionMs, b[i].duracionMs)) continue;
            const qint64 d = std::abs(p.duracionMs - b[i].duracionMs) + (p.numero != b[i].numero ? 1 : 0) + (p.disco != b[i].disco ? 1 : 0);
            if (mejor < 0 || d < dif) { mejor = i; dif = d; }
        }
        if (mejor >= 0) db[mejor].usada = true;
        r.append({p.id, mejor >= 0 ? b[mejor].id : 0});
    }
    for (int i = 0; i < b.size(); ++i) if (!db[i].usada) r.append({0, b[i].id});
    return r;
}

// ---------------------------------------------------------------- análisis

namespace {
struct Instancia { // un álbum en una carpeta
    QVector<int> pistas;
    QString artista, album, carpeta;
    NombreAnalizado n;
};
struct Conjunto { // unión de elementos relacionados
    QVector<int> p;
    explicit Conjunto(int n) : p(n) { std::iota(p.begin(), p.end(), 0); }
    int raiz(int i) { while (p[i] != i) i = p[i] = p[p[i]]; return i; }
    void unir(int a, int b) { p[raiz(a)] = raiz(b); }
};
}

static QString carpetaDeAlbum(const QString &ruta) {
    QString d = QFileInfo(ruta).absolutePath();
    static const QRegularExpression disco("^(cd|disc|disk|disco)[ _\\-.]*\\d+", QRegularExpression::CaseInsensitiveOption);
    if (disco.match(QFileInfo(d).fileName()).hasMatch()) d = QFileInfo(d).absolutePath();
    return d;
}
static bool apartada(const QString &ruta) { return ruta.contains("/organizacion manual requerida/", Qt::CaseInsensitive); }

static bool porPeso(const GrupoDuplicado &a, const GrupoDuplicado &b) { return a.sobrante != b.sobrante ? a.sobrante > b.sobrante : a.nombre < b.nombre; }

Analisis analizarDuplicados(const QVector<Pista> &v, const QSet<QString> &ignorados, const OpcionesDuplicados &o, const std::atomic<bool> *parar) {
    Analisis an;
    const auto alto = [&] { return parar && *parar; };
    static const QString SIN_ALBUM = "Álbum desconocido", SIN_ARTISTA = "Artista desconocido";
    // Los nombres se repiten mucho: se analizan una sola vez.
    QHash<QString, NombreAnalizado> memoria;
    const auto nombreAlbum = [&](const QString &s) { auto i = memoria.constFind(s); return i != memoria.constEnd() ? *i : *memoria.insert(s, analizarNombre(s, true)); };
    QHash<QString, QString> memArtista;
    const auto artista = [&](const QString &s) { auto i = memArtista.constFind(s); return i != memArtista.constEnd() ? *i : *memArtista.insert(s, claveArtista(s)); };

    QVector<NombreAnalizado> titulo(v.size());
    QHash<QString, int> cualInstancia;
    QVector<Instancia> inst;
    QVector<int> deInstancia(v.size(), -1);
    for (int i = 0; i < v.size(); ++i) {
        if (i % 2000 == 0 && alto()) return {};
        titulo[i] = analizarNombre(v[i].titulo, false);
        if (v[i].album == SIN_ALBUM) continue;
        const QString c = carpetaDeAlbum(v[i].ruta), k = artista(v[i].albumArtista) + '\x1f' + plegar(v[i].album) + '\x1f' + c;
        auto it = cualInstancia.constFind(k);
        if (it == cualInstancia.constEnd()) { it = cualInstancia.insert(k, int(inst.size())); inst.append({{}, v[i].albumArtista, v[i].album, c, nombreAlbum(v[i].album)}); }
        inst[*it].pistas << i;
        deInstancia[i] = *it;
    }
    const auto hacerCopia = [&](QVector<int> cuales) {
        std::sort(cuales.begin(), cuales.end(), [&](int a, int b) { const Pista &p = v[a], &q = v[b]; return std::tie(p.album, p.disco, p.numero, p.ruta) < std::tie(q.album, q.disco, q.numero, q.ruta); });
        Copia c;
        QVector<Pista> l;
        double q = 0;
        for (int i : cuales) { const Pista &p = v[i]; l << p; c.ids << p.id; c.tamano += p.tamano; c.duracionMs += std::max<qint64>(0, p.duracionMs); c.anio = std::max(c.anio, p.anio); q += calidadDe(p); }
        c.canciones = int(l.size()); c.calidad = l.isEmpty() ? 0 : q / double(l.size()); c.formato = formatoTexto(l);
        if (!l.isEmpty()) { c.ejemplo = l[0].id; c.artista = l[0].albumArtista; c.titulo = l[0].album; }
        return c;
    };
    const auto claveTitulo = [&](int i) { return titulo[i].base + '\x1f' + titulo[i].versiones.join('|'); };

    // ---- 1. Álbumes: mismo artista y nombre, en carpetas distintas, con la mitad o más de sus canciones en común.
    QHash<QString, QVector<int>> porAlbum;
    for (int i = 0; i < inst.size(); ++i) {
        if (inst[i].pistas.size() < 3) continue; // una o dos canciones sueltas se comparan como canciones
        if (!o.versiones && !inst[i].n.versiones.isEmpty()) continue;
        porAlbum[artista(inst[i].artista) + '\x1f' + inst[i].n.base + '\x1f' + inst[i].n.versiones.join('|')].append(i);
    }
    QHash<int, int> grupoDeInstancia;
    for (auto it = porAlbum.constBegin(); it != porAlbum.constEnd(); ++it) {
        if (it->size() < 2) continue;
        if (alto()) return {};
        const auto &l = *it;
        QVector<QSet<QString>> t(l.size());
        for (int a = 0; a < l.size(); ++a) for (int i : inst[l[a]].pistas) t[a].insert(claveTitulo(i));
        Conjunto c(int(l.size()));
        for (int a = 0; a < l.size(); ++a) for (int b = a + 1; b < l.size(); ++b) {
            const auto comunes = QSet<QString>(t[a]).intersect(t[b]).size();
            if (comunes * 2 >= std::min(t[a].size(), t[b].size()) && comunes > 0) c.unir(a, b);
        }
        QHash<int, QVector<int>> juntos;
        for (int a = 0; a < l.size(); ++a) juntos[c.raiz(a)].append(a);
        for (auto &g : juntos) {
            if (g.size() < 2) continue;
            QHash<int, Copia> cop;
            for (int a : g) { Copia x = hacerCopia(inst[l[a]].pistas); x.carpeta = inst[l[a]].carpeta; x.titulo = inst[l[a]].album; x.edicion = inst[l[a]].n.textoEdicion; cop.insert(a, x); }
            // Primero la edición más completa; después más canciones, mejor calidad y mejor ubicación.
            // Una «edición de lujo» con menos canciones que la normal no cuenta como tal.
            QHash<int, std::tuple<int, int, int, int, int, double, int>> merito;
            for (int a : g) {
                const int ea = inst[l[a]].n.edicion;
                int rango = ea >= 2 ? ea : 0;
                for (int b : g) { const int eb = inst[l[b]].n.edicion; if ((eb >= 2 ? eb : 0) < rango && t[b].size() > t[a].size()) { rango = 0; break; } }
                merito.insert(a, {rango, int(t[a].size()), nivel(cop[a].calidad), apartada(cop[a].carpeta + '/') ? 0 : 1, ea, cop[a].calidad, -l[a]});
            }
            std::sort(g.begin(), g.end(), [&](int a, int b) { return merito[a] > merito[b]; });
            GrupoDuplicado d;
            d.clase = GrupoDuplicado::Albumes;
            d.firma = "album|" + it.key() + '|' + QString::number(g.size());
            bool completa = true, mejor = true, ordenPlano = true;
            for (int k = 0; k < g.size(); ++k) {
                const int a = g[k];
                d.copias << cop[a];
                if (!k) continue;
                for (int i : inst[l[a]].pistas) if (t[g[0]].contains(claveTitulo(i))) { d.sobrante += v[i].tamano; ++d.repetidas; }
                completa &= t[g[0]].contains(t[a]);
                mejor &= cop[g[0]].calidad + 8 >= cop[a].calidad;
                ordenPlano &= inst[l[a]].n.edicion == inst[l[g[0]]].n.edicion;
            }
            d.nombre = d.copias[0].titulo; d.artista = d.copias[0].artista;
            d.motivo = !ordenPlano && inst[l[g[0]]].n.edicion >= 2 ? "Edición más completa" : completa && t[g[0]].size() > t[g[1]].size() ? "Tiene más canciones" : mejor && cop[g[0]].calidad > cop[g[1]].calidad + 8 ? "Mejor calidad de sonido" : "Mismo contenido";
            if (!completa) d.aviso = "La otra copia tiene canciones que no están en la recomendada";
            else if (!mejor) d.aviso = "La otra copia tiene mejor calidad de sonido";
            d.seguro = completa && mejor;
            if (ignorados.contains(d.firma)) continue;
            const int id = int(an.albumes.size());
            for (int a : g) { grupoDeInstancia.insert(l[a], id); an.claveAlbumes.insert(inst[l[a]].album + '\n' + inst[l[a]].artista); for (int i : inst[l[a]].pistas) an.ids.insert(v[i].id); }
            an.albumes << d;
        }
    }

    // ---- 2. Canciones: mismo artista, título y álbum, con duración parecida.
    QHash<QString, QVector<int>> porCancion;
    for (int i = 0; i < v.size(); ++i) {
        if (v[i].artista == SIN_ARTISTA || (!o.versiones && !titulo[i].versiones.isEmpty())) continue;
        const NombreAnalizado al = v[i].album == SIN_ALBUM ? NombreAnalizado{} : nombreAlbum(v[i].album);
        if (!o.versiones && !al.versiones.isEmpty()) continue;
        QString k = artista(v[i].artista) + '\x1f' + claveTitulo(i) + '\x1f' + al.versiones.join('|');
        if (!o.otrosAlbumes) k += '\x1f' + al.base;
        porCancion[k].append(i);
    }
    for (auto it = porCancion.constBegin(); it != porCancion.constEnd(); ++it) {
        if (it->size() < 2) continue;
        if (alto()) return {};
        const auto &l = *it;
        Conjunto c(int(l.size()));
        for (int a = 0; a < l.size(); ++a) for (int b = a + 1; b < l.size(); ++b) {
            const Pista &p = v[l[a]], &q = v[l[b]];
            if (!duracionParecida(p.duracionMs, q.duracionMs)) continue;
            // Dos pistas distintas del mismo disco («Intro», «Interludio») no son una repetición.
            const bool mismoDisco = deInstancia[l[a]] >= 0 && deInstancia[l[a]] == deInstancia[l[b]];
            if (mismoDisco && p.numero && q.numero && (p.numero != q.numero || p.disco != q.disco)) continue;
            // Lo que ya aparece en la comparación de álbumes no se repite aquí.
            const int ga = grupoDeInstancia.value(deInstancia[l[a]], -1), gb = grupoDeInstancia.value(deInstancia[l[b]], -1);
            if (ga >= 0 && ga == gb && !mismoDisco) continue;
            c.unir(a, b);
        }
        QHash<int, QVector<int>> juntos;
        for (int a = 0; a < l.size(); ++a) juntos[c.raiz(a)].append(l[a]);
        for (auto &g : juntos) {
            if (g.size() < 2) continue;
            const auto tam = [&](int i) { return deInstancia[i] < 0 ? 0 : int(inst[deInstancia[i]].pistas.size()); };
            const auto merito = [&](int i) { const double q = calidadDe(v[i]); return std::tuple(nivel(q), apartada(v[i].ruta) ? 0 : 1, tam(i), nombreAlbum(v[i].album).edicion, q, -v[i].id); };
            std::sort(g.begin(), g.end(), [&](int a, int b) { return merito(a) > merito(b); });
            GrupoDuplicado d;
            d.clase = GrupoDuplicado::Canciones;
            d.firma = "cancion|" + it.key() + '|' + QString::number(g.size());
            if (ignorados.contains(d.firma)) continue;
            bool mismoAlbum = true;
            for (int i : g) {
                Copia x = hacerCopia({i});
                x.titulo = v[i].titulo; x.artista = v[i].artista; x.carpeta = QFileInfo(v[i].ruta).absolutePath(); x.edicion = v[i].album == SIN_ALBUM ? QString() : v[i].album;
                if (!d.copias.isEmpty()) { ++d.repetidas; d.sobrante += x.tamano; mismoAlbum &= nombreAlbum(v[i].album) == nombreAlbum(v[g[0]].album); }
                d.copias << x;
                an.ids.insert(v[i].id);
            }
            d.nombre = v[g[0]].titulo; d.artista = v[g[0]].artista;
            d.motivo = nivel(d.copias[0].calidad) > nivel(d.copias[1].calidad) ? "Mejor calidad de sonido" : apartada(v[g[1]].ruta) != apartada(v[g[0]].ruta) || tam(g[0]) > tam(g[1]) ? "Está con el resto de su álbum" : d.copias[0].calidad > d.copias[1].calidad + 8 ? "Mejor calidad de sonido" : "Mismo contenido";
            if (!mismoAlbum) d.aviso = "Pertenecen a álbumes distintos: al borrar una, ese álbum queda incompleto";
            d.seguro = mismoAlbum;
            an.canciones << d;
        }
    }

    // ---- 3. Artistas: el mismo nombre escrito de otra forma, o con una sola letra de diferencia.
    QMap<QString, QVector<int>> porNombre;
    for (int i = 0; i < v.size(); ++i) if (v[i].albumArtista != SIN_ARTISTA) porNombre[v[i].albumArtista].append(i);
    QHash<QString, QStringList> porClave;
    for (auto it = porNombre.constBegin(); it != porNombre.constEnd(); ++it) porClave[artista(it.key())] << it.key();
    QVector<QStringList> grupos;
    QStringList claves = porClave.keys();
    std::sort(claves.begin(), claves.end());
    QVector<bool> exacto;
    for (const QString &k : claves) if (porClave[k].size() > 1) { grupos << porClave[k]; exacto << true; }
    if (!alto()) {
        // Nombres a una letra de distancia: se encuentran por sus variantes con una letra menos.
        QHash<QString, QStringList> variantes;
        for (const QString &k : claves) {
            if (k.size() < 5 || k.contains(QRegularExpression("\\d"))) continue;
            QSet<QString> x{k};
            for (int i = 0; i < k.size(); ++i) x.insert(QString(k).remove(i, 1));
            for (const auto &y : x) variantes[y] << k;
        }
        QSet<QString> pares;
        for (const auto &l : std::as_const(variantes)) for (int a = 0; a < l.size(); ++a) for (int b = a + 1; b < l.size() && b < 40; ++b) if (l[a] != l[b]) pares.insert(std::min(l[a], l[b]) + '\x1f' + std::max(l[a], l[b]));
        QStringList orden(pares.begin(), pares.end());
        orden.sort();
        for (const QString &p : orden) {
            const QString a = p.section('\x1f', 0, 0), b = p.section('\x1f', 1, 1);
            if (std::abs(a.size() - b.size()) > 1) continue;
            // Con nombres tan parecidos se exige una prueba: alguna canción en común, o que sean largos.
            QSet<QString> ta;
            bool comun = false;
            for (const auto &n : porClave[a]) for (int i : porNombre[n]) ta.insert(titulo[i].base);
            for (const auto &n : porClave[b]) for (int i : porNombre[n]) comun |= ta.contains(titulo[i].base);
            if (comun || std::min(a.size(), b.size()) >= 9) { grupos << porClave[a] + porClave[b]; exacto << false; }
        }
    }
    for (int k = 0; k < grupos.size(); ++k) {
        QStringList g = grupos[k];
        std::sort(g.begin(), g.end(), [&](const QString &a, const QString &b) { const auto x = porNombre[a].size(), y = porNombre[b].size(); return x != y ? x > y : a < b; });
        GrupoDuplicado d;
        d.clase = GrupoDuplicado::Artistas;
        QStringList orden = g; orden.sort();
        d.firma = "artista|" + orden.join('|');
        if (ignorados.contains(d.firma)) continue;
        for (const QString &n : g) {
            Copia x = hacerCopia(porNombre[n]);
            x.titulo = x.artista = n;
            QSet<QString> al;
            for (int i : porNombre[n]) al.insert(v[i].album);
            x.edicion = QString("%1 %2").arg(al.size()).arg(al.size() == 1 ? "álbum" : "álbumes");
            d.copias << x;
            an.nombresArtistas.insert(n);
        }
        d.nombre = g[0]; d.artista = g.mid(1).join(", ");
        d.motivo = exacto[k] ? "El mismo nombre escrito de otra forma" : "Nombres casi iguales";
        d.aviso = "Suelen tener música distinta: revisa antes de borrar";
        an.artistas << d;
    }
    std::sort(an.albumes.begin(), an.albumes.end(), porPeso);
    std::sort(an.canciones.begin(), an.canciones.end(), porPeso);
    return an;
}

// ---------------------------------------------------------------- cambios sin volver a empezar

QString claveDeGrupo(const GrupoDuplicado &g) { return g.clase == GrupoDuplicado::Artistas ? g.firma : g.firma.left(g.firma.lastIndexOf('|')); }

Copia resumirCopia(const Copia &c, const QVector<Pista> &pistas) {
    Copia r = c;
    r.ids.clear(); r.tamano = r.duracionMs = 0; r.calidad = 0; r.canciones = 0;
    QVector<Pista> l;
    for (const Pista &p : pistas) if (p.id) { l << p; r.ids << p.id; r.tamano += p.tamano; r.duracionMs += std::max<qint64>(0, p.duracionMs); r.calidad += calidadDe(p); }
    r.canciones = int(l.size());
    if (!l.isEmpty()) { r.calidad /= double(l.size()); r.formato = formatoTexto(l); if (!r.ids.contains(r.ejemplo)) r.ejemplo = l[0].id; }
    return r;
}

void podarAnalisis(Analisis &a, const QSet<qint64> &borradas, const std::function<QVector<Pista>(const QVector<qint64> &)> &leer, const QSet<QString> &ignorados, const OpcionesDuplicados &o) {
    QSet<qint64> tocadas; // todas las canciones de los grupos afectados
    QSet<QString> claves;
    const auto separar = [&](QVector<GrupoDuplicado> &g) {
        g.erase(std::remove_if(g.begin(), g.end(), [&](const GrupoDuplicado &x) {
            bool toca = false;
            for (const Copia &c : x.copias) for (qint64 id : c.ids) if (borradas.contains(id)) { toca = true; break; }
            if (toca) { for (const Copia &c : x.copias) for (qint64 id : c.ids) if (!borradas.contains(id)) tocadas.insert(id); }
            else claves.insert(claveDeGrupo(x));
            return toca;
        }), g.end());
    };
    separar(a.albumes); separar(a.canciones); separar(a.artistas);
    if (!tocadas.isEmpty()) {
        QVector<Pista> v;
        QVector<qint64> ids(tocadas.begin(), tocadas.end());
        std::sort(ids.begin(), ids.end());
        for (const Pista &p : leer(ids)) if (p.id) v << p;
        const Analisis n = analizarDuplicados(v, ignorados, o);
        for (const auto &[de, hacia] : {std::pair(&n.albumes, &a.albumes), std::pair(&n.canciones, &a.canciones), std::pair(&n.artistas, &a.artistas)})
            for (const auto &x : *de) if (!claves.contains(claveDeGrupo(x))) *hacia << x;
        std::sort(a.albumes.begin(), a.albumes.end(), porPeso);
        std::sort(a.canciones.begin(), a.canciones.end(), porPeso);
    }
    a.ids.clear(); a.claveAlbumes.clear(); a.nombresArtistas.clear();
    for (const auto &x : a.albumes) for (const Copia &c : x.copias) { a.claveAlbumes.insert(c.titulo + '\n' + c.artista); for (qint64 id : c.ids) a.ids.insert(id); }
    for (const auto &x : a.canciones) for (const Copia &c : x.copias) for (qint64 id : c.ids) a.ids.insert(id);
    for (const auto &x : a.artistas) for (const Copia &c : x.copias) a.nombresArtistas.insert(c.titulo);
}

// ---------------------------------------------------------------- música que ya está en el celular

static QString limpiarNombre(const QString &s) {
    QString r;
    for (const QChar c : s.trimmed()) r += c.unicode() < 32 || QString("\\/:*?\"<>|").contains(c) ? QChar('_') : c;
    r = r.left(80);
    if (!r.isEmpty() && r.back().isHighSurrogate()) r.chop(1);
    r = r.trimmed();
    while (r.startsWith('.')) r.remove(0, 1);
    while (r.endsWith('.') || r.endsWith(' ')) r.chop(1);
    return r.isEmpty() ? "Sin nombre" : r;
}
static QString nombreEnCelular(const Pista &p, const QString &ext) {
    QString n = p.numero > 0 ? QString("%1 ").arg(p.numero, 2, 10, QChar('0')) : QString();
    if (p.disco > 1) n = QString("%1-%2").arg(p.disco).arg(n);
    return limpiarNombre(n + p.titulo) + '.' + ext;
}
QString rutaEnCelular(const Pista &p, const QString &ext) { return limpiarNombre(p.albumArtista) + '/' + limpiarNombre(p.album) + '/' + nombreEnCelular(p, ext); }

QVector<qint64> reconocer(const QVector<Pista> &v, const QVector<ArchivoCelular> &l) {
    struct Dato { QString titulo, artista, album, archivo; };
    const auto clave = [](const QString &t) { const auto n = analizarNombre(t, false); return n.base + '\x1f' + n.versiones.join('|'); };
    const auto claveAlbum = [](const QString &t) { return t.isEmpty() || t == "Álbum desconocido" || t == "<unknown>" ? QString() : analizarNombre(t, true).base; };
    const auto sinExt = [](const QString &f) { const int p = int(f.lastIndexOf('.')); return (p > 0 ? f.left(p) : f).toCaseFolded(); };
    QVector<Dato> d(l.size());
    QHash<qint64, QVector<int>> porTamano;
    QHash<QString, QVector<int>> porTitulo, porArchivo;
    for (int i = 0; i < l.size(); ++i) {
        const auto &a = l[i];
        d[i] = {clave(a.titulo), a.artista.isEmpty() || a.artista == "<unknown>" ? QString() : claveArtista(a.artista), claveAlbum(a.album), sinExt(a.archivo)};
        if (a.tamano > 0) porTamano[a.tamano] << i;
        if (!a.titulo.isEmpty()) porTitulo[d[i].titulo] << i;
        if (!d[i].archivo.isEmpty()) porArchivo[d[i].archivo] << i;
    }
    struct Posible { double puntos; qint64 id; int archivo; };
    QVector<Posible> pos;
    for (const Pista &p : v) {
        const QString archivo = sinExt(QFileInfo(p.ruta).fileName()), enCelular = sinExt(nombreEnCelular(p, "x")), titulo = clave(p.titulo);
        const auto t = porTamano.constFind(p.tamano); const auto n = porTitulo.constFind(titulo);
        const auto f1 = porArchivo.constFind(archivo), f2 = porArchivo.constFind(enCelular);
        if (t == porTamano.constEnd() && n == porTitulo.constEnd() && f1 == porArchivo.constEnd() && f2 == porArchivo.constEnd()) continue;
        QSet<int> cuales;
        if (t != porTamano.constEnd()) for (int k : *t) cuales.insert(k);
        if (n != porTitulo.constEnd()) for (int k : *n) cuales.insert(k);
        for (const auto &f : {f1, f2}) if (f != porArchivo.constEnd()) for (int k : *f) cuales.insert(k);
        const QString artista = claveArtista(p.artista), artistaAlbum = claveArtista(p.albumArtista), album = claveAlbum(p.album);
        for (int k : cuales) {
            const auto &a = l[k]; const auto &x = d[k];
            const qint64 dif = a.duracionMs > 0 && p.duracionMs > 0 ? std::abs(a.duracionMs - p.duracionMs) : 0;
            const bool mismoTamano = a.tamano > 0 && a.tamano == p.tamano, mismoArchivo = x.archivo == archivo || x.archivo == enCelular, mismoTitulo = x.titulo == titulo;
            const bool mismoArtista = !x.artista.isEmpty() && (x.artista == artista || x.artista == artistaAlbum), mismoAlbum = !x.album.isEmpty() && x.album == album;
            // Copia exacta, o la misma grabación con sus datos; una duración distinta la descarta siempre.
            const bool es = (mismoTamano && dif <= 3000 && (mismoArchivo || mismoTitulo || a.tamano > 300000))
                || (mismoTitulo && mismoArtista && (mismoAlbum ? duracionParecida(a.duracionMs, p.duracionMs) : dif <= 2000))
                || (mismoTitulo && mismoAlbum && dif <= 2000)
                || (mismoArchivo && archivo.size() > 6 && dif <= 1500 && a.duracionMs > 0 && (x.artista.isEmpty() || mismoArtista));
            if (!es) continue;
            pos.append({mismoTamano * 100. + mismoAlbum * 20. + mismoArchivo * 10. + mismoTitulo * 8. + mismoArtista * 5. + (a.numero > 0 && a.numero == p.numero) * 3. - double(dif) / 1000, p.id, k});
        }
    }
    std::sort(pos.begin(), pos.end(), [](const Posible &a, const Posible &b) { return a.puntos != b.puntos ? a.puntos > b.puntos : a.archivo != b.archivo ? a.archivo < b.archivo : a.id < b.id; });
    QVector<qint64> r(l.size(), 0);
    QSet<qint64> usadas;
    for (const auto &x : pos) if (!r[x.archivo] && !usadas.contains(x.id)) { r[x.archivo] = x.id; usadas.insert(x.id); }
    return r;
}
