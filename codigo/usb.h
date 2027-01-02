// SPDX-License-Identifier: GPL-3.0-or-later
// Conexión con el celular por el cable. Si el celular tiene activa la depuración por USB, el computador le presta
// un camino directo hasta el servidor de Lumo, sin pasar por ninguna red. El otro camino, compartir internet por USB,
// no necesita nada de este lado: el cable aparece como una red más.
#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <functional>

class PuenteUsb : public QObject {
    Q_OBJECT
public:
    enum Estado { Apagado, SinCelular, SinPrograma, PorAutorizar, Listo, Fallo };
    explicit PuenteUsb(QObject *padre = nullptr);
    ~PuenteUsb() override { detener(); }
    void iniciar(int puerto);
    void detener();
    Estado estado() const { return m_e; }
    int celulares() const { return int(m_listos.size()); }
    QString detalle() const; // para mostrar
    static bool hayDepuracion(); // ¿algún aparato conectado ofrece depuración?
signals:
    void cambio();
private:
    void vigilar();
    void revisar();
    void poner(Estado e);
    void listar(const QByteArray &salida);
    void abrir(const QStringList &series);
    void correr(const QStringList &args, std::function<void(int, const QByteArray &)> alFinal);
    QFileSystemWatcher m_v;
    QTimer m_t;
    Estado m_e = Apagado;
    int m_puerto = 0, m_intentos = 0, m_turno = 0;
    bool m_corre = false, m_otra = false;
    QStringList m_listos;
    QString m_error;
};
