// SPDX-License-Identifier: GPL-3.0-or-later
// Registro de errores: todo fallo queda escrito con fecha, contexto y causa.
#pragma once
#include <QDateTime>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QVector>
#include <exception>

struct Suceso {
    enum Nivel { Informacion, Aviso, Error };
    QDateTime fecha;
    Nivel nivel = Informacion;
    QString contexto;
    QString detalle;
};

class Registro : public QObject {
    Q_OBJECT
public:
    static Registro &unico();
    static void informacion(const QString &contexto, const QString &detalle) { unico().anotar(Suceso::Informacion, contexto, detalle); }
    static void aviso(const QString &contexto, const QString &detalle) { unico().anotar(Suceso::Aviso, contexto, detalle); }
    static void error(const QString &contexto, const QString &detalle) { unico().anotar(Suceso::Error, contexto, detalle); }
    // Instala el archivo de registro y los manejadores de cierres inesperados.
    void instalar(const QString &carpeta, bool aConsola);
    QString archivo() const { return m_archivo; }
    // Si la ejecución anterior terminó mal, devuelve el informe y lo archiva.
    QString informeAnterior();
    QVector<Suceso> recientes() const;
signals:
    void nuevo(const Suceso &s);
private:
    Registro() = default;
    void anotar(Suceso::Nivel n, const QString &contexto, const QString &detalle);
    mutable QMutex m_m;
    QVector<Suceso> m_recientes;
    QString m_archivo;
    bool m_consola = false;
};
Q_DECLARE_METATYPE(Suceso)

// Ejecuta un bloque; si lanza una excepción la registra y devuelve falso.
template <class F> bool protegido(const char *contexto, F &&f) noexcept {
    try {
        f();
        return true;
    } catch (const std::exception &e) {
        try { Registro::error(QString::fromUtf8(contexto), QString::fromUtf8(e.what())); } catch (...) {}
    } catch (...) {
        try { Registro::error(QString::fromUtf8(contexto), QStringLiteral("Excepción de tipo desconocido")); } catch (...) {}
    }
    return false;
}
