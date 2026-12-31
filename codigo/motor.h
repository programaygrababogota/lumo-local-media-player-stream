// SPDX-License-Identifier: GPL-3.0-or-later
// Motor de reproducción: un hilo decodifica y el servidor de sonido consume.
#pragma once
#include "decodificador.h"
#include "senal.h"
#include <QMap>
#include <QObject>
#include <QTimer>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

struct pa_threaded_mainloop;
struct pa_context;
struct pa_stream;

struct SalidaAudio {
    QString nombre, descripcion;
    int canales = 2, frecuencia = 48000;
    bool predeterminada = false;
};
Q_DECLARE_METATYPE(SalidaAudio)
Q_DECLARE_METATYPE(InfoAudio)

enum class ModoCanales { Automatico, Estereo, Cinco, Siete, SieteEnvolvente };

class Motor : public QObject {
    Q_OBJECT
public:
    enum Estado { Detenido, Reproduciendo, EnPausa };
    explicit Motor(QObject *padre = nullptr);
    ~Motor() override;

    void reproducir(const QString &ruta, qint64 ficha, qint64 desdeMs = 0, bool enPausa = false);
    void prepararSiguiente(const QString &ruta, qint64 ficha); // ruta vacía: nada después
    void pausar();
    void reanudar();
    void detener();
    void buscar(qint64 ms);
    void setVolumen(float v);      // 0..1
    void setSilencio(bool s);
    void setEcualizador(const AjusteEcualizador &a);
    void setModo(ModoCanales m);
    void setSalida(const QString &nombre); // vacío: la predeterminada del sistema
    void pedirSalidas();
    void probarParlantes();

    Estado estado() const { return m_estado; }
    qint64 posicionMs() const;
    qint64 fichaActual() const { return m_fichaActual; }
    InfoAudio infoActual() const { return m_infoActual; }
    int canalesSalida() const { return m_canales; }
    int frecuencia() const { return m_frec; }
    // Últimas n muestras que se están oyendo, por lado.
    void copiarOnda(float *izq, float *der, int n) const;
    // Nivel máximo reciente de cada canal; se reinicia al leerlo.
    std::array<float, MAX_CANALES> niveles();

signals:
    void pistaIniciada(qint64 ficha, const InfoAudio &info);
    void colaTerminada();
    // etapa: 0 no se pudo abrir, 1 falló la siguiente ya preparada, 2 se dañó a mitad de la lectura
    void errorPista(qint64 ficha, const QString &detalle, int etapa);
    void busquedaPendiente(qint64 ms); // la pista que se oye ya no está abierta: hay que volver a pedirla
    void errorSalida(const QString &detalle);
    void salidaRecuperada();
    void estadoCambiado(int estado);
    void salidasListas(const QVector<SalidaAudio> &s);
    void salidaAbierta(int canales, int frecuencia, const QString &dispositivo, int canalesDispositivo);
    void parlanteEnPrueba(int canal); // -1 al terminar

private:
    struct Orden {
        bool abrir = false, buscar = false, reabrir = false, siguiente = false, detener = false, listar = false, probar = false;
        bool conservarSiguiente = false;
        QString ruta, rutaSig;
        qint64 ficha = 0, fichaSig = 0, ms = 0, buscarMs = 0;
        bool enPausa = false;
        int pausa = -1;
    };
    struct Marca { qint64 cuadro; qint64 ficha; qint64 baseMs; InfoAudio info; bool prueba; };

    void hilo();
    void atender(Orden o);
    bool conectar();
    void desconectar();
    bool abrirFlujo(int canales);
    void cerrarFlujo();
    void corcho(bool c);
    void vaciar();
    void marcar(qint64 ficha, qint64 baseMs, const InfoAudio &i, bool prueba = false);
    int canalesPara(const InfoAudio &i) const;
    std::unique_ptr<Decodificador> abrirArchivo(const QString &ruta, qint64 ms, int &canales);
    void decodificarTramo();
    void reintentarLuego(Orden o);
    size_t empujar(const float *d, size_t cuadros);
    size_t libre() const;
    size_t ocupado() const;
    void consultarSalida();
    void listar();
    void generarPrueba();
    void ponerEstado(Estado e);
    void sondear();
    void alEscribir(size_t bytes);
    static void cbEscribir(pa_stream *, size_t, void *);

    // Órdenes hacia el hilo de decodificación
    std::mutex m_mOrden;
    std::condition_variable m_cv;
    Orden m_orden;
    bool m_hayOrden = false, m_salir = false;
    std::thread m_hilo;

    // Propiedad exclusiva del hilo de decodificación
    std::unique_ptr<Decodificador> m_dec, m_decSig;
    int m_canSig = 0;
    qint64 m_ficha = 0, m_fichaSig = 0;
    QString m_ruta, m_rutaSig;
    std::vector<float> m_bloque;
    Envolvente m_envolvente;
    bool m_corcho = true, m_finDatos = false, m_avisadoFin = false, m_probando = false;
    bool m_faltaConexion = false, m_avisadaFalta = false;
    int m_canalPrueba = 0;
    QString m_dispositivo;
    int m_canDispositivo = 2;

    // Servidor de sonido
    pa_threaded_mainloop *m_bucle = nullptr;
    pa_context *m_ctx = nullptr;
    pa_stream *m_flujo = nullptr;
    std::atomic<bool> m_roto{false};

    // Anillo de muestras: lo llena el hilo de decodificación, lo vacía el de sonido
    std::vector<float> m_anillo;
    size_t m_cap = 0; // cuadros
    std::atomic<qint64> m_prod{0}, m_cons{0};
    std::atomic<int> m_canales{2};
    int m_canAnillo = 2;
    std::atomic<int> m_frec{48000};
    std::atomic<qint64> m_latencia{0};
    std::atomic<float> m_volumen{1.f};
    std::atomic<bool> m_silencio{false};
    float m_ganancia = 0.f; // rampa contra chasquidos, solo la usa el hilo de sonido

    std::mutex m_mEq;
    AjusteEcualizador m_ajuste;
    std::atomic<bool> m_eqNuevo{true};
    Ecualizador m_eq;
    Limitador m_lim;

    static constexpr int VIS = 16384;
    std::array<std::atomic<float>, VIS> m_visI{}, m_visD{};
    std::atomic<qint64> m_visPos{0};
    std::array<std::atomic<float>, MAX_CANALES> m_nivel{};

    std::atomic<int> m_modo{0};
    std::mutex m_mSalida;
    QString m_salida;

    mutable std::mutex m_mMarcas;
    std::deque<Marca> m_marcas;

    // Hilo de la interfaz
    QTimer m_sonda;
    std::atomic<Estado> m_estado{Detenido};
    qint64 m_fichaActual = 0;
    std::atomic<bool> m_esperaInicio{false};
    std::atomic<bool> m_terminado{false};
    InfoAudio m_infoActual;
    qint64 m_ultimaMarca = -1;
    std::atomic<bool> m_marcaNueva{false};
};
