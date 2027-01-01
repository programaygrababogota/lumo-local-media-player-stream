// SPDX-License-Identifier: GPL-3.0-or-later
// Copia música al celular por el cable. En KDE Plasma usa el servicio del escritorio que ya tiene abierto el celular;
// en otros escritorios, la carpeta donde quede montado. Nunca borra ni reemplaza música del celular.
#pragma once
#include "biblioteca.h"
#include <QThread>
#include <atomic>
#include <functional>
#include <memory>

struct Celular {
    enum Clase { Escritorio, Carpeta };
    Clase clase = Carpeta;
    QString nombre, almacen, ruta; // ruta: objeto del servicio, o carpeta
    qint64 libre = -1;
    bool bloqueado = false;        // conectado, pero sin dejar ver sus archivos
    bool operator==(const Celular &o) const { return clase == o.clase && ruta == o.ruta && nombre == o.nombre; }
};
Q_DECLARE_METATYPE(Celular)
// Puede tardar unos segundos mientras se abre la conexión: se llama fuera de la interfaz.
QVector<Celular> buscarCelulares();

class DestinoCable {
public:
    struct Entrada { QString nombre; bool carpeta = false; qint64 tamano = 0; };
    virtual ~DestinoCable() = default;
    virtual bool listar(const QString &dir, QVector<Entrada> &v) = 0; // dir: «» o «Music/Lumo», sin barra inicial
    virtual bool crear(const QString &dir) = 0;
    virtual bool enviar(const QString &local, const QString &destino, const std::function<void(qint64)> &avance, QString &error) = 0;
    virtual void retirar(const QString &destino) = 0; // solo para restos de un envío propio que falló
    virtual qint64 libre() = 0;
    static std::unique_ptr<DestinoCable> abrir(const Celular &c);
};

struct ResultadoCopia { int copiadas = 0, estaban = 0, distintas = 0; qint64 bytes = 0; QStringList errores; bool detenida = false; QString celular; };
Q_DECLARE_METATYPE(ResultadoCopia)

class Copiador : public QThread {
    Q_OBJECT
public:
    Copiador(const QString &base, QObject *padre) : QThread(padre), m_base(base) {}
    ~Copiador() override { detener(); wait(); }
    void empezar(const Celular &c, const QVector<qint64> &ids) { m_c = c; m_ids = ids; m_parar = false; start(); }
    void detener() { m_parar = true; } // termina la canción en curso
signals:
    void avance(int hechas, int total, const QString &titulo, qint64 bytes, qint64 totalBytes);
    void terminado(const ResultadoCopia &r);
protected:
    void run() override;
private:
    void copiar(ResultadoCopia &r);
    QString m_base;
    Celular m_c;
    QVector<qint64> m_ids;
    std::atomic<bool> m_parar{false};
};
