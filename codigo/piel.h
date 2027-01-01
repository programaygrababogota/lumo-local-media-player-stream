// SPDX-License-Identifier: GPL-3.0-or-later
// Pieles: cada una cambia colores, material y silueta de la ventana.
#pragma once
#include <QColor>
#include <QIcon>
#include <QPainterPath>
#include <QPixmap>
#include <QString>
#include <QVector>

struct Piel {
    QString nombre;
    QColor alto, medio, bajo;     // cuerpo de la ventana, de arriba abajo
    QColor borde, filo;           // línea exterior y reflejo del borde
    QColor panel, panelAlto;      // fondo de las listas
    QColor texto, tenue;          // sobre los paneles
    QColor rotulo;                // sobre el cuerpo
    QColor acento, acento2;       // selección, botones y barras
    QColor led, ledFondo;         // pantalla
    bool metal = false;           // textura cepillada
    int silueta = 0;              // 0 curva, 1 cápsula, 2 angular
};

const QVector<Piel> &pieles();
const Piel &piel();
void usarPiel(int indice);
int indicePiel();
QString hojaDeEstilo(const Piel &p);

enum class Icono { Reproducir, Pausa, Detener, Anterior, Siguiente, Aleatorio, Repetir, RepetirUna, Altavoz, Silencio, Cerrar, Minimizar, Maximizar, Compacto, Ecualizador,
                   Visual, Artista, Album, Cancion, Genero, Lista, Celular, Ajustes, Diagnostico, PantallaCompleta, Izquierda, Derecha, Cola, Buscar, Duplicados, Organizar, Nombres, Bloques, Estrella };
// Dibujo del icono dentro del rectángulo, en vectores.
void pintarIcono(QPainter &p, Icono i, const QRectF &r, const QColor &c);
QIcon icono(Icono i, const QColor &c, int lado = 20);

// Superficies compartidas
void pintarEsfera(QPainter &p, const QRectF &r, const QColor &base, double brillo, bool hundida);
void pintarPildora(QPainter &p, const QRectF &r, double radio, const QColor &base, double brillo, bool hundida);
void pintarHueco(QPainter &p, const QRectF &r, double radio, const QColor &fondo);
QPainterPath siluetaVentana(const QRectF &r, int silueta, bool maximizada);
QPixmap logotipo(int lado);
QPixmap texturaMetal();
QColor mezclar(const QColor &a, const QColor &b, double t);
