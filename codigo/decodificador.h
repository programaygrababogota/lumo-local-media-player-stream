// SPDX-License-Identifier: GPL-3.0-or-later
// Abre cualquier archivo con audio y lo entrega como muestras flotantes.
#pragma once
#include <QByteArray>
#include <QString>
#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <vector>

struct AVFormatContext;
struct AVCodecContext;
struct AVPacket;
struct AVFrame;
struct SwrContext;

struct ErrorAudio : std::runtime_error {
    explicit ErrorAudio(const QString &m) : std::runtime_error(m.toUtf8().constData()) {}
};

struct InfoAudio {
    QString formato;       // nombre corto del formato, por ejemplo «flac»
    int frecuencia = 0;
    int canales = 0;
    int bits = 0;
    qint64 tasa = 0;       // bits por segundo
    qint64 duracionMs = 0;
    bool sinPerdida = false;
    bool lateralesPropios = false, traserosPropios = false;
};

struct Etiquetas {
    QString titulo, artista, albumArtista, album, genero;
    QString colaboradores; // «A; B», como los escribe Namizor en la descripción
    int anio = 0, disco = 0, numero = 0;
    InfoAudio info;
};

class Decodificador {
public:
    // canalesSalida: 2, 6 u 8. Lanza ErrorAudio si no hay nada que reproducir.
    Decodificador(const QString &ruta, int frecuenciaSalida, int canalesSalida);
    ~Decodificador();
    Decodificador(const Decodificador &) = delete;
    Decodificador &operator=(const Decodificador &) = delete;

    // Agrega muestras intercaladas a «salida». Devuelve falso al terminar el archivo.
    bool leer(std::vector<float> &salida);
    void buscar(qint64 ms);
    void setCanales(int n) { m_canSal = n; } // solo antes de la primera lectura
    const InfoAudio &info() const { return m_info; }
    int erroresToleradosTotales() const { return m_errores; }
    int64_t cuadrosEntregados() const { return m_cuadros; }
    void cancelar() { m_cancelar = true; }

    static Etiquetas leerEtiquetas(const QString &ruta);
    static QByteArray leerCaratula(const QString &ruta);
    static QString etiqueta(const QString &ruta, const QStringList &nombres); // en minúsculas; vacío si no está
    static QString textoError(int codigo);

private:
    void convertir(AVFrame *f, std::vector<float> &salida);
    void prepararConversor(AVFrame *f);
    void renovarPlazo() { m_plazo = std::chrono::steady_clock::now() + std::chrono::seconds(20); }
    static int interrumpir(void *yo);
    void abrir();
    void liberar();

    QString m_ruta;
    AVFormatContext *m_fmt = nullptr;
    AVCodecContext *m_cod = nullptr;
    AVPacket *m_paq = nullptr;
    AVFrame *m_cua = nullptr;
    SwrContext *m_swr = nullptr;
    int m_flujo = -1, m_frecSal, m_canSal;
    int m_frecEnt = 0, m_fmtEnt = -1, m_canEnt = 0;
    uint64_t m_mascaraEnt = 0;
    int m_errores = 0, m_seguidos = 0;
    int64_t m_cuadros = 0;
    int64_t m_saltarHastaMs = -1, m_recorte = 0;
    bool m_finEntrada = false, m_fin = false, m_busco = false;
    std::chrono::steady_clock::time_point m_plazo;
    std::atomic<bool> m_cancelar{false};
    InfoAudio m_info;
};
