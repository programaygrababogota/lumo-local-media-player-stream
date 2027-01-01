// SPDX-License-Identifier: GPL-3.0-or-later
// Artistas de la propia biblioteca que van bien con lo que suena. No usa internet.
#pragma once
#include "biblioteca.h"

struct Sugerido { Grupo artista; QString motivo; double puntos = 0; };
// Ordenados del más al menos afín; «semilla» cambia un poco el orden entre una canción y otra.
QVector<Sugerido> sugerirArtistas(Biblioteca &b, const Pista &p, int cuantos, quint32 semilla);
