// SPDX-License-Identifier: GPL-3.0-or-later
// Pruebas automáticas del núcleo: formatos, archivos dañados, ecualizador, 7.1, continuidad y servidor de sonido.
#include "biblioteca.h"
#include "decodificador.h"
#include "motor.h"
#include "registro.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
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

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QString c = argc > 1 ? argv[1] : "/tmp/formatos", cual = argc > 2 ? argv[2] : "";
    if (cual.isEmpty() || cual == "formatos") formatos(c);
    if (cual.isEmpty() || cual == "danados") danados(c);
    if (cual.isEmpty() || cual == "senal") senal();
    if (cual.isEmpty() || cual == "biblioteca") biblioteca(c);
    if (cual.isEmpty() || cual == "motor") motor(c);
    if (cual.isEmpty() || cual == "maltrato") maltrato(c);
    std::printf("\n%d comprobaciones correctas, %d fallas\n", g_bien, g_mal);
    return g_mal ? 1 : 0;
}
