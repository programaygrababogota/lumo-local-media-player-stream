// SPDX-License-Identifier: GPL-3.0-or-later
#include "diagnostico.h"
#include "biblioteca.h"
#include "decodificador.h"
#include "registro.h"
#include "servidor.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <pulse/pulseaudio.h>
extern "C" {
#include <libavcodec/avcodec.h>
}

namespace {
struct Sonido { QString servidor, error; QStringList salidas; int maxCanales = 0; int faltan = 2; bool fin = false; };
Sonido consultarSonido() {
    Sonido s;
    pa_mainloop *b = pa_mainloop_new();
    pa_context *c = b ? pa_context_new(pa_mainloop_get_api(b), "Lumo (diagnóstico)") : nullptr;
    if (!c) { if (b) pa_mainloop_free(b); s.error = "Memoria insuficiente"; return s; }
    pa_context_set_state_callback(c, [](pa_context *c, void *u) {
        auto *s = static_cast<Sonido *>(u);
        const auto e = pa_context_get_state(c);
        if (e == PA_CONTEXT_FAILED || e == PA_CONTEXT_TERMINATED) { s->error = QString::fromUtf8(pa_strerror(pa_context_errno(c))); s->fin = true; }
        if (e != PA_CONTEXT_READY) return;
        if (auto *o = pa_context_get_server_info(c, [](pa_context *, const pa_server_info *i, void *u) { auto *s = static_cast<Sonido *>(u); if (i) s->servidor = QString::fromUtf8(i->server_name); if (!--s->faltan) s->fin = true; }, u)) pa_operation_unref(o);
        if (auto *o = pa_context_get_sink_info_list(c, [](pa_context *, const pa_sink_info *i, int fin, void *u) {
                auto *s = static_cast<Sonido *>(u);
                if (fin) { if (!--s->faltan) s->fin = true; return; }
                s->salidas << QString("%1 (%2 canales, %3 hercios)").arg(QString::fromUtf8(i->description)).arg(i->sample_spec.channels).arg(i->sample_spec.rate);
                s->maxCanales = std::max(s->maxCanales, int(i->sample_spec.channels));
            }, u)) pa_operation_unref(o);
    }, &s);
    if (pa_context_connect(c, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0) { s.error = QString::fromUtf8(pa_strerror(pa_context_errno(c))); s.fin = true; }
    for (int i = 0; i < 500 && !s.fin; ++i) { pa_mainloop_prepare(b, 10000); pa_mainloop_poll(b); pa_mainloop_dispatch(b); }
    if (!s.fin && s.error.isEmpty()) s.error = "El servidor de sonido no respondió";
    pa_context_set_state_callback(c, nullptr, nullptr);
    pa_context_disconnect(c);
    pa_context_unref(c);
    pa_mainloop_free(b);
    return s;
}
}

QVector<Comprobacion> diagnosticar(const QString &base, int puerto) {
    QVector<Comprobacion> r;
    const auto agregar = [&](Comprobacion::Nivel n, const QString &a, const QString &b) { r.append({n, a, b}); };
    const auto seccion = [&](const char *nombre, auto &&f) {
        try { f(); } catch (const std::exception &e) { agregar(Comprobacion::Falla, nombre, QString::fromUtf8(e.what())); }
    };
    seccion("Servidor de sonido", [&] {
        const Sonido s = consultarSonido();
        if (!s.error.isEmpty()) return agregar(Comprobacion::Falla, "Servidor de sonido", s.error + ". Revisa que «pipewire-pulse» esté activo");
        agregar(Comprobacion::Bien, "Servidor de sonido", s.servidor);
        if (s.salidas.isEmpty()) agregar(Comprobacion::Falla, "Dispositivos de salida", "No hay ninguno conectado");
        for (const auto &x : s.salidas) agregar(Comprobacion::Bien, "Dispositivo de salida", x);
        if (s.maxCanales >= 8) agregar(Comprobacion::Bien, "Sonido 7.1", "Hay un dispositivo con ocho canales");
        else agregar(Comprobacion::Atencion, "Sonido 7.1", QString("Ningún dispositivo tiene ocho canales activos (el mayor tiene %1). Elige el perfil 7.1 en la configuración de sonido del sistema").arg(s.maxCanales));
    });
    seccion("Decodificadores", [&] {
        QStringList faltan;
        int n = 0;
        void *it = nullptr;
        while (const AVCodec *c = av_codec_iterate(&it)) if (c->type == AVMEDIA_TYPE_AUDIO && av_codec_is_decoder(c)) ++n;
        for (const char *c : {"mp3", "flac", "vorbis", "opus", "aac", "alac", "wavpack", "ape", "wmav2", "dsd_lsbf", "ac3", "dca", "pcm_s24le"}) if (!avcodec_find_decoder_by_name(c)) faltan << c;
        agregar(faltan.isEmpty() ? Comprobacion::Bien : Comprobacion::Atencion, "Decodificadores", QString("%1 formatos de audio disponibles%2").arg(n).arg(faltan.isEmpty() ? "" : ". Faltan: " + faltan.join(", ")));
    });
    seccion("Biblioteca", [&] {
        Biblioteca b(base);
        agregar(Comprobacion::Bien, "Biblioteca", QString("%1 canciones, base de datos íntegra").arg(b.total()));
        for (const auto &c : b.carpetas()) {
            const QFileInfo f(c);
            if (!f.isDir()) agregar(Comprobacion::Falla, "Carpeta de música", c + ": no está disponible (¿disco sin montar?)");
            else if (!f.isReadable()) agregar(Comprobacion::Falla, "Carpeta de música", c + ": sin permiso de lectura");
            else agregar(Comprobacion::Bien, "Carpeta de música", c);
        }
        if (b.carpetas().isEmpty()) agregar(Comprobacion::Atencion, "Carpeta de música", "Todavía no has agregado ninguna");
    });
    seccion("Espacio en disco", [&] {
        const qint64 l = QStorageInfo(QFileInfo(base).absolutePath()).bytesAvailable() / (1024 * 1024);
        agregar(l > 1024 ? Comprobacion::Bien : Comprobacion::Atencion, "Espacio en disco", QString("%1 mebibytes libres para la base de datos y las carátulas").arg(l));
    });
    seccion("Conversión para el celular", [&] {
        const QString ff = QStandardPaths::findExecutable("ffmpeg");
        if (ff.isEmpty()) return agregar(Comprobacion::Atencion, "Conversión para el celular", "Falta el programa «ffmpeg»; los formatos que Android no reproduce no se podrán enviar");
        QProcess p;
        p.start(ff, {"-hide_banner", "-encoders"});
        if (!p.waitForFinished(8000)) { p.kill(); throw std::runtime_error("«ffmpeg» no respondió"); }
        const QByteArray s = p.readAllStandardOutput();
        const bool ok = s.contains("libopus") && s.contains(" flac ");
        agregar(ok ? Comprobacion::Bien : Comprobacion::Atencion, "Conversión para el celular", ok ? "«ffmpeg» puede convertir a los formatos que Android reproduce" : "Tu «ffmpeg» no incluye los codificadores «libopus» y «flac»");
    });
    seccion("Red", [&] {
        QStringList l;
        bool remota = false;
        for (const auto &d : direccionesLocales()) { l << d.direccion + (d.remota ? " (red privada virtual)" : " (red local)"); remota |= d.remota; }
        if (l.isEmpty()) agregar(Comprobacion::Falla, "Red", "Sin conexión de red");
        else agregar(Comprobacion::Bien, "Red", l.join(", "));
        if (!remota) agregar(Comprobacion::Atencion, "Acceso remoto", "No hay una red privada virtual activa; el celular solo se podrá conectar dentro de la casa");
        QTcpSocket s;
        s.connectToHost(QHostAddress::LocalHost, quint16(puerto));
        if (s.waitForConnected(1500)) agregar(Comprobacion::Bien, "Servidor para el celular", QString("Responde en el puerto %1").arg(puerto));
        else agregar(Comprobacion::Atencion, "Servidor para el celular", "Está apagado");
    });
    return r;
}

ResultadoArchivo verificarArchivo(const QString &ruta) {
    ResultadoArchivo r;
    r.ruta = ruta;
    try {
        Decodificador d(ruta, 48000, 2);
        std::vector<float> b;
        while (d.leer(b)) b.clear();
        r.danos = d.erroresToleradosTotales();
        r.segundos = double(d.cuadrosEntregados()) / 48000;
        if (d.info().duracionMs > 3000 && r.segundos * 1000 < double(d.info().duracionMs) * 0.9)
            r.error = QString("Está incompleto: dura %1 de %2").arg(duracionTexto(qint64(r.segundos * 1000)), duracionTexto(d.info().duracionMs));
    } catch (const std::exception &e) { r.error = QString::fromUtf8(e.what()); }
    return r;
}
