// SPDX-License-Identifier: GPL-3.0-or-later
// Une la cola, el motor y la biblioteca. Toda la lógica de reproducción vive aquí.
#pragma once
#include "borrado.h"
#include "cable.h"
#include "corrector.h"
#include "duplicados.h"
#include "modelos.h"
#include "motor.h"
#include "organizador.h"
#include "portadas.h"
#include "servidor.h"
#include "usb.h"
#include <QSettings>
#include <memory>

class Controlador : public QObject {
    Q_OBJECT
public:
    explicit Controlador(const QString &base, QObject *padre = nullptr);
    ~Controlador() override;

    Motor motor;
    Biblioteca bib;
    Cola cola;
    CargadorCaratulas caratulas;
    Explorador explorador;
    Borrador borrador;
    Copiador copiador;
    Portadas portadas;
    Organizador organizador;
    Corrector corrector;
    QSettings ajustes;
    PuenteUsb puente;
    Servidor *servidor; // vive en su propio hilo

    void reproducirIds(const QVector<qint64> &ids, int indice);
    void reproducirFila(int fila, qint64 desdeMs = 0, bool enPausa = false);
    void alternar();
    void siguiente();
    void anterior();
    void detener() { motor.detener(); }
    void buscar(qint64 ms);
    // Archivos, carpetas y listas de reproducción externas
    QVector<qint64> resolver(const QStringList &rutas);
    void abrir(const QStringList &rutas, bool reproducir = true);

    void setVolumen(double v);
    double volumen() const { return m_volumen; }
    void setSilencio(bool s);
    bool silencio() const { return m_silencio; }
    void setEcualizador(const AjusteEcualizador &a);
    AjusteEcualizador ecualizador() const { return m_eq; }
    void setModo(ModoCanales m);
    ModoCanales modo() const { return m_modo; }
    void setSalida(const QString &s);

    Pista actual() const { return m_pista; }
    QString base() const { return m_base; }
    void restaurar();
    void guardarSesion();
    void explorar();
    void avisar(const QString &t, bool error = false);
    // Borrar y organizar tocan archivos: van de a uno y nunca junto con una exploración.
    bool ocupado() const { return borrador.isRunning() || organizador.ocupado() || corrector.ocupado() || copiador.isRunning(); }
    bool copiarAlCelular(const Celular &a, const QVector<qint64> &ids);
    // Carátulas de MusicBrainz
    bool descargarCaratulas();
    bool ponerCaratula(const QString &album, const QString &artista, const QByteArray &imagen);
    bool quitarCaratula(const QString &album, const QString &artista);
    bool caratulasEnCarpeta() const { return ajustes.value("caratulas/carpeta", true).toBool(); }
    bool borrar(const PedidoBorrado &p);
    bool organizar(const QString &carpeta, const OpcionesOrganizar &o, bool aplicar);
    bool deshacerOrganizar();
    bool corregir(const QString &carpeta, const OpcionesCorregir &o, bool aplicar);
    bool deshacerCorregir();
    // Duplicados: se buscan en segundo plano cuando la biblioteca cambia.
    const Analisis &analisis() const { return m_analisis; }
    bool analizando() const { return m_analizando; }
    OpcionesDuplicados opcionesDuplicados() const;
    void analizar();
    void ignorarDuplicado(const QString &firma);

    bool servidorActivo() const { return ajustes.value("servidor/activo", false).toBool(); }
    int puerto() const { return ajustes.value("servidor/puerto", PUERTO_PREDETERMINADO).toInt(); }
    void activarServidor(bool a);

signals:
    void pistaCambiada(const Pista &p);
    void bibliotecaCambiada();
    void aviso(const QString &texto, bool error);
    void volumenCambiado(double v, bool silencio);
    void saltoHecho(qint64 ms);
    void restaurada();
    void duplicadosCambiados();
    void borradoTerminado(const ResultadoBorrado &r);
    void copiaTerminada(const ResultadoCopia &r);
    void escuchaAnotada();
    void caratulasBuscadas(const ResultadoPortadas &r);

private:
    void preparar();
    bool libre();
    void alBorrar(const ResultadoBorrado &r);
    void caratulaNueva(const QVector<qint64> &ids);
    void alMover(const QVector<QPair<QString, QString>> &movidas);
    void volverAPreparar() { m_preparada = 0; if (motor.estado() != Motor::Detenido) preparar(); }
    void alFallar(qint64 ficha, const QString &detalle, int etapa);
    QString archivoSesion() const;
    QThread m_hiloServidor;
    Pista m_pista;
    double m_volumen = 0.8;
    bool m_silencio = false;
    AjusteEcualizador m_eq;
    ModoCanales m_modo = ModoCanales::Automatico;
    qint64 m_preparada = 0;
    QTimer m_guardar, m_tOido;
    qint64 m_oido = 0; // milisegundos realmente oídos de la canción actual
    bool m_contada = false;
    QString m_base;
    Analisis m_analisis;
    std::atomic<bool> m_pararAnalisis{false};
    bool m_analizando = false, m_analizarOtra = false, m_exploracionCortada = false;
    QTimer m_tAnalisis; // tras varios borrados seguidos se repasa la biblioteca una sola vez
    QThreadPool m_hilos;
};
