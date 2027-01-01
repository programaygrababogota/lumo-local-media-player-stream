// SPDX-License-Identifier: GPL-3.0-or-later
// Única parte de Lumo que borra archivos de música, y solo los que el usuario eligió.
#pragma once
#include "biblioteca.h"
#include <QThread>
#include <atomic>

struct PedidoBorrado {
    QVector<qint64> ids;
    QHash<qint64, qint64> reemplazos; // borrada → copia conservada
    bool definitivo = false;          // falso: a la papelera
};
struct ResultadoBorrado {
    QVector<qint64> borradas;
    QHash<qint64, qint64> reemplazos;
    QStringList errores;
    qint64 bytes = 0;
    bool definitivo = false;
};
Q_DECLARE_METATYPE(ResultadoBorrado)

class Borrador : public QThread {
    Q_OBJECT
public:
    Borrador(const QString &base, QObject *padre) : QThread(padre), m_base(base) {}
    ~Borrador() override { detener(); }
    void detener() { m_parar = true; wait(); } // termina el archivo en curso y no sigue con los demás
    void empezar(const PedidoBorrado &p) { m_p = p; m_parar = false; start(); }
signals:
    void avance(int hechas, int total);
    void terminado(const ResultadoBorrado &r);
protected:
    void run() override;
private:
    void borrar(ResultadoBorrado &r);
    QString m_base;
    PedidoBorrado m_p;
    std::atomic<bool> m_parar{false};
};
