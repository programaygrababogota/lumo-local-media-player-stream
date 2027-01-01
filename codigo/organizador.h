// SPDX-License-Identifier: GPL-3.0-or-later
// Puente con Ganizor: ordena la música en Artista/Álbum (Año)/01 - Canción. Ganizor nunca borra ni reemplaza.
#pragma once
#include <QObject>
#include <QPair>
#include <QProcess>
#include <QStringList>
#include <QVector>

struct OpcionesOrganizar { bool caratulas = true, etiquetas = false, manual = false, vacias = true; };
struct FilaPlan { QString estado, motivo, origen, destino; };
struct PlanOrganizar { int canciones = 0, ordenadas = 0, manuales = 0, porMover = 0; QVector<FilaPlan> filas; QString reporte; };
Q_DECLARE_METATYPE(PlanOrganizar)

class Organizador : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~Organizador() override;
    static QString programa();              // vacío si no está instalado
    bool ocupado() const { return m_p != nullptr; }
    void simular(const QString &carpeta, const OpcionesOrganizar &o) { lanzar(Simular, carpeta, o); }
    void aplicar(const QString &carpeta, const OpcionesOrganizar &o) { lanzar(Aplicar, carpeta, o); }
    void deshacer() { lanzar(Deshacer, {}, {}); }
    void cancelar();
    static QVector<QStringList> leerTabla(const QByteArray &csv);
    static QVector<QPair<QString, QString>> leerMovidas(const QString &registro); // solo lo que de verdad se movió
signals:
    void avance(const QString &t);
    void simulado(const PlanOrganizar &p);
    void aplicado(const QVector<QPair<QString, QString>> &movidas, const QString &resumen, bool completo);
    void fallo(const QString &e);
private:
    enum Accion { Simular, Aplicar, Deshacer };
    void lanzar(Accion a, const QString &carpeta, const OpcionesOrganizar &o);
    void alTerminar(int codigo, bool normal);
    QProcess *m_p = nullptr;
    Accion m_a = Simular;
    QByteArray m_salida, m_error;
    QStringList m_avisos, m_previos;
    bool m_cancelado = false;
};
