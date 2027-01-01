// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "paginas.h"
#include <QLineEdit>

class Aviso : public QWidget {
    Q_OBJECT
public:
    explicit Aviso(QWidget *p);
    void mostrar(const QString &t, bool error);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override { hide(); }
private:
    QString m_texto;
    bool m_error = false;
    double m_op = 0;
    QVariantAnimation m_a;
    QTimer m_t;
};

class Ventana : public QWidget {
    Q_OBJECT
public:
    explicit Ventana(Controlador *c);
    void irA(int pagina);
    void setCompacto(bool c, bool animar = true);
    void elegirPiel(int i);
    PaginaVisual *visual() { return m_visual; }
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void changeEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
private:
    void distribuir();
    bool enGestion() const;
    void moverCola();
    void mostrarPista(const Pista &p);
    void mostrarEstado();
    void latido();
    void menuPrincipal();
    void abrirArchivos();
    void menuCola(const QPoint &p);
    void guardarCola();
    void resumenCola();
    void atajos();
    Qt::Edges borde(const QPoint &p) const;
    QRectF rectCubierta() const;

    Controlador *m_c;
    QVector<BotonSeccion *> m_sec;
    QVector<Pagina *> m_pag;
    QVector<bool> m_vieja; // páginas que deben releerse al mostrarse
    QStackedWidget *m_pila;
    PaginaVisual *m_visual;
    PanelVisual *m_mini;
    QLineEdit *m_buscar;
    BotonVidrio *m_logo, *m_cerrar, *m_max, *m_min, *m_comp, *m_play, *m_ant, *m_sig, *m_det, *m_alea, *m_rep, *m_mudo, *m_eq, *m_verCola;
    Deslizador *m_avance, *m_vol;
    PantallaLuminosa *m_led;
    QListView *m_cola;
    QLabel *m_colaTit, *m_colaRes;
    QPushButton *m_colaAbrir, *m_colaVaciar, *m_colaGuardar;
    Aviso *m_aviso;
    QTimer m_t, m_tBusca;
    QPixmap m_fondo;
    bool m_compacto = false, m_colaVisible = true, m_colaEnGestion = false;
    double m_anchoCola = 1; // 0 cerrada, 1 abierta
    QVariantAnimation m_animCola, m_animTam;
    QRect m_antes;
    qint64 m_caratulaDe = 0;
};
