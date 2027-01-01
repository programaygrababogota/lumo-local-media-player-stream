// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "controlador.h"
#include "controles.h"
#include "visual.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableView>

QLabel *rotulo(const QString &t, const char *clase, QWidget *p);
QPushButton *boton(const QString &t, QWidget *p);
bool preguntar(QWidget *padre, const QString &titulo, const QString &texto, const QString &aceptar); // «Cancelar» es lo predeterminado

class Pagina : public QWidget {
    Q_OBJECT
public:
    Pagina(Controlador *c, QWidget *p) : QWidget(p), m_c(c) {}
    virtual void buscar(const QString &) {}
    virtual bool admiteBusqueda() const { return false; }
    virtual void refrescar() {}
    virtual void pielCambiada() {}
protected:
    Controlador *m_c;
};

// Tabla de canciones con todas las acciones; la usan varias páginas.
class TablaPistas : public QTableView {
    Q_OBJECT
public:
    TablaPistas(Controlador *c, QWidget *p);
    ModeloPistas *modelo() const { return m_m; }
    void setIds(const QVector<qint64> &ids); // conserva la selección y el lugar si es la misma lista
    QWidget *marco();                          // la tabla con su barra de selección, para ponerla en una página
    void setLista(qint64 id) { m_lista = id; } // permite quitar canciones de una lista propia
    QVector<qint64> seleccion() const;
    static void menuComun(QMenu &m, Controlador *c, const QVector<qint64> &ids, QWidget *padre);
signals:
    void listaCambiada();
protected:
    void contextMenuEvent(QContextMenuEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
private:
    bool alternarCasilla(QMouseEvent *e);
    void contar();
    void quitarSeleccion();
    Controlador *m_c;
    ModeloPistas *m_m;
    qint64 m_lista = 0;
    QWidget *m_marco = nullptr, *m_barra = nullptr;
    QLabel *m_cuantas = nullptr;
    QPushButton *m_bRep = nullptr;
    QTimer m_tContar;
    int m_ancla = -1;
    bool m_casillas = false; // se está eligiendo con las casillas
};

class PaginaVisual : public Pagina {
    Q_OBJECT
public:
    PaginaVisual(Controlador *c, QWidget *p);
    PanelVisual *panel() { return m_v; }
    void pantallaCompleta();
    void pielCambiada() override { m_v->pielCambiada(); }
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    PanelVisual *m_v;
    QLabel *m_n;
};

class PaginaGrupos : public Pagina {
    Q_OBJECT
public:
    enum Clase { Artistas, Generos, Listas };
    PaginaGrupos(Clase k, Controlador *c, QWidget *p);
    void buscar(const QString &t) override { m_b = t; refrescar(); }
    bool admiteBusqueda() const override { return m_k != Listas; }
    void refrescar() override;
private:
    void mostrar();
    QVector<qint64> idsDe(const Grupo &g) const;
    Clase m_k;
    QString m_b;
    QListView *m_l;
    ModeloGrupos *m_g;
    TablaPistas *m_t;
    QLabel *m_vacio;
};

class PaginaAlbumes : public Pagina {
    Q_OBJECT
public:
    PaginaAlbumes(Controlador *c, QWidget *p);
    void buscar(const QString &t) override { m_b = t; m_s->setCurrentIndex(0); refrescar(); }
    bool admiteBusqueda() const override { return true; }
    void refrescar() override;
private:
    void abrir(const Grupo &g);
    QString m_b;
    QStackedWidget *m_s;
    QListView *m_l;
    ModeloGrupos *m_g;
    TablaPistas *m_t;
    QLabel *m_titulo, *m_det, *m_im;
    Grupo m_abierto;
    int m_filas = -1;
};

class PaginaCanciones : public Pagina {
    Q_OBJECT
public:
    PaginaCanciones(Controlador *c, QWidget *p);
    void buscar(const QString &t) override { m_b = t; refrescar(); }
    bool admiteBusqueda() const override { return true; }
    void refrescar() override;
private:
    QString m_b;
    Biblioteca::Orden m_o = Biblioteca::PorArtista;
    bool m_desc = false;
    TablaPistas *m_t;
    QLabel *m_n;
};

class PaginaSonido : public Pagina {
    Q_OBJECT
public:
    PaginaSonido(Controlador *c, QWidget *p);
    void refrescar() override;
protected:
    void showEvent(QShowEvent *) override;
private:
    void aplicar();
    void mostrarEcualizador();
    void nota();
    QCheckBox *m_act;
    QComboBox *m_pre, *m_modo, *m_sal;
    Deslizador *m_amp;
    std::array<Deslizador *, BANDAS> m_bandas{};
    CurvaEcualizador *m_curva;
    PlanoParlantes *m_plano;
    QLabel *m_nota;
    QPushButton *m_probar;
    int m_canDisp = 0;
};

class PaginaCelular : public Pagina {
    Q_OBJECT
public:
    PaginaCelular(Controlador *c, QWidget *p);
    void refrescar() override;
private:
    QCheckBox *m_act;
    QLabel *m_est, *m_dir, *m_ult;
    CodigoLuminoso *m_cod;
    QPushButton *m_emp;
    QWidget *m_disp;
    bool m_vivo = false;
};

class PaginaAjustes : public Pagina {
    Q_OBJECT
public:
    PaginaAjustes(Controlador *c, QWidget *p);
    void refrescar() override;
signals:
    void pielElegida(int i);
private:
    QListView *m_l;
    QLabel *m_prog;
    class QStringListModel *m_m;
    QWidget *m_pieles;
};

class PaginaDiagnostico : public Pagina {
    Q_OBJECT
public:
    PaginaDiagnostico(Controlador *c, QWidget *p);
    ~PaginaDiagnostico() override;
private:
    void revisar();
    void verificar();
    void mostrarRegistro();
    QPlainTextEdit *m_t;
    QPushButton *m_b1, *m_b2, *m_b3;
    QThreadPool m_h;
    std::atomic<bool> m_parar{false};
};
