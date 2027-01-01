// SPDX-License-Identifier: GPL-3.0-or-later
// Controles dibujados a mano: botones de vidrio, deslizadores y pantalla luminosa.
#pragma once
#include "motor.h"
#include "piel.h"
#include <functional>
#include <QAbstractButton>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>

class BotonVidrio : public QAbstractButton {
    Q_OBJECT
public:
    enum Forma { Esfera, Pildora, Plano };
    BotonVidrio(Icono i, Forma f, const QString &nombre, QWidget *padre);
    void setIcono(Icono i) { m_icono = i; update(); }
    void setAcento(bool a) { m_acento = a; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void focusInEvent(QFocusEvent *e) override { QAbstractButton::focusInEvent(e); update(); }
private:
    void animar(double a);
    Icono m_icono;
    Forma m_forma;
    bool m_acento = false;
    double m_brillo = 0;
    QVariantAnimation m_anim;
};

// Pestaña de la barra lateral
class BotonSeccion : public QAbstractButton {
    Q_OBJECT
public:
    BotonSeccion(Icono i, const QString &texto, QWidget *padre);
    QSize sizeHint() const override { return {150, 32}; }
    void setCuenta(int n) { if (n != m_cuenta) { m_cuenta = n; update(); } }
protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    void animar(double a);
    Icono m_icono;
    int m_cuenta = 0;
    double m_brillo = 0;
    QVariantAnimation m_anim;
};

class Deslizador : public QWidget {
    Q_OBJECT
public:
    enum Tipo { Avance, Volumen, Banda };
    Deslizador(Tipo t, const QString &nombre, QWidget *padre = nullptr);
    void setRango(double a, double b) { m_min = a; m_max = std::max(b, a + 1e-9); update(); }
    void setValor(double v); // sin emitir
    double valor() const { return m_valor; }
    bool arrastrando() const { return m_arrastra; }
    void setPaso(double p) { m_paso = p; }
    void setTexto(std::function<QString(double)> f) { m_texto = std::move(f); }
signals:
    void cambiado(double v);   // mientras se mueve
    void soltado(double v);    // al terminar
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void enterEvent(QEnterEvent *) override { m_encima = true; update(); }
    void leaveEvent(QEvent *) override { m_encima = false; update(); }
private:
    double desdePunto(const QPointF &p) const;
    void fijar(double v, bool fin);
    Tipo m_tipo;
    double m_min = 0, m_max = 1, m_valor = 0, m_paso = 0.05;
    bool m_arrastra = false, m_encima = false;
    std::function<QString(double)> m_texto;
};

void pintarDigitos(QPainter &p, const QString &t, const QRectF &r, const QColor &c); // siete segmentos

class PantallaLuminosa : public QWidget {
    Q_OBJECT
public:
    explicit PantallaLuminosa(QWidget *padre);
    void setTextos(const QString &titulo, const QString &detalle);
    void setFormato(const QString &f) { if (f != m_formato) { m_formato = f; update(); } }
    void setTiempo(qint64 pos, qint64 total);
    void setMovimiento(bool m);
signals:
    void pulsada();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override { m_restante = !m_restante; update(); }
    void showEvent(QShowEvent *) override { ajustar(); }
    void hideEvent(QHideEvent *) override { m_t.stop(); }
    void resizeEvent(QResizeEvent *) override { ajustar(); }
private:
    void ajustar();
    QString m_titulo, m_detalle, m_formato;
    qint64 m_pos = 0, m_total = 0;
    bool m_restante = false, m_mueve = false;
    double m_desp = 0;
    int m_ancho = 0;
    QTimer m_t;
};

// Plano de la sala con el nivel de cada parlante
class PlanoParlantes : public QWidget {
    Q_OBJECT
public:
    explicit PlanoParlantes(Motor *m, QWidget *padre = nullptr);
    void setPrueba(int canal) { m_prueba = canal; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override { m_t.start(); }
    void hideEvent(QHideEvent *) override { m_t.stop(); }
private:
    Motor *m_motor;
    std::array<float, MAX_CANALES> m_n{};
    int m_prueba = -1;
    QTimer m_t;
};

class CurvaEcualizador : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;
    void setAjuste(const AjusteEcualizador &a) { m_a = a; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    AjusteEcualizador m_a;
};

class CodigoLuminoso : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;
    void setCodigo(const QString &c) { m_c = c; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_c;
};
