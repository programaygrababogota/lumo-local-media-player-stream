// SPDX-License-Identifier: GPL-3.0-or-later
// Une la cola, el motor y la biblioteca. Toda la lógica de reproducción vive aquí.
#pragma once
#include "modelos.h"
#include "motor.h"
#include "servidor.h"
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
    QSettings ajustes;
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
    void restaurar();
    void guardarSesion();
    void explorar();
    void avisar(const QString &t, bool error = false);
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

private:
    void preparar();
    void alFallar(qint64 ficha, const QString &detalle, int etapa);
    QString archivoSesion() const;
    QThread m_hiloServidor;
    Pista m_pista;
    double m_volumen = 0.8;
    bool m_silencio = false;
    AjusteEcualizador m_eq;
    ModoCanales m_modo = ModoCanales::Automatico;
    qint64 m_preparada = 0;
    QTimer m_guardar;
    QString m_base;
};
