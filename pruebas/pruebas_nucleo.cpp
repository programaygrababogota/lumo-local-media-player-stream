// SPDX-License-Identifier: GPL-3.0-or-later
// Pruebas automáticas del núcleo: formatos, archivos dañados, ecualizador, 7.1, continuidad y servidor de sonido.
#include "biblioteca.h"
#include "borrado.h"
#include "cable.h"
#include "duplicados.h"
#include "organizador.h"
#include "portadas.h"
#include "sugerencias.h"
#include "usb.h"
#include "corrector.h"
#include "decodificador.h"
#include "motor.h"
#include "registro.h"
#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMimeDatabase>
#include <QStandardPaths>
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

static void congelado(const QString &carpeta) {
    std::printf("— Servidor de sonido congelado\n");
    const auto servidor = [](const char *s) { return QProcess::execute("pkill", {s, "-x", "pipewire-pulse|pulseaudio"}) == 0; };
    if (!servidor("-0")) { std::printf("  (sin servidor de sonido, se omite)\n"); return; }
    { Motor m; qint64 ultima = 0; int errores = 0, vuelve = 0;
      QObject::connect(&m, &Motor::pistaIniciada, &m, [&](qint64 f, const InfoAudio &) { ultima = f; });
      QObject::connect(&m, &Motor::errorSalida, &m, [&] { ++errores; }); QObject::connect(&m, &Motor::salidaRecuperada, &m, [&] { ++vuelve; });
      m.reproducir(carpeta + "/a.flac", 1); esperar(4000, [&] { return ultima == 1; }); esperar(300);
      servidor("-STOP"); m.reproducir(carpeta + "/a.mp3", 2); esperar(9000, [&] { return errores > 0; }); comprobar(errores == 1, "avisa que el sonido no responde, una sola vez");
      servidor("-CONT"); esperar(20000, [&] { return ultima == 2; }); esperar(500); comprobar(ultima == 2 && m.posicionMs() > 100 && vuelve, "cuando vuelve, sigue con la canción pedida");
      servidor("-STOP"); m.buscar(50); esperar(200); }
    QElapsedTimer t; t.start(); { Motor m; m.reproducir(carpeta + "/a.flac", 3); esperar(300); } const auto ms = t.elapsed(); servidor("-CONT");
    comprobar(ms < 9000, QString("aun congelado, el programa se puede cerrar: %1 ms").arg(ms));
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

static void cable() {
    std::printf("— Celular por cable\n");
    { // qué se reconoce como ya copiado
        QVector<Pista> v; qint64 id = 0;
        for (int i = 1; i <= 4; ++i) v << ficha(++id, "Banda", "Disco", i, QString("Tema %1").arg(i), "Banda/Disco");                 // 1-4
        v << ficha(++id, "Banda", "Grandes éxitos", 1, "Tema 1", "Banda/Exitos");                                                  // 5 otra edición, misma duración
        v << ficha(++id, "Banda", "Disco", 1, "Tema 1 (En vivo)", "Banda/Vivo");                                                    // 6
        v << ficha(++id, "Ana & Beto", "Dúo", 1, "Juntos", "Ana/Duo"); v << ficha(++id, "Café Tacvba", "Re", 1, "El Baile (feat. X)", "Cafe/Re"); // 7, 8
        const auto de = [](const QString &t, const QString &a, const QString &al, const QString &f, qint64 tam, qint64 ms, int n = 0) { ArchivoCelular x; x.titulo = t; x.artista = a; x.album = al; x.archivo = f; x.tamano = tam; x.duracionMs = ms; x.numero = n; return x; };
        const auto r = reconocer(v, {de("Tema 2", "Banda", "Disco", "02 Tema 2.flac", v[1].tamano, v[1].duracionMs, 2),   // copia exacta
            de("TEMA 3", "banda", "disco", "t3.mp3", 5000000, v[2].duracionMs + 900, 3),                                   // convertida a otro formato
            de("pista rara", "<unknown>", "Music", "04 Tema 4.flac", 1234, v[3].duracionMs, 0),                              // sin etiquetas, mismo nombre de archivo
            de("Tema 1", "Banda", "Grandes éxitos", "x.mp3", 1, v[4].duracionMs, 1), de("Tema 1", "Banda", "Disco", "y.mp3", 1, v[0].duracionMs, 1),
            de("Tema 1", "Banda", "Disco", "otra vez.mp3", 1, v[0].duracionMs, 1),                                          // repetida en el celular
            de("El baile", "Cafe Tacvba", "RE", "z.ogg", 9, v[7].duracionMs), de("Juntos", "Ana y Beto", "", "q.ogg", 9, v[6].duracionMs + 500),
            de("Tema 2", "Banda", "", "larga.mp3", 9, v[1].duracionMs + 60000), de("Tema 2", "Otra gente", "Otro", "w.mp3", 9, v[1].duracionMs), de("Ajena", "Nadie", "Nada", "a.mp3", 77, 1000), de("", "", "", "", 0, 0)});
        const QVector<qint64> e{2, 3, 4, 5, 1, 0, 8, 7, 0, 0, 0, 0};
        QStringList o; for (qint64 x : r) o << QString::number(x);
        comprobar(r == e, "reconoce copias exactas, convertidas, sin etiquetas y con otra escritura; no confunde las demás: " + o.join(' '));
        comprobar(!r.contains(6), "la versión en vivo no se da por copiada");
        QVector<Pista> g; id = 0; for (int i = 0; i < 60000; ++i) g << ficha(++id, QString("Artista %1").arg(i / 100), QString("Álbum %1").arg(i / 10), i % 10 + 1, QString("Tema %1").arg(i), "g");
        QVector<ArchivoCelular> l; for (int i = 0; i < 4000; ++i) l << de(g[i * 7].titulo, g[i * 7].artista, g[i * 7].album, "f.mp3", 1, g[i * 7].duracionMs);
        QElapsedTimer t; t.start(); const auto q = reconocer(g, l); int bien = 0; for (int i = 0; i < 4000; ++i) bien += q[i] == g[i * 7].id;
        comprobar(bien == 4000, QString("4000 archivos contra 60 mil canciones: %1 bien en %2 ms").arg(bien).arg(t.elapsed())); std::printf("  reconocer 4000 entre 60 mil: %lld ms\n", static_cast<long long>(t.elapsed()));
    }
    QTemporaryDir t; const QString db = t.filePath("b.db"), m = t.filePath("Música"), cel = t.filePath("celular"); QDir().mkpath(m); QDir().mkpath(cel + "/Music/lumo/ABBA");
    const auto crear = [&](const QString &f, const QStringList &et, const QStringList &ex = {}) { QStringList a{"-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", "sine=frequency=440:duration=4"}; for (const auto &x : et) a << "-metadata" << x; QProcess::execute("ffmpeg", a + ex + QStringList{m + "/" + f}); };
    crear("a.flac", {"title=Uno: el \"primero\"?", "artist=Abba", "album=Disco/Uno", "track=1"}); crear("b.mp3", {"title=Dos", "artist=Abba", "album=Disco/Uno", "track=2"}); crear("c.wv", {"title=Tres", "artist=Ñandú.", "album=Otro", "track=3", "disc=2"}, {"-c:a", "wavpack"});
    { Biblioteca b(db); b.agregarCarpeta(m); } Explorador ex(db); ex.start(); ex.wait(); Biblioteca b(db); const auto ids = b.ids({}, Biblioteca::PorArtista);
    Copiador co(db, nullptr); ResultadoCopia r; QObject::connect(&co, &Copiador::terminado, &co, [&](const ResultadoCopia &x) { r = x; }, Qt::DirectConnection);
    const auto arbol = [&](const QString &raiz) { QStringList l; QDirIterator i(raiz, QDir::Files, QDirIterator::Subdirectories); while (i.hasNext()) l << i.next().mid(raiz.size() + 1); l.sort(); return l; };
    const auto probar = [&](const Celular &c, const QString &raiz, const QString &como) {
        r = {}; co.empezar(c, ids); co.wait();
        const auto l = arbol(raiz);
        comprobar(r.copiadas == 3 && r.errores.isEmpty() && l == QStringList({"Music/lumo/ABBA/Disco_Uno/01 Uno_ el _primero__.flac", "Music/lumo/ABBA/Disco_Uno/02 Dos.mp3", QString::fromUtf8("Music/lumo/Ñandú/Otro/2-03 Tres.flac")}), como + ": copia, convierte lo que el celular no lee y usa las carpetas que ya existen: " + l.join(" | ") + " " + r.errores.join("; "));
        bool igual = false; for (const Pista &p : b.pistas(ids)) if (p.titulo == "Dos") { QFile x(p.ruta), y(raiz + "/Music/lumo/ABBA/Disco_Uno/02 Dos.mp3"); igual = x.open(QIODevice::ReadOnly) && y.open(QIODevice::ReadOnly) && x.readAll() == y.readAll(); }
        comprobar(igual, como + ": el archivo llega idéntico");
        r = {}; co.empezar(c, ids); co.wait(); comprobar(r.copiadas == 0 && r.estaban == 3, como + ": repetir no copia nada");
        { QFile f(raiz + "/Music/lumo/ABBA/Disco_Uno/02 Dos.mp3"); f.open(QIODevice::Append); f.write("x"); } r = {}; co.empezar(c, ids); co.wait(); comprobar(r.copiadas == 0 && r.distintas == 1, como + ": no reemplaza una versión distinta");
    };
    probar({Celular::Carpeta, "Prueba", "", cel, -1, false}, cel, "carpeta montada");
    r = {}; co.empezar({Celular::Carpeta, "Prueba", "", t.filePath("no existe"), -1, false}, ids); co.wait(); comprobar(r.copiadas == 0 && !r.errores.isEmpty() && r.detenida, "celular desconectado: se detiene y lo explica: " + r.errores.value(0).section(": ", 1));
    // Con el servicio de KDE simulado (pruebas/servicio_mtp), si está corriendo
    const QString sim = qEnvironmentVariable("LUMO_MTP");
    if (sim.isEmpty()) { std::printf("  (sin servicio de KDE simulado)\n"); return; }
    QDir().mkpath(sim + "/Music/lumo/ABBA");
    const auto cs = buscarCelulares();
    comprobar(cs.size() == 2 && cs[0].nombre == "Galaxy de prueba" && cs[0].almacen == "Almacenamiento interno" && cs[0].libre > 0 && cs[1].bloqueado, QString("encuentra los celulares conectados: %1").arg(cs.size()));
    if (cs.isEmpty()) return;
    probar(cs[0], sim, "servicio de KDE");
    { QFile f(sim + "/.fallar"); f.open(QIODevice::WriteOnly); } QFile::remove(sim + "/Music/lumo/ABBA/Disco_Uno/02 Dos.mp3");
    r = {}; co.empezar(cs[0], ids); co.wait(); comprobar(r.copiadas == 0 && r.errores.size() == 1 && !QFile::exists(sim + "/Music/lumo/ABBA/Disco_Uno/02 Dos.mp3"), "un envío que falla no deja un archivo a medias: " + r.errores.value(0)); QFile::remove(sim + "/.fallar");
    { QFile f(sim + "/.morir"); f.open(QIODevice::WriteOnly); } r = {}; QElapsedTimer e; e.start(); co.empezar(cs[0], ids); co.wait(); comprobar(r.copiadas == 0 && !r.errores.isEmpty() && e.elapsed() < 30000, QString("el cable se desconecta a mitad: avisa en %1 s: %2").arg(e.elapsed() / 1000).arg(r.errores.value(0)));
}

static void caratulas() {
    std::printf("— Carátulas\n");
    const auto h = [](const QString &t, const QString &a) { Hallazgo x; x.titulo = t; x.artista = a; x.nombres = QStringList{a}; return x; };
    comprobar(MusicBrainz::coincide(h("Abbey Road", "The Beatles"), "Beatles", "Abbey Road (Remastered)"), "reconoce una reedición sin «The»");
    comprobar(MusicBrainz::coincide(h("Re", "Café Tacuba"), "Cafe Tacuba", "RE") && !MusicBrainz::coincide(h("Re", "Café Tacuba"), "Tacuba", "RE"), "sin tildes sí, a medias no");
    comprobar(!MusicBrainz::coincide(h("Greatest Hits", "Queen Latifah"), "Queen", "Greatest Hits") && !MusicBrainz::coincide(h("Primero", "Banda"), "Banda", "Primero (En vivo)") && !MusicBrainz::coincide(h("Primero", "Banda"), "Banda", "Segundo"), "no confunde artistas, versiones en vivo ni otros álbumes");
    comprobar(MusicBrainz::sinEdicion("Abbey Road (Super Deluxe) [Disc 1]") == "Abbey Road" && MusicBrainz::sinEdicion("The Wall CD 2") == "The Wall" && MusicBrainz::sinEdicion("(What)") == "(What)" && MusicBrainz::sinEdicion("Vol. 3") == "Vol. 3", "quita la edición del nombre");
    if (qEnvironmentVariable("LUMO_MUSICBRAINZ").isEmpty()) { std::printf("  (sin servicio simulado)\n"); return; }
    QTemporaryDir t; const QString db = t.filePath("b.db"), m = t.filePath("Música");
    qputenv("XDG_DATA_HOME", QFile::encodeName(t.filePath("datos"))); qputenv("XDG_CACHE_HOME", QFile::encodeName(t.filePath("cache")));
    int hz = 300;
    const auto crear = [&](const QString &r, const QStringList &et) { QDir().mkpath(QFileInfo(m + "/" + r).absolutePath()); QStringList a{"-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", QString("sine=frequency=%1:duration=1").arg(hz += 7)}; for (const auto &x : et) a << "-metadata" << x; QProcess::execute("ffmpeg", a << m + "/" + r); };
    crear("uno/1.mp3", {"title=a", "artist=Banda Uno", "album=Primero"}); crear("uno/2.mp3", {"title=b", "artist=Banda Uno", "album=Primero"});
    crear("deluxe/1.flac", {"title=a", "artist=Banda Uno", "album=Primero (Deluxe Edition)"}); crear("vivo/1.mp3", {"title=a", "artist=Banda Uno", "album=Primero (En vivo)"});
    crear("nada/1.mp3", {"title=a", "artist=Banda Dos", "album=Inexistente"}); crear("varios/1.mp3", {"title=a", "artist=X", "album_artist=Varios artistas", "album=Greatest Hits"});
    crear("alias/1.mp3", {"title=a", "artist=Banda Beta", "album=Alias"}); crear("mezcla/1.mp3", {"title=a", "artist=Banda Gama", "album=Mezclado"}); crear("mezcla/2.mp3", {"title=b", "artist=Banda Gama", "album=Mezclado Dos"});
    crear("etiqueta/1.flac", {"title=a", "artist=Mal escrito", "album=Cualquiera", "MUSICBRAINZ_ALBUMID=00000009-0000-4000-8000-000000000009"}); crear("propia/1.mp3", {"title=a", "artist=Banda Uno", "album=Primero Propio"});
    QImage mia(80, 80, QImage::Format_RGB32); mia.fill(Qt::magenta); mia.save(m + "/propia/foto.png");
    { Biblioteca b(db); b.agregarCarpeta(m); } Explorador ex(db); ex.start(); ex.wait(); Biblioteca b(db);
    const auto color = [&](const QString &a, const QString &ar) { const auto v = b.idsDeAlbum(a, ar); if (v.isEmpty()) return QColor(); const QImage i = Caratulas::cargar(b.pista(v[0]), 100); return i.isNull() ? QColor() : i.pixelColor(98, 50); };
    const auto es = [](const QColor &c, int r, int g, int z) { return c.isValid() && std::abs(c.red() - r) < 14 && std::abs(c.green() - g) < 14 && std::abs(c.blue() - z) < 14; };
    Portadas po(db, nullptr); ResultadoPortadas r; int avisos = 0;
    QObject::connect(&po, &Portadas::terminado, &po, [&](const ResultadoPortadas &x) { r = x; }, Qt::DirectConnection); QObject::connect(&po, &Portadas::puesta, &po, [&] { ++avisos; }, Qt::DirectConnection);
    po.empezar(true); po.wait();
    comprobar(r.error.isEmpty() && r.puestas == 6 && avisos == 6 && r.sin == 3, QString("descarga 6 carátulas y 3 no aparecen: %1, %2 %3").arg(r.puestas).arg(r.sin).arg(r.error));
    comprobar(es(color("Primero", "Banda Uno"), 60, 90, 220) && QFile::exists(m + "/uno/cover.png"), "álbum normal: queda en su carpeta");
    comprobar(es(color("Primero (Deluxe Edition)", "Banda Uno"), 200, 60, 60), "la edición especial usa su propia carátula");
    comprobar(!color("Primero (En vivo)", "Banda Uno").isValid() && !color("Inexistente", "Banda Dos").isValid() && !color("Greatest Hits", "Varios artistas").isValid(), "no pone una carátula ajena al disco en vivo ni a una recopilación con otra cantidad de canciones");
    comprobar(es(color("Alias", "Banda Beta"), 220, 180, 40), "reconoce al artista por su otro nombre");
    comprobar(es(color("Mezclado", "Banda Gama"), 160, 60, 200) && es(color("Mezclado Dos", "Banda Gama"), 40, 200, 200) && QDir(m + "/mezcla").entryList({"cover.*"}).isEmpty(), "dos álbumes en una carpeta: cada uno con la suya, sin dejar una imagen ahí");
    comprobar(es(color("Cualquiera", "Mal escrito"), 90, 200, 90), "usa el número de MusicBrainz que traiga el archivo");
    comprobar(es(color("Primero Propio", "Banda Uno"), 255, 0, 255) && !QFile::exists(m + "/propia/cover.png"), "respeta la imagen que ya estaba");
    r = {}; QElapsedTimer e; e.start(); po.empezar(true); po.wait(); comprobar(r.puestas == 0 && r.antes == 3 && e.elapsed() < 2000, "repetir no vuelve a preguntar lo que no apareció");
    { QFile f(m + "/uno/cover.png"); f.open(QIODevice::ReadOnly); const QByteArray antes = f.readAll(); QImage v(300, 300, QImage::Format_RGB32); v.fill(Qt::yellow); QByteArray y; QBuffer bu(&y); bu.open(QIODevice::WriteOnly); v.save(&bu, "PNG");
      comprobar(Portadas::guardar(b, "Primero", "Banda Uno", y, true, true) && es(color("Primero", "Banda Uno"), 255, 255, 0), "la elegida a mano manda"); QFile g(m + "/uno/cover.png"); g.open(QIODevice::ReadOnly); comprobar(g.readAll() == antes, "y no reemplaza el archivo de la carpeta"); }
    comprobar(!Portadas::guardar(b, "Primero", "Banda Uno", "esto no es una imagen", true, true) && es(color("Primero", "Banda Uno"), 255, 255, 0), "rechaza lo que no es una imagen");
    comprobar(Portadas::quitar(b, "Primero", "Banda Uno") && !color("Primero", "Banda Uno").isValid() && !QFile::exists(m + "/uno/cover.png"), "quitar retira la elegida y la que Lumo dejó en la carpeta");
    comprobar(!Portadas::quitar(b, "Primero Propio", "Banda Uno") && QFile::exists(m + "/propia/foto.png"), "quitar no toca imágenes ajenas");
    { Candidatas ca(nullptr); int n = 0, gr = 0; QString er = "?"; QString clase, id; QByteArray im;
      QObject::connect(&ca, &Candidatas::candidata, &ca, [&](const Hallazgo &, const QString &k, const QString &i, const QByteArray &x) { ++n; gr = QImage::fromData(x).width(); if (clase.isEmpty()) { clase = k; id = i; } }); QObject::connect(&ca, &Candidatas::fin, &ca, [&](const QString &x, int) { er = x; }); QObject::connect(&ca, &Candidatas::imagen, &ca, [&](const QByteArray &x) { im = x; });
      ca.buscar("Banda Uno", "Primero"); esperar(20000, [&] { return er != "?"; }); comprobar(er.isEmpty() && n >= 3 && gr == 250, QString("muestra %1 candidatas pequeñas").arg(n));
      er = "?"; ca.traer(clase, id); esperar(20000, [&] { return er != "?"; }); comprobar(QImage::fromData(im).width() == 1200, "la elegida llega en buena calidad");
      e.restart(); ca.buscar("Banda Uno", "Primero"); ca.parar(); comprobar(e.elapsed() < 1500, "cerrar la ventana no espera a la red"); }
    { const QByteArray u = qgetenv("LUMO_MUSICBRAINZ"); qputenv("LUMO_MUSICBRAINZ", "http://127.0.0.1:9/ws/2"); for (const auto &f : QDir(Caratulas::carpetaMiniaturas()).entryInfoList({"*.buscada", "*.nada"})) QFile::remove(f.filePath()); r = {}; po.empezar(true); po.wait(); qputenv("LUMO_MUSICBRAINZ", u);
      comprobar(r.puestas == 0 && r.error.startsWith("No hay conexión"), "sin internet se detiene y lo explica: " + r.error); comprobar(QDir(Caratulas::carpetaMiniaturas()).entryList({"*.buscada"}).isEmpty(), "sin internet no da nada por buscado"); }
    std::printf("  carátulas: listo\n");
}

static void escuchasYSugerencias() {
    std::printf("— Más escuchados y artistas sugeridos\n");
    QTemporaryDir t; Biblioteca b(t.filePath("b.db"));
    const auto poner = [&](const QString &ar, const QString &al, const QString &ti, const QString &ge, int anio, const QString &col = {}) { Pista p; p.ruta = QString("/m/%1/%2/%3.mp3").arg(ar, al, ti); p.titulo = ti; p.artista = p.albumArtista = ar; p.album = al; p.genero = ge; p.anio = anio; p.colaboradores = col; p.duracionMs = 200000; b.guardar(p, 1, false); return b.pista(b.idDeRuta(p.ruta)); };
    const Pista a = poner("Los Uno", "A", "Uno", "Salsa", 1980), a2 = poner("Los Uno", "A", "Dos", "Salsa; Son", 1980);
    poner("Afín", "B", "x", "Salsa", 1982); poner("Afín", "B2", "y", "Salsa", 1984); poner("Lejano", "C", "x", "Metal", 2010); poner("Compadre", "D", "x", "Rock", 1990, "Los Uno"); poner("Varios artistas", "E", "x", "Salsa", 1980); poner("Moderno", "F", "x", "salsa / pop", 2020);
    for (int i = 0; i < 30; ++i) poner(QString("Relleno %1").arg(i), "Z", "z", i % 2 ? "Pop" : "Sin género", 2000);
    const auto s = sugerirArtistas(b, a, 12, 7); QStringList n; for (const auto &x : s) n << x.artista.nombre + "=" + x.motivo;
    comprobar(s.size() == 3 && s[0].artista.nombre == "Compadre" && s[0].motivo == "Han grabado juntos" && s[1].artista.nombre == "Afín" && s[1].motivo == "Salsa" && s[2].artista.nombre == "Moderno", "sugiere por colaboración, género y época: " + n.join(", "));
    comprobar(s[1].artista.otros.size() == 2 && s[1].artista.cantidad == 2, "cada sugerido trae sus álbumes");
    Pista sola; sola.id = 999; sola.artista = sola.albumArtista = "Nadie"; comprobar(sugerirArtistas(b, sola, 12, 1).isEmpty(), "sin datos no inventa sugerencias");
    const qint64 l = b.crearLista("Mía"); b.agregarALista(l, {a.id, b.idDeRuta("/m/Lejano/C/x.mp3")}); bool esta = false; for (const auto &x : sugerirArtistas(b, a, 12, 7)) esta |= x.artista.nombre == "Lejano" && x.motivo == "Comparten tus listas"; comprobar(esta, "tiene en cuenta las listas propias");
    comprobar(b.masEscuchadas(0).isEmpty() && b.artistasMasEscuchados(0).isEmpty(), "al principio no hay escuchas");
    const Pista q = b.pista(b.idDeRuta("/m/Afín/B/x.mp3"));
    for (int i = 0; i < 3; ++i) b.anotarEscucha(a);
    b.anotarEscucha(a2); for (int i = 0; i < 2; ++i) b.anotarEscucha(q);
    { QSqlQuery x(b.base()); x.exec(QString("INSERT INTO escuchas(pista,titulo,artista,fecha) SELECT %1,'x','afin',strftime('%s','now')-86400*20 FROM pistas LIMIT 5").arg(q.id)); }
    auto c = b.masEscuchadas(7), ar = b.artistasMasEscuchados(7);
    comprobar(c.size() == 3 && c[0].nombre == "Uno" && c[0].cantidad == 3 && ar.size() == 2 && ar[0].nombre == "Los Uno" && ar[0].cantidad == 4, "clasifica la última semana por canción y por artista");
    c = b.masEscuchadas(30); ar = b.artistasMasEscuchados(0); comprobar(c[0].ejemplo == q.id && c[0].cantidad == 7 && ar[0].nombre == "Afín" && ar[0].cantidad == 7 && ar[0].otros.size() == 2, "y otros períodos");
    { QSqlQuery x(b.base()); x.exec(QString("DELETE FROM pistas WHERE id=%1").arg(a.id)); } comprobar(b.masEscuchadas(7).size() == 2, "lo borrado deja de aparecer");
    const Pista z = poner("Los Uno", "A2", "Uno", "Salsa", 1981); c = b.masEscuchadas(7); comprobar(c[0].ejemplo == z.id && c[0].cantidad == 3, "si queda otra copia, conserva sus escuchas");
    b.olvidarEscuchas(); comprobar(b.masEscuchadas(0).isEmpty(), "se puede empezar de cero");
    { QElapsedTimer e; QSqlQuery x(b.base()); x.exec("BEGIN"); for (int i = 0; i < 40000; ++i) { Pista p; p.ruta = QString("/g/%1.mp3").arg(i); p.titulo = QString::number(i); p.artista = p.albumArtista = QString("G%1").arg(i / 20); p.album = QString("H%1").arg(i / 10); p.genero = QStringList{"Salsa", "Rock", "Pop", "Metal"}[i / 20 % 4]; p.anio = 1970 + i % 50; b.guardar(p, 1, false); } for (int i = 0; i < 20000; ++i) { Pista p = z; p.id = i % 5000 + 50; p.titulo = "q"; b.anotarEscucha(p); } x.exec("COMMIT");
      e.start(); const int n1 = sugerirArtistas(b, z, 12, 3).size(); const auto t1 = e.restart(); const int n2 = b.masEscuchadas(0).size(); const auto t2 = e.restart(); const int n3 = b.artistasMasEscuchados(0).size(); const auto t3 = e.elapsed();
      std::printf("  con 40 mil canciones y 20 mil escuchas: sugeridos %lld ms, canciones %lld ms, artistas %lld ms\n", static_cast<long long>(t1), static_cast<long long>(t2), static_cast<long long>(t3)); comprobar(n1 == 12 && n2 == 200 && n3 > 50 && t1 < 6000 && t2 < 3000 && t3 < 4000, QString("responde a tiempo con una biblioteca grande: %1 %2 %3").arg(t1).arg(t2).arg(t3)); }
}

static void tiposDeArchivo() {
    std::printf("— Tipos de archivo declarados al escritorio\n");
    QFile f(QStringLiteral(LUMO_ESCRITORIO)); comprobar(f.open(QIODevice::ReadOnly), "abre el archivo del menú de aplicaciones");
    QStringList l; for (const QString &x : QString::fromUtf8(f.readAll()).split('\n')) if (x.startsWith("MimeType=")) l = x.mid(9).split(';', Qt::SkipEmptyParts);
    QMimeDatabase d; QStringList faltan;
    for (const QString &e : extensionesAudio()) for (const auto &m : d.mimeTypesForFileName("x." + e)) { if (!m.name().startsWith("audio/")) continue; for (const QString &n : QStringList{m.name()} + m.aliases()) if (!l.contains(n, Qt::CaseInsensitive) && !n.contains("encrypted")) faltan << e + "=" + n; }
    comprobar(faltan.isEmpty(), "declara todos los tipos de audio que abre: " + faltan.join(" "));
    for (const char *n : {"audio/vnd.rn-realaudio", "audio/x-pn-realaudio", "audio/x-speex", "audio/x-mpegurl"}) comprobar(l.contains(n), QString("declara ") + n);
}

static void puente() {
    std::printf("— Conexión con el celular por cable\n");
    QTemporaryDir t; const QString sys = t.filePath("sys"), dev = t.filePath("dev"), bin = t.filePath("bin"), reg = t.filePath("ordenes");
    for (const QString &d : {sys, dev + "/001", bin}) QDir().mkpath(d);
    const auto escribir = [](const QString &r, const QByteArray &b) { QDir().mkpath(QFileInfo(r).absolutePath()); QFile f(r); f.open(QIODevice::WriteOnly); f.write(b); };
    const QByteArray antes = qgetenv("PATH"); qputenv("LUMO_SYSFS", sys.toUtf8()); qputenv("LUMO_DEVUSB", dev.toUtf8());
    const auto adb = [&](const QByteArray &lista, int c) { escribir(bin + "/adb", "#!/bin/sh\necho \"$@\" >> " + reg.toUtf8() + "\ncase \"$1\" in devices) printf 'List of devices attached\\n" + lista + "\\n';; *) exit " + QByteArray::number(c) + ";; esac\n"); QFile::setPermissions(bin + "/adb", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); };
    const auto ordenes = [&] { QFile f(reg); f.open(QIODevice::ReadOnly); return QString::fromUtf8(f.readAll()); };
    qputenv("PATH", bin.toUtf8());
    PuenteUsb p; p.iniciar(4747); esperar(600);
    comprobar(p.estado() == PuenteUsb::SinCelular && !PuenteUsb::hayDepuracion(), "sin nada conectado no hace nada");
    escribir(sys + "/1-2:1.0/bInterfaceClass", "06\n"); escribir(dev + "/001/005", ""); esperar(1800); comprobar(p.estado() == PuenteUsb::SinCelular && ordenes().isEmpty(), "un celular sin depuración no abre adb");
    const auto conectar = [&](const char *n) { escribir(sys + "/1-2:1.1/bInterfaceClass", "ff\n"); escribir(sys + "/1-2:1.1/bInterfaceSubClass", "42\n"); escribir(sys + "/1-2:1.1/bInterfaceProtocol", "01\n"); escribir(dev + "/001/" + n, ""); };
    conectar("006"); esperar(4000, [&] { return p.estado() == PuenteUsb::SinPrograma; }); comprobar(p.estado() == PuenteUsb::SinPrograma && p.detalle().contains("android-tools"), "explica qué programa falta: " + p.detalle());
    adb("ZY22\\tunauthorized", 0); conectar("007"); esperar(4000, [&] { return p.estado() == PuenteUsb::PorAutorizar; }); comprobar(p.estado() == PuenteUsb::PorAutorizar && !ordenes().contains("reverse"), "espera la autorización en el celular");
    adb("ZY22\\tdevice\\nemulator-5554\\tdevice", 0); esperar(7000, [&] { return p.estado() == PuenteUsb::Listo; }); comprobar(p.estado() == PuenteUsb::Listo && p.celulares() == 1 && ordenes().contains("-s ZY22 reverse tcp:4747 tcp:4747") && !ordenes().contains("emulator"), "al autorizar, abre el camino solo: " + p.detalle());
    QDir(sys + "/1-2:1.1").removeRecursively(); QFile::remove(dev + "/001/007"); esperar(4000, [&] { return p.estado() == PuenteUsb::SinCelular; }); comprobar(p.estado() == PuenteUsb::SinCelular, "al desconectar lo nota");
    adb("ZY22\\tdevice", 1); conectar("008"); esperar(4000, [&] { return p.estado() == PuenteUsb::Fallo; }); comprobar(p.estado() == PuenteUsb::Fallo, "si el celular no acepta, lo dice: " + p.detalle());
    adb("ZY22\\tdevice", 0); esperar(8000, [&] { return p.estado() == PuenteUsb::Listo; }); comprobar(p.estado() == PuenteUsb::Listo, "y lo vuelve a intentar"); p.detener(); esperar(500); comprobar(ordenes().contains("reverse --remove tcp:4747") && p.detalle().isEmpty(), "al dejar de compartir cierra el camino");
    qputenv("PATH", antes); qunsetenv("LUMO_SYSFS"); qunsetenv("LUMO_DEVUSB");
}

static void perfiles() {
    std::printf("— Copia de la sincronización del celular\n");
    QTemporaryDir t; const QString a(64, 'a'), z(64, 'b');
    Biblioteca b(t.filePath("p.db"));
    const QByteArray h1(32, 1), h2(32, 2), h3(32, 3);
    b.agregarDispositivo("Mi celular", h1); b.agregarDispositivo("Otro", h2);
    comprobar(b.perfil(a).isEmpty(), "sin copia, nada que devolver");
    b.guardarPerfil(a, b.dispositivoPorHuella(h1), "{\"uno\":1}"); b.guardarPerfil(z, b.dispositivoPorHuella(h2), "{\"dos\":2}");
    comprobar(b.perfil(a) == "{\"uno\":1}" && b.perfil(z) == "{\"dos\":2}", "cada celular tiene la suya");
    b.guardarPerfil(a, b.dispositivoPorHuella(h1), "{\"uno\":3}"); comprobar(b.perfil(a) == "{\"uno\":3}" && b.dispositivos().size() == 2, "la nueva reemplaza a la anterior y nadie pierde su llave");
    b.agregarDispositivo("Mi celular", h3); b.guardarPerfil(a, b.dispositivoPorHuella(h3), "{}");
    comprobar(!b.dispositivoPorHuella(h1) && b.dispositivoPorHuella(h2) && b.dispositivoPorHuella(h3), "al reinstalar, la llave vieja deja de servir y las demás siguen");
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QString c = argc > 1 ? argv[1] : "/tmp/formatos", cual = argc > 2 ? argv[2] : "";
    if (cual.isEmpty() || cual == "formatos") formatos(c);
    if (cual.isEmpty() || cual == "danados") danados(c);
    if (cual.isEmpty() || cual == "senal") senal();
    if (cual.isEmpty() || cual == "biblioteca") biblioteca(c);
    if (cual.isEmpty() || cual == "duplicados") duplicados();
    if (cual.isEmpty() || cual == "cable") cable();
    if (cual.isEmpty() || cual == "puente") puente();
    if (cual.isEmpty() || cual == "perfiles") perfiles();
    if (cual.isEmpty() || cual == "caratulas") caratulas();
    if (cual.isEmpty() || cual == "escuchas") escuchasYSugerencias();
    if (cual.isEmpty() || cual == "tipos") tiposDeArchivo();
    if (cual.isEmpty() || cual == "gestion") gestion(c);
    if (cual.isEmpty() || cual == "nombres") nombres();
    if (cual.isEmpty() || cual == "motor") motor(c);
    if (cual.isEmpty() || cual == "maltrato") maltrato(c);
    if (cual.isEmpty() || cual == "congelado") congelado(c);
    std::printf("\n%d comprobaciones correctas, %d fallas\n", g_bien, g_mal);
    return g_mal ? 1 : 0;
}
