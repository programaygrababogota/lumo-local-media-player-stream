// SPDX-License-Identifier: GPL-3.0-or-later
#include "sugerencias.h"
#include "duplicados.h"
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSqlQuery>
#include <algorithm>
#include <cmath>

// «Salsa/Tropical; Son» → {salsa, tropical, son}
static QStringList generosDe(const QString &s) {
    static const QRegularExpression corte(R"(\s*[;,/|]\s*)");
    static const QSet<QString> nada{"", "sin genero", "unknown", "other", "otro", "otros", "genre", "desconocido", "misc", "none"};
    QStringList r;
    for (const QString &x : normalizar(s).split(corte)) if (const QString y = x.trimmed(); !nada.contains(y) && !r.contains(y)) r << y;
    return r;
}
static bool suelto(const QString &a) { static const QSet<QString> s{"varios artistas", "various artists", "artista desconocido", "unknown artist", "varios", "various"}; return s.contains(normalizar(a)); }

QVector<Sugerido> sugerirArtistas(Biblioteca &b, const Pista &p, int cuantos, quint32 semilla) {
    struct Perfil { QString nombre; QHash<QString, int> generos; QSet<QString> socios; int canciones = 0, conAnio = 0, escuchas = 0; double anios = 0; };
    QHash<QString, Perfil> todos;              // por clave de artista
    QHash<QString, QString> comoSeEscribe;     // género, tal como aparece
    QSqlQuery q(b.base());
    q.setForwardOnly(true);
    q.exec("SELECT albumartista, genero, count(*), sum(CASE WHEN anio>0 THEN anio ELSE 0 END), sum(anio>0) FROM pistas WHERE suelta=0 GROUP BY albumartista, genero");
    while (q.next()) {
        const QString n = q.value(0).toString();
        if (suelto(n)) continue;
        Perfil &x = todos[claveArtista(n)];
        if (x.nombre.isEmpty() || q.value(2).toInt() > x.canciones) x.nombre = n;
        x.canciones += q.value(2).toInt(); x.anios += q.value(3).toDouble(); x.conAnio += q.value(4).toInt();
        const QStringList visibles = q.value(1).toString().split(QRegularExpression(R"(\s*[;,/|]\s*)"));
        for (const QString &g : generosDe(q.value(1).toString())) {
            x.generos[g] += q.value(2).toInt();
            if (!comoSeEscribe.contains(g)) for (const QString &v : visibles) if (normalizar(v).trimmed() == g) { comoSeEscribe.insert(g, v.trimmed()); break; }
        }
    }
    const QString yo = claveArtista(suelto(p.albumArtista) ? p.artista : p.albumArtista);
    Perfil mio = todos.value(yo);
    for (const QString &g : generosDe(p.genero)) mio.generos[g] += std::max(1, mio.canciones / 3); // lo que suena pesa más que el resto de su obra
    // Con quién ha grabado cada uno
    q.exec("SELECT DISTINCT albumartista, artista, colaboradores FROM pistas WHERE suelta=0 AND (colaboradores<>'' OR artista<>albumartista)");
    const auto unir = [&](const QString &a, const QString &c) { if (a == c || a.isEmpty() || c.isEmpty()) return; if (auto i = todos.find(a); i != todos.end()) i->socios << c; if (auto i = todos.find(c); i != todos.end()) i->socios << a; if (a == yo) mio.socios << c; if (c == yo) mio.socios << a; };
    while (q.next()) {
        QStringList v;
        for (const QString &x : QStringList{q.value(0).toString(), q.value(1).toString()} + q.value(2).toString().split("; ", Qt::SkipEmptyParts)) if (!suelto(x)) v << claveArtista(x);
        for (int i = 0; i < v.size(); ++i) for (int j = i + 1; j < v.size(); ++j) unir(v[i], v[j]);
    }
    for (const QString &x : p.colaboradores.split("; ", Qt::SkipEmptyParts)) mio.socios << claveArtista(x);
    // Con quién comparte tus listas
    QHash<QString, int> enListas;
    q.prepare("SELECT p.albumartista, count(DISTINCT lp.lista) FROM lista_pistas lp JOIN pistas p ON p.id=lp.pista WHERE lp.lista IN (SELECT l.lista FROM lista_pistas l JOIN pistas x ON x.id=l.pista WHERE x.albumartista=?) GROUP BY p.albumartista");
    q.addBindValue(p.albumArtista);
    if (q.exec()) while (q.next()) enListas[claveArtista(q.value(0).toString())] += q.value(1).toInt();
    if (q.exec("SELECT p.albumartista, count(*) FROM escuchas e JOIN pistas p ON p.id=e.pista GROUP BY p.albumartista")) while (q.next()) if (auto i = todos.find(claveArtista(q.value(0).toString())); i != todos.end()) i->escuchas += q.value(1).toInt();

    QHash<QString, int> artistasPorGenero;
    for (const auto &x : todos) for (auto g = x.generos.constBegin(); g != x.generos.constEnd(); ++g) ++artistasPorGenero[g.key()];
    double totalMio = 0; for (int n : mio.generos) totalMio += n;
    const auto actuales = generosDe(p.genero);
    QRandomGenerator azar(semilla ? semilla : 1);
    QVector<Sugerido> r;
    QStringList claves = todos.keys(); claves.sort(); // el azar depende solo de la semilla
    for (const QString &k : claves) {
        const double suerte = azar.generateDouble() * 0.5;
        const Perfil &x = todos[k];
        if (k == yo || k == claveArtista(p.artista)) continue;
        double total = 0; for (int n : x.generos) total += n;
        double genero = 0, mejor = 0; QString cual;
        for (auto g = x.generos.constBegin(); g != x.generos.constEnd(); ++g) {
            const int m = mio.generos.value(g.key());
            if (!m || total <= 0 || totalMio <= 0) continue;
            // Compartir un género poco común dice más que compartir «Pop».
            const double raro = std::clamp(std::log(double(todos.size() + 1) / artistasPorGenero.value(g.key(), 1)) / 3.0, 0.25, 1.2);
            const double v = std::min(g.value() / total, m / totalMio) * 4 * raro + (actuales.contains(g.key()) ? 1.0 * g.value() / total : 0);
            genero += v;
            if (v > mejor) { mejor = v; cual = g.key(); }
        }
        const bool juntos = mio.socios.contains(k);
        int comunes = 0; if (!juntos) for (const QString &s : x.socios) if (mio.socios.contains(s)) ++comunes;
        const int listas = enListas.value(k);
        const double base = genero + (juntos ? 5 : 0) + std::min(3, comunes) * 0.9 + std::min(3, listas) * 0.8;
        const double distancia = x.conAnio && mio.conAnio ? std::abs(x.anios / x.conAnio - mio.anios / mio.conAnio) : 99;
        // Sin género ni colaboraciones en común, la época solo sirve de relleno.
        const bool relleno = base < 0.35;
        if (relleno && distancia > 6) continue;
        const double s = (relleno ? suerte * 0.1 : 1 + base + suerte) + std::min(0.8, std::log1p(x.escuchas) * 0.2) * (relleno ? 0.2 : 1) + std::exp(-distancia / 10.0) * (relleno ? 0.5 : 1);
        Sugerido z; z.artista.nombre = x.nombre; z.artista.cantidad = x.canciones; z.puntos = s;
        z.motivo = relleno ? "De la misma época" : juntos ? "Han grabado juntos" : listas && listas * 0.8 > genero ? "Comparten tus listas" : !cual.isEmpty() ? comoSeEscribe.value(cual, cual) : "Colaboran con los mismos artistas";
        r << z;
    }
    std::sort(r.begin(), r.end(), [](const Sugerido &a, const Sugerido &c) { return a.puntos != c.puntos ? a.puntos > c.puntos : a.artista.nombre < c.artista.nombre; });
    if (r.size() > cuantos) r.resize(cuantos);
    for (auto &x : r) {
        for (const auto &a : b.albumes({}, x.artista.nombre)) if (x.artista.otros.size() < 4) x.artista.otros << a.ejemplo;
        if (!x.artista.otros.isEmpty()) x.artista.ejemplo = x.artista.otros[0];
    }
    return r;
}
