// SPDX-License-Identifier: GPL-3.0-or-later
// Puente con Namizor: corrige nombres de artistas, álbumes y canciones, y pasa a los colaboradores a los metadatos.
#pragma once
#include <QObject>
#include <QPair>
#include <QProcess>
#include <QStringList>
#include <QVector>

struct OpcionesCorregir { bool mover = true, vacias = true; };
struct NombreCorregido { QString estado, antes, artista, colaboradores, motivo, decidir; int canciones = 0; };
struct CancionCorregida { QString estado, motivo, origen, destino, artistaAntes, artista, colaboradores, albumAntes, album, tituloAntes, titulo; };
struct PlanCorregir {
    int canciones = 0, artistasAntes = 0, artistasDespues = 0, porCorregir = 0, porMover = 0, porRevisar = 0;
    QVector<NombreCorregido> nombres;
    QVector<CancionCorregida> filas;
};
Q_DECLARE_METATYPE(PlanCorregir)

class Corrector : public QObject {
    Q_OBJECT
public:
    enum Decision { Separar, Junto, Olvidar };
    using QObject::QObject;
    ~Corrector() override;
    static QString programa();              // vacío si no está instalado
    bool ocupado() const { return m_p != nullptr; }
    void simular(const QString &carpeta, const OpcionesCorregir &o) { lanzar(Simular, carpeta, o); }
    void aplicar(const QString &carpeta, const OpcionesCorregir &o) { lanzar(Aplicar, carpeta, o); }
    void deshacer() { lanzar(Deshacer, {}, {}); }
    void cancelar();
    static bool decidir(Decision d, const QStringList &nombres); // se recuerda para las próximas veces
signals:
    void avance(const QString &t);
    void simulado(const PlanCorregir &p);
    void aplicado(const QVector<QPair<QString, QString>> &movidas, const QString &resumen, bool completo);
    void fallo(const QString &e);
private:
    enum Accion { Simular, Aplicar, Deshacer };
    void lanzar(Accion a, const QString &carpeta, const OpcionesCorregir &o);
    void alTerminar(int codigo, bool normal);
    QProcess *m_p = nullptr;
    Accion m_a = Simular;
    QByteArray m_salida, m_error;
    QStringList m_avisos, m_previos;
    bool m_cancelado = false;
};
