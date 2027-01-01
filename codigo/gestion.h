// SPDX-License-Identifier: GPL-3.0-or-later
// Páginas que modifican archivos: duplicados, organizar y nombres. Todo borrado pasa por la confirmación.
#pragma once
#include "paginas.h"
#include <QListWidget>
#include <QProgressBar>

// Muestra qué se va a borrar y cómo; devuelve verdadero si el usuario aceptó y el borrado empezó.
bool confirmarBorrado(QWidget *padre, Controlador *c, const QVector<qint64> &ids, const QHash<qint64, qint64> &reemplazos = {}, const QString &nota = {});

// Elige a qué celular conectado copiar y empieza la copia.
void copiarPorCable(QWidget *padre, Controlador *c, const QVector<qint64> &ids);

// Ficha de una de las dos copias comparadas
class TarjetaCopia : public QWidget {
    Q_OBJECT
public:
    TarjetaCopia(Controlador *c, QWidget *p);
    void setCopia(const Copia *a, const Copia *otra, GrupoDuplicado::Clase k, const QString &medalla);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    struct Dato { QString texto; bool mejor; };
    Controlador *m_c;
    Copia m_a;
    QVector<Dato> m_d;
    QString m_medalla;
    bool m_hay = false;
};

// Las dos copias, canción por canción, en la misma fila
class ModeloComparacion : public QAbstractTableModel {
    Q_OBJECT
public:
    enum { Num, TituloA, DatosA, TituloB, DatosB, Columnas };
    explicit ModeloComparacion(QObject *p) : QAbstractTableModel(p) {}
    void poner(const QVector<Pista> &a, const QVector<Pista> &b);
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : int(m_f.size()); }
    int columnCount(const QModelIndex & = {}) const override { return Columnas; }
    QVariant data(const QModelIndex &i, int rol) const override;
    QVariant headerData(int s, Qt::Orientation o, int rol) const override;
    qint64 idEn(const QModelIndex &i) const { return !i.isValid() ? 0 : i.column() >= TituloB ? m_f[i.row()].second.id : m_f[i.row()].first.id; }
    // Canciones marcadas con su casilla, en cualquiera de los dos lados
    bool marcada(qint64 id) const { return m_sel.contains(id); }
    void marcar(const QModelIndex &i, bool si);
    void marcarRango(int de, int a, bool derecha, bool si);
    void desmarcar() { if (!m_sel.isEmpty()) { m_sel.clear(); avisar(); } }
    const QSet<qint64> &marcadas() const { return m_sel; }
    QVector<qint64> marcadasEnOrden() const;
    QHash<qint64, qint64> parejasDe(const QVector<qint64> &ids) const;
    bool todas(bool derecha) const;
    qint64 pareja(const QModelIndex &i) const { return !i.isValid() ? 0 : i.column() >= TituloB ? m_f[i.row()].first.id : m_f[i.row()].second.id; }
signals:
    void marcasCambiadas();
private:
    void avisar() { if (!m_f.isEmpty()) emit dataChanged(index(0, 0), index(rowCount() - 1, Columnas - 1)); emit marcasCambiadas(); }
    QVector<QPair<Pista, Pista>> m_f;
    QSet<qint64> m_sel;
};

class PaginaDuplicados : public Pagina {
    Q_OBJECT
public:
    PaginaDuplicados(Controlador *c, QWidget *p);
    void refrescar() override;
protected:
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    const QVector<GrupoDuplicado> &grupos() const;
    const GrupoDuplicado *actual() const;
    void llenar();
    void mostrar();
    void borrarCopia(bool izquierda);
    void borrarMarcados();
    void borrarCanciones(const QVector<qint64> &ids);
    void contarCanciones();
    void mostrarGrupo(int fila);
    QHash<qint64, qint64> parejas(const Copia &fuera, const Copia &queda) const;
    void contarMarcados();
    void rotularBotones();
    int m_clase = 0;
    std::array<QPushButton *, 3> m_tabs{};
    QCheckBox *m_versiones, *m_otros, *m_conservar;
    QListWidget *m_l;
    QComboBox *m_cual;
    QLabel *m_estado, *m_aviso, *m_vacio;
    QPushButton *m_seguros, *m_masivo, *m_no, *m_borrarA, *m_borrarB, *m_oirA, *m_oirB, *m_verA, *m_verB;
    TarjetaCopia *m_ta, *m_tb;
    QTableView *m_t;
    ModeloComparacion *m_m;
    QWidget *m_cuerpo;
    // Lo que se ve es una copia propia: no cambia de álbum porque la lista se actualice.
    GrupoDuplicado m_ver;
    bool m_hay = false;
    bool m_fijo = false; // se borraron canciones sueltas aquí: se queda hasta que el usuario elija otro
    QPushButton *m_bBorrarSel, *m_bNinguna;
    int m_ancla = -1; bool m_anclaDer = false;
    QSet<QString> m_marcados;
    bool m_llenando = false;
};

class ModeloPlan : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit ModeloPlan(QObject *p) : QAbstractTableModel(p) {}
    void poner(const QVector<FilaPlan> &f, const QString &raiz) { beginResetModel(); m_f = f; m_raiz = raiz + '/'; endResetModel(); }
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : int(m_f.size()); }
    int columnCount(const QModelIndex & = {}) const override { return 3; }
    QVariant data(const QModelIndex &i, int rol) const override;
    QVariant headerData(int s, Qt::Orientation o, int rol) const override;
private:
    QVector<FilaPlan> m_f;
    QString m_raiz;
};

class PaginaOrganizar : public Pagina {
    Q_OBJECT
public:
    PaginaOrganizar(Controlador *c, QWidget *p);
    void refrescar() override;
private:
    OpcionesOrganizar opciones() const;
    void estado(bool trabajando, const QString &t);
    QComboBox *m_carpeta;
    QCheckBox *m_car, *m_eti, *m_man, *m_vac;
    QPushButton *m_ver, *m_apl, *m_des, *m_parar;
    QProgressBar *m_barra;
    QLabel *m_est;
    QTableView *m_t;
    ModeloPlan *m_m;
    bool m_listo = false;
};

// Tabla sencilla de textos; las filas resaltadas piden atención.
class ModeloFilas : public QAbstractTableModel {
    Q_OBJECT
public:
    struct Fila { QStringList celdas; QString ayuda, clave; bool resaltada = false; };
    ModeloFilas(const QStringList &titulos, QObject *p) : QAbstractTableModel(p), m_t(titulos) {}
    void poner(const QVector<Fila> &f) { beginResetModel(); m_f = f; endResetModel(); }
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : int(m_f.size()); }
    int columnCount(const QModelIndex & = {}) const override { return int(m_t.size()); }
    QVariant data(const QModelIndex &i, int rol) const override;
    QVariant headerData(int s, Qt::Orientation o, int rol) const override;
    const Fila &fila(int i) const { return m_f[i]; }
private:
    QStringList m_t;
    QVector<Fila> m_f;
};

class PaginaNombres : public Pagina {
    Q_OBJECT
public:
    PaginaNombres(Controlador *c, QWidget *p);
    void refrescar() override;
private:
    OpcionesCorregir opciones() const { return {m_mover->isChecked(), m_vac->isChecked()}; }
    void estado(bool trabajando, const QString &t);
    void vaciar();
    void mostrarTabla(int cual);
    void decidir(Corrector::Decision d);
    void contarElegidos();
    QComboBox *m_carpeta;
    QCheckBox *m_mover, *m_vac;
    QPushButton *m_ver, *m_apl, *m_des, *m_parar, *m_bArtistas, *m_bCanciones, *m_bSeparar, *m_bJunto, *m_bOlvidar;
    QProgressBar *m_barra;
    QLabel *m_est, *m_ayuda;
    QTableView *m_ta, *m_tc;
    ModeloFilas *m_ma, *m_mc;
    bool m_listo = false, m_trabaja = false;
};
