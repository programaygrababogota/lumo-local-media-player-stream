// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "controlador.h"
#include "controles.h"
#include "sugerencias.h"
#include "visual.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListView>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableView>
#include <QThreadPool>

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

// Botones para elegir la vista, tamaño de los bloques y carátulas
class BarraVista : public QWidget {
    Q_OBJECT
public:
    BarraVista(Controlador *c, const QString &ajuste, const QVector<QPair<Icono, QString>> &vistas, int inicial, QWidget *p);
    int vista() const { return m_v; }
    void setBloques(bool b) { m_lado->setVisible(b); }
signals:
    void elegida(int vista);
    void ladoCambiado();
protected:
    void showEvent(QShowEvent *e) override;
private:
    void menuCaratulas();
    Controlador *m_c;
    QString m_ajuste;
    int m_v;
    QVector<BotonVidrio *> m_b;
    Deslizador *m_lado;
    QPushButton *m_car;
    QLabel *m_av;
};

// Artistas o álbumes con sus carátulas, en bloques o en filas. Un artista se abre en sus álbumes, y un álbum en sus canciones.
class Mosaico : public QWidget {
    Q_OBJECT
public:
    enum Clase { Artistas, Albumes };
    Mosaico(Controlador *c, QWidget *p);
    void abrirArtista(const QString &nombre) { Grupo g; g.nombre = nombre; abrir(g, true); }
    void setClase(Clase k) { if (k != m_k) { m_k = k; m_p->setCurrentIndex(0); } }
    void setLista(bool l) { m_enLista = l; formar(); }
    void formar(); // tamaño y forma según los ajustes
    void refrescar(const QString &busqueda);
    void inicio() { m_p->setCurrentIndex(0); }
private:
    QListView *vista(ModeloGrupos *m, QWidget *p);
    QWidget *cabecera(QLabel **im, QLabel **t, QLabel **d, QPushButton **extra, const QString &textoExtra, const std::function<void()> &volver);
    void abrir(const Grupo &g, bool artista);
    void mostrarArtista();
    void mostrarAlbum();
    void retrato(QLabel *l, const Grupo &g);
    void menu(const Grupo &g, bool artista, const QPoint &p);
    QVector<qint64> ids(const Grupo &g, bool artista) const;
    Controlador *m_c;
    Clase m_k = Albumes;
    bool m_enLista = false, m_desdeArtista = false, m_todas = false;
    QStackedWidget *m_p;
    QListView *m_l[2];           // la principal y la de los álbumes de un artista
    ModeloGrupos *m_g[2];
    DelegadoAlbum *m_d[2];
    TablaPistas *m_t;
    QLabel *m_im[2], *m_tit[2], *m_det[2];
    QPushButton *m_extra[2];
    Grupo m_artista, m_album;
};
// Elige la carátula de un álbum entre las que haya en MusicBrainz, o desde un archivo.
void elegirCaratula(QWidget *padre, Controlador *c, const QString &album, const QString &artista);

// Un artista sugerido: su carátula lo reproduce; el resto lo abre en la biblioteca
class TarjetaArtista : public QAbstractButton {
    Q_OBJECT
public:
    TarjetaArtista(Controlador *c, QWidget *p);
    void poner(const Sugerido &s);
    const Sugerido &sugerido() const { return m_s; }
signals:
    void reproducir();
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override { m_enCaratula = false; update(); }
    void enterEvent(QEnterEvent *) override { update(); }
private:
    QRectF caratula() const { return {7, 7, 46, 46}; }
    Controlador *m_c;
    Sugerido m_s;
    bool m_enCaratula = false;
};
class CintaSugeridos : public QWidget {
    Q_OBJECT
public:
    CintaSugeridos(Controlador *c, QWidget *p);
    ~CintaSugeridos() override { m_hilos.clear(); m_hilos.waitForDone(); }
    void setActiva(bool a);
signals:
    void abrirArtista(const QString &nombre);
protected:
    void resizeEvent(QResizeEvent *) override { repartir(); }
private:
    void buscar();
    void repartir();
    void mezcla();
    Controlador *m_c;
    QVector<Sugerido> m_v;
    QVector<TarjetaArtista *> m_t;
    QWidget *m_fila;
    QThreadPool m_hilos;
    bool m_activa = true;
    int m_pedido = 0;
};

// Lo más escuchado, por artista o por canción
class PaginaMas : public Pagina {
    Q_OBJECT
public:
    PaginaMas(Controlador *c, QWidget *p);
    void refrescar() override;
signals:
    void abrirArtista(const QString &nombre);
private:
    QVector<qint64> idsDe(const Grupo &g) const;
    QPushButton *m_ar, *m_ca, *m_rep;
    QComboBox *m_per;
    QListView *m_l;
    ModeloGrupos *m_g;
    DelegadoPuesto *m_d;
    QLabel *m_nada;
    bool m_canciones = false;
};

class PaginaVisual : public Pagina {
    Q_OBJECT
public:
    PaginaVisual(Controlador *c, QWidget *p);
    PanelVisual *panel() { return m_v; }
    void pantallaCompleta();
    void pielCambiada() override { m_v->pielCambiada(); }
signals:
    void abrirArtista(const QString &nombre);
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    PanelVisual *m_v;
    QLabel *m_n;
    CintaSugeridos *m_cinta;
};

class PaginaGrupos : public Pagina {
    Q_OBJECT
public:
    enum Clase { Artistas, Generos, Listas };
    PaginaGrupos(Clase k, Controlador *c, QWidget *p);
    void buscar(const QString &t) override { m_b = t; refrescar(); }
    bool admiteBusqueda() const override { return m_k != Listas; }
    void refrescar() override;
    void abrirArtista(const QString &nombre);
private:
    void mostrar();
    QVector<qint64> idsDe(const Grupo &g) const;
    bool enBloques() const { return m_barra && m_barra->vista() > 0; }
    Clase m_k;
    BarraVista *m_barra = nullptr;
    QStackedWidget *m_s;
    QWidget *m_lista;
    Mosaico *m_mos = nullptr;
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
    void buscar(const QString &t) override { if (t != m_b) m_mos->inicio(); m_b = t; refrescar(); }
    bool admiteBusqueda() const override { return true; }
    void refrescar() override;
private:
    QString m_b;
    BarraVista *m_barra;
    Mosaico *m_mos;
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
    BarraVista *m_barra;
    QStackedWidget *m_s;
    Mosaico *m_mos = nullptr;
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
    void cable(bool copiando);
    QLabel *m_cable, *m_usb;
    QProgressBar *m_barra;
    QPushButton *m_todo, *m_alto;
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
