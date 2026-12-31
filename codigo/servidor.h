// SPDX-License-Identifier: GPL-3.0-or-later
// Servidor para el celular: catálogo, transmisión con saltos y descarga.
#pragma once
#include "biblioteca.h"
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <functional>
#include <memory>

constexpr quint16 PUERTO_PREDETERMINADO = 4747;

struct DireccionLocal { QString direccion, interfaz; bool remota; };
QVector<DireccionLocal> direccionesLocales();
bool esDireccionPrivada(const QHostAddress &d);

class Convertidor;

class Servidor : public QObject {
    Q_OBJECT
public:
    Servidor(const QString &base, const QString &cache) : m_archivoBase(base), m_cache(cache) {}
    ~Servidor() override;
    QString nombreEquipo() const;
    Q_INVOKABLE void iniciar(int puerto);
    Q_INVOKABLE void detener();
    Q_INVOKABLE void abrirEmparejamiento();
    Q_INVOKABLE void cerrarEmparejamiento();
    Q_INVOKABLE void quitarDispositivo(qint64 id);
signals:
    void estado(bool activo, const QString &detalle);
    void codigo(const QString &codigo); // vacío: emparejamiento cerrado
    void dispositivosCambiados();
    void actividad(const QString &texto);
private:
    friend class Conexion;
    void descubrir();
    QString m_archivoBase, m_cache, m_codigo;
    int m_fallos = 0, m_puerto = 0;
    std::unique_ptr<Biblioteca> m_bib;
    std::unique_ptr<QTcpServer> m_tcp;
    std::unique_ptr<QUdpSocket> m_udp;
    std::unique_ptr<QTimer> m_vence;
    std::unique_ptr<Convertidor> m_conv;
    int m_conexiones = 0;
};

// Convierte con FFmpeg lo que Android no reproduce, y guarda el resultado para reutilizarlo.
class Convertidor : public QObject {
    Q_OBJECT
public:
    explicit Convertidor(const QString &carpeta) : m_carpeta(carpeta) {}
    ~Convertidor() override;
    struct Destino { QString extension, tipo; bool convertir = false; QString clase; };
    static Destino destinoPara(const Pista &p, bool liviana);
    using Aviso = std::function<void(const QString &ruta, const QString &error)>;
    void pedir(const Pista &p, const Destino &d, Aviso a);
private:
    struct Tarea { Pista p; Destino d; QString final; QVector<Aviso> avisos; class QProcess *proceso = nullptr; };
    void avanzar();
    void podar();
    QString m_carpeta;
    QHash<QString, std::shared_ptr<Tarea>> m_tareas;
    QStringList m_espera;
    int m_activas = 0;
};
