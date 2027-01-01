// SPDX-License-Identifier: GPL-3.0-or-later
// Modelos de datos ligeros: solo se leen de la base las filas que se ven.
#pragma once
#include "biblioteca.h"
#include <QAbstractTableModel>
#include <QCache>
#include <QStyledItemDelegate>
#include <QThreadPool>
#include <QTimer>
#include <functional>
#include <random>

class ModeloPistas : public QAbstractTableModel {
    Q_OBJECT
public:
    static const QSet<qint64> *repetidas; // posibles duplicados por resaltar
    enum Columna { Numero, Titulo, Artista, Album, Duracion, Anio, Formato, Marca, Columnas };
    ModeloPistas(Biblioteca *b, QObject *padre) : QAbstractTableModel(padre), m_b(b) {}
    void setIds(const QVector<qint64> &ids);
    const QVector<qint64> &ids() const { return m_ids; }
    Pista pistaEn(int fila) const;
    qint64 idEn(int f) const { return m_ids.value(f); }
    void setSonando(qint64 id) { if (id == m_sonando) return; m_sonando = id; refrescar(); }
    void refrescar() { if (!m_ids.isEmpty()) emit dataChanged(index(0, 0), index(rowCount({}) - 1, Columnas - 1)); }
    void olvidar() { m_paginas.clear(); refrescar(); }
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : int(m_ids.size()); }
    int columnCount(const QModelIndex & = {}) const override { return Columnas; }
    QVariant data(const QModelIndex &i, int rol) const override;
    QVariant headerData(int s, Qt::Orientation o, int rol) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override { return QAbstractTableModel::flags(i) | Qt::ItemIsDragEnabled; }
    QStringList mimeTypes() const override { return {"application/x-lumo-pistas"}; }
    QMimeData *mimeData(const QModelIndexList &l) const override;
protected:
    Biblioteca *m_b;
    QVector<qint64> m_ids;
    qint64 m_sonando = 0;
    static constexpr int TAM = 128;
    mutable QCache<int, QVector<Pista>> m_paginas{24};
};

// Cola de reproducción: cada entrada tiene una ficha propia, así una canción puede repetirse.
class Cola : public ModeloPistas {
    Q_OBJECT
public:
    enum Repeticion { Nada, Todo, Una };
    using ModeloPistas::ModeloPistas;
    void reemplazar(const QVector<qint64> &ids, int actual);
    void insertar(int donde, const QVector<qint64> &ids);
    void agregar(const QVector<qint64> &ids) { insertar(int(m_ids.size()), ids); }
    void despues(const QVector<qint64> &ids);
    void quitar(QVector<int> filas);
    void cambiarIds(const QHash<qint64, qint64> &nuevos);
    void vaciar();
    void revolver();
    int actual() const { return int(m_fichas.indexOf(m_actual)); }
    qint64 fichaActual() const { return m_actual; }
    void setActual(qint64 ficha);
    qint64 ficha(int f) const { return m_fichas.value(f); }
    int filaDe(qint64 ficha) const { return int(m_fichas.indexOf(ficha)); }
    // Fila siguiente o anterior según el orden aleatorio y la repetición; -1 si no hay.
    int siguiente(qint64 desde, bool automatico) const;
    int anterior() const;
    void setAleatorio(bool a);
    bool aleatorio() const { return m_aleatorio; }
    void setRepeticion(Repeticion r) { m_rep = r; emit ordenCambiado(); }
    Repeticion repeticion() const { return m_rep; }
    void marcarFallida(qint64 ficha) { m_fallidas.insert(ficha); refrescar(); }
    bool fallida(int fila) const { return m_fallidas.contains(m_fichas.value(fila)); }
    int fallidas() const { return int(m_fallidas.size()); }
    void limpiarFallidas() { if (!m_fallidas.isEmpty()) { m_fallidas.clear(); refrescar(); } }
    qint64 duracionTotal() const;
    Qt::ItemFlags flags(const QModelIndex &i) const override { return i.isValid() ? ModeloPistas::flags(i) : Qt::ItemFlags(Qt::ItemIsDropEnabled); }
    Qt::DropActions supportedDropActions() const override { return Qt::CopyAction | Qt::MoveAction; }
    bool canDropMimeData(const QMimeData *d, Qt::DropAction, int, int, const QModelIndex &) const override;
    bool dropMimeData(const QMimeData *d, Qt::DropAction a, int fila, int, const QModelIndex &p) override;
    QMimeData *mimeData(const QModelIndexList &l) const override;
    QStringList mimeTypes() const override { return {"application/x-lumo-pistas", "application/x-lumo-filas", "text/uri-list"}; }
signals:
    void ordenCambiado();
    void archivosSoltados(const QStringList &rutas, int donde);
private:
    void mover(QVector<int> filas, int donde);
    void barajar();
    QVector<qint64> m_fichas, m_orden;
    QSet<qint64> m_fallidas;
    qint64 m_proxima = 1, m_actual = 0;
    bool m_aleatorio = false;
    Repeticion m_rep = Nada;
    std::mt19937 m_azar{std::random_device{}()};
};

class ModeloGrupos : public QAbstractListModel {
    Q_OBJECT
public:
    using QAbstractListModel::QAbstractListModel;
    void setRepetido(std::function<bool(const Grupo &)> f) { m_rep = std::move(f); }
    void setGrupos(const QVector<Grupo> &g) { beginResetModel(); m_g = g; endResetModel(); }
    const Grupo &grupo(int f) const { return m_g[f]; }
    const QVector<Grupo> &grupos() const { return m_g; }
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : int(m_g.size()); }
    QVariant data(const QModelIndex &i, int rol) const override;
private:
    QVector<Grupo> m_g;
    std::function<bool(const Grupo &)> m_rep;
};

// Carga carátulas en segundo plano, con memoria limitada.
class CargadorCaratulas : public QObject {
    Q_OBJECT
public:
    explicit CargadorCaratulas(Biblioteca *b, QObject *padre);
    ~CargadorCaratulas() override;
    // Devuelve la imagen si ya está; si no, la pide y avisa después.
    QPixmap *pedir(qint64 pista);
    void olvidar(const QVector<qint64> &pistas);
signals:
    void lista(qint64 pista);
private:
    Biblioteca *m_b;
    QThreadPool m_hilos;
    QCache<qint64, QPixmap> m_cache{320};
    QSet<qint64> m_pedidas;
    int m_epoca = 0; // lo pedido antes de un cambio de carátula no se guarda
};

class DelegadoCola : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {120, 38}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
};
class DelegadoGrupo : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {120, 38}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
};
class DelegadoAlbum : public QStyledItemDelegate {
    Q_OBJECT
public:
    DelegadoAlbum(CargadorCaratulas *c, QObject *p) : QStyledItemDelegate(p), m_c(c) {}
    void setForma(bool lista, int lado) { m_lista = lista; m_lado = lado; }
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return m_lista ? QSize(200, 52) : QSize(m_lado + 24, m_lado + 64); }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
private:
    CargadorCaratulas *m_c;
    bool m_lista = false;
    int m_lado = 122;
};
// Clasificación: puesto, carátula, nombre y cuántas veces se oyó
class DelegadoPuesto : public QStyledItemDelegate {
    Q_OBJECT
public:
    DelegadoPuesto(CargadorCaratulas *c, QObject *p) : QStyledItemDelegate(p), m_c(c) {}
    void setMayor(int n) { m_mayor = std::max(1, n); }
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {200, 56}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
private:
    CargadorCaratulas *m_c;
    int m_mayor = 1;
};
void pintarPila(QPainter &p, const QRectF &r, CargadorCaratulas *c, const QVector<qint64> &otros, qint64 ejemplo);
void pintarSeleccion(QPainter *p, const QRectF &r, bool seleccion, bool encima);
void pintarCaratula(QPainter &p, const QRectF &r, const QPixmap *m); // con brillo de estuche plástico
