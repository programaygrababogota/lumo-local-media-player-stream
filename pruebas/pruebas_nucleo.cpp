// SPDX-License-Identifier: GPL-3.0-or-later
// Pruebas automáticas del núcleo: formatos, archivos dañados, ecualizador, 7.1, continuidad y servidor de sonido.
#include "biblioteca.h"
#include "borrado.h"
#include "duplicados.h"
#include "organizador.h"
#include "corrector.h"
#include "decodificador.h"
#include "motor.h"
#include "registro.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <cstdio>
#include <functional>
#include <random>

static int g_bien = 0, g_mal = 0;
static void comprobar(bool ok, const QString &q) {
    ok ? ++g_bien : ++g_mal;
    if (!ok || qEnvironmentVariableIsSet("DETALLE")) std::printf("%s %s\n", ok ? "  bien " : "✗ FALLA", q.toUtf8().constData());
    std::fflush(stdout);
}
static double tono(const std::vector<float> &v, int can, int k, double f, double fs, size_t a, size_t n) {
    double s = 0, c = 0;
    for (size_t i = 0; i < n; ++i) { const double x = v[(a + i) * size_t(can) + size_t(k)], w = 2 * M_PI * f * double(i) / fs; s += x * std::sin(w); c += x * std::cos(w); }
    return 2 * std::hypot(s, c) / double(n);
}
static double eficaz(const std::vector<float> &v, int can, int k, size_t a, size_t n) {
    double s = 0;
    for (size_t i = 0; i < n; ++i) { const double x = v[(a + i) * size_t(can) + size_t(k)]; s += x * x; }
    return std::sqrt(s / double(n));
}
static std::vector<float> todo(const QString &r, int can = 2) {
    Decodificador d(r, 48000, can);
    std::vector<float> v;
    while (d.leer(v)) {}
    return v;
}
static void esperar(int ms, const std::function<bool()> &hasta = [] { return false; }) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < ms && !hasta()) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents | QEventLoop::AllEvents, 20);
}

static void formatos(const QString &carpeta) {
    std::printf("— Formatos\n");
    int n = 0;
    for (const auto &f : QDir(carpeta).entryInfoList(QDir::Files)) {
        ++n;
        try {
            const auto v = todo(f.filePath());
            const size_t c = v.size() / 2;
            const double s = double(c) / 48000, t = tono(v, 2, 0, 1000, 48000, 48000, 96000), e = eficaz(v, 2, 0, 48000, 96000);
            comprobar(std::abs(s - 6) < 0.25, QString("%1: duración %2 s").arg(f.fileName()).arg(s));
            // El tono de 1000 hercios debe concentrar casi toda la energía.
            comprobar(t > 0.05 && t / std::sqrt(2.0) / e > (QStringList{"spx", "voc"}.contains(f.suffix()) ? 0.8 : 0.97), QString("%1: tono %2, pureza %3").arg(f.fileName()).arg(t).arg(t / std::sqrt(2.0) / e));
            const Pista p = Biblioteca::leerArchivo(f.filePath());
            comprobar(p.duracionMs > 5500 && p.duracionMs < 6500, QString("%1: duración en etiquetas %2").arg(f.fileName()).arg(p.duracionMs));
            Decodificador d(f.filePath(), 48000, 2);
            bool salta = true;
            try { d.buscar(4000); } catch (const std::exception &) { salta = false; }
            std::vector<float> w;
            while (d.leer(w)) {}
            const double resto = double(w.size() / 2) / 48000;
            comprobar(!salta || (resto > 1.75 && resto < 2.25), QString("%1: salto a 4 s deja %2 s").arg(f.fileName()).arg(resto));
            if (!salta) std::printf("   nota: %s no admite saltos\n", qUtf8Printable(f.fileName()));
        } catch (const std::exception &e) { comprobar(false, f.fileName() + ": " + QString::fromUtf8(e.what())); }
    }
    std::printf("  %d archivos\n", n);
    const Pista p = Biblioteca::leerArchivo(carpeta + "/a.flac");
    comprobar(p.titulo == "Canción ñandú" && p.artista == "Prueba" && p.numero == 3 && p.anio == 2004, "etiquetas con tildes");
    comprobar(!Decodificador::leerCaratula(carpeta + "/caratula.mp3").isEmpty() && !Decodificador::leerCaratula(carpeta + "/caratula.flac").isEmpty(), "carátulas incrustadas");
}

static void danados(const QString &carpeta) {
    std::printf("— Archivos dañados\n");
    QTemporaryDir t;
    const auto escribir = [&](const QString &n, const QByteArray &b) { QFile f(t.filePath(n)); f.open(QIODevice::WriteOnly); f.write(b); return t.filePath(n); };
    const auto debeFallar = [&](const QString &r, const char *q) {
        try { todo(r); comprobar(false, QString(q) + ": debió informar un error"); }
        catch (const std::exception &e) { comprobar(qstrlen(e.what()) > 5, QString("%1 → %2").arg(q, QString::fromUtf8(e.what()))); }
    };
    debeFallar("/no/existe.mp3", "inexistente");
    debeFallar(t.path(), "carpeta");
    debeFallar(escribir("vacio.mp3", {}), "vacío");
    debeFallar(escribir("texto.mp3", QByteArray("esto no es música\n").repeated(400)), "texto");
    std::mt19937 g(7);
    QByteArray ruido(200000, 0);
    for (char &c : ruido) c = char(g());
    debeFallar(escribir("ruido.flac", ruido), "bytes al azar .flac");
    int casos = 0, conError = 0;
    // Alteraciones al azar: se acepta error o audio parcial, nunca un cierre, un bloqueo ni valores no numéricos.
    for (const auto &f : QDir(carpeta).entryInfoList(QDir::Files, QDir::Size | QDir::Reversed)) {
        if (f.size() > 1500000) continue;
        QFile o(f.filePath()); o.open(QIODevice::ReadOnly);
        const QByteArray b = o.readAll();
        for (int k = 0; k < 6; ++k) {
            QByteArray m = b;
            if (k == 0) m.truncate(m.size() / 2);
            else if (k == 1) m.truncate(300);
            else if (k == 2) for (int i = 0; i < 200 && m.size() > 200; ++i) m[i] = char(g());
            else for (int i = 0; i < 40 * k; ++i) m[qsizetype(g() % size_t(m.size()))] = char(g());
            const QString r = escribir("x" + QString::number(k) + "." + f.suffix(), m);
            ++casos;
            QElapsedTimer cr; cr.start();
            try {
                Decodificador d(r, 48000, 8);
                std::vector<float> v;
                bool finito = true;
                size_t total = 0;
                while (d.leer(v)) { for (float x : v) finito &= std::isfinite(x); total += v.size(); v.clear(); if (total > 48000u * 8 * 900) break; }
                if (!finito) comprobar(false, f.fileName() + ": valores no numéricos");
            } catch (const std::exception &) { ++conError; }
            try { Biblioteca::leerArchivo(r); } catch (const std::exception &) {}
            try { Decodificador::leerCaratula(r); } catch (const std::exception &) {}
            if (cr.elapsed() > 25000) comprobar(false, f.fileName() + ": tardó demasiado");
        }
    }
    comprobar(casos > 200, QString("%1 archivos alterados sin cierres (%2 rechazados con mensaje)").arg(casos).arg(conError));
    std::printf("  %d archivos alterados, %d rechazados con mensaje, el resto se oyó en parte\n", casos, conError);
}

static void senal() {
    std::printf("— Ecualizador, limitador y expansión\n");
    for (int b = 0; b < BANDAS; ++b)
        for (float g : {-12.f, 6.f, 12.f}) {
            AjusteEcualizador a; a.activo = true; a.ganancia[size_t(b)] = g;
            Ecualizador e; e.configurar(a, 48000);
            const size_t n = 96000;
            std::vector<float> v(n * 8);
            for (size_t i = 0; i < n; ++i) for (int k = 0; k < 8; ++k) v[i * 8 + size_t(k)] = 0.1f * std::sin(2 * float(M_PI) * std::fmod(FRECUENCIAS[size_t(b)] * float(i) / 48000.f, 1.f));
            for (size_t i = 0; i < n; i += 480) e.procesar(v.data() + i * 8, 480, 8);
            for (int k : {0, 7}) {
                const double db = 20 * std::log10(eficaz(v, 8, k, 48000, 48000) * std::sqrt(2.0) / 0.1);
                comprobar(std::abs(db - g) < 0.35, QString("banda %1 Hz, %2 dB: medido %3").arg(FRECUENCIAS[size_t(b)]).arg(g).arg(db));
            }
        }
    Limitador l; std::vector<float> v(48000 * 2);
    for (size_t i = 0; i < 48000; ++i) v[i * 2] = v[i * 2 + 1] = 3.f * std::sin(float(i) * 0.05f);
    l.procesar(v.data(), 48000, 2, 48000);
    float m = 0; for (float x : v) m = std::max(m, std::abs(x));
    comprobar(m <= 0.99f && m > 0.9f, QString("limitador: máximo %1").arg(m));
    Envolvente en; en.configurar(48000);
    std::vector<float> w(48000 * 8, 0.f);
    for (size_t i = 0; i < 48000; ++i) { w[i * 8] = 0.5f * std::sin(float(i) * 0.13f); w[i * 8 + 1] = 0.5f * std::sin(float(i) * 0.09f); if (i % 2) w[i * 8] += 0.1f * std::sin(float(i) * 0.008f); }
    en.procesar(w.data(), 48000, false, false, 2);
    for (int k : {0, 1, 2, 4, 5, 6, 7}) comprobar(eficaz(w, 8, k, 20000, 20000) > 0.02, QString("expansión: canal %1 suena").arg(k));
    // Afinación del espectro
    Espectro es; std::vector<float> x(Espectro::N), mag(Espectro::N / 2);
    for (int i = 0; i < Espectro::N; ++i) x[size_t(i)] = std::sin(2 * float(M_PI) * 3000 * float(i) / 48000);
    es.calcular(x.data(), mag.data());
    const auto p = std::max_element(mag.begin(), mag.end()) - mag.begin();
    comprobar(std::abs(double(p) * 48000 / Espectro::N - 3000) < 30, QString("espectro: pico en %1 Hz").arg(double(p) * 48000 / Espectro::N));
}

struct Grabacion {
    QProcess p; QString r; int can;
    Grabacion(const QString &disp, int c, const QString &ruta) : r(ruta), can(c) {
        p.setStandardOutputFile(ruta);
        p.start("parec", QStringList{"-d", disp + ".monitor", "--format=float32le", "--rate=48000", "--channels=" + QString::number(c), "--latency-msec=30"} + (c == 8 ? QStringList{"--channel-map=front-left,front-right,front-center,lfe,rear-left,rear-right,side-left,side-right"} : QStringList{}));
        p.waitForStarted(); esperar(600);
    }
    std::vector<float> fin() {
        esperar(300); p.terminate(); p.waitForFinished();
        QFile f(r); f.open(QIODevice::ReadOnly); const QByteArray b = f.readAll();
        std::vector<float> v(size_t(b.size()) / 4); memcpy(v.data(), b.constData(), v.size() * 4); return v;
    }
};
static size_t inicioDe(const std::vector<float> &v, int can, int k, float u = 0.02f) {
    for (size_t i = 0; i < v.size() / size_t(can); ++i) if (std::abs(v[i * size_t(can) + size_t(k)]) > u) return i;
    return v.size() / size_t(can);
}

static void motor(const QString &carpeta) {
    std::printf("— Motor con servidor de sonido real\n");
    QTemporaryDir t;
    const auto ff = [&](QStringList a) { return QProcess::execute("ffmpeg", QStringList{"-nostdin", "-v", "error", "-y"} + a) == 0; };
    Motor m;
    m.setSalida("siete");
    int inicios = 0, errores = 0, fines = 0; qint64 ultima = 0; QString msg;
    QObject::connect(&m, &Motor::pistaIniciada, &m, [&](qint64 f, const InfoAudio &) { ++inicios; ultima = f; });
    QObject::connect(&m, &Motor::errorPista, &m, [&](qint64, const QString &e, int) { ++errores; msg = e; });
    QObject::connect(&m, &Motor::errorSalida, &m, [&](const QString &e) { msg = e; });
    QObject::connect(&m, &Motor::colaTerminada, &m, [&] { ++fines; });
    bool listas = false;
    QObject::connect(&m, &Motor::salidasListas, &m, [&](const QVector<SalidaAudio> &s) { for (const auto &x : s) listas |= x.nombre == "siete" && x.canales == 8; });
    m.pedirSalidas(); esperar(3000, [&] { return listas; });
    comprobar(listas, "se detecta la salida de ocho canales");

    { // Archivo 7.1 con una frecuencia distinta en cada canal: cada una debe salir por su parlante.
        const double fr[8] = {300, 500, 700, 60, 1100, 1300, 1700, 1900};
        QString e;
        for (int k = 0; k < 8; ++k) e += QString("%1sin(2*PI*%2*t)*0.3").arg(k ? "|" : "").arg(fr[k]);
        ff({"-f", "lavfi", "-i", "aevalsrc=" + e + ":c=7.1:s=48000:d=4", "-c:a", "flac", t.filePath("m71.flac")});
        Grabacion g("siete", 8, t.filePath("g1"));
        m.reproducir(t.filePath("m71.flac"), 1);
        esperar(3000);
        const qint64 pos = m.posicionMs();
        comprobar(pos > 2300 && pos < 3050, QString("posición tras 3 s: %1").arg(pos));
        comprobar(m.canalesSalida() == 8, "el modo automático abre ocho canales");
        m.detener();
        const auto v = g.fin();
        const size_t a = inicioDe(v, 8, 0) + 12000;
        for (int k = 0; k < 8; ++k) {
            double prop = tono(v, 8, k, fr[k], 48000, a, 48000), otro = 0;
            for (int j = 0; j < 8; ++j) if (j != k) otro = std::max(otro, tono(v, 8, k, fr[j], 48000, a, 48000));
            comprobar(prop > 0.28 && prop < 0.32 && otro < 0.002, QString("7.1 canal %1: propio %2, ajeno %3").arg(k).arg(prop).arg(otro));
        }
    }
    { // Fidelidad: sin ecualizador y a volumen máximo la señal llega idéntica.
        ff({"-f", "lavfi", "-i", "anoisesrc=d=3:r=48000:a=0.4:seed=5", "-ac", "2", "-c:a", "pcm_f32le", t.filePath("r.wav")});
        Grabacion g("siete", 8, t.filePath("g2"));
        m.setModo(ModoCanales::Estereo);
        m.reproducir(t.filePath("r.wav"), 2); esperar(2500); m.detener();
        const auto v = g.fin(), o = todo(t.filePath("r.wav"));
        // se alinea por búsqueda exacta de un tramo
        const size_t ref = 48000; size_t hallado = 0; double err = 1e9;
        for (size_t d = 0; d + 20 < v.size() / 8 && err > 1e-9; ++d) { double e = 0; for (size_t i = 0; i < 16; ++i) e += std::pow(v[(d + i) * 8] - o[(ref + i) * 2], 2); if (e < err) { err = e; hallado = d; } }
        double peor = 0; for (size_t i = 0; i < 24000; ++i) peor = std::max<double>(peor, std::abs(v[(hallado + i) * 8] - o[(ref + i) * 2]));
        comprobar(peor < 1e-6, QString("la señal llega intacta: diferencia máxima %1").arg(peor));
        m.setModo(ModoCanales::Automatico);
    }
    { // Continuidad: un tono partido en dos archivos debe sonar sin corte.
        ff({"-f", "lavfi", "-i", "sine=frequency=480:duration=4:sample_rate=48000", "-af", "volume=4", "-ac", "2", "-c:a", "flac", t.filePath("ent.flac")});
        ff({"-i", t.filePath("ent.flac"), "-t", "2", t.filePath("p1.flac")}); ff({"-ss", "2", "-i", t.filePath("ent.flac"), t.filePath("p2.flac")});
        Grabacion g("siete", 8, t.filePath("g3"));
        inicios = fines = 0;
        m.reproducir(t.filePath("p1.flac"), 10); m.prepararSiguiente(t.filePath("p2.flac"), 11);
        esperar(1500); comprobar(ultima == 10, "suena la primera");
        esperar(1200); comprobar(ultima == 11 && inicios == 2, QString("se anuncia la segunda (%1 inicios)").arg(inicios));
        esperar(4000, [&] { return fines > 0; });
        comprobar(fines == 1 && m.estado() == Motor::Detenido, "se anuncia el fin de la cola");
        const auto v = g.fin();
        const size_t a = inicioDe(v, 8, 0) + 2400;
        double salto = 0; int silencio = 0, maxS = 0;
        for (size_t i = a; i < a + 180000 && (i + 1) * 8 < v.size(); ++i) { salto = std::max<double>(salto, std::abs(v[(i + 1) * 8] - v[i * 8])); silencio = std::abs(v[i * 8]) < 1e-4 ? silencio + 1 : 0; maxS = std::max(maxS, silencio); }
        const double normal = 2 * M_PI * 480 / 48000 * 0.5;
        comprobar(salto < normal * 1.6 && maxS < 5, QString("sin corte entre pistas: salto %1 (normal %2), silencio %3 muestras").arg(salto).arg(normal).arg(maxS));
    }
    { // Pausa, salto y reanudación
        m.reproducir(carpeta + "/a.flac", 20); esperar(700); m.pausar(); esperar(200);
        const qint64 a = m.posicionMs(); esperar(500); const qint64 b = m.posicionMs();
        comprobar(a == b, QString("en pausa la posición se queda quieta: %1 y %2").arg(a).arg(b));
        m.buscar(4000); esperar(300); comprobar(std::abs(m.posicionMs() - 4000) < 60, QString("salto en pausa: %1").arg(m.posicionMs()));
        m.reanudar(); esperar(500); comprobar(m.posicionMs() > 4200 && m.posicionMs() < 4600, QString("reanuda desde el salto: %1").arg(m.posicionMs()));
        m.reproducir(carpeta + "/a.flac", 21, 3000, true); esperar(500);
        comprobar(ultima == 21 && m.estado() == Motor::EnPausa && std::abs(m.posicionMs() - 3000) < 30, QString("restaura la sesión en pausa: %1").arg(m.posicionMs()));
    }
    { // Expansión y ecualizador en vivo, y prueba de parlantes
        m.setModo(ModoCanales::SieteEnvolvente);
        AjusteEcualizador e; e.activo = true; e.ganancia[5] = 6; m.setEcualizador(e);
        m.reproducir(carpeta + "/a.mp3", 30); esperar(1500);
        const auto n = m.niveles();
        comprobar(m.canalesSalida() == 8 && n[0] > 0.1f && n[2] > 0.05f && n[6] > 0.05f, "expansión a 7.1 en vivo");
        m.setEcualizador({});
        QVector<int> vistos; const auto con = QObject::connect(&m, &Motor::parlanteEnPrueba, &m, [&](int k) { vistos << k; });
        m.detener(); esperar(300); Grabacion g("siete", 8, t.filePath("g4")); m.probarParlantes();
        esperar(11000, [&] { return vistos.contains(-1); }); const auto v = g.fin(); QObject::disconnect(con);
        comprobar(vistos == QVector<int>{0, 1, 2, 3, 4, 5, 6, 7, -1}, "la prueba recorre los ocho parlantes en orden");
        const size_t ini = inicioDe(v, 8, 0, 0.001f);
        for (int s = 0; s < 8; ++s) for (int k = 0; k < 8; ++k) { const double x = eficaz(v, 8, k, ini + size_t(s) * 48000 + 9600, 24000); if ((x > 0.1) != (s == k)) comprobar(false, QString("prueba: segundo %1, canal %2: %3").arg(s).arg(k).arg(x)); }
        m.setModo(ModoCanales::Automatico);
    }
    { // Errores
        errores = 0; m.reproducir("/no/existe.flac", 40); esperar(1500, [&] { return errores > 0; }); comprobar(errores == 1, "archivo inexistente: " + msg);
        errores = 0; inicios = 0; m.reproducir(t.filePath("p1.flac"), 41); m.prepararSiguiente("/no/existe.flac", 42); esperar(2600);
        comprobar(errores >= 1, "se avisa si la siguiente no abre"); m.detener();
    }
    { // El servidor de sonido se cae y vuelve
        bool vuelta = false; msg.clear();
        QObject::connect(&m, &Motor::salidaRecuperada, &m, [&] { vuelta = true; });
        m.reproducir(t.filePath("ent.flac"), 50, 500); esperar(900);
        QProcess::execute("pkill", {"-x", "pipewire-pulse"}); esperar(1200);
        comprobar(!msg.isEmpty(), "caída del sonido avisada: " + msg);
        QProcess::startDetached("setsid", {"pipewire-pulse"}); esperar(7000, [&] { return vuelta; }); esperar(700);
        comprobar(vuelta && m.posicionMs() > 1200, QString("se recupera sola y sigue donde iba: %1 ms").arg(m.posicionMs()));
        m.detener();
    }
}

static void maltrato(const QString &carpeta) {
    std::printf("— Órdenes al azar\n");
    Motor m; m.setSalida("siete"); qint64 ultima = 0; int inicios = 0;
    QObject::connect(&m, &Motor::pistaIniciada, &m, [&](qint64 f, const InfoAudio &) { ++inicios; ultima = f; });
    { // Maltrato: órdenes rápidas y mezcladas
        std::mt19937 g(3); const auto fs = QDir(carpeta).entryInfoList(QDir::Files);
        for (int i = 0; i < 400; ++i) {
            switch (g() % 8) {
            case 0: case 1: m.reproducir(fs[qsizetype(g() % size_t(fs.size()))].filePath(), 100 + i, g() % 3 ? 0 : g() % 7000); break;
            case 2: m.buscar(g() % 7000); break;
            case 3: m.pausar(); break;
            case 4: m.reanudar(); break;
            case 5: m.prepararSiguiente(fs[qsizetype(g() % size_t(fs.size()))].filePath(), 1000 + i); break;
            case 6: m.setModo(ModoCanales(g() % 5)); { AjusteEcualizador e; e.activo = g() % 2; e.ganancia[3] = float(g() % 12); m.setEcualizador(e); m.niveles(); float a[256], b[256]; m.copiarOnda(a, b, 256); } break;
            case 7: if (g() % 3 == 0) m.detener(); break;
            }
            esperar(int(g() % 40));
        }
        m.setModo(ModoCanales::Automatico);
        inicios = 0; m.reproducir(carpeta + "/a.flac", 9999); esperar(2500, [&] { return ultima == 9999; }); esperar(500);
        comprobar(ultima == 9999 && m.posicionMs() > 200, "sigue funcionando después de 400 órdenes al azar");
    }
}

static void biblioteca(const QString &carpeta) {
    std::printf("— Biblioteca\n");
    QTemporaryDir t; const QString db = t.filePath("b.db"), mus = t.filePath("m");
    QDir().mkpath(mus + "/uno"); int n = 0;
    for (const char *f : {"a.flac", "a.mp3", "a.ogg", "a.wv"}) { QFile::copy(carpeta + "/" + f, mus + "/uno/" + f); ++n; }
    { QFile f(mus + "/uno/malo.mp3"); f.open(QIODevice::WriteOnly); f.write("basura"); }
    { Biblioteca b(db); b.agregarCarpeta(mus); }
    Explorador e(db); int fall = -1; QObject::connect(&e, &Explorador::terminado, qApp, [&](int, int, int, int f) { fall = f; }, Qt::DirectConnection);
    e.start(); e.wait();
    Biblioteca b(db);
    comprobar(b.total() == n && fall == 1, QString("explora %1 y omite el dañado (%2)").arg(b.total()).arg(fall));
    comprobar(b.ids("cancion NANDU", Biblioteca::PorTitulo).size() == n, "busca sin tildes ni mayúsculas");
    comprobar(b.ids("100%_'\"; DROP", Biblioteca::PorTitulo).isEmpty() && b.total() == n, "la búsqueda resiste caracteres especiales");
    const qint64 id = b.idDeRuta(mus + "/uno/a.flac"), l = b.crearLista("Favoritas"); b.agregarALista(l, {id, id});
    QDir().mkpath(mus + "/dos"); QFile::rename(mus + "/uno/a.flac", mus + "/dos/a.flac"); QFile::remove(mus + "/uno/a.mp3");
    e.start(); e.wait();
    comprobar(b.idDeRuta(mus + "/dos/a.flac") == id && b.idsDeLista(l).size() == 2, "un archivo movido conserva su lugar en las listas");
    comprobar(b.total() == n - 1, "quita los borrados");
    QDir().rename(mus, t.filePath("desmontado")); e.start(); e.wait();
    comprobar(b.total() == n - 1, "si el disco no está montado no borra nada");
    const QString mala = t.filePath("mala.db"); { QFile f(mala); f.open(QIODevice::WriteOnly); f.write(QByteArray("basura").repeated(2000)); }
    comprobar(Biblioteca::repararSiHaceFalta(mala), "detecta y aparta una base dañada"); { Biblioteca c(mala); comprobar(c.total() == 0, "y empieza una nueva"); }
}

static Pista ficha(qint64 id, const QString &artista, const QString &album, int n, const QString &titulo, const QString &carpeta, const QString &formato = "flac", qint64 ms = 200000, qint64 tasa = 900000) {
    Pista p; p.id = id; p.artista = p.albumArtista = artista; p.album = album; p.numero = n; p.titulo = titulo; p.formato = formato; p.duracionMs = ms + n * 1000; p.tasa = tasa; p.bits = formato == "flac" ? 16 : 0; p.frecuencia = 44100; p.canales = 2;
    p.tamano = p.duracionMs * tasa / 8000; p.ruta = QString("/m/%1/%2 %3.%4").arg(carpeta).arg(n, 2, 10, QChar('0')).arg(titulo, formato); return p;
}
static void duplicados() {
    std::printf("— Duplicados\n");
    const auto igual = [](const char *a, const char *b, bool album = false) { return analizarNombre(a, album) == analizarNombre(b, album); };
    for (const auto &[a, b] : QVector<QPair<const char *, const char *>>{{"Come Together", "Come Together (Remastered 2009)"}, {"Come Together", "Come Together - 2019 Mix Remaster"}, {"Canción", "CANCION"}, {"Hola (feat. Ana)", "Hola"}, {"Hola", "Hola ft. Ana"}, {"Uno [Explicit]", "Uno"}, {"Rock & Roll", "Rock and Roll"}, {"Don't Stop", "Dont Stop"}, {"Dos (Album Version)", "Dos"}, {"Tres - Remastered", "Tres"}})
        if (!QString(b).contains("Mix")) comprobar(igual(a, b), QString("«%1» = «%2»").arg(a, b));
    for (const auto &[a, b] : QVector<QPair<const char *, const char *>>{{"Hey", "Hey (Live)"}, {"Hey", "Hey - En vivo"}, {"Hey", "Hey (Acoustic Version)"}, {"Hey", "Hey (Versión acústica)"}, {"Hey (Live in Paris)", "Hey (Live in Rome)"}, {"Hey", "Hey (Demo)"}, {"Hey", "Hey (Karaoke Version)"}, {"Hey", "Hey (Extended Mix)"}, {"Parte 1", "Parte 2"}, {"Hey (Part 1)", "Hey (Part 2)"}, {"Hey", "Hey (Taylor's Version)"}, {"Hey", "Hey (Instrumental)"}, {"Live Forever", "Live Forever (Live)"}, {"Hey", "Hey (DJ X Remix)"}, {"Hey", "Hey [MTV Unplugged]"}})
        comprobar(!igual(a, b), QString("«%1» ≠ «%2»").arg(a, b));
    comprobar(analizarNombre("Live Forever", false).versiones.isEmpty() && analizarNombre("Live and Let Die", false).versiones.isEmpty(), "«Live Forever» no es una versión en vivo");
    for (const char *x : {"Abbey Road (Super Deluxe Edition)", "Abbey Road [Deluxe]", "Abbey Road (50th Anniversary Edition)", "Abbey Road - Extended Edition", "Abbey Road Deluxe Edition", "Abbey Road (Special Edition) [FLAC]", "Abbey Road (1969)", "Abbey Road (Edición especial)", "Abbey Road (Remastered 2009)", "ABBEY ROAD (Deluxe) (Remastered)"})
        comprobar(igual("Abbey Road", x, true), QString("álbum «%1» = «Abbey Road»").arg(x));
    for (const char *x : {"Live at Abbey Road", "Abbey Road (Live)", "Abbey Road (Acoustic)", "Abbey Road Sessions", "Abbey Road 2", "Abbey Road (Remixes)"}) comprobar(!igual("Abbey Road", x, true), QString("álbum «%1» ≠ «Abbey Road»").arg(x));
    comprobar(analizarNombre("X (Super Deluxe Edition)", true).edicion > analizarNombre("X (Special Edition)", true).edicion && analizarNombre("X (Special Edition)", true).edicion > analizarNombre("X (Remastered)", true).edicion, "orden de las ediciones");
    comprobar(claveArtista("The Beatles") == claveArtista("beatles") && claveArtista("Beatles, The") == claveArtista("Beatles") && claveArtista("Simon & Garfunkel") == claveArtista("Simon and Garfunkel") && claveArtista("Café Tacvba feat. X") == claveArtista("Cafe Tacvba"), "nombres de artista");

    QVector<Pista> v; qint64 id = 0;
    const QStringList t{"Uno", "Dos", "Tres", "Cuatro", "Cinco"};
    for (int i = 0; i < 5; ++i) v << ficha(++id, "Banda", "Disco", i + 1, t[i], "Banda/Disco");                                  // 1-5 normal
    for (int i = 0; i < 5; ++i) v << ficha(++id, "Banda", "Disco (Deluxe Edition)", i + 1, t[i], "Banda/Disco Deluxe");          // 6-12 de lujo
    for (int i = 0; i < 2; ++i) v << ficha(++id, "Banda", "Disco (Deluxe Edition)", i + 6, QString("Extra %1").arg(i), "Banda/Disco Deluxe");
    for (int i = 0; i < 5; ++i) v << ficha(++id, "Banda", "Live at Disco", i + 1, t[i], "Banda/En vivo");                       // 13-17 en vivo
    for (int i = 0; i < 4; ++i) v << ficha(++id, "Otra", "Calidad", i + 1, t[i], "Otra/mp3", "mp3", 200000, 320000);           // 18-21
    for (int i = 0; i < 4; ++i) v << ficha(++id, "Otra", "Calidad", i + 1, t[i], "Otra/flac");                                  // 22-25
    v << ficha(++id, "Sola", "Album", 1, "Repetida", "Sola/a", "mp3", 200000, 128000); v << ficha(++id, "Sola", "Album", 1, "Repetida", "Descargas", "mp3", 200500, 320000); // 26, 27
    v << ficha(++id, "Sola", "Album", 2, "Repetida (Live)", "Sola/b"); v << ficha(++id, "Sola", "Grandes éxitos", 1, "Repetida", "Sola/c");                                  // 28, 29
    v << ficha(++id, "Sola", "Inter", 1, "Intro", "Sola/i"); v << ficha(++id, "Sola", "Inter", 5, "Intro", "Sola/i");                                                    // 30, 31
    v << ficha(++id, "The Zeta", "Z", 1, "A", "z1"); v << ficha(++id, "Zeta", "Y", 1, "B", "z2"); v << ficha(++id, "Soda Stereo", "C", 1, "C", "s1"); v << ficha(++id, "Soda Estereo", "D", 1, "D", "s2");
    for (int c = 1; c <= 2; ++c) for (int i = 0; i < 4; ++i) { Pista p = ficha(++id, "Doble", "Dos Discos", i + 1, QString("T%1%2").arg(c).arg(i), QString("Doble/CD%1").arg(c)); p.disco = c; v << p; }
    const auto a = analizarDuplicados(v, {}, {});
    const auto de = [&](const QVector<GrupoDuplicado> &g, const QString &n) { for (const auto &x : g) if (x.artista == n || x.nombre == n) return x; return GrupoDuplicado{}; };
    const auto banda = de(a.albumes, "Banda"), otra = de(a.albumes, "Otra");
    comprobar(a.albumes.size() == 2, QString("álbumes repetidos: %1").arg(a.albumes.size()));
    comprobar(banda.copias.size() == 2 && banda.copias[0].titulo.contains("Deluxe") && banda.copias[0].canciones == 7 && banda.seguro, "recomienda la edición de lujo y deja por fuera la versión en vivo");
    comprobar(otra.copias.size() == 2 && otra.copias[0].formato.contains("FLAC") && otra.seguro, "recomienda la copia sin pérdida: " + (otra.copias.isEmpty() ? QString() : otra.copias[0].formato));
    comprobar(a.canciones.size() == 1 && a.canciones[0].copias[0].ids[0] == 27 && a.canciones[0].copias[1].ids[0] == 26, QString("canciones repetidas: %1 (ni en vivo, ni de otro álbum, ni dos «Intro» del mismo disco)").arg(a.canciones.size()));
    comprobar(a.artistas.size() == 2, QString("artistas repetidos: %1 (The Zeta y Zeta, Soda Stereo y Soda Estereo)").arg(a.artistas.size()));
    comprobar(!a.ids.contains(13) && a.ids.contains(1) && a.ids.contains(6), "resalta solo lo repetido");
    const auto b = analizarDuplicados(v, {}, {true, true});
    const auto rep = de(b.canciones, "Repetida");
    comprobar(rep.copias.size() == 3 && !rep.seguro && !rep.aviso.isEmpty(), "con otros álbumes: avisa que uno quedaría incompleto");
    comprobar(analizarDuplicados(v, {banda.firma}, {}).albumes.size() == 1, "respeta «no son duplicados»");
    { // Borrar canciones sueltas actualiza el conteo al instante y da lo mismo que volver a empezar
        const auto igualQue = [&](QSet<qint64> fuera, const QString &q, int al, int ca) {
            auto p = a; QVector<Pista> quedan; for (const auto &x : v) if (!fuera.contains(x.id)) quedan << x;
            podarAnalisis(p, fuera, [&](const QVector<qint64> &ids) { QVector<Pista> r; for (qint64 i : ids) for (const auto &x : quedan) if (x.id == i) r << x; return r; }, {}, {});
            const auto n = analizarDuplicados(quedan, {}, {});
            comprobar(p.albumes.size() == al && p.canciones.size() == ca && p.total() == n.total() && p.repetidas() == n.repetidas() && p.repetidas() < a.repetidas() && p.ids == n.ids && p.claveAlbumes == n.claveAlbumes && p.nombresArtistas == n.nombresArtistas, QString("%1: %6 repetidas de %7; %2 álbumes, %3 canciones (de nuevo: %4, %5)").arg(q).arg(p.albumes.size()).arg(p.canciones.size()).arg(n.albumes.size()).arg(n.canciones.size()).arg(p.repetidas()).arg(a.repetidas()));
        };
        igualQue({1}, "borrar una canción de un álbum", 2, 1);
        igualQue({1, 2, 3}, "el álbum queda con dos canciones: pasan a compararse sueltas", 1, 3);
        igualQue({1, 2, 3, 4, 5}, "borrar una copia entera", 1, 1);
        igualQue({26}, "resolver una canción", 2, 0);
        igualQue({18, 19, 20, 21, 26, 1, 2, 3, 4, 5}, "borrar todo lo sobrante", 0, 0);
    }
    // De lujo en menor calidad: se recomienda por edición, pero no se marca como segura.
    QVector<Pista> w; id = 0;
    for (int i = 0; i < 4; ++i) w << ficha(++id, "B", "D", i + 1, t[i], "B/D");
    for (int i = 0; i < 5; ++i) w << ficha(++id, "B", "D (Special Edition)", i + 1, t[i], "B/DS", "mp3", 200000, 192000);
    const auto c = analizarDuplicados(w, {}, {});
    comprobar(c.albumes.size() == 1 && c.albumes[0].copias[0].titulo.contains("Special") && !c.albumes[0].seguro && c.albumes[0].aviso.contains("calidad"), "edición especial con menor calidad: recomienda y advierte");
    // Una «de lujo» incompleta no reemplaza a la normal
    QVector<Pista> x; id = 0;
    for (int i = 0; i < 5; ++i) x << ficha(++id, "B", "D", i + 1, t[i], "B/D");
    for (int i = 0; i < 3; ++i) x << ficha(++id, "B", "D (Deluxe)", i + 1, t[i], "B/DL");
    const auto d = analizarDuplicados(x, {}, {});
    comprobar(d.albumes.size() == 1 && !d.albumes[0].copias[0].titulo.contains("Deluxe"), "una edición de lujo incompleta no gana");
    const auto e = emparejar(v.mid(0, 5), v.mid(5, 7));
    int ambos = 0, solos = 0; for (const auto &[l, r] : e) (l && r ? ambos : solos)++;
    comprobar(ambos == 5 && solos == 2, "empareja las canciones de dos copias");
    // Tamaño real
    QVector<Pista> g; id = 0;
    for (int ar = 0; ar < 3000; ++ar) for (int al = 0; al < 4; ++al) for (int n = 1; n <= 10; ++n) g << ficha(++id, QString("Artista %1%2").arg(QChar('a' + ar % 26)).arg(ar), QString("Álbum %1").arg(al), n, QString("Tema %1").arg(n), QString("%1/%2").arg(ar).arg(al));
    for (int i = 0; i < 400; ++i) { Pista p = g[i * 10]; for (int n = 0; n < 10; ++n) { Pista q = g[i * 10 + n]; q.id = ++id; q.ruta = "/otra/" + q.ruta; g << q; } }
    QElapsedTimer cr; cr.start(); const auto h = analizarDuplicados(g, {}, {});
    comprobar(h.albumes.size() == 400, QString("124 mil canciones: %1 álbumes repetidos en %2 ms").arg(h.albumes.size()).arg(cr.elapsed())); std::printf("  124 mil canciones analizadas en %lld ms\n", static_cast<long long>(cr.elapsed()));
}

static void gestion(const QString &) {
    std::printf("— Borrar, organizar y avisar al celular\n");
    QTemporaryDir t; const QString db = t.filePath("b.db"), m = t.filePath("Música");
    qputenv("XDG_DATA_HOME", QFile::encodeName(t.filePath("datos"))); QDir().mkpath(t.filePath("datos"));
    int hz = 300;
    const auto crear = [&](const QString &r, const QStringList &et) { QDir().mkpath(QFileInfo(m + "/" + r).absolutePath()); QStringList a{"-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", QString("sine=frequency=%1:duration=3").arg(hz += 7)}; for (const auto &x : et) a << "-metadata" << x; QProcess::execute("ffmpeg", a << m + "/" + r); };
    const auto poner = [&](const QString &r, const QByteArray &b) { QFile f(m + "/" + r); f.open(QIODevice::WriteOnly); f.write(b); };
    const auto contar = [&] { int n = 0; QDirIterator i(m, QDir::Files, QDirIterator::Subdirectories); while (i.hasNext()) { i.next(); ++n; } return n; };
    for (int i = 1; i <= 3; ++i) { crear(QString("a/normal/%1.flac").arg(i), {QString("title=Tema %1").arg(i), "artist=Banda", "album=Disco", QString("track=%1").arg(i), "date=1999"}); crear(QString("a/lujo/%1.flac").arg(i), {QString("title=Tema %1").arg(i), "artist=Banda", "album=Disco (Deluxe Edition)", QString("track=%1").arg(i), "date=1999"}); }
    crear("a/lujo/4.flac", {"title=Extra", "artist=Banda", "album=Disco (Deluxe Edition)", "track=4", "date=1999"});
    poner("a/normal/cover.jpg", "foto"); poner("a/normal/1.lrc", "letra"); poner("a/lujo/notas.docx", "importante");
    crear("fotos/x.mp3", {"title=Suelta", "artist=Otra"}); for (int i = 0; i < 20; ++i) poner(QString("fotos/IMG_%1.jpg").arg(i), "foto");
    { Biblioteca b(db); b.agregarCarpeta(m); }
    Explorador ex(db); ex.start(); ex.wait();
    Biblioteca b(db);
    const auto de = [&](const QString &r) { return b.idDeRuta(m + "/" + r); };
    const qint64 n1 = de("a/normal/1.flac"), n2 = de("a/normal/2.flac"), n3 = de("a/normal/3.flac"), l1 = de("a/lujo/1.flac"), l2 = de("a/lujo/2.flac"), l3 = de("a/lujo/3.flac"), fo = de("fotos/x.mp3");
    const QString ident = b.identidad(); comprobar(ident.size() == 32 && b.identidad() == ident, "la biblioteca tiene identidad propia y estable");
    const auto an = analizarDuplicados(b.todas(), b.ignorados(), {});
    comprobar(an.albumes.size() == 1 && an.albumes[0].copias[0].titulo.contains("Deluxe") && an.albumes[0].seguro, "detecta el álbum repetido en archivos reales");
    const qint64 lista = b.crearLista("Mía"); b.agregarALista(lista, {n1, fo, n2});
    Borrador bo(db, nullptr); ResultadoBorrado r; QObject::connect(&bo, &Borrador::terminado, &bo, [&](const ResultadoBorrado &x) { r = x; }, Qt::DirectConnection);
    const auto borrar = [&](const PedidoBorrado &p) { r = {}; bo.empezar(p); bo.wait(); };
    // Protecciones
    poner("a/normal/2.flac.tmp", "x"); const QByteArray orig = [&] { QFile f(m + "/a/normal/2.flac"); f.open(QIODevice::ReadOnly); return f.readAll(); }();
    { QFile f(m + "/a/normal/2.flac"); f.open(QIODevice::Append); f.write("zz"); } borrar({{n2}, {}, true});
    comprobar(r.borradas.isEmpty() && r.errores.size() == 1 && QFile::exists(m + "/a/normal/2.flac"), "no borra un archivo que cambió: " + r.errores.value(0).section(": ", 1));
    poner("a/normal/2.flac", orig); QFile::remove(m + "/a/normal/2.flac.tmp");
    QFile::rename(m + "/a/lujo/1.flac", m + "/a/lujo/oculta"); borrar({{n1}, {{n1, l1}}, true}); comprobar(r.borradas.isEmpty() && QFile::exists(m + "/a/normal/1.flac"), "no borra si falta la copia que se conserva: " + r.errores.value(0).section(": ", 1)); QFile::rename(m + "/a/lujo/oculta", m + "/a/lujo/1.flac");
    borrar({{n1, l1}, {{n1, l1}}, true}); comprobar(!r.borradas.contains(n1), "no borra las dos copias a la vez"); // l1 no tenía pareja: se borra sola
    comprobar(r.borradas == QVector<qint64>{l1}, "la otra sí se pidió borrar");
    // A la papelera, con reemplazo
    borrar({{n2, n3}, {{n2, l2}, {n3, l3}}, false});
    comprobar(r.borradas.size() == 2 && r.errores.isEmpty() && !QFile::exists(m + "/a/normal/2.flac") && QDir(t.filePath("datos/Trash/files")).entryList(QDir::Files).contains("2.flac"), "mueve a la papelera y se puede recuperar");
    comprobar(b.idsDeLista(lista) == QVector<qint64>({n1, fo, l2}), "en las listas, la copia conservada ocupa el lugar de la borrada");
    borrar({{n1}, {}, true});
    comprobar(r.borradas.size() == 1 && !QDir(m + "/a/normal").exists() && QDir(m + "/a/lujo").exists(), "retira la carpeta que quedó sin música, con su carátula y su letra");
    borrar({{fo}, {}, true}); comprobar(r.borradas.size() == 1 && QDir(m + "/fotos").entryList(QDir::Files).size() == 20, "no toca una carpeta con fotos");
    borrar({{l2, l3, de("a/lujo/4.flac")}, {}, true}); comprobar(r.borradas.size() == 3 && QFile::exists(m + "/a/lujo/notas.docx"), "no toca otros documentos");
    comprobar(QDir(m).exists(), "la carpeta principal nunca se borra");
    const auto av = b.borradasDesde(0, 100); comprobar(av.size() == 8 && av[0].id == l1 && av[1].id == n2 && av[1].titulo == "Tema 2" && b.borradasDesde(av[7].n, 10).isEmpty(), QString("quedan %1 avisos para el celular").arg(av.size()));
    // Cierre inesperado a mitad de un borrado
    crear("c/1.flac", {"title=C1", "artist=C"}); crear("c/2.flac", {"title=C2", "artist=C"}); ex.start(); ex.wait();
    const Pista c1 = b.pista(de("c/1.flac")), c2 = b.pista(de("c/2.flac")); b.anunciarBorrado(c1, 0); b.anunciarBorrado(c2, 0); QFile::remove(c1.ruta); b.conciliarBorrados();
    comprobar(!b.pista(c1.id).id && b.pista(c2.id).id && b.borradasDesde(av[7].n, 10).size() == 1, "un cierre a mitad de camino se resuelve al abrir");

    // Organizar con Ganizor
    if (Organizador::programa().isEmpty()) { comprobar(false, "falta ganizor"); return; }
    for (int i = 1; i <= 3; ++i) crear(QString("bajadas/SODA - dynamo [320]/%1 x.mp3").arg(i), {QString("title=Amanecer %1").arg(QChar(96 + i)), "artist=Soda", "album=Dynamo", QString("track=%1").arg(i), "date=1992"});
    crear("bajadas/ñ raro/sin nada.mp3", {}); ex.start(); ex.wait();
    const int antes = contar(); const qint64 s1 = de("bajadas/SODA - dynamo [320]/1 x.mp3"); b.agregarALista(lista, {s1});
    Organizador og; PlanOrganizar pl; QString err; QVector<QPair<QString, QString>> mov; int fin = 0;
    QObject::connect(&og, &Organizador::simulado, &og, [&](const PlanOrganizar &p) { pl = p; ++fin; }); QObject::connect(&og, &Organizador::fallo, &og, [&](const QString &e) { err = e; ++fin; }); QObject::connect(&og, &Organizador::aplicado, &og, [&](const auto &x, const QString &, bool) { mov = x; ++fin; });
    og.simular(m, {}); esperar(20000, [&] { return fin == 1; }); comprobar(err.isEmpty() && pl.porMover > 0 && contar() == antes, QString("vista previa: %1 por mover, nada cambió %2").arg(pl.porMover).arg(err));
    og.aplicar(m, {}); esperar(20000, [&] { return fin == 2; }); const int n = b.cambiarRutas(mov);
    for (const auto &[de_, a_] : mov) if (qEnvironmentVariableIsSet("DETALLE")) std::printf("    %s → %s\n", qPrintable(de_.mid(m.size())), qPrintable(a_.mid(m.size())));
    comprobar(QFile::exists(m + "/Soda/Dynamo (1992)/01 - Amanecer a.mp3") && n >= 3 && b.idDeRuta(m + "/Soda/Dynamo (1992)/01 - Amanecer a.mp3") == s1, QString("organiza y cada canción conserva su identidad (%1)").arg(n));
    const int total = b.total(); ex.start(); ex.wait(); comprobar(b.total() == total && b.pista(s1).id == s1, "una exploración posterior no encuentra nada raro");
    comprobar(contar() == antes, QString("no se perdió ningún archivo: %1").arg(contar()));
    mov.clear(); og.deshacer(); esperar(20000, [&] { return fin == 3; }); b.cambiarRutas(mov);
    comprobar(QFile::exists(m + "/bajadas/SODA - dynamo [320]/1 x.mp3") && de("bajadas/SODA - dynamo [320]/1 x.mp3") == s1, "deshacer devuelve todo a su sitio");
    og.simular("/usr", {}); esperar(20000, [&] { return fin == 4; }); comprobar(!err.isEmpty(), "se niega a organizar carpetas del sistema: " + err);
}

static void nombres() {
    std::printf("— Corregir nombres con Namizor\n");
    if (Corrector::programa().isEmpty()) { comprobar(false, "falta namizor"); return; }
    QTemporaryDir t; const QString db = t.filePath("b.db"), m = t.filePath("Música");
    qputenv("XDG_DATA_HOME", QFile::encodeName(t.filePath("datos"))); QDir().mkpath(t.filePath("datos"));
    // Una biblioteca de una versión anterior, sin la columna de colaboradores
    { Biblioteca b(db); QSqlQuery q(b.base()); comprobar(q.exec("ALTER TABLE pistas DROP COLUMN colaboradores"), "prepara una biblioteca antigua"); }
    int hz = 300;
    const auto crear = [&](const QString &r, const QStringList &et) { QDir().mkpath(QFileInfo(m + "/" + r).absolutePath()); QStringList a{"-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", QString("sine=frequency=%1:duration=2").arg(hz += 7)}; for (const auto &x : et) a << "-metadata" << x; if (r.endsWith("aiff")) a << "-write_id3v2" << "1"; QProcess::execute("ffmpeg", a << m + "/" + r); };
    for (int i = 1; i <= 4; ++i) crear(QString("Calvin Harris/Motion (2014)/0%1 - Tema %1.mp3").arg(i), {QString("title=Tema %1").arg(i), "artist=Calvin Harris", "album=Motion", QString("track=%1").arg(i), "date=2014"});
    const QStringList ext{"mp3", "flac", "m4a", "ogg", "opus", "wav", "wma", "aiff"};
    for (const QString &e : ext) crear("bajadas/" + e + "." + e, {"title=Tema en " + e + " (feat. Young Thug)", "artist=Calvin Harris ft. Dua Lipa"});
    crear("duo/1.mp3", {"title=Dos", "artist=Nora & Lino"});
    { Biblioteca b(db); b.agregarCarpeta(m); }
    Explorador ex(db); ex.start(); ex.wait();
    Biblioteca b(db);
    const int total = b.total(); const qint64 id = b.idDeRuta(m + "/bajadas/mp3.mp3"), lista = b.crearLista("Mía"); b.agregarALista(lista, {id});
    comprobar(total == 13 && id && b.artistas().size() == 3, QString("antes hay %1 artistas").arg(b.artistas().size()));
    Corrector co; PlanCorregir pl; QString err, res; QVector<QPair<QString, QString>> mov; int fin = 0;
    QObject::connect(&co, &Corrector::simulado, &co, [&](const PlanCorregir &p) { pl = p; ++fin; }); QObject::connect(&co, &Corrector::fallo, &co, [&](const QString &e) { err = e; ++fin; }); QObject::connect(&co, &Corrector::aplicado, &co, [&](const auto &x, const QString &r, bool) { mov = x; res = r; ++fin; });
    const auto paso = [&](auto f) { const int n = fin; mov.clear(); f(); esperar(30000, [&] { return fin > n; }); };
    paso([&] { co.simular(m, {}); });
    comprobar(err.isEmpty() && pl.canciones == 13 && pl.porCorregir == 9 && pl.porMover == 9 && pl.artistasAntes == 3 && pl.artistasDespues == 2 && QFile::exists(m + "/bajadas/mp3.mp3"), QString("vista previa: %1 canciones, %2 por corregir, %3 por mover, %4 → %5 artistas %6").arg(pl.canciones).arg(pl.porCorregir).arg(pl.porMover).arg(pl.artistasAntes).arg(pl.artistasDespues).arg(err));
    comprobar(pl.nombres.size() == 2 && pl.nombres[0].estado == "por decidir" && pl.nombres[0].decidir == "Nora & Lino" && pl.nombres[1].colaboradores == "Dua Lipa" && pl.nombres[1].canciones == 8, "separa a los colaboradores y pide decidir lo dudoso");
    comprobar(Corrector::decidir(Corrector::Separar, {"Nora & Lino"}), "guarda una decisión"); paso([&] { co.simular(m, {}); });
    comprobar(pl.nombres.size() == 2 && pl.nombres[0].estado != "por decidir" && pl.nombres[1].artista == "Nora", "la decisión se aplica en la siguiente vista previa");
    paso([&] { co.aplicar(m, {}); }); b.cambiarRutas(mov); ex.start(); ex.wait();
    const Pista p = b.pista(id);
    comprobar(b.total() == total && p.ruta == m + "/Calvin Harris/Canciones sueltas/Tema en mp3.mp3" && p.titulo == "Tema en mp3" && p.artista == "Calvin Harris" && b.idsDeLista(lista) == QVector<qint64>{id}, "corrige y cada canción conserva su identidad y su lista: " + p.ruta.mid(m.size()));
    comprobar(p.colaboradores == "Dua Lipa; Young Thug" && artistaCompleto(p) == "Calvin Harris con Dua Lipa, Young Thug", "lee a los colaboradores: " + p.colaboradores);
    for (const QString &e : ext) { const Pista x = b.pista(b.idDeRuta(m + "/Calvin Harris/Canciones sueltas/Tema en " + e + "." + e)); comprobar(x.artista == "Calvin Harris" && x.colaboradores == "Dua Lipa; Young Thug", e + ": guarda y lee a los colaboradores: " + x.artista + " / " + x.colaboradores); }
    comprobar(b.ids("dua lipa", Biblioteca::PorArtista).size() == 8 && b.artistas().size() == 2, QString("la búsqueda encuentra por colaborador y quedan %1 artistas").arg(b.artistas().size()));
    paso([&] { co.simular(m, {}); }); comprobar(pl.porCorregir == 0 && pl.porMover == 0, "repetir no cambia nada");
    paso([&] { co.deshacer(); }); b.cambiarRutas(mov); ex.start(); ex.wait();
    const Pista q = b.pista(id); comprobar(q.ruta == m + "/bajadas/mp3.mp3" && q.artista == "Calvin Harris ft. Dua Lipa" && q.colaboradores.isEmpty() && b.artistas().size() == 3, "deshacer devuelve todo: " + q.artista);
    paso([&] { co.aplicar(m, {false, false}); }); comprobar(mov.isEmpty() && QFile::exists(m + "/bajadas/mp3.mp3") && Biblioteca::leerArchivo(m + "/bajadas/mp3.mp3").artista == "Calvin Harris", "solo metadatos: no mueve nada. " + res);
    err.clear(); paso([&] { co.simular("/usr", {}); }); comprobar(!err.isEmpty(), "se niega a tocar carpetas del sistema: " + err);
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QString c = argc > 1 ? argv[1] : "/tmp/formatos", cual = argc > 2 ? argv[2] : "";
    if (cual.isEmpty() || cual == "formatos") formatos(c);
    if (cual.isEmpty() || cual == "danados") danados(c);
    if (cual.isEmpty() || cual == "senal") senal();
    if (cual.isEmpty() || cual == "biblioteca") biblioteca(c);
    if (cual.isEmpty() || cual == "duplicados") duplicados();
    if (cual.isEmpty() || cual == "gestion") gestion(c);
    if (cual.isEmpty() || cual == "nombres") nombres();
    if (cual.isEmpty() || cual == "motor") motor(c);
    if (cual.isEmpty() || cual == "maltrato") maltrato(c);
    std::printf("\n%d comprobaciones correctas, %d fallas\n", g_bien, g_mal);
    return g_mal ? 1 : 0;
}
