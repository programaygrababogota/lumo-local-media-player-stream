// SPDX-License-Identifier: GPL-3.0-or-later
#include "decodificador.h"
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

static void silenciarBiblioteca() {
    static const bool hecho = [] { av_log_set_level(AV_LOG_QUIET); return true; }();
    (void)hecho;
}

QString Decodificador::textoError(int c) {
    switch (c) {
    case AVERROR_INVALIDDATA: return "El archivo está dañado o su contenido no es audio válido";
    case AVERROR_DECODER_NOT_FOUND: return "No hay un decodificador instalado para este formato";
    case AVERROR_DEMUXER_NOT_FOUND: return "El tipo de archivo no se reconoce";
    case AVERROR_STREAM_NOT_FOUND: return "El archivo no contiene ninguna pista de audio";
    case AVERROR_EXIT: return "La lectura tardó demasiado y se canceló";
    case AVERROR(ENOENT): return "El archivo no existe o fue movido";
    case AVERROR(EACCES): return "No hay permiso para leer el archivo";
    case AVERROR(EISDIR): return "La ruta es una carpeta, no un archivo";
    case AVERROR(EIO): return "Error de lectura del disco";
    case AVERROR(ENOMEM): return "Memoria insuficiente";
    case AVERROR_EOF: return "El archivo termina antes de tiempo";
    }
    char b[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(c, b, sizeof b);
    return QString("Error del decodificador: %1").arg(QString::fromUtf8(b));
}

int Decodificador::interrumpir(void *yo) {
    auto *d = static_cast<Decodificador *>(yo);
    return d->m_cancelar || std::chrono::steady_clock::now() > d->m_plazo;
}

static bool esSinPerdida(AVCodecID id) {
    const AVCodecDescriptor *d = avcodec_descriptor_get(id);
    return d && (d->props & AV_CODEC_PROP_LOSSLESS) && !(d->props & AV_CODEC_PROP_LOSSY);
}

static QString nombreFormato(AVCodecID id) {
    QString n = QString::fromUtf8(avcodec_get_name(id));
    if (n.startsWith("pcm_")) return "pcm";
    if (n.startsWith("dsd_")) return "dsd";
    if (n.startsWith("wma")) return "wma";
    return n;
}

static void llenarInfo(InfoAudio &i, const AVFormatContext *f, const AVStream *s) {
    const AVCodecParameters *p = s->codecpar;
    i.formato = nombreFormato(p->codec_id);
    i.frecuencia = p->sample_rate;
    i.canales = p->ch_layout.nb_channels;
    i.sinPerdida = esSinPerdida(p->codec_id) || i.formato == "pcm" || i.formato == "dsd";
    i.bits = i.sinPerdida ? (p->bits_per_raw_sample ? p->bits_per_raw_sample : p->bits_per_coded_sample) : 0;
    i.tasa = p->bit_rate > 0 ? p->bit_rate : f->bit_rate;
    if (f->duration != AV_NOPTS_VALUE && f->duration > 0) i.duracionMs = f->duration / 1000;
    else if (s->duration != AV_NOPTS_VALUE && s->duration > 0) i.duracionMs = av_rescale_q(s->duration, s->time_base, AVRational{1, 1000});
    if (p->ch_layout.order == AV_CHANNEL_ORDER_NATIVE) {
        i.lateralesPropios = p->ch_layout.u.mask & AV_CH_SIDE_LEFT;
        i.traserosPropios = p->ch_layout.u.mask & AV_CH_BACK_LEFT;
    }
}

Decodificador::Decodificador(const QString &ruta, int frec, int canales) : m_ruta(ruta), m_frecSal(frec), m_canSal(canales) {
    silenciarBiblioteca();
    if (canales != 2 && canales != 6 && canales != 8) throw ErrorAudio("Cantidad de canales de salida no admitida");
    const QFileInfo fi(ruta);
    if (!fi.exists()) throw ErrorAudio(textoError(AVERROR(ENOENT)));
    if (fi.isDir()) throw ErrorAudio(textoError(AVERROR(EISDIR)));
    if (fi.size() == 0) throw ErrorAudio("El archivo está vacío");
    abrir();
}

void Decodificador::abrir() {
    try {
        m_fmt = avformat_alloc_context();
        m_paq = av_packet_alloc();
        m_cua = av_frame_alloc();
        if (!m_fmt || !m_paq || !m_cua) throw ErrorAudio(textoError(AVERROR(ENOMEM)));
        m_fmt->interrupt_callback = {&Decodificador::interrumpir, this};
        renovarPlazo();
        // El prefijo «file:» evita que un nombre con dos puntos se tome como dirección de red.
        const QByteArray r = "file:" + QFile::encodeName(m_ruta);
        int e = avformat_open_input(&m_fmt, r.constData(), nullptr, nullptr);
        if (e < 0) throw ErrorAudio(textoError(e));
        renovarPlazo();
        e = avformat_find_stream_info(m_fmt, nullptr);
        if (e < 0) throw ErrorAudio(textoError(e));
        const AVCodec *dec = nullptr;
        m_flujo = av_find_best_stream(m_fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &dec, 0);
        if (m_flujo < 0) throw ErrorAudio(textoError(m_flujo));
        for (unsigned i = 0; i < m_fmt->nb_streams; ++i)
            if (int(i) != m_flujo) m_fmt->streams[i]->discard = AVDISCARD_ALL;
        AVStream *s = m_fmt->streams[m_flujo];
        m_cod = avcodec_alloc_context3(dec);
        if (!m_cod) throw ErrorAudio(textoError(AVERROR(ENOMEM)));
        e = avcodec_parameters_to_context(m_cod, s->codecpar);
        if (e < 0) throw ErrorAudio(textoError(e));
        m_cod->pkt_timebase = s->time_base;
        m_cod->thread_count = 1;
        e = avcodec_open2(m_cod, dec, nullptr);
        if (e < 0) throw ErrorAudio(textoError(e));
        llenarInfo(m_info, m_fmt, s);
        if (!m_info.frecuencia) m_info.frecuencia = m_cod->sample_rate;
        if (!m_info.canales) m_info.canales = m_cod->ch_layout.nb_channels;
    } catch (...) {
        liberar();
        throw;
    }
}

Decodificador::~Decodificador() { liberar(); }

void Decodificador::liberar() {
    swr_free(&m_swr);
    av_frame_free(&m_cua);
    av_packet_free(&m_paq);
    avcodec_free_context(&m_cod);
    if (m_fmt) avformat_close_input(&m_fmt);
}

void Decodificador::prepararConversor(AVFrame *f) {
    AVChannelLayout ent{};
    if (f->ch_layout.nb_channels <= 0) throw ErrorAudio("El archivo no indica cuántos canales tiene");
    if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default(&ent, f->ch_layout.nb_channels);
    else if (int e = av_channel_layout_copy(&ent, &f->ch_layout); e < 0) throw ErrorAudio(textoError(e));
    AVChannelLayout sal{};
    if (m_canSal == 8) av_channel_layout_from_mask(&sal, AV_CH_LAYOUT_7POINT1);
    else if (m_canSal == 6) av_channel_layout_from_mask(&sal, AV_CH_LAYOUT_5POINT1_BACK);
    else av_channel_layout_from_mask(&sal, AV_CH_LAYOUT_STEREO);
    const int frec = f->sample_rate > 0 ? f->sample_rate : m_cod->sample_rate;
    if (frec <= 0) { av_channel_layout_uninit(&ent); throw ErrorAudio("El archivo no indica su frecuencia de muestreo"); }
    swr_free(&m_swr);
    int e = swr_alloc_set_opts2(&m_swr, &sal, AV_SAMPLE_FMT_FLT, m_frecSal, &ent, AVSampleFormat(f->format), frec, 0, nullptr);
    if (e >= 0) {
        // Conversión de frecuencia de calidad alta: filtro largo y corte cercano al límite.
        av_opt_set_int(m_swr, "filter_size", 64, 0);
        av_opt_set_double(m_swr, "cutoff", 0.97, 0);
        e = swr_init(m_swr);
    }
    if (e < 0) {
        // Distribuciones de canales poco comunes: se reintenta con la distribución estándar.
        swr_free(&m_swr);
        const int n = ent.nb_channels;
        av_channel_layout_uninit(&ent);
        av_channel_layout_default(&ent, n);
        e = swr_alloc_set_opts2(&m_swr, &sal, AV_SAMPLE_FMT_FLT, m_frecSal, &ent, AVSampleFormat(f->format), frec, 0, nullptr);
        if (e >= 0) e = swr_init(m_swr);
    }
    if (e < 0 && ent.nb_channels > 2) {
        // Último recurso (audio con demasiados canales): se toman los dos primeros.
        swr_free(&m_swr);
        AVChannelLayout dos{};
        av_channel_layout_from_mask(&dos, AV_CH_LAYOUT_STEREO);
        const int mapa[2] = {0, 1};
        e = swr_alloc_set_opts2(&m_swr, &sal, AV_SAMPLE_FMT_FLT, m_frecSal, &dos, AVSampleFormat(f->format), frec, 0, nullptr);
        if (e >= 0) e = swr_set_channel_mapping(m_swr, mapa);
        if (e >= 0) e = swr_init(m_swr);
    }
    av_channel_layout_uninit(&ent);
    if (e < 0) { swr_free(&m_swr); throw ErrorAudio("No se pudo convertir la distribución de canales: " + textoError(e)); }
    m_frecEnt = f->sample_rate;
    m_fmtEnt = f->format;
    m_canEnt = f->ch_layout.nb_channels;
    m_mascaraEnt = f->ch_layout.order == AV_CHANNEL_ORDER_NATIVE ? f->ch_layout.u.mask : 0;
}

void Decodificador::convertir(AVFrame *f, std::vector<float> &salida) {
    if (f) {
        const uint64_t mascara = f->ch_layout.order == AV_CHANNEL_ORDER_NATIVE ? f->ch_layout.u.mask : 0;
        // Hay archivos que cambian de frecuencia o de canales a mitad de camino.
        if (!m_swr || f->sample_rate != m_frecEnt || f->format != m_fmtEnt || f->ch_layout.nb_channels != m_canEnt || mascara != m_mascaraEnt) {
            if (m_swr) convertir(nullptr, salida);
            prepararConversor(f);
        }
    } else if (!m_swr) return;
    const int cupo = swr_get_out_samples(m_swr, f ? f->nb_samples : 0) + 32;
    if (cupo <= 0) return;
    const size_t antes = salida.size();
    salida.resize(antes + size_t(cupo) * size_t(m_canSal));
    uint8_t *dst[1] = {reinterpret_cast<uint8_t *>(salida.data() + antes)};
    const int n = swr_convert(m_swr, dst, cupo, f ? const_cast<const uint8_t **>(f->extended_data) : nullptr, f ? f->nb_samples : 0);
    if (n < 0) { salida.resize(antes); throw ErrorAudio(textoError(n)); }
    salida.resize(antes + size_t(n) * size_t(m_canSal));
    // Un archivo dañado puede producir valores no numéricos o desmedidos: se neutralizan.
    for (size_t i = antes; i < salida.size(); ++i)
        if (!(salida[i] > -8.f && salida[i] < 8.f)) salida[i] = 0.f;
    m_cuadros += n;
}

bool Decodificador::leer(std::vector<float> &salida) {
    if (m_fin) return false;
    const size_t inicio = salida.size();
    while (salida.size() == inicio) {
        int e = avcodec_receive_frame(m_cod, m_cua);
        if (e == 0) {
            m_seguidos = 0;
            const AVStream *s = m_fmt->streams[m_flujo];
            if (m_saltarHastaMs >= 0 && m_cua->best_effort_timestamp != AV_NOPTS_VALUE) {
                // Tras una búsqueda se descartan los cuadros anteriores al punto pedido.
                const int64_t base = s->start_time != AV_NOPTS_VALUE ? s->start_time : 0;
                const int64_t ms = av_rescale_q(m_cua->best_effort_timestamp - base, s->time_base, AVRational{1, 1000});
                const int64_t dur = m_cua->sample_rate > 0 ? m_cua->nb_samples * 1000LL / m_cua->sample_rate : 0;
                if (ms + dur < m_saltarHastaMs) { av_frame_unref(m_cua); continue; }
                // El primer cuadro útil se recorta para caer justo en el punto pedido.
                if (ms < m_saltarHastaMs) m_recorte = (m_saltarHastaMs - ms) * m_frecSal / 1000;
            }
            m_saltarHastaMs = -1;
            if (m_cua->nb_samples > 0) convertir(m_cua, salida);
            if (m_recorte > 0) {
                const int64_t hay = int64_t(salida.size() - inicio) / m_canSal, q = std::min(hay, m_recorte);
                salida.erase(salida.begin() + std::ptrdiff_t(inicio), salida.begin() + std::ptrdiff_t(inicio) + q * m_canSal);
                m_recorte -= q;
            }
            av_frame_unref(m_cua);
            continue;
        }
        if (e == AVERROR_EOF) {
            convertir(nullptr, salida);
            m_fin = true;
            if (m_cuadros == 0 && !m_busco) throw ErrorAudio("El archivo no contiene audio que se pueda decodificar");
            return salida.size() > inicio;
        }
        if (e != AVERROR(EAGAIN)) {
            ++m_errores;
            if (++m_seguidos > 400) throw ErrorAudio("Demasiados fragmentos dañados seguidos: " + textoError(e));
            if (m_finEntrada) { m_fin = true; if (!m_cuadros) throw ErrorAudio(textoError(e)); return false; }
        }
        renovarPlazo();
        e = av_read_frame(m_fmt, m_paq);
        if (e < 0) {
            if (e == AVERROR_EXIT) throw ErrorAudio(m_cancelar ? QString("Lectura cancelada") : textoError(e));
            if (e == AVERROR(EIO) && m_cuadros == 0) throw ErrorAudio(textoError(e));
            if (e != AVERROR_EOF) ++m_errores;
            if (!m_finEntrada) { m_finEntrada = true; avcodec_send_packet(m_cod, nullptr); }
            continue;
        }
        if (m_paq->stream_index == m_flujo) {
            const int r = avcodec_send_packet(m_cod, m_paq);
            if (r < 0 && r != AVERROR(EAGAIN)) {
                ++m_errores;
                if (++m_seguidos > 400) { av_packet_unref(m_paq); throw ErrorAudio("Demasiados fragmentos dañados seguidos: " + textoError(r)); }
            }
        }
        av_packet_unref(m_paq);
    }
    return true;
}

void Decodificador::buscar(qint64 ms) {
    renovarPlazo();
    if (ms < 0) ms = 0;
    if (m_info.duracionMs > 0 && ms > m_info.duracionMs) ms = m_info.duracionMs;
    const AVStream *s = m_fmt->streams[m_flujo];
    const int64_t base = s->start_time != AV_NOPTS_VALUE ? s->start_time : 0;
    const int64_t t = av_rescale_q(ms, AVRational{1, 1000}, s->time_base) + base;
    // En estos formatos la búsqueda directa es imprecisa: se vuelve al inicio y se descarta contando muestras.
    const bool contar = m_cod->codec_id >= AV_CODEC_ID_ADPCM_IMA_QT && m_cod->codec_id < AV_CODEC_ID_AMR_NB;
    m_recorte = contar ? ms * m_frecSal / 1000 : 0;
    int e = av_seek_frame(m_fmt, m_flujo, contar ? base : t, AVSEEK_FLAG_BACKWARD);
    if (e < 0) e = avformat_seek_file(m_fmt, m_flujo, INT64_MIN, t, INT64_MAX, AVSEEK_FLAG_ANY);
    if (e < 0) {
        // Sin índice, como muchos RealAudio: se abre de nuevo y se lee desde el comienzo hasta el punto pedido.
        liberar();
        m_flujo = -1;
        abrir();
        m_recorte = ms * m_frecSal / 1000;
        m_saltarHastaMs = -1;
        m_finEntrada = m_fin = false; m_seguidos = 0; m_busco = true;
        return;
    }
    avcodec_flush_buffers(m_cod);
    swr_free(&m_swr);
    m_finEntrada = m_fin = false;
    m_seguidos = 0;
    m_busco = true;
    m_saltarHastaMs = contar ? -1 : ms;
}

// ---------------------------------------------------------------- etiquetas

namespace {
struct Abierto {
    AVFormatContext *f = nullptr;
    std::chrono::steady_clock::time_point plazo = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    static int cb(void *p) { return std::chrono::steady_clock::now() > static_cast<Abierto *>(p)->plazo; }
    explicit Abierto(const QString &ruta) {
        silenciarBiblioteca();
        f = avformat_alloc_context();
        if (!f) throw ErrorAudio(Decodificador::textoError(AVERROR(ENOMEM)));
        f->interrupt_callback = {&Abierto::cb, this};
        const int e = avformat_open_input(&f, ("file:" + QFile::encodeName(ruta)).constData(), nullptr, nullptr);
        if (e < 0) throw ErrorAudio(Decodificador::textoError(e));
    }
    ~Abierto() { if (f) avformat_close_input(&f); }
};
QString texto(const char *v) {
    // Muchas etiquetas antiguas vienen en otra codificación: si no es Unicode válido se lee como latina.
    const QByteArray b(v);
    QString s = QString::fromUtf8(b);
    if (s.contains(QChar(0xFFFD))) s = QString::fromLatin1(b);
    s.remove(QChar(0));
    return s.trimmed().left(500);
}
int numero(const QString &s) {
    static const QRegularExpression re("\\d+");
    const auto m = re.match(s);
    const int v = m.hasMatch() ? m.captured().toInt() : 0;
    return v < 0 || v > 99999 ? 0 : v;
}
}

Etiquetas Decodificador::leerEtiquetas(const QString &ruta) {
    Abierto a(ruta);
    int fl = av_find_best_stream(a.f, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    const auto incompleto = [&] {
        if (fl < 0) return true;
        const AVStream *s = a.f->streams[fl];
        const bool sinDuracion = (a.f->duration == AV_NOPTS_VALUE || a.f->duration <= 0) && (s->duration == AV_NOPTS_VALUE || s->duration <= 0);
        return sinDuracion || s->codecpar->sample_rate <= 0 || s->codecpar->ch_layout.nb_channels <= 0;
    };
    // El análisis profundo solo se hace si el encabezado no basta: así el escaneo es rápido.
    if (incompleto()) {
        avformat_find_stream_info(a.f, nullptr);
        fl = av_find_best_stream(a.f, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    }
    if (fl < 0) throw ErrorAudio(textoError(AVERROR_STREAM_NOT_FOUND));
    Etiquetas t;
    llenarInfo(t.info, a.f, a.f->streams[fl]);
    if (t.info.duracionMs <= 0) {
        // Flujos sin encabezado de duración: se suman las duraciones de sus fragmentos.
        AVPacket *p = av_packet_alloc();
        const AVStream *s = a.f->streams[fl];
        int64_t suma = 0, muestras = 0;
        while (p && av_read_frame(a.f, p) >= 0) {
            if (p->stream_index == fl) { suma += p->duration; muestras += std::max(0, av_get_audio_frame_duration2(s->codecpar, p->size)); }
            av_packet_unref(p);
        }
        av_packet_free(&p);
        if (suma > 0) t.info.duracionMs = av_rescale_q(suma, s->time_base, AVRational{1, 1000});
        else if (muestras > 0 && s->codecpar->sample_rate > 0) t.info.duracionMs = muestras * 1000 / s->codecpar->sample_rate;
    }
    if (t.info.tasa <= 0 && t.info.duracionMs > 0) t.info.tasa = QFileInfo(ruta).size() * 8000 / t.info.duracionMs;
    const auto leer = [&](const AVDictionary *d) {
        const AVDictionaryEntry *e = nullptr;
        while ((e = av_dict_get(d, "", e, AV_DICT_IGNORE_SUFFIX))) {
            const QByteArray k = QByteArray(e->key).toLower();
            const QString v = texto(e->value);
            if (v.isEmpty()) continue;
            const auto poner2 = [](QString &c, const QString &x) { if (c.isEmpty()) c = x; };
            const auto poner = [&](QString &c) { poner2(c, v); };
            if (k == "title") poner(t.titulo);
            else if (k == "artist") poner(t.artista);
            else if (k == "album_artist" || k == "albumartist" || k == "album artist") poner(t.albumArtista);
            else if (k == "album") poner(t.album);
            else if (k == "genre") poner(t.genero);
            else if (k == "comment" || k == "description") { for (const QString &l : v.split('\n')) if (l.startsWith("Colaboradores: ")) { const QString c = l.mid(15).trimmed(); poner2(t.colaboradores, c); } }
            else if ((k == "date" || k == "year" || k == "originaldate") && !t.anio) t.anio = numero(v.left(4));
            else if ((k == "track" || k == "tracknumber") && !t.numero) t.numero = numero(v);
            else if ((k == "disc" || k == "discnumber") && !t.disco) t.disco = numero(v);
        }
    };
    leer(a.f->metadata);
    leer(a.f->streams[fl]->metadata);
    return t;
}

QString Decodificador::etiqueta(const QString &ruta, const QStringList &nombres) {
    Abierto a(ruta);
    QString r;
    const auto mirar = [&](AVDictionary *d) {
        const AVDictionaryEntry *e = nullptr;
        while (r.isEmpty() && (e = av_dict_get(d, "", e, AV_DICT_IGNORE_SUFFIX))) if (nombres.contains(QString::fromUtf8(e->key).toLower())) r = QString::fromUtf8(e->value).trimmed();
    };
    mirar(a.f->metadata);
    for (unsigned i = 0; i < a.f->nb_streams && r.isEmpty(); ++i) mirar(a.f->streams[i]->metadata);
    return r;
}

QByteArray Decodificador::leerCaratula(const QString &ruta) {
    Abierto a(ruta);
    const auto buscarImagen = [&]() -> QByteArray {
        for (unsigned i = 0; i < a.f->nb_streams; ++i) {
            const AVStream *s = a.f->streams[i];
            if ((s->disposition & AV_DISPOSITION_ATTACHED_PIC) && s->attached_pic.size > 0)
                return QByteArray(reinterpret_cast<const char *>(s->attached_pic.data), s->attached_pic.size);
        }
        return {};
    };
    QByteArray b = buscarImagen();
    if (b.isEmpty() && a.f->nb_streams == 0) { avformat_find_stream_info(a.f, nullptr); b = buscarImagen(); }
    return b;
}
