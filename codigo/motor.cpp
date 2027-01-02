// SPDX-License-Identifier: GPL-3.0-or-later
#include "motor.h"
#include "registro.h"
#include <cstring>
#include <pulse/pulseaudio.h>

namespace {
struct Cerrojo {
    pa_threaded_mainloop *b;
    explicit Cerrojo(pa_threaded_mainloop *x) : b(x) { if (b) pa_threaded_mainloop_lock(b); }
    ~Cerrojo() { if (b) pa_threaded_mainloop_unlock(b); }
};
}

Motor::Motor(QObject *padre) : QObject(padre) {
    qRegisterMetaType<InfoAudio>();
    qRegisterMetaType<QVector<SalidaAudio>>();
    m_sonda.setInterval(60);
    connect(&m_sonda, &QTimer::timeout, this, &Motor::sondear);
    m_hilo = std::thread([this] { hilo(); });
}

Motor::~Motor() {
    {
        std::lock_guard l(m_mOrden);
        m_salir = true;
    }
    m_cv.notify_all();
    if (m_hilo.joinable()) m_hilo.join();
}

// ------------------------------------------------------------- órdenes (interfaz)

void Motor::reproducir(const QString &ruta, qint64 ficha, qint64 desdeMs, bool enPausa) {
    {
        std::lock_guard l(m_mOrden);
        m_orden.abrir = true;
        m_orden.ruta = ruta; m_orden.ficha = ficha; m_orden.ms = desdeMs; m_orden.enPausa = enPausa;
        m_orden.buscar = m_orden.detener = m_orden.siguiente = false;
        m_orden.pausa = -1;
        m_hayOrden = true;
    }
    m_cv.notify_one();
    m_esperaInicio = true;
    ponerEstado(enPausa ? EnPausa : Reproduciendo);
    m_sonda.start();
}
void Motor::prepararSiguiente(const QString &ruta, qint64 ficha) {
    { std::lock_guard l(m_mOrden); m_orden.siguiente = true; m_orden.rutaSig = ruta; m_orden.fichaSig = ficha; m_hayOrden = true; }
    m_cv.notify_one();
}
void Motor::pausar() {
    if (m_estado != Reproduciendo) return;
    { std::lock_guard l(m_mOrden); m_orden.pausa = 1; m_hayOrden = true; }
    m_cv.notify_one();
    ponerEstado(EnPausa);
}
void Motor::reanudar() {
    if (m_estado != EnPausa) return;
    { std::lock_guard l(m_mOrden); m_orden.pausa = 0; m_hayOrden = true; }
    m_cv.notify_one();
    ponerEstado(Reproduciendo);
    m_sonda.start();
}
void Motor::detener() {
    { std::lock_guard l(m_mOrden); m_orden = Orden{}; m_orden.detener = true; m_hayOrden = true; }
    m_cv.notify_one();
    m_fichaActual = 0;
    ponerEstado(Detenido);
}
void Motor::buscar(qint64 ms) {
    if (m_estado == Detenido) return;
    { std::lock_guard l(m_mOrden);
      if (m_orden.abrir) m_orden.ms = ms; else { m_orden.buscar = true; m_orden.buscarMs = ms; }
      m_hayOrden = true; }
    m_cv.notify_one();
}
void Motor::setVolumen(float v) { m_volumen = std::clamp(v, 0.f, 1.f); }
void Motor::setSilencio(bool s) { m_silencio = s; }
void Motor::setEcualizador(const AjusteEcualizador &a) {
    { std::lock_guard l(m_mEq); m_ajuste = a; }
    m_eqNuevo = true;
}
void Motor::setModo(ModoCanales m) {
    if (m_modo.exchange(int(m)) == int(m)) return;
    { std::lock_guard l(m_mOrden); m_orden.reabrir = true; m_hayOrden = true; }
    m_cv.notify_one();
}
void Motor::setSalida(const QString &n) {
    { std::lock_guard l(m_mSalida); if (m_salida == n) return; m_salida = n; }
    { std::lock_guard l(m_mOrden); m_orden.reabrir = true; m_hayOrden = true; }
    m_cv.notify_one();
}
void Motor::pedirSalidas() {
    { std::lock_guard l(m_mOrden); m_orden.listar = true; m_hayOrden = true; }
    m_cv.notify_one();
}
void Motor::probarParlantes() {
    { std::lock_guard l(m_mOrden); m_orden = Orden{}; m_orden.probar = true; m_hayOrden = true; }
    m_cv.notify_one();
    ponerEstado(Reproduciendo);
    m_sonda.start();
}
void Motor::ponerEstado(Estado e) {
    if (m_estado.exchange(e) != e) emit estadoCambiado(e);
}

// ------------------------------------------------------------- posición

qint64 Motor::posicionMs() const {
    const qint64 oido = std::max<qint64>(0, m_cons - m_latencia);
    std::lock_guard l(m_mMarcas);
    if (m_marcas.empty()) return 0;
    const Marca *m = &m_marcas.front();
    for (const auto &x : m_marcas) if (x.cuadro <= oido) m = &x;
    qint64 p = m->baseMs + std::max<qint64>(0, oido - m->cuadro) * 1000 / m_frec;
    if (m->info.duracionMs > 0) p = std::min(p, m->info.duracionMs);
    return p;
}

void Motor::marcar(qint64 ficha, qint64 baseMs, const InfoAudio &i, bool prueba) {
    std::lock_guard l(m_mMarcas);
    m_marcas.push_back({m_prod, ficha, baseMs, i, prueba});
}

// Corre en la interfaz: detecta qué pista se está oyendo de verdad.
void Motor::sondear() {
    protegido("Seguimiento de la reproducción", [this] {
        const qint64 oido = m_cons - m_latencia;
        bool cambio = false;
        Marca actual{};
        {
            std::lock_guard l(m_mMarcas);
            while (m_marcas.size() > 1 && m_marcas[1].cuadro <= oido) m_marcas.pop_front();
            if (!m_marcas.empty() && m_marcaNueva) { m_ultimaMarca = -1; m_marcaNueva = false; }
            if (!m_marcas.empty() && m_marcas.front().cuadro != m_ultimaMarca && (m_marcas.front().cuadro <= oido || m_ultimaMarca < 0)) {
                actual = m_marcas.front();
                m_ultimaMarca = actual.cuadro;
                cambio = true;
            }
        }
        if (cambio) {
            m_esperaInicio = false;
            if (actual.prueba) emit parlanteEnPrueba(int(actual.ficha));
            else if (actual.ficha != m_fichaActual || actual.baseMs == 0) {
                m_fichaActual = actual.ficha;
                m_infoActual = actual.info;
                emit pistaIniciada(actual.ficha, actual.info);
            } else m_infoActual = actual.info;
        }
        if (m_terminado.exchange(false)) {
            emit parlanteEnPrueba(-1);
            ponerEstado(Detenido);
            m_fichaActual = 0;
            emit colaTerminada();
        }
        if (m_estado != Reproduciendo && !m_esperaInicio) m_sonda.stop();
    });
}

void Motor::copiarOnda(float *izq, float *der, int n) const {
    const qint64 fin = m_visPos - m_latencia;
    for (int i = 0; i < n; ++i) {
        const qint64 p = fin - n + i;
        if (p < 0 || m_estado != Reproduciendo) { izq[i] = der[i] = 0; continue; }
        izq[i] = m_visI[size_t(p) % VIS].load(std::memory_order_relaxed);
        der[i] = m_visD[size_t(p) % VIS].load(std::memory_order_relaxed);
    }
}

std::array<float, MAX_CANALES> Motor::niveles() {
    std::array<float, MAX_CANALES> r{};
    for (int i = 0; i < MAX_CANALES; ++i) r[size_t(i)] = m_nivel[size_t(i)].exchange(0.f);
    return r;
}

// ------------------------------------------------------------- servidor de sonido

static void cbContexto(pa_context *, void *yo) { pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop *>(yo), 0); }
static void cbFlujo(pa_stream *, void *yo) { pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop *>(yo), 0); }

// Un servidor congelado no avisa nada. Pasado el plazo se corta la conexión, y el hilo sigue como si se hubiera caído.
// Se usa con el cerrojo del bucle puesto.
class Plazo {
public:
    Plazo(pa_threaded_mainloop *b, pa_context *c) : m_b(b), m_c(c), m_e(pa_context_rttime_new(c, pa_rtclock_now() + 6 * PA_USEC_PER_SEC, [](pa_mainloop_api *, pa_time_event *, const timeval *, void *u) {
        auto *p = static_cast<Plazo *>(u); p->m_vencido = true; pa_threaded_mainloop_signal(p->m_b, 0);
    }, this)) {}
    ~Plazo() { if (m_e) pa_threaded_mainloop_get_api(m_b)->time_free(m_e); }
    Plazo(const Plazo &) = delete;
    Plazo &operator=(const Plazo &) = delete;
    bool esperar() {
        if (!m_vencido) pa_threaded_mainloop_wait(m_b);
        if (!m_vencido) return true;
        Registro::aviso("Salida de audio", "El servidor de sonido no responde");
        pa_context_disconnect(m_c);
        return false;
    }
private:
    pa_threaded_mainloop *m_b; pa_context *m_c; bool m_vencido = false; pa_time_event *m_e;
};

bool Motor::conectar() {
    if (m_ctx && !m_roto) {
        Cerrojo c(m_bucle);
        if (pa_context_get_state(m_ctx) == PA_CONTEXT_READY) return true;
    }
    desconectar();
    m_roto = false;
    m_bucle = pa_threaded_mainloop_new();
    if (!m_bucle) return false;
    pa_proplist *pl = pa_proplist_new();
    pa_proplist_sets(pl, PA_PROP_APPLICATION_NAME, "Lumo");
    pa_proplist_sets(pl, PA_PROP_APPLICATION_ID, "org.lumo.Reproductor");
    pa_proplist_sets(pl, PA_PROP_APPLICATION_ICON_NAME, "org.lumo.Reproductor");
    pa_proplist_sets(pl, PA_PROP_MEDIA_ROLE, "music");
    m_ctx = pa_context_new_with_proplist(pa_threaded_mainloop_get_api(m_bucle), "Lumo", pl);
    pa_proplist_free(pl);
    if (!m_ctx) { desconectar(); return false; }
    pa_context_set_state_callback(m_ctx, cbContexto, m_bucle);
    if (pa_context_connect(m_ctx, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0 || pa_threaded_mainloop_start(m_bucle) < 0) { desconectar(); return false; }
    bool listo = false;
    {
        Cerrojo c(m_bucle);
        Plazo plazo(m_bucle, m_ctx);
        for (;;) {
            const auto e = pa_context_get_state(m_ctx);
            if (e == PA_CONTEXT_READY) { listo = true; break; }
            if (!PA_CONTEXT_IS_GOOD(e) || !plazo.esperar()) break;
        }
    }
    if (!listo) desconectar();
    return listo;
}

void Motor::desconectar() {
    cerrarFlujo();
    if (m_bucle) pa_threaded_mainloop_stop(m_bucle);
    if (m_ctx) { pa_context_set_state_callback(m_ctx, nullptr, nullptr); pa_context_disconnect(m_ctx); pa_context_unref(m_ctx); m_ctx = nullptr; }
    if (m_bucle) { pa_threaded_mainloop_free(m_bucle); m_bucle = nullptr; }
}

void Motor::cerrarFlujo() {
    if (!m_flujo) return;
    Cerrojo c(m_bucle);
    pa_stream_set_state_callback(m_flujo, nullptr, nullptr);
    pa_stream_set_write_callback(m_flujo, nullptr, nullptr);
    pa_stream_disconnect(m_flujo);
    pa_stream_unref(m_flujo);
    m_flujo = nullptr;
}

static void cbExito(pa_stream *, int, void *b) { pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop *>(b), 0); }

static void esperar(pa_threaded_mainloop *b, pa_context *ctx, pa_operation *o) {
    if (!o) return;
    Plazo plazo(b, ctx);
    while (pa_operation_get_state(o) == PA_OPERATION_RUNNING && PA_CONTEXT_IS_GOOD(pa_context_get_state(ctx)) && plazo.esperar()) {}
    if (pa_operation_get_state(o) == PA_OPERATION_RUNNING) pa_operation_cancel(o);
    pa_operation_unref(o);
}

struct Consulta {
    pa_threaded_mainloop *b;
    QString predeterminada;
    QVector<SalidaAudio> lista;
};

void Motor::listar() {
    Consulta q{m_bucle, {}, {}};
    if (!conectar()) { emit salidasListas({}); return; }
    q.b = m_bucle;
    {
        Cerrojo c(m_bucle);
        esperar(m_bucle, m_ctx, pa_context_get_server_info(m_ctx, [](pa_context *, const pa_server_info *i, void *u) {
            auto *q = static_cast<Consulta *>(u);
            if (i && i->default_sink_name) q->predeterminada = QString::fromUtf8(i->default_sink_name);
            pa_threaded_mainloop_signal(q->b, 0);
        }, &q));
        esperar(m_bucle, m_ctx, pa_context_get_sink_info_list(m_ctx, [](pa_context *, const pa_sink_info *i, int fin, void *u) {
            auto *q = static_cast<Consulta *>(u);
            if (i && !fin) q->lista.append({QString::fromUtf8(i->name), QString::fromUtf8(i->description ? i->description : i->name), i->sample_spec.channels, int(i->sample_spec.rate), false});
            if (fin) pa_threaded_mainloop_signal(q->b, 0);
        }, &q));
    }
    for (auto &s : q.lista) s.predeterminada = s.nombre == q.predeterminada;
    emit salidasListas(q.lista);
}

// Averigua canales y frecuencia del dispositivo elegido para respetar su reloj.
void Motor::consultarSalida() {
    QString nombre;
    { std::lock_guard l(m_mSalida); nombre = m_salida; }
    Consulta q{m_bucle, {}, {}};
    Cerrojo c(m_bucle);
    const auto pedir = [&](const QByteArray &n) {
        esperar(m_bucle, m_ctx, pa_context_get_sink_info_by_name(m_ctx, n.constData(), [](pa_context *, const pa_sink_info *i, int fin, void *u) {
            auto *q = static_cast<Consulta *>(u);
            if (i && !fin) q->lista.append({QString::fromUtf8(i->name), QString::fromUtf8(i->description ? i->description : i->name), i->sample_spec.channels, int(i->sample_spec.rate), false});
            if (fin) pa_threaded_mainloop_signal(q->b, 0);
        }, &q));
    };
    pedir(nombre.isEmpty() ? QByteArray("@DEFAULT_SINK@") : nombre.toUtf8());
    if (q.lista.isEmpty() && !nombre.isEmpty()) {
        Registro::aviso("Salida de audio", "El dispositivo elegido no está conectado; se usa el predeterminado");
        pedir("@DEFAULT_SINK@");
    }
    if (!q.lista.isEmpty()) {
        m_canDispositivo = q.lista[0].canales;
        m_dispositivo = q.lista[0].descripcion;
        const int f = q.lista[0].frecuencia;
        m_frec = f >= 8000 && f <= 384000 ? f : 48000;
    }
}

bool Motor::abrirFlujo(int canales) {
    cerrarFlujo();
    if (!m_ctx) return false;
    m_canales = m_canAnillo = canales;
    m_cap = size_t(m_frec) * 2;
    m_anillo.assign(m_cap * size_t(canales), 0.f);
    m_prod = m_cons = 0;
    m_visPos = 0;
    m_ganancia = 0;
    m_latencia = 0;
    m_eq = Ecualizador{};
    m_eqNuevo = true;
    m_envolvente.configurar(m_frec);
    { std::lock_guard l(m_mMarcas); m_marcas.clear(); }

    pa_sample_spec ss{PA_SAMPLE_FLOAT32LE, uint32_t(m_frec.load()), uint8_t(canales)};
    pa_channel_map cm;
    pa_channel_map_init(&cm);
    static const pa_channel_position_t orden[8] = {PA_CHANNEL_POSITION_FRONT_LEFT, PA_CHANNEL_POSITION_FRONT_RIGHT, PA_CHANNEL_POSITION_FRONT_CENTER, PA_CHANNEL_POSITION_LFE,
                                                   PA_CHANNEL_POSITION_REAR_LEFT, PA_CHANNEL_POSITION_REAR_RIGHT, PA_CHANNEL_POSITION_SIDE_LEFT, PA_CHANNEL_POSITION_SIDE_RIGHT};
    cm.channels = uint8_t(canales);
    for (int i = 0; i < canales; ++i) cm.map[i] = orden[i];

    QByteArray dispositivo;
    { std::lock_guard l(m_mSalida); dispositivo = m_salida.toUtf8(); }
    bool ok = false;
    for (int intento = 0; intento < 2 && !ok; ++intento) {
        Cerrojo c(m_bucle);
        m_flujo = pa_stream_new(m_ctx, "Música", &ss, &cm);
        if (!m_flujo) break;
        pa_stream_set_state_callback(m_flujo, cbFlujo, m_bucle);
        pa_stream_set_write_callback(m_flujo, &Motor::cbEscribir, this);
        pa_buffer_attr ba;
        ba.maxlength = ba.prebuf = ba.minreq = ba.fragsize = uint32_t(-1);
        ba.tlength = uint32_t(pa_usec_to_bytes(120 * PA_USEC_PER_MSEC, &ss));
        const auto op = pa_stream_flags_t(PA_STREAM_START_CORKED | PA_STREAM_INTERPOLATE_TIMING | PA_STREAM_AUTO_TIMING_UPDATE | PA_STREAM_ADJUST_LATENCY);
        const char *d = dispositivo.isEmpty() || intento ? nullptr : dispositivo.constData();
        if (pa_stream_connect_playback(m_flujo, d, &ba, op, nullptr, nullptr) >= 0) {
            Plazo plazo(m_bucle, m_ctx);
            for (;;) {
                const auto e = pa_stream_get_state(m_flujo);
                if (e == PA_STREAM_READY) { ok = true; break; }
                if (!PA_STREAM_IS_GOOD(e) || !plazo.esperar()) break;
            }
        }
        if (!ok) {
            pa_stream_set_state_callback(m_flujo, nullptr, nullptr);
            pa_stream_set_write_callback(m_flujo, nullptr, nullptr);
            pa_stream_unref(m_flujo);
            m_flujo = nullptr;
        }
        if (!PA_CONTEXT_IS_GOOD(pa_context_get_state(m_ctx))) { m_roto = true; break; }
    }
    m_corcho = true;
    if (ok) emit salidaAbierta(canales, m_frec, m_dispositivo, m_canDispositivo);
    return ok;
}

void Motor::corcho(bool c) {
    if (!m_flujo || m_corcho == c) return;
    Cerrojo cer(m_bucle);
    if (pa_operation *o = pa_stream_cork(m_flujo, c, nullptr, nullptr)) pa_operation_unref(o);
    m_corcho = c;
}

// Descarta todo lo pendiente (al saltar o cambiar de pista a mano).
void Motor::vaciar() {
    if (!m_flujo) return;
    Cerrojo c(m_bucle);
    m_prod = m_cons = 0;
    m_visPos = 0;
    m_latencia = 0;
    m_ganancia = 0;
    esperar(m_bucle, m_ctx, pa_stream_flush(m_flujo, cbExito, m_bucle));
    { std::lock_guard l(m_mMarcas); m_marcas.clear(); }
    m_marcaNueva = true;
}

void Motor::cbEscribir(pa_stream *, size_t n, void *yo) { static_cast<Motor *>(yo)->alEscribir(n); }

// Hilo de sonido: sin memoria dinámica ni esperas.
void Motor::alEscribir(size_t bytes) {
    pa_usec_t us = 0;
    int neg = 0;
    if (pa_stream_get_latency(m_flujo, &us, &neg) >= 0 && !neg) m_latencia = qint64(us) * m_frec / 1000000;
    const int can = m_canAnillo;
    const size_t tamCuadro = size_t(can) * sizeof(float);
    while (bytes >= tamCuadro) {
        void *p = nullptr;
        size_t n = bytes;
        if (pa_stream_begin_write(m_flujo, &p, &n) < 0 || !p) return;
        n -= n % tamCuadro;
        if (!n) { pa_stream_cancel_write(m_flujo); return; }
        auto *d = static_cast<float *>(p);
        const size_t cuadros = n / tamCuadro;
        const size_t hay = std::min(cuadros, ocupado());
        const size_t ini = size_t(m_cons.load() % qint64(m_cap));
        const size_t a = std::min(hay, m_cap - ini);
        std::memcpy(d, m_anillo.data() + ini * size_t(can), a * tamCuadro);
        std::memcpy(d + a * size_t(can), m_anillo.data(), (hay - a) * tamCuadro);
        std::memset(d + hay * size_t(can), 0, (cuadros - hay) * tamCuadro);

        if (m_eqNuevo) {
            if (std::unique_lock l(m_mEq, std::try_to_lock); l) { m_eqNuevo = false; m_eq.configurar(m_ajuste, m_frec); }
        }
        m_eq.procesar(d, int(hay), can);
        if (m_eq.activo() || m_modo == int(ModoCanales::SieteEnvolvente)) m_lim.procesar(d, int(hay), can, m_frec);

        qint64 v = m_visPos;
        std::array<float, MAX_CANALES> pico{};
        const float meta = m_silencio ? 0.f : m_volumen * m_volumen * m_volumen; // curva perceptual
        const float paso = 1.f / (0.012f * float(m_frec));
        for (size_t i = 0; i < hay; ++i) {
            float *c = d + i * size_t(can);
            m_visI[size_t(v) % VIS].store(c[0], std::memory_order_relaxed);
            m_visD[size_t(v) % VIS].store(c[1], std::memory_order_relaxed);
            ++v;
            m_ganancia += std::clamp(meta - m_ganancia, -paso, paso);
            for (int k = 0; k < can; ++k) {
                pico[size_t(k)] = std::max(pico[size_t(k)], std::abs(c[k]));
                c[k] *= m_ganancia;
            }
        }
        m_visPos = v;
        for (int k = 0; k < can; ++k) {
            auto &nv = m_nivel[size_t(k)];
            if (pico[size_t(k)] > nv.load(std::memory_order_relaxed)) nv.store(pico[size_t(k)], std::memory_order_relaxed);
        }
        m_cons += qint64(hay);
        if (pa_stream_write(m_flujo, p, n, nullptr, 0, PA_SEEK_RELATIVE) < 0) return;
        bytes -= std::min(bytes, n);
    }
}

// ------------------------------------------------------------- anillo

size_t Motor::ocupado() const { return size_t(std::max<qint64>(0, m_prod - m_cons)); }
size_t Motor::libre() const { return m_cap - std::min(m_cap, ocupado()); }
size_t Motor::empujar(const float *d, size_t cuadros) {
    const size_t n = std::min(cuadros, libre()), can = size_t(m_canAnillo);
    const size_t ini = size_t(m_prod.load() % qint64(m_cap)), a = std::min(n, m_cap - ini);
    std::memcpy(m_anillo.data() + ini * can, d, a * can * sizeof(float));
    std::memcpy(m_anillo.data(), d + a * can, (n - a) * can * sizeof(float));
    m_prod += qint64(n);
    return n;
}

// ------------------------------------------------------------- hilo de decodificación

int Motor::canalesPara(const InfoAudio &i) const {
    switch (ModoCanales(m_modo.load())) {
    case ModoCanales::Estereo: return 2;
    case ModoCanales::Cinco: return 6;
    case ModoCanales::Siete:
    case ModoCanales::SieteEnvolvente: return 8;
    case ModoCanales::Automatico: break;
    }
    const int n = i.canales <= 2 ? 2 : i.canales <= 6 ? 6 : 8;
    return m_canDispositivo >= 8 ? n : m_canDispositivo >= 6 ? std::min(n, 6) : 2;
}

std::unique_ptr<Decodificador> Motor::abrirArchivo(const QString &ruta, qint64 ms, int &canales) {
    // La cantidad de canales del archivo solo se conoce al abrirlo.
    auto d = std::make_unique<Decodificador>(ruta, m_frec, 2);
    canales = canalesPara(d->info());
    d->setCanales(canales);
    if (ms > 0) protegido("Posición inicial", [&] { d->buscar(ms); });
    return d;
}

void Motor::atender(Orden o) {
    if (o.detener) {
        corcho(true);
        vaciar();
        m_dec.reset(); m_decSig.reset();
        m_rutaSig.clear();
        m_ruta.clear();
        m_probando = false;
        cerrarFlujo(); // detenido no ocupa el dispositivo
    }
    if (o.listar) listar();
    if (o.siguiente) {
        m_rutaSig = o.rutaSig; m_fichaSig = o.fichaSig;
        m_decSig.reset();
    }
    if (o.probar) {
        m_dec.reset(); m_decSig.reset(); m_rutaSig.clear(); m_ruta.clear();
        if (!conectar()) throw std::runtime_error("Sin conexión con el servidor de sonido");
        consultarSalida();
        if (!abrirFlujo(8)) throw std::runtime_error("No se pudo abrir la salida de ocho canales");
        m_probando = true; m_canalPrueba = 0; m_finDatos = false; m_avisadoFin = false;
        m_marcaNueva = true;
        generarPrueba();
        corcho(false);
        return;
    }
    if (o.reabrir && !o.abrir && m_dec && !m_probando) {
        // Cambió el modo de canales o el dispositivo: se retoma donde iba.
        const qint64 pos = posicionMs();
        qint64 ficha = m_ficha;
        { std::lock_guard l(m_mMarcas); if (!m_marcas.empty()) ficha = m_marcas.front().ficha; }
        o.abrir = o.conservarSiguiente = true; o.ruta = m_ruta; o.ficha = m_ficha; o.ms = ficha == m_ficha ? pos : 0; o.enPausa = m_corcho;
        if (o.pausa >= 0) o.enPausa = o.pausa == 1;
        cerrarFlujo();
    } else if (o.reabrir && !o.abrir) cerrarFlujo();
    if (o.abrir) {
        m_probando = false;
        m_dec.reset();
        if (o.reabrir) cerrarFlujo();
        if (!o.siguiente && !o.conservarSiguiente) { m_decSig.reset(); m_rutaSig.clear(); }
        if (o.conservarSiguiente) m_decSig.reset(); // pudo cambiar la cantidad de canales
        m_ruta = o.ruta; m_ficha = o.ficha;
        m_finDatos = false; m_avisadoFin = false; m_terminado = false;
        if (!conectar()) {
            reintentarLuego(o);
            throw std::runtime_error("Sin conexión con el servidor de sonido; se reintenta cada dos segundos");
        }
        consultarSalida();
        int canales = 2;
        try {
            m_dec = abrirArchivo(o.ruta, o.ms, canales);
        } catch (const std::exception &e) {
            corcho(true);
            vaciar();
            m_esperaInicio = false;
            emit errorPista(o.ficha, QString::fromUtf8(e.what()), 0);
            return;
        }
        // El flujo se reutiliza solo si coincide en canales y frecuencia.
        bool sirve = false;
        if (m_flujo && !m_roto && m_canales == canales) {
            Cerrojo c(m_bucle);
            const pa_sample_spec *ss = pa_stream_get_sample_spec(m_flujo);
            sirve = pa_stream_get_state(m_flujo) == PA_STREAM_READY && ss && int(ss->rate) == m_frec;
        }
        if (sirve) vaciar();
        else if (!abrirFlujo(canales)) {
            m_dec.reset();
            reintentarLuego(o);
            throw std::runtime_error("No se pudo abrir la salida de audio; se reintenta cada dos segundos");
        }
        m_marcaNueva = true;
        marcar(o.ficha, o.ms, m_dec->info());
        decodificarTramo();
        corcho(o.enPausa);
    } else if (o.buscar && m_dec) {
        qint64 ficha = m_ficha;
        { std::lock_guard l(m_mMarcas); if (!m_marcas.empty()) ficha = m_marcas.front().ficha; }
        if (ficha != m_ficha) {
            emit busquedaPendiente(o.buscarMs);
            return;
        }
        m_dec->buscar(o.buscarMs);
        vaciar();
        m_finDatos = false; m_avisadoFin = false; m_terminado = false;
        marcar(m_ficha, std::max<qint64>(1, o.buscarMs), m_dec->info());
        decodificarTramo();
    }
    if (o.pausa >= 0) corcho(o.pausa == 1);
}

// Conserva la orden para repetirla cuando vuelva el sonido, sin pisar una más reciente.
void Motor::reintentarLuego(Orden o) {
    m_faltaConexion = true;
    std::lock_guard l(m_mOrden);
    if (m_orden.abrir || m_orden.detener || m_orden.probar) return;
    if (m_orden.pausa >= 0) o.enPausa = m_orden.pausa == 1;
    if (m_orden.siguiente) { o.siguiente = true; o.rutaSig = m_orden.rutaSig; o.fichaSig = m_orden.fichaSig; }
    if (m_orden.buscar) o.ms = m_orden.buscarMs;
    o.reabrir = o.listar = o.buscar = false;
    o.pausa = -1;
    m_orden = o;
}

void Motor::generarPrueba() {
    // Un tono por parlante: 440 hercios, y 55 para el subgrave.
    const int fs = m_frec, n = fs * 9 / 10, total = fs;
    while (m_canalPrueba < 8 && libre() >= size_t(total)) {
        std::vector<float> b(size_t(total) * 8, 0.f);
        const double f = m_canalPrueba == 3 ? 55 : 440;
        for (int i = 0; i < n; ++i) {
            const double env = std::min({1.0, i / (fs * 0.02), (n - i) / (fs * 0.05)});
            b[size_t(i * 8 + m_canalPrueba)] = float(0.35 * env * std::sin(2 * M_PI * f * i / fs));
        }
        marcar(m_canalPrueba, 0, {}, true);
        empujar(b.data(), size_t(total));
        ++m_canalPrueba;
    }
    if (m_canalPrueba >= 8) m_finDatos = true;
}

void Motor::decodificarTramo() {
    if (m_probando) { if (!m_finDatos) generarPrueba(); return; }
    // Se llena hasta donde quepa un bloque grande sin partirlo.
    const size_t can = size_t(m_canAnillo);
    while (m_dec && !m_finDatos) {
        if (!m_bloque.empty()) {
            const size_t c = m_bloque.size() / can, e = empujar(m_bloque.data(), c);
            m_bloque.erase(m_bloque.begin(), m_bloque.begin() + std::ptrdiff_t(e * can));
            if (!m_bloque.empty()) return;
        }
        if (libre() < size_t(m_frec) / 4) return;
        bool sigue = false;
        try {
            sigue = m_dec->leer(m_bloque);
        } catch (const std::exception &e) {
            emit errorPista(m_ficha, QString::fromUtf8(e.what()), 2);
            m_bloque.clear();
        }
        if (sigue) {
            if (m_modo == int(ModoCanales::SieteEnvolvente) && can == 8)
                m_envolvente.procesar(m_bloque.data(), int(m_bloque.size() / 8), m_dec->info().lateralesPropios, m_dec->info().traserosPropios, m_dec->info().canales);
            continue;
        }
        if (m_dec->erroresToleradosTotales() > 0)
            Registro::aviso("Archivo con daños", QString("%1: fragmentos dañados omitidos: %2").arg(m_ruta).arg(m_dec->erroresToleradosTotales()));
        // Fin del archivo: se encadena la siguiente sin silencio intermedio.
        if (!m_decSig && !m_rutaSig.isEmpty()) {
            try { m_decSig = abrirArchivo(m_rutaSig, 0, m_canSig); }
            catch (const std::exception &e) { emit errorPista(m_fichaSig, QString::fromUtf8(e.what()), 1); m_rutaSig.clear(); }
        }
        if (m_decSig && m_canSig == m_canAnillo) {
            m_dec = std::move(m_decSig);
            m_ruta = m_rutaSig; m_ficha = m_fichaSig;
            m_rutaSig.clear();
            marcar(m_ficha, 0, m_dec->info());
        } else m_finDatos = true;
    }
}

void Motor::hilo() {
    for (;;) {
        Orden o;
        bool hay = false;
        {
            std::unique_lock l(m_mOrden);
            const auto lista = [this] { return m_salir || m_hayOrden; };
            if (m_faltaConexion) { m_cv.wait_for(l, std::chrono::seconds(2), [this] { return m_salir; }); }
            else if (m_flujo && !m_corcho) m_cv.wait_for(l, std::chrono::milliseconds(m_finDatos ? 40 : 200), lista);
            else m_cv.wait(l, lista);
            if (m_salir) break;
            if (m_hayOrden) { o = m_orden; m_orden = Orden{}; m_hayOrden = false; hay = true; }
        }
        protegido("Motor de audio", [&] {
            try {
                if (hay) {
                    if (o.abrir || o.buscar || o.detener || o.reabrir || o.probar) m_bloque.clear();
                    atender(o);
                    if (m_faltaConexion && m_ctx && !m_roto) { m_faltaConexion = m_avisadaFalta = false; emit salidaRecuperada(); }
                } else if (m_faltaConexion && conectar()) { m_faltaConexion = m_avisadaFalta = false; emit salidaRecuperada(); }
                // ¿Se cayó el servidor de sonido?
                if (m_ctx && !m_faltaConexion) {
                    bool vivo;
                    { Cerrojo c(m_bucle); vivo = PA_CONTEXT_IS_GOOD(pa_context_get_state(m_ctx)) && (!m_flujo || PA_STREAM_IS_GOOD(pa_stream_get_state(m_flujo))); }
                    if (!vivo) {
                        const qint64 pos = posicionMs();
                        const bool enPausa = m_corcho;
                        m_roto = true;
                        desconectar();
                        if (m_dec) {
                            std::lock_guard l(m_mOrden);
                            if (!m_orden.abrir && !m_orden.detener) {
                                m_orden.abrir = m_orden.conservarSiguiente = true; m_orden.ruta = m_ruta; m_orden.ficha = m_ficha; m_orden.ms = std::max<qint64>(1, pos); m_orden.enPausa = enPausa;
                                m_hayOrden = true;
                            }
                        }
                        m_faltaConexion = true;
                        throw std::runtime_error("Se perdió la conexión con el servidor de sonido; se reintenta cada dos segundos");
                    }
                }
                decodificarTramo();
                // La siguiente pista se abre con anticipación para no producir pausas.
                if (!m_decSig && !m_rutaSig.isEmpty() && m_dec && !m_finDatos && ocupado() > size_t(m_frec)) {
                    try { m_decSig = abrirArchivo(m_rutaSig, 0, m_canSig); }
                    catch (const std::exception &e) { const auto f = m_fichaSig; m_rutaSig.clear(); emit errorPista(f, QString::fromUtf8(e.what()), 1); }
                }
                if (m_finDatos && !m_avisadoFin && ocupado() == 0 && !m_corcho) {
                    if (m_decSig || !m_rutaSig.isEmpty()) {
                        // La siguiente usa otra cantidad de canales: se reabre la salida.
                        std::this_thread::sleep_for(std::chrono::milliseconds(m_latencia * 1000 / m_frec + 30));
                        Orden s; s.abrir = true; s.ruta = m_rutaSig; s.ficha = m_fichaSig;
                        m_rutaSig.clear(); m_decSig.reset(); m_bloque.clear();
                        atender(s);
                    } else {
                        std::this_thread::sleep_for(std::chrono::milliseconds(m_latencia * 1000 / m_frec + 30));
                        m_avisadoFin = true;
                        m_dec.reset();
                        m_probando = false;
                        cerrarFlujo();
                        m_terminado = true;
                    }
                }
            } catch (const std::exception &e) {
                if (m_faltaConexion) {
                    if (m_avisadaFalta) return; // un solo aviso por cada caída
                    m_avisadaFalta = true;
                }
                emit errorSalida(QString::fromUtf8(e.what()));
                throw;
            }
        });
        if (m_faltaConexion) {
            std::lock_guard l(m_mOrden);
            if (m_orden.abrir) m_hayOrden = true;
        }
    }
    m_dec.reset(); m_decSig.reset();
    desconectar();
}
