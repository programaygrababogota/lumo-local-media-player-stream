// SPDX-License-Identifier: GPL-3.0-or-later
// Descarga carátulas de Cover Art Archive, guiándose por los datos de MusicBrainz.
// A internet solo salen el nombre del artista y el del álbum (o el número de MusicBrainz que ya traiga el archivo).
#pragma once
#include "biblioteca.h"
#include <QThread>
#include <atomic>
#include <memory>
#include <stdexcept>

class QNetworkAccessManager;

struct Hallazgo { QString lanzamiento, grupo, titulo, artista, fecha; QStringList nombres; int puntos = 0, canciones = 0; };
Q_DECLARE_METATYPE(Hallazgo)

struct SinServicio : std::runtime_error { using std::runtime_error::runtime_error; };

// Consultas de a una, en el hilo que la crea. MusicBrainz pide no pasar de una por segundo.
class MusicBrainz {
public:
    explicit MusicBrainz(const std::atomic<bool> *parar);
    ~MusicBrainz();
    QVector<Hallazgo> buscar(const QString &artista, const QString &album);
    QByteArray portada(const QString &clase, const QString &id, int lado); // clase: «release» o «release-group»; vacío si no hay
    QByteArray paraAlbum(const Pista &p, int canciones);                   // solo si la coincidencia es segura
    static bool coincide(const Hallazgo &h, const QString &artista, const QString &album);
    static QString sinEdicion(const QString &album);                       // «Abbey Road (Remastered) [Disc 1]» → «Abbey Road»
private:
    QByteArray traer(const QUrl &u, qint64 tope, int &codigo);
    void esperar(int ms) const;
    const std::atomic<bool> *m_parar;
    std::unique_ptr<QNetworkAccessManager> m_red;
};

struct ResultadoPortadas { int puestas = 0, sin = 0, antes = 0, revisados = 0; bool detenida = false; QString error; };
Q_DECLARE_METATYPE(ResultadoPortadas)

// Recorre los álbumes sin carátula y se la pone a los que reconozca.
class Portadas : public QThread {
    Q_OBJECT
public:
    Portadas(const QString &base, QObject *padre) : QThread(padre), m_base(base) {}
    ~Portadas() override { detener(); wait(); }
    void empezar(bool enCarpeta) { m_enCarpeta = enCarpeta; m_parar = false; start(QThread::LowPriority); }
    void detener() { m_parar = true; }
    // Guarda la imagen de un álbum. «elegida»: manda sobre la que traiga el archivo. Devuelve falso si la imagen no sirve.
    static bool guardar(Biblioteca &b, const QString &album, const QString &artista, const QByteArray &imagen, bool elegida, bool enCarpeta);
    static bool quitar(Biblioteca &b, const QString &album, const QString &artista); // lo que puso Lumo; la imagen de la carpeta va a la papelera
signals:
    void avance(int hechos, int total, const QString &texto, int puestas);
    void puesta(const QVector<qint64> &ids);
    void terminado(const ResultadoPortadas &r);
protected:
    void run() override;
private:
    void recorrer(ResultadoPortadas &r);
    QString m_base;
    bool m_enCarpeta = true;
    std::atomic<bool> m_parar{false};
};

// Para elegir a mano: muestra lo que haya, sin exigir que el nombre coincida.
class Candidatas : public QThread {
    Q_OBJECT
public:
    explicit Candidatas(QObject *padre) : QThread(padre) {}
    ~Candidatas() override { m_parar = true; wait(); }
    void buscar(const QString &artista, const QString &album) { parar(); m_artista = artista; m_album = album; m_clase.clear(); m_parar = false; start(); }
    void traer(const QString &clase, const QString &id) { parar(); m_clase = clase; m_id = id; m_parar = false; start(); }
    void parar() { m_parar = true; wait(); }
signals:
    void candidata(const Hallazgo &h, const QString &clase, const QString &id, const QByteArray &imagen);
    void imagen(const QByteArray &b);
    void fin(const QString &error, int cuantas);
protected:
    void run() override;
private:
    QString m_artista, m_album, m_clase, m_id;
    std::atomic<bool> m_parar{false};
};
