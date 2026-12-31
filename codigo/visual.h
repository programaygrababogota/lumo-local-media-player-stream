// SPDX-License-Identifier: GPL-3.0-or-later
// Visualizaciones animadas que siguen la música.
#pragma once
#include "motor.h"
#include <QElapsedTimer>
#include <QImage>
#include <QPixmap>
#include <QTimer>
#include <QWidget>
#include <random>

class PanelVisual : public QWidget {
    Q_OBJECT
public:
    enum Tipo { Barras, Onda, Vortice, Caleidoscopio, Chispas, Caratula, Cuantos };
    explicit PanelVisual(Motor *m, QWidget *padre = nullptr);
    static QString nombre(int t);
    int tipo() const { return m_tipo; }
    void setTipo(int t);
    void setPista(const QString &titulo, const QString &detalle);
    void setCaratula(const QImage &im);
    void setSencillo(bool s) { m_sencillo = s; setAttribute(Qt::WA_OpaquePaintEvent, !s); update(); } // sin rótulos, para el modo compacto
    void pielCambiada();
signals:
    void tipoCambiado(int t);
    void dobleClic();
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override { m_fondoBarras = QPixmap(); }
    void showEvent(QShowEvent *) override { revisar(); }
    void hideEvent(QHideEvent *) override { m_t.stop(); }
    void mouseDoubleClickEvent(QMouseEvent *) override { emit dobleClic(); }
    void wheelEvent(QWheelEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
private:
    static constexpr int A = 400, B = 225; // lienzo interno de los efectos fluidos
    void revisar();
    void cuadro();
    void analizar(double dt);
    void avanzarFluido(double dt);
    void crearMapa();
    void crearColores();
    void pintarBarras(QPainter &p);
    void pintarOnda(QPainter &p);
    void pintarFluido(QPainter &p);
    void pintarCaratula(QPainter &p);
    void pintarRotulo(QPainter &p);

    Motor *m_motor;
    int m_tipo = Barras;
    bool m_sencillo = false;
    QTimer m_t;
    QElapsedTimer m_reloj;
    double m_seg = 0, m_quieto = 0, m_costo = 0;
    std::array<float, Espectro::N> m_i{}, m_d{}, m_mono{};
    std::array<float, Espectro::N / 2> m_mag{};
    Espectro m_esp;
    static constexpr int NB = 48;
    std::array<float, NB> m_barra{}, m_pico{}, m_caida{};
    float m_grave = 0, m_graveMedio = 0, m_nivel = 0, m_golpe = 0;
    double m_ultimoGolpe = 0;

    std::vector<uint8_t> m_a, m_b;
    std::vector<uint32_t> m_mapa; // índice de origen y pesos de interpolación
    double m_proximoMapa = 0;
    int m_cualMapa = 0;
    QVector<QRgb> m_col, m_colMeta, m_colAct;
    double m_proximoColor = 0;
    struct Chispa { float x, y, vx, vy, vida; };
    std::vector<Chispa> m_chispas;
    std::mt19937 m_azar{2004};
    QPixmap m_fondoBarras, m_caratula, m_reflejo;
    QString m_titulo, m_detalle;
    double m_rotulo = -100;
};
