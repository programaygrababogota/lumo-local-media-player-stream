// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
#include <QVector>
struct Comprobacion { enum Nivel { Bien, Atencion, Falla } nivel; QString nombre, detalle; };
// Revisa todas las partes de las que depende el programa.
QVector<Comprobacion> diagnosticar(const QString &base, int puerto);
// Decodifica por completo cada archivo y devuelve los que tienen problemas.
struct ResultadoArchivo { QString ruta, error; int danos = 0; double segundos = 0; };
ResultadoArchivo verificarArchivo(const QString &ruta);
