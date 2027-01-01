// SPDX-License-Identifier: GPL-3.0-or-later
// Busca canciones, álbumes y artistas repetidos y propone cuál conservar. Nunca borra nada.
#pragma once
#include "biblioteca.h"
#include <QSet>
#include <atomic>
#include <functional>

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
    int repetidas = 0;                 // canciones que también están en la recomendada
};
struct OpcionesDuplicados { bool versiones = false, otrosAlbumes = false; };
struct Analisis {
    QVector<GrupoDuplicado> albumes, canciones, artistas;
    QSet<qint64> ids;                  // canciones por resaltar
    QSet<QString> claveAlbumes, nombresArtistas; // «álbum\nartista» y nombres, tal como aparecen en la biblioteca
    int total() const { return int(albumes.size() + canciones.size() + artistas.size()); }
    int repetidas() const { int n = 0; for (const auto *g : {&albumes, &canciones}) for (const auto &x : *g) n += x.repetidas; return n; }
};
// Las canciones borradas salen al instante: solo se vuelven a comparar los grupos que las tenían.
void podarAnalisis(Analisis &a, const QSet<qint64> &borradas, const std::function<QVector<Pista>(const QVector<qint64> &)> &leer, const QSet<QString> &ignorados, const OpcionesDuplicados &o);
// Identifica un grupo aunque cambie su cantidad de copias.
QString claveDeGrupo(const GrupoDuplicado &g);
// Suma lo que queda de una copia, sin las canciones borradas.
Copia resumirCopia(const Copia &c, const QVector<Pista> &pistas);
Analisis analizarDuplicados(const QVector<Pista> &pistas, const QSet<QString> &ignorados, const OpcionesDuplicados &o, const std::atomic<bool> *parar = nullptr);

// Un archivo de música que el celular ya tenía, copiado por cable o de cualquier otra forma.
struct ArchivoCelular { QString titulo, artista, album, archivo; qint64 tamano = 0, duracionMs = 0; int numero = 0; };
// Para cada archivo, la canción de la biblioteca que le corresponde (0 si no se reconoce). Una canción se asigna una sola vez.
QVector<qint64> reconocer(const QVector<Pista> &biblioteca, const QVector<ArchivoCelular> &archivos);
// Carpeta y nombre que la música lleva en el celular; igual que en Lumo Móvil.
QString rutaEnCelular(const Pista &p, const QString &extension);

// Empareja las canciones de dos copias: cada fila tiene una, la otra o ambas (0 si falta).
QVector<QPair<qint64, qint64>> emparejar(const QVector<Pista> &a, const QVector<Pista> &b);
