// SPDX-License-Identifier: GPL-3.0-or-later
// Busca canciones, álbumes y artistas repetidos y propone cuál conservar. Nunca borra nada.
#pragma once
#include "biblioteca.h"
#include <QSet>
#include <atomic>

// «Abbey Road (Super Deluxe Edition) [Live at X]» → base «abbey road», edición 5, versiones {live at x}
struct NombreAnalizado {
    QString base;
    QStringList versiones; // en vivo, acústica, remezcla… distinguen una grabación de otra
    int edicion = 0;       // 0 normal, 1 remasterizada … 5 la más completa
    QString textoEdicion;
    bool operator==(const NombreAnalizado &o) const { return base == o.base && versiones == o.versiones; }
};
NombreAnalizado analizarNombre(const QString &s, bool album);
QString claveArtista(const QString &s);

struct Copia {
    QString titulo, artista, carpeta, formato, edicion;
    int anio = 0, canciones = 0;
    QVector<qint64> ids;
    qint64 tamano = 0, duracionMs = 0, ejemplo = 0;
    double calidad = 0; // para comparar; mayor es mejor
};
struct GrupoDuplicado {
    enum Clase { Albumes, Canciones, Artistas };
    Clase clase = Albumes;
    QString firma, nombre, artista, motivo, aviso;
    QVector<Copia> copias;             // la primera es la recomendada
    bool seguro = false;               // la recomendada contiene todo lo de las demás, con igual o mejor calidad
    qint64 sobrante = 0;               // bytes que se liberarían
};
struct OpcionesDuplicados { bool versiones = false, otrosAlbumes = false; };
struct Analisis {
    QVector<GrupoDuplicado> albumes, canciones, artistas;
    QSet<qint64> ids;                  // canciones por resaltar
    QSet<QString> claveAlbumes, nombresArtistas; // «álbum\nartista» y nombres, tal como aparecen en la biblioteca
    int total() const { return int(albumes.size() + canciones.size() + artistas.size()); }
};
Analisis analizarDuplicados(const QVector<Pista> &pistas, const QSet<QString> &ignorados, const OpcionesDuplicados &o, const std::atomic<bool> *parar = nullptr);

// Empareja las canciones de dos copias: cada fila tiene una, la otra o ambas (0 si falta).
QVector<QPair<qint64, qint64>> emparejar(const QVector<Pista> &a, const QVector<Pista> &b);
