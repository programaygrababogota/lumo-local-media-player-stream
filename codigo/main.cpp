// SPDX-License-Identifier: GPL-3.0-or-later
#include "biblioteca.h"
#include "diagnostico.h"
#include "mpris.h"
#include "registro.h"
#include "usb.h"
#include "ventana.h"
#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QTimer>
#include <QUrl>
#include <QCommandLineParser>
#include <QDirIterator>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTranslator>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

// Ninguna excepción lanzada dentro de un evento puede cerrar el programa.
class Aplicacion : public QApplication {
public:
    using QApplication::QApplication;
    bool notify(QObject *o, QEvent *e) override {
        try { return QApplication::notify(o, e); }
        catch (const std::exception &x) { Registro::error("Interfaz", QString::fromUtf8(x.what())); }
        catch (...) { Registro::error("Interfaz", "Excepción de tipo desconocido"); }
        return false;
    }
};

static void decir(const QString &t) { std::fputs((t + "\n").toUtf8().constData(), stdout); std::fflush(stdout); }
static QString carpetaRegistro() {
    const QString e = qEnvironmentVariable("XDG_STATE_HOME");
    return (e.isEmpty() ? QDir::homePath() + "/.local/state" : e) + "/lumo";
}

static int verificar(const QStringList &rutas) {
    int n = 0, malos = 0;
    const auto uno = [&](const QString &r) {
        const auto v = verificarArchivo(r);
        ++n;
        if (!v.error.isEmpty()) { ++malos; decir("✘  " + r + ": " + v.error); }
        else if (v.danos) { ++malos; decir(QString("●  %1: fragmentos dañados: %2; el resto se oye").arg(r).arg(v.danos)); }
        else decir(QString("✔  %1 (%2)").arg(r, duracionTexto(qint64(v.segundos * 1000))));
    };
    for (const QString &r : rutas) {
        if (QFileInfo(r).isDir()) { QDirIterator it(r, QDir::Files, QDirIterator::Subdirectories); while (it.hasNext()) if (const QString x = it.next(); esAudio(x)) uno(x); }
        else uno(r);
    }
    decir(QString("%1 archivos verificados, %2 con problemas").arg(n).arg(malos));
    return malos ? 1 : 0;
}

static int soloServidor(QCoreApplication &app, const QString &base, int puerto) {
    Servidor s(base, QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/lumo/conversiones");
    int salida = 0;
    QObject::connect(&s, &Servidor::estado, &app, [&](bool a, const QString &d) {
        if (a) { for (const auto &x : direccionesLocales()) decir(QString("Compartiendo en http://%1:%2").arg(x.direccion, d)); }
        else if (!d.isEmpty()) { decir("No se pudo iniciar: " + d); salida = 1; QMetaObject::invokeMethod(&app, &QCoreApplication::quit, Qt::QueuedConnection); }
    });
    QObject::connect(&s, &Servidor::codigo, &app, [&](const QString &c) { if (!c.isEmpty()) decir("Código para emparejar un celular (vence en cinco minutos): " + c); });
    QObject::connect(&s, &Servidor::actividad, &app, [&](const QString &t) { decir("Enviando: " + t); });
    PuenteUsb pu;
    QObject::connect(&s, &Servidor::estado, &app, [&](bool a, const QString &d) { if (a) pu.iniciar(d.toInt()); });
    QObject::connect(&pu, &PuenteUsb::cambio, &app, [&] { if (pu.estado() != PuenteUsb::SinCelular && !pu.detalle().isEmpty()) decir(pu.detalle()); });
    s.iniciar(puerto);
    if (!salida) s.abrirEmparejamiento();
    Explorador e(base);
    e.start();
    const int r = app.exec();
    return salida ? salida : r;
}

// Este programa se llamó antes «Cromo»: la biblioteca, los ajustes y la sesión se conservan con el nombre nuevo.
static void traerDatosAnteriores() {
    const auto carpeta = [](QStandardPaths::StandardLocation l) { return QStandardPaths::writableLocation(l); };
    const QString estado = QFileInfo(carpetaRegistro()).absolutePath();
    for (const QString &d : {carpeta(QStandardPaths::GenericDataLocation), carpeta(QStandardPaths::GenericConfigLocation), carpeta(QStandardPaths::GenericCacheLocation), estado})
        if (QFileInfo(d + "/cromo").isDir() && !QFileInfo::exists(d + "/lumo") && !QDir().rename(d + "/cromo", d + "/lumo"))
            std::fputs(("No se pudieron traer los datos de " + d + "/cromo\n").toUtf8().constData(), stderr);
    const QString c = carpeta(QStandardPaths::GenericConfigLocation) + "/lumo/";
    if (QFile::exists(c + "cromo.conf") && !QFile::exists(c + "lumo.conf")) QFile::rename(c + "cromo.conf", c + "lumo.conf");
}

// Al apagar el equipo se cierra con calma y se guarda la sesión.
static int g_tubo[2] = {-1, -1};
static void alTerminar(int) { const char c = 1; const ssize_t r = ::write(g_tubo[1], &c, 1); (void)r; }

int main(int argc, char **argv) {
    // Las tareas de consola no necesitan pantalla.
    bool consola = false;
    for (int i = 1; i < argc; ++i) { const QByteArray a(argv[i]); consola |= a == "--diagnostico" || a == "--verificar" || a == "--servidor" || a == "--explorar" || a == "--duplicados" || a == "--celulares" || a == "--version" || a == "-v" || a == "--help" || a == "-h"; }
    std::unique_ptr<QCoreApplication> app;
    if (consola) app = std::make_unique<QCoreApplication>(argc, argv);
    else app = std::make_unique<Aplicacion>(argc, argv);
    QCoreApplication::setApplicationName("lumo");
    QCoreApplication::setApplicationVersion(LUMO_VERSION);
    std::unique_ptr<QSocketNotifier> aviso;
    if (::pipe2(g_tubo, O_CLOEXEC | O_NONBLOCK) == 0) {
        aviso = std::make_unique<QSocketNotifier>(g_tubo[0], QSocketNotifier::Read);
        QObject::connect(aviso.get(), &QSocketNotifier::activated, app.get(), [&] { aviso->setEnabled(false); QCoreApplication::quit(); });
        std::signal(SIGTERM, alTerminar);
        std::signal(SIGHUP, alTerminar);
        std::signal(SIGINT, alTerminar);
    }

    QCommandLineParser cl;
    cl.setApplicationDescription("Lumo, reproductor de música");
    cl.addOptions({{"diagnostico", "Revisa el sonido, los decodificadores, la biblioteca y la red."}, {"verificar", "Lee por completo cada archivo o carpeta e informa los dañados."},
                   {"servidor", "Comparte la música con el celular sin abrir la ventana."}, {"explorar", "Actualiza la biblioteca y termina."}, {"celulares", "Muestra los celulares conectados por cable."}, {"duplicados", "Muestra lo que parece repetido en la biblioteca. No borra nada."}, {"puerto", "Puerto del servidor.", "número", QString::number(PUERTO_PREDETERMINADO)}});
    cl.addHelpOption();
    cl.addVersionOption();
    cl.addPositionalArgument("archivos", "Archivos, carpetas o listas por reproducir.", "[archivos…]");
    cl.process(*app);
    QStringList rutas;
    for (const QString &r : cl.positionalArguments()) rutas << (r.startsWith("file:") ? QUrl(r).toLocalFile() : QFileInfo(r).absoluteFilePath());

    traerDatosAnteriores();
    Registro::unico().instalar(carpetaRegistro(), true);
    try {
        const QString base = Biblioteca::archivoPredeterminado();
        if (cl.isSet("verificar")) return verificar(rutas);
        if (!consola && InstanciaUnica::delegar(rutas)) return 0;
        const bool reparada = Biblioteca::repararSiHaceFalta(base);
        if (cl.isSet("diagnostico")) {
            int mal = 0;
            for (const auto &x : diagnosticar(base, cl.value("puerto").toInt())) { mal += x.nivel == Comprobacion::Falla; decir(QString("%1  %2: %3").arg(x.nivel == Comprobacion::Bien ? "✔" : x.nivel == Comprobacion::Atencion ? "●" : "✘", x.nombre, x.detalle)); }
            return mal ? 1 : 0;
        }
        if (cl.isSet("servidor")) return soloServidor(*app, base, cl.value("puerto").toInt());
        if (cl.isSet("explorar")) {
            if (!rutas.isEmpty()) { Biblioteca b(base); for (const auto &r : rutas) b.agregarCarpeta(r); }
            Explorador e(base);
            QObject::connect(&e, &Explorador::terminado, app.get(), [](int t, int n, int q, int f) { decir(QString("%1 canciones; %2 nuevas o modificadas, %3 retiradas, %4 omitidas").arg(t).arg(n).arg(q).arg(f)); }, Qt::DirectConnection);
            e.start(); e.wait();
            return 0;
        }
        if (cl.isSet("celulares")) {
            const auto v = buscarCelulares();
            for (const auto &x : v) decir(QString("%1 · %2%3").arg(x.nombre, x.almacen, x.bloqueado ? QString("(conectado, sin permiso para ver archivos)") : x.libre >= 0 ? " · " + tamanoTexto(x.libre) + " libres" : QString()));
            if (v.isEmpty()) decir("Ningún celular conectado por cable");
            return 0;
        }
        if (cl.isSet("duplicados")) {
            Biblioteca b(base);
            const auto a = analizarDuplicados(b.todas(), b.ignorados(), {});
            for (const auto *g : {&a.albumes, &a.canciones, &a.artistas}) for (const auto &x : *g) {
                decir(QString("%1: %2 · %3 (%4)%5").arg(x.clase == GrupoDuplicado::Albumes ? "Álbum" : x.clase == GrupoDuplicado::Canciones ? "Canción" : "Artista", x.nombre, x.artista, x.motivo, x.aviso.isEmpty() ? QString() : ". " + x.aviso));
                for (qsizetype i = 0; i < x.copias.size(); ++i) { const auto &c = x.copias[i]; decir(QString("   %1 %2 · %3 canciones · %4 · %5  %6").arg(x.clase != GrupoDuplicado::Artistas && !i ? "conservar" : "         ", c.titulo).arg(c.canciones).arg(c.formato, tamanoTexto(c.tamano), c.carpeta)); }
            }
            decir(QString("%1 álbumes, %2 canciones y %3 artistas con posibles repeticiones").arg(a.albumes.size()).arg(a.canciones.size()).arg(a.artistas.size()));
            return 0;
        }
        QTranslator textos; // menús y diálogos propios de Qt en español, si el sistema los tiene
        if (textos.load("qtbase_es", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) QCoreApplication::installTranslator(&textos);
        QApplication::setStyle(QStyleFactory::create("Fusion"));
        QApplication::setDesktopFileName("org.lumo.Reproductor");
        QApplication::setQuitOnLastWindowClosed(false);
        QFont f; f.setFamilies({"Tahoma", "Verdana", "DejaVu Sans", "Noto Sans"}); f.setPixelSize(12); QApplication::setFont(f);
        const QString cierre = Registro::unico().informeAnterior();

        Controlador c(base);
        Ventana v(&c);
        QObject raiz;
        InstanciaUnica::publicar(&raiz, &c, &v);
        v.show();
        if (!cierre.isEmpty()) { Registro::aviso("Cierre anterior", cierre); QTimer::singleShot(900, &c, [&] { c.avisar("La vez pasada Lumo se cerró de forma inesperada. El informe quedó en «Diagnóstico», en el registro.", true); }); }
        if (reparada) QTimer::singleShot(900, &c, [&] { c.avisar("La biblioteca estaba dañada. Se guardó una copia y se creó una nueva; vuelve a agregar tus carpetas.", true); });
        // Lo pesado empieza cuando la ventana ya está a la vista.
        QTimer::singleShot(0, &c, [&] {
            c.restaurar();
            if (!rutas.isEmpty()) c.abrir(rutas);
            if (c.servidorActivo()) c.activarServidor(true);
            QTimer::singleShot(2500, &c, [&] { c.explorar(); });
        });
        return app->exec();
    } catch (const std::exception &e) {
        Registro::error("Inicio", QString::fromUtf8(e.what()));
        if (!consola) QMessageBox::critical(nullptr, "Lumo", QString("Lumo no pudo iniciar:\n\n%1\n\nEl detalle está en %2").arg(QString::fromUtf8(e.what()), Registro::unico().archivo()));
        return 1;
    }
}
