// SPDX-License-Identifier: GPL-3.0-or-later
#include "paginas.h"
#include "diagnostico.h"
#include "gestion.h"
#include "registro.h"
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStringListModel>
#include <QUrl>
#include <QVBoxLayout>

QLabel *rotulo(const QString &t, const char *clase, QWidget *p) { auto *l = new QLabel(t, p); l->setObjectName(clase); l->setWordWrap(true); return l; }
QPushButton *boton(const QString &t, QWidget *p) { auto *b = new QPushButton(t, p); b->setCursor(Qt::PointingHandCursor); return b; }
static void limpiar(QLayout *l) { while (QLayoutItem *i = l->takeAt(0)) { if (i->widget()) i->widget()->deleteLater(); if (i->layout()) limpiar(i->layout()); delete i; } }

bool preguntar(QWidget *padre, const QString &titulo, const QString &texto, const QString &aceptar) {
    QMessageBox m(QMessageBox::Question, titulo, texto, QMessageBox::NoButton, padre);
    auto *si = m.addButton(aceptar, QMessageBox::AcceptRole);
    auto *no = m.addButton("Cancelar", QMessageBox::RejectRole);
    m.setDefaultButton(no); m.setEscapeButton(no);
    m.exec();
    return m.clickedButton() == si;
}

// ---------------------------------------------------------------- tabla

// La casilla muestra si la fila está seleccionada; no hay dos selecciones distintas.
class DelegadoCasilla : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
protected:
    void initStyleOption(QStyleOptionViewItem *o, const QModelIndex &i) const override {
        QStyledItemDelegate::initStyleOption(o, i);
        o->features |= QStyleOptionViewItem::HasCheckIndicator;
        o->checkState = o->state & QStyle::State_Selected ? Qt::Checked : Qt::Unchecked;
    }
};

TablaPistas::TablaPistas(Controlador *c, QWidget *p) : QTableView(p), m_c(c), m_m(new ModeloPistas(&c->bib, this)) {
    setModel(m_m);
    setSelectionBehavior(SelectRows); setSelectionMode(ExtendedSelection);
    setShowGrid(false); setWordWrap(false); setDragEnabled(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(ScrollPerPixel);
    verticalHeader()->hide();
    verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    verticalHeader()->setDefaultSectionSize(24);
    horizontalHeader()->setHighlightSections(false);
    horizontalHeader()->setMinimumSectionSize(30);
    setItemDelegateForColumn(ModeloPistas::Marca, new DelegadoCasilla(this));
    horizontalHeader()->moveSection(ModeloPistas::Marca, 0);
    horizontalHeader()->setSectionsClickable(true);
    connect(horizontalHeader(), &QHeaderView::sectionClicked, this, [this](int s) {
        if (s != ModeloPistas::Marca) return;
        m_casillas = true;
        if (selectionModel()->selectedRows().size() == m_m->rowCount()) clearSelection(); else selectAll();
    });
    m_tContar.setSingleShot(true); m_tContar.setInterval(0);
    connect(&m_tContar, &QTimer::timeout, this, &TablaPistas::contar);
    connect(selectionModel(), &QItemSelectionModel::selectionChanged, &m_tContar, qOverload<>(&QTimer::start));
    connect(m_m, &QAbstractItemModel::modelReset, &m_tContar, qOverload<>(&QTimer::start));
    connect(this, &QTableView::doubleClicked, this, [this](const QModelIndex &i) { m_c->reproducirIds(m_m->ids(), i.row()); });
    connect(c, &Controlador::pistaCambiada, this, [this](const Pista &p) { m_m->setSonando(p.id); });
    connect(c, &Controlador::duplicadosCambiados, this, [this] { m_m->refrescar(); });
}
void TablaPistas::setIds(const QVector<qint64> &ids) {
    const auto sel = seleccion();
    const int fila = currentIndex().row(), y = verticalScrollBar()->value();
    bool misma = false;
    if (fila >= 0 || y > 0 || !sel.isEmpty()) {
        const QSet<qint64> antes(m_m->ids().begin(), m_m->ids().end());
        for (qsizetype i = 0; i < ids.size() && i < 300 && !misma; ++i) misma = antes.contains(ids[i]);
    }
    m_m->setIds(ids);
    m_m->setSonando(m_c->actual().id);
    if (!misma) { m_casillas = false; m_ancla = -1; return; }
    if (fila >= 0) selectionModel()->setCurrentIndex(m_m->index(std::min(fila, int(ids.size()) - 1), ModeloPistas::Titulo), QItemSelectionModel::NoUpdate);
    if (!sel.isEmpty()) {
        const QSet<qint64> q(sel.begin(), sel.end());
        QItemSelection s;
        for (int i = 0; i < ids.size(); ++i) if (q.contains(ids[i])) { int j = i; while (j + 1 < ids.size() && q.contains(ids[j + 1])) ++j; s.select(m_m->index(i, 0), m_m->index(j, ModeloPistas::Columnas - 1)); i = j; }
        selectionModel()->select(s, QItemSelectionModel::ClearAndSelect);
    }
    updateGeometries();
    verticalScrollBar()->setValue(y);
}
QWidget *TablaPistas::marco() {
    if (m_marco) return m_marco;
    m_marco = new QWidget(parentWidget());
    auto *l = new QVBoxLayout(m_marco); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(4); l->addWidget(this, 1);
    m_barra = new QWidget(m_marco); auto *h = new QHBoxLayout(m_barra); h->setContentsMargins(8, 2, 4, 2); h->setSpacing(5);
    m_cuantas = rotulo({}, "", m_barra); m_cuantas->setWordWrap(false); m_cuantas->setMinimumWidth(40); m_cuantas->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_bRep = boton("Reproducir", m_barra); auto *co = boton("A la cola", m_barra), *bo = boton("Borrar…", m_barra), *na = boton("Ninguna", m_barra);
    bo->setToolTip("Borrar del disco las canciones seleccionadas"); na->setToolTip("Quitar la selección");
    h->addWidget(m_cuantas, 1); h->addWidget(m_bRep); h->addWidget(co); h->addWidget(bo); h->addWidget(na);
    connect(m_bRep, &QPushButton::clicked, this, [this] { m_c->reproducirIds(seleccion(), 0); });
    connect(co, &QPushButton::clicked, this, [this] { m_c->cola.agregar(seleccion()); });
    connect(bo, &QPushButton::clicked, this, [this] { confirmarBorrado(this, m_c, seleccion()); });
    connect(na, &QPushButton::clicked, this, [this] { clearSelection(); });
    l->addWidget(m_barra); m_barra->hide();
    return m_marco;
}
void TablaPistas::contar() {
    if (!m_barra) return;
    const auto ids = seleccion();
    if (ids.isEmpty()) m_casillas = false;
    // Un clic normal no mueve nada; la barra aparece al elegir varias o al usar las casillas.
    m_barra->setVisible(ids.size() > 1 || m_casillas);
    if (!m_barra->isVisibleTo(m_marco)) return;
    qint64 b = 0;
    if (ids.size() <= 5000) protegido("Selección", [&] { for (const auto &p : m_c->bib.pistas(ids)) b += p.tamano; });
    m_cuantas->setText(QString("%L1 %2%3").arg(ids.size()).arg(ids.size() == 1 ? "seleccionada" : "seleccionadas", b ? " · " + tamanoTexto(b) : QString()));
    m_bRep->setVisible(m_marco->width() > 520);
}
bool TablaPistas::alternarCasilla(QMouseEvent *e) {
    const QModelIndex i = indexAt(e->position().toPoint());
    if (e->button() != Qt::LeftButton || !i.isValid() || i.column() != ModeloPistas::Marca) { if (i.isValid()) m_ancla = i.row(); return false; }
    m_casillas = true;
    auto *s = selectionModel();
    if (e->modifiers() & Qt::ShiftModifier && m_ancla >= 0 && m_ancla < m_m->rowCount()) s->select(QItemSelection(m_m->index(std::min(m_ancla, i.row()), 0), m_m->index(std::max(m_ancla, i.row()), ModeloPistas::Columnas - 1)), QItemSelectionModel::Select);
    else s->select(i, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
    m_ancla = i.row();
    s->setCurrentIndex(i, QItemSelectionModel::NoUpdate);
    m_tContar.start();
    e->accept();
    return true;
}
void TablaPistas::mousePressEvent(QMouseEvent *e) { if (!alternarCasilla(e)) QTableView::mousePressEvent(e); }
void TablaPistas::mouseDoubleClickEvent(QMouseEvent *e) { if (!alternarCasilla(e)) QTableView::mouseDoubleClickEvent(e); }
void TablaPistas::resizeEvent(QResizeEvent *e) {
    QTableView::resizeEvent(e);
    const int w = viewport()->width();
    const bool ancho = w > 620;
    setColumnHidden(ModeloPistas::Anio, !ancho); setColumnHidden(ModeloPistas::Formato, w < 480); setColumnHidden(ModeloPistas::Album, w < 400);
    setColumnWidth(ModeloPistas::Marca, 30);
    if (m_bRep) m_bRep->setVisible(w > 520);
    const int fijo = 30 + 40 + 66 + (ancho ? 56 : 0) + (w < 480 ? 0 : 94), l = std::max(150, w - fijo);
    setColumnWidth(ModeloPistas::Numero, 40); setColumnWidth(ModeloPistas::Duracion, 66); setColumnWidth(ModeloPistas::Anio, 56); setColumnWidth(ModeloPistas::Formato, 94);
    const int a = w < 400 ? 0 : l * 28 / 100, r = l * (w < 400 ? 40 : 30) / 100;
    setColumnWidth(ModeloPistas::Album, a); setColumnWidth(ModeloPistas::Artista, r); setColumnWidth(ModeloPistas::Titulo, l - a - r);
}
QVector<qint64> TablaPistas::seleccion() const {
    QVector<int> f;
    for (const auto &i : selectionModel()->selectedRows()) f << i.row();
    std::sort(f.begin(), f.end());
    QVector<qint64> r;
    for (int x : f) r << m_m->idEn(x);
    return r;
}
void TablaPistas::menuComun(QMenu &m, Controlador *c, const QVector<qint64> &ids, QWidget *padre) {
    m.addAction("Reproducir a continuación", padre, [c, ids] { c->cola.despues(ids); });
    m.addAction("Agregar a la cola", padre, [c, ids] { c->cola.agregar(ids); });
    QMenu *l = m.addMenu("Agregar a una lista");
    const auto agregar = [c, ids](qint64 lista) { protegido("Listas", [&] { c->bib.agregarALista(lista, ids); emit c->bibliotecaCambiada(); }); };
    protegido("Listas", [&] { for (const auto &g : c->bib.listas()) l->addAction(g.nombre, padre, [agregar, g] { agregar(g.id); }); });
    l->addSeparator();
    l->addAction("Lista nueva…", padre, [c, agregar, padre] {
        bool ok = false;
        const QString n = QInputDialog::getText(padre, "Lista nueva", "Nombre de la lista:", QLineEdit::Normal, {}, &ok).trimmed();
        if (ok && !n.isEmpty()) protegido("Listas", [&] { agregar(c->bib.crearLista(n)); });
    });
    if (ids.size() == 1) m.addAction("Mostrar en la carpeta", padre, [c, ids] { protegido("Abrir carpeta", [&] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(c->bib.pista(ids[0]).ruta).absolutePath())); }); });
    m.addAction(ids.size() == 1 ? "Copiar al celular por cable…" : QString("Copiar al celular por cable (%L1 canciones)…").arg(ids.size()), padre, [c, ids, padre] { copiarPorCable(padre, c, ids); });
    m.addSeparator();
    m.addAction(ids.size() == 1 ? "Borrar del disco…" : QString("Borrar del disco (%L1 canciones)…").arg(ids.size()), padre, [c, ids, padre] { confirmarBorrado(padre, c, ids); });
}
void TablaPistas::contextMenuEvent(QContextMenuEvent *e) {
    const auto ids = seleccion();
    if (ids.isEmpty()) return;
    QMenu m(this);
    const int f = currentIndex().row();
    m.addAction("Reproducir", this, [this, f] { m_c->reproducirIds(m_m->ids(), f); });
    menuComun(m, m_c, ids, this);
    if (m_lista) { m.addSeparator(); m.addAction("Quitar de esta lista", this, [this] { quitarSeleccion(); }); }
    m.exec(e->globalPos());
}
void TablaPistas::quitarSeleccion() {
    if (!m_lista) return;
    QVector<int> f;
    for (const auto &i : selectionModel()->selectedRows()) f << i.row();
    protegido("Listas", [&] { m_c->bib.quitarDeLista(m_lista, f); emit m_c->bibliotecaCambiada(); });
}
void TablaPistas::keyPressEvent(QKeyEvent *e) {
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && currentIndex().isValid()) m_c->reproducirIds(m_m->ids(), currentIndex().row());
    else if (e->key() == Qt::Key_Delete && m_lista && !(e->modifiers() & Qt::ShiftModifier)) quitarSeleccion();
    else if (e->key() == Qt::Key_Delete) { if (const auto ids = seleccion(); !ids.isEmpty()) confirmarBorrado(this, m_c, ids); }
    else if (e->key() == Qt::Key_Space) e->ignore(); // la barra espaciadora es para pausar
    else QTableView::keyPressEvent(e);
}

// ---------------------------------------------------------------- visualización

PaginaVisual::PaginaVisual(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(4);
    m_v = new PanelVisual(&c->motor, this);
    auto *b = new QHBoxLayout; b->setContentsMargins(8, 0, 8, 4);
    auto *a = new BotonVidrio(Icono::Izquierda, BotonVidrio::Pildora, "Visualización anterior", this), *s = new BotonVidrio(Icono::Derecha, BotonVidrio::Pildora, "Visualización siguiente", this), *f = new BotonVidrio(Icono::PantallaCompleta, BotonVidrio::Pildora, "Pantalla completa (F11)", this);
    for (auto *x : {a, s, f}) x->setFixedSize(30, 22);
    m_n = rotulo(PanelVisual::nombre(m_v->tipo()), "", this); m_n->setAlignment(Qt::AlignCenter); m_n->setMinimumWidth(130);
    b->addWidget(a); b->addWidget(m_n); b->addWidget(s); b->addStretch(); b->addWidget(f);
    auto *sg = new BotonVidrio(Icono::Artista, BotonVidrio::Pildora, "Mostrar u ocultar los artistas sugeridos", this); sg->setFixedSize(30, 22); b->insertWidget(b->count() - 1, sg);
    m_cinta = new CintaSugeridos(c, this);
    const bool ver = c->ajustes.value("apariencia/sugeridos", true).toBool(); sg->setAcento(ver); m_cinta->setActiva(ver);
    connect(sg, &QAbstractButton::clicked, this, [this, sg] { const bool v = !m_c->ajustes.value("apariencia/sugeridos", true).toBool(); m_c->ajustes.setValue("apariencia/sugeridos", v); sg->setAcento(v); m_cinta->setActiva(v); });
    connect(m_cinta, &CintaSugeridos::abrirArtista, this, &PaginaVisual::abrirArtista);
    l->addWidget(m_v, 1); l->addWidget(m_cinta); l->addLayout(b);
    connect(a, &QAbstractButton::clicked, this, [this] { m_v->setTipo(m_v->tipo() - 1); });
    connect(s, &QAbstractButton::clicked, this, [this] { m_v->setTipo(m_v->tipo() + 1); });
    connect(f, &QAbstractButton::clicked, this, &PaginaVisual::pantallaCompleta);
    connect(m_v, &PanelVisual::dobleClic, this, &PaginaVisual::pantallaCompleta);
    connect(m_v, &PanelVisual::tipoCambiado, this, [this](int t) { m_n->setText(PanelVisual::nombre(t)); m_c->ajustes.setValue("apariencia/visualizacion", t); });
    m_v->installEventFilter(this);
}
void PaginaVisual::pantallaCompleta() {
    if (m_v->isFullScreen()) {
        m_v->setWindowFlags(Qt::Widget);
        static_cast<QVBoxLayout *>(layout())->insertWidget(0, m_v, 1);
        m_v->showNormal(); m_v->unsetCursor();
    } else {
        m_v->setWindowFlags(Qt::Window);
        m_v->setWindowTitle("Lumo");
        m_v->showFullScreen(); m_v->setCursor(Qt::BlankCursor); m_v->setFocus();
    }
}
bool PaginaVisual::eventFilter(QObject *o, QEvent *e) {
    if (o == m_v && m_v->isFullScreen()) {
        if (e->type() == QEvent::KeyPress) {
            switch (static_cast<QKeyEvent *>(e)->key()) {
            case Qt::Key_Escape: case Qt::Key_F11: pantallaCompleta(); return true;
            case Qt::Key_Space: m_c->alternar(); return true;
            case Qt::Key_Right: m_c->siguiente(); return true;
            case Qt::Key_Left: m_c->anterior(); return true;
            case Qt::Key_Up: m_v->setTipo(m_v->tipo() - 1); return true;
            case Qt::Key_Down: m_v->setTipo(m_v->tipo() + 1); return true;
            }
        } else if (e->type() == QEvent::Close) { pantallaCompleta(); e->ignore(); return true; }
    }
    return Pagina::eventFilter(o, e);
}

// ---------------------------------------------------------------- artistas, géneros y listas

PaginaGrupos::PaginaGrupos(Clase k, Controlador *c, QWidget *p) : Pagina(c, p), m_k(k) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(4, 4, 4, 4); l->setSpacing(2);
    if (k == Artistas) { m_barra = new BarraVista(c, "artistas", {{Icono::Lista, "Ver en lista"}, {Icono::Bloques, "Ver en bloques, con carátulas"}}, 0, this); l->addWidget(m_barra); connect(m_barra, &BarraVista::elegida, this, [this] { refrescar(); }); connect(m_barra, &BarraVista::ladoCambiado, this, [this] { if (m_mos) m_mos->formar(); }); }
    m_s = new QStackedWidget(this); l->addWidget(m_s, 1);
    auto *s = new QSplitter(m_s); m_lista = s; m_s->addWidget(s); s->setHandleWidth(1); s->setChildrenCollapsible(false);
    auto *iz = new QWidget(s); auto *v = new QVBoxLayout(iz); v->setContentsMargins(0, 0, 0, 0);
    m_l = new QListView(iz); m_g = new ModeloGrupos(this); if (k == Artistas) m_g->setRepetido([c](const Grupo &g) { return c->analisis().nombresArtistas.contains(g.nombre); }); m_l->setModel(m_g); m_l->setItemDelegate(new DelegadoGrupo(this)); m_l->setUniformItemSizes(true); m_l->setMouseTracking(true);
    m_l->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); m_l->setContextMenuPolicy(Qt::CustomContextMenu); m_l->setMinimumWidth(150);
    v->addWidget(m_l, 1);
    if (k == Listas) { auto *b = boton("Lista nueva…", iz); v->addWidget(b); connect(b, &QPushButton::clicked, this, [this] { bool ok = false; const QString n = QInputDialog::getText(this, "Lista nueva", "Nombre de la lista:", QLineEdit::Normal, {}, &ok).trimmed(); if (ok && !n.isEmpty()) protegido("Listas", [&] { m_c->bib.crearLista(n); refrescar(); }); }); }
    m_t = new TablaPistas(c, s);
    s->addWidget(iz); s->addWidget(m_t->marco()); s->setStretchFactor(1, 1); s->setSizes({190, 600});
    m_vacio = rotulo(k == Listas ? "Crea una lista, o selecciona canciones y elige «Agregar a una lista»." : "Tu música aparecerá aquí cuando agregues una carpeta en «Ajustes».", "tenue", this); m_vacio->setAlignment(Qt::AlignCenter); l->addWidget(m_vacio);
    connect(c, &Controlador::duplicadosCambiados, m_l->viewport(), qOverload<>(&QWidget::update));
    connect(m_l->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] { mostrar(); });
    connect(m_l, &QListView::doubleClicked, this, [this](const QModelIndex &i) { protegido("Biblioteca", [&] { m_c->reproducirIds(idsDe(m_g->grupo(i.row())), -1); }); });
    connect(m_l, &QWidget::customContextMenuRequested, this, [this](const QPoint &q) {
        const auto i = m_l->indexAt(q);
        if (!i.isValid()) return;
        const Grupo g = m_g->grupo(i.row());
        QVector<qint64> ids; protegido("Biblioteca", [&] { ids = idsDe(g); });
        QMenu m(this);
        if (!ids.isEmpty()) { m.addAction("Reproducir", this, [this, ids] { m_c->reproducirIds(ids, -1); }); TablaPistas::menuComun(m, m_c, ids, this); }
        if (m_k == Listas) {
            m.addSeparator();
            m.addAction("Cambiar el nombre…", this, [this, g] { bool ok = false; const QString n = QInputDialog::getText(this, "Cambiar el nombre", "Nombre de la lista:", QLineEdit::Normal, g.nombre, &ok).trimmed(); if (ok && !n.isEmpty()) protegido("Listas", [&] { m_c->bib.renombrarLista(g.id, n); refrescar(); }); });
            m.addAction("Eliminar la lista…", this, [this, g] { if (preguntar(this, "Eliminar la lista", QString("¿Eliminar la lista «%1»? Las canciones no se borran del disco.").arg(g.nombre), "Eliminar")) protegido("Listas", [&] { m_c->bib.borrarLista(g.id); refrescar(); }); });
        }
        m.exec(m_l->viewport()->mapToGlobal(q));
    });
}
QVector<qint64> PaginaGrupos::idsDe(const Grupo &g) const { return m_k == Artistas ? m_c->bib.idsDeArtista(g.nombre) : m_k == Generos ? m_c->bib.idsDeGenero(g.nombre) : m_c->bib.idsDeLista(g.id); }
void PaginaGrupos::mostrar() {
    const auto i = m_l->currentIndex();
    protegido("Biblioteca", [&] { m_t->setLista(m_k == Listas && i.isValid() ? m_g->grupo(i.row()).id : 0); m_t->setIds(i.isValid() ? idsDe(m_g->grupo(i.row())) : QVector<qint64>()); });
}
void PaginaGrupos::abrirArtista(const QString &nombre) {
    if (enBloques() && m_mos) { m_mos->abrirArtista(nombre); return; }
    for (int i = 0; i < m_g->rowCount(); ++i) if (m_g->grupo(i).nombre == nombre) { m_l->setCurrentIndex(m_g->index(i)); m_l->scrollTo(m_g->index(i), QAbstractItemView::PositionAtCenter); return; }
}
void PaginaGrupos::refrescar() {
    protegido("Biblioteca", [&] {
        if (enBloques() && m_c->bib.total() > 0) {
            if (!m_mos) { m_mos = new Mosaico(m_c, m_s); m_mos->setClase(Mosaico::Artistas); m_s->addWidget(m_mos); }
            m_mos->refrescar(m_b); m_s->setCurrentWidget(m_mos); m_s->show(); m_vacio->hide();
            return;
        }
        m_s->setCurrentWidget(m_lista);
        const auto g = m_k == Artistas ? m_c->bib.artistas(m_b) : m_k == Generos ? m_c->bib.generos(m_b) : m_c->bib.listas();
        const auto i = m_l->currentIndex();
        const Grupo previo = i.isValid() ? m_g->grupo(i.row()) : Grupo{};
        const int y = m_l->verticalScrollBar()->value();
        m_g->setGrupos(g);
        int fila = std::clamp(i.row(), 0, std::max(0, int(g.size()) - 1)); // si ya no está, el que quedó en su lugar
        for (int k = 0; k < g.size(); ++k) if (m_k == Listas ? g[k].id == previo.id : g[k].nombre == previo.nombre) { fila = k; break; }
        if (!g.isEmpty()) m_l->setCurrentIndex(m_g->index(fila));
        m_l->verticalScrollBar()->setValue(y);
        mostrar();
        const bool nada = g.isEmpty() && m_b.isEmpty() && m_k != Listas;
        m_vacio->setVisible(nada); m_s->setVisible(!nada);
    });
}

// ---------------------------------------------------------------- álbumes

PaginaAlbumes::PaginaAlbumes(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(4, 4, 4, 4); l->setSpacing(2);
    m_barra = new BarraVista(c, "albumes", {{Icono::Lista, "Ver en lista"}, {Icono::Bloques, "Ver en bloques, con carátulas"}}, 1, this); l->addWidget(m_barra);
    m_mos = new Mosaico(c, this); m_mos->setLista(m_barra->vista() == 0); l->addWidget(m_mos, 1);
    connect(m_barra, &BarraVista::elegida, this, [this](int v) { m_mos->inicio(); m_mos->setLista(v == 0); });
    connect(m_barra, &BarraVista::ladoCambiado, m_mos, &Mosaico::formar);
}
void PaginaAlbumes::refrescar() { protegido("Biblioteca", [&] { m_mos->refrescar(m_b); }); }

// ---------------------------------------------------------------- canciones

PaginaCanciones::PaginaCanciones(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(4, 4, 4, 2); l->setSpacing(2);
    m_barra = new BarraVista(c, "canciones", {{Icono::Lista, "Ver en lista"}, {Icono::Album, "Ver en bloques, por álbum"}, {Icono::Artista, "Ver en bloques, por artista"}}, 0, this); l->addWidget(m_barra);
    connect(m_barra, &BarraVista::elegida, this, [this] { refrescar(); }); connect(m_barra, &BarraVista::ladoCambiado, this, [this] { if (m_mos) m_mos->formar(); });
    m_s = new QStackedWidget(this); l->addWidget(m_s, 1);
    m_t = new TablaPistas(c, m_s); m_s->addWidget(m_t->marco());
    m_n = rotulo({}, "tenue", this); m_n->setContentsMargins(8, 0, 0, 2); l->addWidget(m_n);
    m_t->horizontalHeader()->setSectionsClickable(true);
    m_t->horizontalHeader()->setToolTip("Clic en un encabezado para ordenar");
    connect(m_t->horizontalHeader(), &QHeaderView::sectionClicked, this, [this](int s) {
        static const QHash<int, Biblioteca::Orden> o{{ModeloPistas::Titulo, Biblioteca::PorTitulo}, {ModeloPistas::Artista, Biblioteca::PorArtista}, {ModeloPistas::Album, Biblioteca::PorAlbum}, {ModeloPistas::Duracion, Biblioteca::PorDuracion}, {ModeloPistas::Anio, Biblioteca::PorAnio}, {ModeloPistas::Formato, Biblioteca::PorFormato}};
        if (!o.contains(s)) return;
        m_desc = m_o == o[s] && !m_desc; m_o = o[s];
        refrescar(); m_t->scrollToTop();
    });
}
void PaginaCanciones::refrescar() {
    protegido("Biblioteca", [&] {
        if (const int v = m_barra->vista(); v > 0) {
            if (!m_mos) { m_mos = new Mosaico(m_c, m_s); m_s->addWidget(m_mos); }
            m_mos->setClase(v == 1 ? Mosaico::Albumes : Mosaico::Artistas);
            m_mos->refrescar(m_b); m_s->setCurrentWidget(m_mos); m_n->hide();
            return;
        }
        m_s->setCurrentIndex(0); m_n->show();
        const int y = m_t->verticalScrollBar()->value();
        const auto ids = m_c->bib.ids(m_b, m_o, m_desc);
        m_t->setIds(ids);
        m_t->verticalScrollBar()->setValue(y);
        m_n->setText(ids.isEmpty() ? (m_b.isEmpty() ? QString("Agrega una carpeta de música en «Ajustes».") : QString("Nada coincide con «%1».").arg(m_b)) : QString("%L1 %2").arg(ids.size()).arg(ids.size() == 1 ? "canción" : "canciones"));
    });
}

// ---------------------------------------------------------------- sonido

struct Preajuste { const char *n; std::array<float, BANDAS> g; float pre; };
static const Preajuste PREAJUSTES[] = {
    {"Plano", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0}, {"Rock", {5, 4, 2.5f, -1, -2, -0.5f, 1.5f, 3, 4, 4.5f}, -4}, {"Pop", {-1, 1, 2.5f, 3.5f, 2.5f, 0.5f, -0.5f, 0.5f, 1.5f, 2}, -3},
    {"Electrónica", {6, 5, 2, 0, -2, 1, 0.5f, 2, 4, 5}, -5}, {"Salsa y tropical", {3, 3.5f, 1, 0, -0.5f, 1, 2, 3, 3.5f, 3}, -3}, {"Jazz", {3, 2.5f, 1, 1.5f, -1, -1, 0, 1.5f, 2.5f, 3}, -3},
    {"Clásica", {3, 2, 1, 0, 0, 0, -0.5f, 1, 2, 2.5f}, -3}, {"Metal", {5, 4, 0, -2, -3, -1, 2, 4, 5, 4.5f}, -5}, {"Hip hop", {6, 5, 2, 2.5f, -1, -1, 1, 0, 1.5f, 3}, -5},
    {"Más graves", {7, 6, 4, 2, 0, 0, 0, 0, 0, 0}, -5}, {"Más agudos", {0, 0, 0, 0, 0, 1, 3, 5, 6, 7}, -5}, {"Voz clara", {-4, -3, -1, 1, 3, 4, 4, 2.5f, 0.5f, -1}, -3}, {"Volumen bajo", {6, 4.5f, 2, 0, -1, 0, 0, 1.5f, 4, 5}, -4}};

PaginaSonido::PaginaSonido(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *raiz = new QHBoxLayout(this); raiz->setContentsMargins(0, 0, 0, 0);
    auto *sc = new QScrollArea(this); sc->setWidgetResizable(true); raiz->addWidget(sc);
    auto *w = new QWidget(sc); sc->setWidget(w);
    auto *l = new QHBoxLayout(w); l->setContentsMargins(12, 12, 12, 10); l->setSpacing(14);
    sc->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *iz = new QVBoxLayout, *de = new QVBoxLayout; l->addLayout(iz, 3); l->addLayout(de, 2);

    iz->addWidget(rotulo("Ecualizador", "titulo", w));
    auto *h = new QHBoxLayout; m_act = new QCheckBox("Activado", w); m_pre = new QComboBox(w); m_pre->setMinimumWidth(130);
    for (const auto &x : PREAJUSTES) m_pre->addItem(QString::fromUtf8(x.n));
    m_pre->addItem("Personalizado");
    h->addWidget(m_act); h->addStretch(); h->addWidget(new QLabel("Preajuste:", w)); h->addWidget(m_pre); iz->addLayout(h);
    m_curva = new CurvaEcualizador(w); m_curva->setFixedHeight(78); iz->addWidget(m_curva);
    auto *b = new QHBoxLayout; b->setSpacing(0);
    const auto columna = [&](const QString &n, const QString &largo) {
        auto *v = new QVBoxLayout; v->setSpacing(2);
        auto *d = new Deslizador(Deslizador::Banda, largo, w); d->setRango(-12, 12); d->setPaso(0.5); d->setMinimumSize(24, 120); d->setToolTip(largo + ". Doble clic: volver a cero");
        d->setTexto([](double x) { return QString("%1%2 decibelios").arg(x > 0 ? "+" : "").arg(x, 0, 'f', 1); });
        auto *t = rotulo(n, "tenue", w); t->setAlignment(Qt::AlignCenter); t->setWordWrap(false);
        v->addWidget(d, 1); v->addWidget(t); b->addLayout(v);
        connect(d, &Deslizador::cambiado, this, [this] { aplicar(); });
        return d;
    };
    m_amp = columna("General", "Nivel general del ecualizador");
    b->addSpacing(8);
    const char *nom[] = {"31", "62", "125", "250", "500", "1 k", "2 k", "4 k", "8 k", "16 k"};
    for (int i = 0; i < BANDAS; ++i) m_bandas[size_t(i)] = columna(nom[i], QString("%1 hercios").arg(double(FRECUENCIAS[size_t(i)]), 0, 'f', 0));
    iz->addLayout(b, 1);
    iz->addWidget(rotulo("Frecuencias en hercios. Si una banda sube demasiado, el limitador evita que el sonido se distorsione.", "tenue", w));

    de->addWidget(rotulo("Parlantes", "titulo", w));
    auto *g = new QGridLayout; g->setColumnStretch(1, 1);
    m_sal = new QComboBox(w); m_modo = new QComboBox(w);
    for (auto *x : {m_sal, m_modo}) { x->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); x->setMinimumContentsLength(8); }
    m_modo->addItems({"Automático, según el archivo", "Estéreo", "5.1", "7.1 directo", "7.1 envolvente (expande el estéreo)"});
    g->addWidget(new QLabel("Salida:", w), 0, 0); g->addWidget(m_sal, 0, 1); g->addWidget(new QLabel("Canales:", w), 1, 0); g->addWidget(m_modo, 1, 1); de->addLayout(g);
    m_plano = new PlanoParlantes(&c->motor, w); de->addWidget(m_plano, 1);
    m_nota = rotulo({}, "tenue", w); de->addWidget(m_nota);
    m_probar = boton("Probar los ocho parlantes", w); de->addWidget(m_probar, 0, Qt::AlignLeft);

    connect(m_act, &QCheckBox::toggled, this, [this] { aplicar(); });
    connect(m_pre, &QComboBox::activated, this, [this](int i) {
        if (i >= int(std::size(PREAJUSTES))) return;
        AjusteEcualizador a = m_c->ecualizador(); a.activo = true; a.ganancia = PREAJUSTES[i].g; a.preamplificacion = PREAJUSTES[i].pre;
        m_c->setEcualizador(a); mostrarEcualizador();
    });
    connect(m_modo, &QComboBox::activated, this, [this](int i) { m_c->setModo(ModoCanales(i)); nota(); });
    connect(m_sal, &QComboBox::activated, this, [this] { m_c->setSalida(m_sal->currentData().toString()); m_canDisp = m_sal->currentData(Qt::UserRole + 1).toInt(); nota(); });
    connect(m_probar, &QPushButton::clicked, this, [this] { m_c->motor.probarParlantes(); });
    connect(&c->motor, &Motor::parlanteEnPrueba, m_plano, &PlanoParlantes::setPrueba);
    connect(&c->motor, &Motor::pistaIniciada, m_plano, [this] { m_plano->setPrueba(-1); });
    connect(&c->motor, &Motor::salidasListas, this, [this](const QVector<SalidaAudio> &s) {
        const QString elegida = m_c->ajustes.value("sonido/salida").toString();
        m_sal->clear();
        m_canDisp = 0;
        QString pre = "Predeterminada del sistema"; int cp = 0;
        for (const auto &x : s) if (x.predeterminada) cp = x.canales;
        m_sal->addItem(pre, QString()); m_sal->setItemData(0, cp, Qt::UserRole + 1);
        for (const auto &x : s) { m_sal->addItem(QString("%1 (%2 canales)").arg(x.descripcion).arg(x.canales), x.nombre); m_sal->setItemData(m_sal->count() - 1, x.canales, Qt::UserRole + 1); }
        const int i = std::max(0, m_sal->findData(elegida));
        m_sal->setCurrentIndex(i); m_canDisp = m_sal->itemData(i, Qt::UserRole + 1).toInt();
        nota();
    });
    mostrarEcualizador();
}
void PaginaSonido::showEvent(QShowEvent *) { m_c->motor.pedirSalidas(); refrescar(); }
void PaginaSonido::refrescar() { m_modo->setCurrentIndex(int(m_c->modo())); mostrarEcualizador(); }
void PaginaSonido::nota() {
    const int m = m_modo->currentIndex(), pide = m == 2 ? 6 : m >= 3 ? 8 : 0;
    m_nota->setText(m_canDisp == 0 ? "No hay ningún dispositivo de salida disponible."
        : pide > m_canDisp ? QString("Esta salida solo tiene %1 canales, así que el sistema mezclará los demás. Para usar los ocho, elige el perfil 7.1 del dispositivo en la configuración de sonido.").arg(m_canDisp)
        : m_canDisp >= 8 ? "Esta salida tiene los ocho canales de un sistema 7.1." : QString("Esta salida tiene %1 canales.").arg(m_canDisp));
}
void PaginaSonido::aplicar() {
    AjusteEcualizador a; a.activo = m_act->isChecked(); a.preamplificacion = float(m_amp->valor());
    for (int i = 0; i < BANDAS; ++i) a.ganancia[size_t(i)] = float(m_bandas[size_t(i)]->valor());
    // Mover una banda enciende el ecualizador
    if (qobject_cast<Deslizador *>(sender()) && !a.activo) { a.activo = true; }
    m_c->setEcualizador(a);
    mostrarEcualizador();
}
void PaginaSonido::mostrarEcualizador() {
    const auto a = m_c->ecualizador();
    { const QSignalBlocker x(m_act); m_act->setChecked(a.activo); }
    m_amp->setValor(a.preamplificacion);
    for (int i = 0; i < BANDAS; ++i) m_bandas[size_t(i)]->setValor(a.ganancia[size_t(i)]);
    m_curva->setAjuste(a);
    int pre = int(std::size(PREAJUSTES));
    for (int i = 0; i < int(std::size(PREAJUSTES)); ++i) if (PREAJUSTES[i].g == a.ganancia && PREAJUSTES[i].pre == a.preamplificacion) { pre = i; break; }
    m_pre->setCurrentIndex(pre);
}

// ---------------------------------------------------------------- celular

PaginaCelular::PaginaCelular(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *raiz = new QHBoxLayout(this); raiz->setContentsMargins(0, 0, 0, 0);
    auto *sc = new QScrollArea(this); sc->setWidgetResizable(true); raiz->addWidget(sc);
    auto *w = new QWidget(sc); sc->setWidget(w);
    auto *l = new QHBoxLayout(w); l->setContentsMargins(16, 14, 16, 12); l->setSpacing(22);
    auto *iz = new QVBoxLayout, *de = new QVBoxLayout; l->addLayout(iz, 1); l->addLayout(de, 1);
    iz->setSpacing(8); de->setSpacing(8);
    iz->addWidget(rotulo("Mi celular", "titulo", w));
    iz->addWidget(rotulo("Oye tu biblioteca desde el celular o descarga canciones, álbumes y artistas completos, por la red o por el cable.", "tenue", w));
    m_act = new QCheckBox("Compartir mi música con el celular", w); iz->addWidget(m_act);
    m_est = rotulo({}, "", w); iz->addWidget(m_est);
    m_dir = rotulo({}, "", w); m_dir->setTextInteractionFlags(Qt::TextSelectableByMouse); iz->addWidget(m_dir);
    m_usb = rotulo({}, "", w); iz->addWidget(m_usb); m_usb->hide();
    connect(&c->puente, &PuenteUsb::cambio, this, [this] { const QString t = m_c->puente.detalle(); m_usb->setText(t); m_usb->setVisible(!t.isEmpty()); });
    m_ult = rotulo({}, "tenue", w); iz->addWidget(m_ult);
    iz->addSpacing(8);
    iz->addWidget(rotulo("Copiar archivos por cable", "titulo", w));
    m_cable = rotulo({}, "", w); iz->addWidget(m_cable);
    m_barra = new QProgressBar(w); m_barra->setTextVisible(false); m_barra->setRange(0, 1000); iz->addWidget(m_barra);
    auto *fc = new QHBoxLayout; m_todo = boton("Copiar toda la música…", w); m_alto = boton("Detener", w); fc->addWidget(m_todo); fc->addWidget(m_alto); fc->addStretch(); iz->addLayout(fc);
    iz->addSpacing(8);
    iz->addWidget(rotulo("Celulares emparejados", "titulo", w));
    m_disp = new QWidget(w); new QVBoxLayout(m_disp); m_disp->layout()->setContentsMargins(0, 0, 0, 0); iz->addWidget(m_disp);
    iz->addStretch();
    de->addWidget(rotulo("Emparejar", "titulo", w));
    m_cod = new CodigoLuminoso(w); m_cod->setFixedHeight(74); de->addWidget(m_cod);
    m_emp = boton("Generar un código", w); de->addWidget(m_emp, 0, Qt::AlignLeft);
    de->addWidget(rotulo("1. Instala la aplicación: con el celular en la misma red, abre en su navegador la primera dirección de la izquierda.\n2. Abre Lumo Móvil, pulsa «Conectar» y elige este computador.\n3. Escribe el código. Sirve una sola vez y vence a los cinco minutos.", "", w));
    de->addSpacing(8);
    de->addWidget(rotulo("Fuera de la casa", "titulo", w));
    de->addWidget(rotulo("Instala una red privada virtual, como Tailscale, en el computador y en el celular. La aplicación usará esa dirección sola cuando no estés en tu red. Lumo no acepta conexiones desde internet abierta, así que no hace falta abrir puertos en el módem.", "", w));
    de->addWidget(rotulo("¿El celular no lo encuentra? Puede ser el cortafuegos:", "tenue", w));
    auto *cf = boton("Copiar la orden para permitirlo", w); de->addWidget(cf, 0, Qt::AlignLeft);
    de->addStretch();

    connect(m_todo, &QPushButton::clicked, this, [this] { protegido("Copiar al celular", [&] { copiarPorCable(this, m_c, m_c->bib.ids({}, Biblioteca::PorArtista)); }); });
    connect(m_alto, &QPushButton::clicked, this, [this] { m_alto->setEnabled(false); m_cable->setText("Terminando la canción en curso…"); m_c->copiador.detener(); });
    connect(&c->copiador, &Copiador::avance, this, [this](int n, int t, const QString &q, qint64 b, qint64 tb) {
        cable(true);
        m_barra->setValue(tb > 0 ? int(b * 1000 / tb) : 0);
        if (m_alto->isEnabled()) m_cable->setText(QString("%L1 de %L2 · %3 de %4\n%5").arg(std::min(n + 1, t)).arg(t).arg(tamanoTexto(b), tamanoTexto(tb), q));
    });
    connect(c, &Controlador::copiaTerminada, this, [this] { cable(false); });
    cable(false);
    connect(m_act, &QCheckBox::toggled, this, [this](bool a) { m_c->activarServidor(a); });
    connect(cf, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(QString("sudo ufw allow %1/tcp && sudo ufw allow %2/udp").arg(m_c->puerto()).arg(m_c->puerto() + 1));
        m_c->avisar("Orden copiada: pégala en la terminal");
    });
    connect(m_emp, &QPushButton::clicked, this, [this] {
        if (!m_vivo) { m_act->setChecked(true); }
        QMetaObject::invokeMethod(m_c->servidor, &Servidor::abrirEmparejamiento, Qt::QueuedConnection);
    });
    connect(c->servidor, &Servidor::codigo, this, [this](const QString &x) { m_cod->setCodigo(x); m_emp->setText(x.isEmpty() ? "Generar un código" : "Generar otro código"); });
    connect(c->servidor, &Servidor::estado, this, [this](bool a, const QString &d) {
        m_vivo = a;
        if (!a && !d.isEmpty()) { m_est->setText("No se pudo encender: " + d); m_c->avisar("No se pudo compartir la música: " + d, true); const QSignalBlocker b(m_act); m_act->setChecked(false); }
        else m_est->setText(a ? "Encendido" : "Apagado");
        refrescar();
    });
    connect(c->servidor, &Servidor::dispositivosCambiados, this, [this] { refrescar(); });
    connect(c->servidor, &Servidor::actividad, this, [this](const QString &t) { m_ult->setText("Último envío: " + t); });
    m_est->setText("Apagado");
    { const QSignalBlocker b(m_act); m_act->setChecked(c->servidorActivo()); }
}
void PaginaCelular::cable(bool copiando) {
    m_barra->setVisible(copiando); m_alto->setVisible(copiando); m_todo->setVisible(!copiando);
    if (!copiando) { m_alto->setEnabled(true); m_cable->setText("Conecta el celular, desbloquéalo y elige «Transferir archivos». Luego haz clic derecho sobre canciones, álbumes, artistas o listas y elige «Copiar al celular por cable»."); }
}
void PaginaCelular::refrescar() {
    protegido("Mi celular", [&] {
        QStringList d;
        if (m_vivo) for (const auto &x : direccionesLocales()) d << QString("http://%1:%2  (%3)").arg(x.direccion).arg(m_c->puerto()).arg(x.remota ? "fuera de la casa" : "en la casa");
        m_dir->setText(d.isEmpty() ? QString() : d.join('\n')); m_dir->setVisible(!d.isEmpty());
        limpiar(m_disp->layout());
        const auto ds = m_c->bib.dispositivos();
        if (ds.isEmpty()) m_disp->layout()->addWidget(rotulo("Ninguno todavía.", "tenue", m_disp));
        for (const auto &x : ds) {
            auto *f = new QWidget(m_disp); auto *h = new QHBoxLayout(f); h->setContentsMargins(0, 0, 0, 0);
            h->addWidget(rotulo(QString("%1\nÚltima conexión: %2").arg(x.nombre, x.ultimo), "", f), 1);
            auto *b = boton("Quitar", f); h->addWidget(b); m_disp->layout()->addWidget(f);
            connect(b, &QPushButton::clicked, this, [this, x] { if (preguntar(this, "Quitar el celular", QString("«%1» ya no podrá conectarse hasta emparejarlo de nuevo. ¿Quitarlo?").arg(x.nombre), "Quitar")) QMetaObject::invokeMethod(m_c->servidor, [s = m_c->servidor, id = x.id] { s->quitarDispositivo(id); }, Qt::QueuedConnection); });
        }
    });
}

// ---------------------------------------------------------------- ajustes

class MuestraPiel : public QAbstractButton {
public:
    MuestraPiel(int i, QWidget *p) : QAbstractButton(p), m_i(i) { setFixedSize(104, 84); setCursor(Qt::PointingHandCursor); setToolTip(pieles()[i].nombre); setAccessibleName(pieles()[i].nombre); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        const Piel &k = pieles()[m_i];
        const QRectF r(6, 4, 92, 56);
        QLinearGradient g(r.topLeft(), r.bottomLeft()); g.setColorAt(0, k.alto); g.setColorAt(0.5, k.medio); g.setColorAt(1, k.bajo);
        const bool act = indicePiel() == m_i;
        p.setPen(QPen(act ? piel().acento2 : k.borde, act ? 3 : 1)); p.setBrush(g); p.drawPath(siluetaVentana(r, k.silueta == 0 ? 1 : k.silueta, false).intersected([&] { QPainterPath q; q.addRoundedRect(r, 10, 10); return q; }()));
        p.setPen(Qt::NoPen); p.setBrush(k.ledFondo); p.drawRoundedRect(QRectF(16, 13, 72, 22), 4, 4);
        p.setBrush(k.led); const int h[] = {6, 12, 9, 15, 7, 11, 5}; for (int i = 0; i < 7; ++i) p.drawRect(QRectF(23 + i * 8.6, 32 - h[i], 5, h[i]));
        QRadialGradient e(QPointF(52, 52), 10); e.setColorAt(0, mezclar(k.acento, Qt::white, 0.5)); e.setColorAt(1, mezclar(k.acento, Qt::black, 0.3)); p.setBrush(e); p.drawEllipse(QPointF(52, 47), 8, 8);
        p.setPen(piel().texto); QFont f = font(); f.setBold(act); p.setFont(f); p.drawText(QRectF(0, 63, 104, 18), Qt::AlignCenter, k.nombre);
    }
private:
    int m_i;
};

PaginaAjustes::PaginaAjustes(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(16, 12, 16, 12); l->setSpacing(8);
    l->addWidget(rotulo("Piel", "titulo", this));
    m_pieles = new QWidget(this); auto *h = new QHBoxLayout(m_pieles); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(4);
    for (int i = 0; i < pieles().size(); ++i) { auto *b = new MuestraPiel(i, m_pieles); h->addWidget(b); connect(b, &QAbstractButton::clicked, this, [this, i] { emit pielElegida(i); }); }
    h->addStretch(); l->addWidget(m_pieles);
    l->addWidget(rotulo("Carpetas de música", "titulo", this));
    m_l = new QListView(this); m_m = new QStringListModel(this); m_l->setModel(m_m); m_l->setEditTriggers(QAbstractItemView::NoEditTriggers); l->addWidget(m_l, 1);
    auto *b = new QHBoxLayout; auto *a = boton("Agregar una carpeta…", this), *q = boton("Quitar", this), *x = boton("Buscar cambios", this);
    b->addWidget(a); b->addWidget(q); b->addWidget(x); b->addStretch(); l->addLayout(b);
    m_prog = rotulo({}, "tenue", this); l->addWidget(m_prog);
    connect(a, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, "Elige tu carpeta de música", QDir::homePath());
        if (!d.isEmpty()) protegido("Carpetas", [&] { m_c->bib.agregarCarpeta(d); refrescar(); m_prog->setText("Explorando…"); m_c->explorar(); });
    });
    connect(q, &QPushButton::clicked, this, [this] {
        const QString d = m_l->currentIndex().data().toString();
        if (m_c->ocupado()) return m_c->avisar("Espera a que termine la tarea en curso");
        if (!d.isEmpty() && preguntar(this, "Quitar la carpeta", QString("Las canciones de «%1» saldrán de la biblioteca. Los archivos no se tocan. ¿Continuar?").arg(d), "Quitar")) protegido("Carpetas", [&] { m_c->bib.quitarCarpeta(d); refrescar(); m_c->explorador.detener(); m_c->explorador.start(); });
    });
    connect(x, &QPushButton::clicked, this, [this] { if (m_c->bib.carpetas().isEmpty()) m_prog->setText("Primero agrega una carpeta."); else { m_prog->setText("Explorando…"); m_c->explorar(); } });
    connect(&c->explorador, &Explorador::avance, this, [this](int r, int n, const QString &d) { m_prog->setText(QString("Explorando: %L1 archivos revisados, %L2 agregados · %3").arg(r).arg(n).arg(d)); });
    connect(&c->explorador, &Explorador::terminado, this, [this](int t, int, int, int f) { m_prog->setText(QString("%L1 canciones en la biblioteca.%2").arg(t).arg(f ? QString(" %1 archivos dañados se omitieron; el detalle está en «Diagnóstico».").arg(f) : QString())); });
    l->addWidget(rotulo("Carátulas", "titulo", this));
    auto *k1 = new QCheckBox("Guardar las carátulas descargadas en la carpeta de cada álbum", this), *k2 = new QCheckBox("Descargar sola la carátula de los álbumes nuevos que no la tengan", this);
    k1->setToolTip("Queda como cover.jpg y la ven también otros programas. Nunca reemplaza una imagen que ya esté ahí."); k2->setToolTip("Consulta MusicBrainz por internet con el nombre del artista y del álbum");
    k1->setChecked(c->caratulasEnCarpeta()); k2->setChecked(c->ajustes.value("caratulas/automatico", false).toBool());
    connect(k1, &QCheckBox::toggled, this, [this](bool v) { m_c->ajustes.setValue("caratulas/carpeta", v); });
    connect(k2, &QCheckBox::toggled, this, [this](bool v) { m_c->ajustes.setValue("caratulas/automatico", v); if (v) m_c->descargarCaratulas(); });
    l->addWidget(k1); l->addWidget(k2);
    refrescar();
}
void PaginaAjustes::refrescar() { protegido("Carpetas", [&] { const auto c = m_c->bib.carpetas(); if (c != m_m->stringList()) m_m->setStringList(c); }); m_pieles->update(); for (auto *w : m_pieles->findChildren<QWidget *>()) w->update(); }

// ---------------------------------------------------------------- diagnóstico

PaginaDiagnostico::PaginaDiagnostico(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(16, 12, 16, 12); l->setSpacing(8);
    l->addWidget(rotulo("Diagnóstico", "titulo", this));
    l->addWidget(rotulo("Revisa cada parte del programa, comprueba que tus archivos se puedan leer completos y consulta los errores registrados.", "tenue", this));
    auto *b = new QHBoxLayout; m_b1 = boton("Revisar el sistema", this); m_b2 = boton("Verificar archivos…", this); m_b3 = boton("Ver el registro", this); auto *cp = boton("Copiar", this);
    for (auto *x : {m_b1, m_b2, m_b3, cp}) b->addWidget(x);
    b->addStretch(); l->addLayout(b);
    m_t = new QPlainTextEdit(this); m_t->setReadOnly(true); m_t->setMaximumBlockCount(5000); m_t->setLineWrapMode(QPlainTextEdit::WidgetWidth); l->addWidget(m_t, 1);
    m_h.setMaxThreadCount(1);
    connect(m_b1, &QPushButton::clicked, this, &PaginaDiagnostico::revisar);
    connect(m_b2, &QPushButton::clicked, this, &PaginaDiagnostico::verificar);
    connect(m_b3, &QPushButton::clicked, this, &PaginaDiagnostico::mostrarRegistro);
    connect(cp, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(m_t->toPlainText()); });
}
PaginaDiagnostico::~PaginaDiagnostico() { m_parar = true; m_h.waitForDone(); }
void PaginaDiagnostico::revisar() {
    m_t->setPlainText("Revisando…"); m_b1->setEnabled(false);
    m_h.start([this, puerto = m_c->puerto()] {
        QString t;
        protegido("Diagnóstico", [&] { for (const auto &x : diagnosticar(Biblioteca::archivoPredeterminado(), puerto)) t += QString("%1  %2: %3\n").arg(x.nivel == Comprobacion::Bien ? "✔" : x.nivel == Comprobacion::Atencion ? "●" : "✘", x.nombre, x.detalle); });
        QMetaObject::invokeMethod(this, [this, t] { m_t->setPlainText(t); m_b1->setEnabled(true); }, Qt::QueuedConnection);
    });
}
void PaginaDiagnostico::verificar() {
    if (m_b2->text() == "Detener") { m_parar = true; return; }
    const QString d = QFileDialog::getExistingDirectory(this, "Carpeta por verificar", m_c->bib.carpetas().value(0, QDir::homePath()));
    if (d.isEmpty()) return;
    m_parar = false; m_b2->setText("Detener"); m_t->setPlainText("Leyendo por completo cada archivo de " + d + "…\n");
    m_h.start([this, d] {
        int n = 0, malos = 0;
        protegido("Verificación de archivos", [&] {
            QDirIterator it(d, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext() && !m_parar) {
                const QString r = it.next();
                if (!esAudio(r)) continue;
                const auto v = verificarArchivo(r);
                ++n;
                QString t;
                if (!v.error.isEmpty()) t = "✘  " + r + ": " + v.error;
                else if (v.danos) t = QString("●  %1: fragmentos dañados: %2; el resto se oye").arg(r).arg(v.danos);
                if (!t.isEmpty()) ++malos;
                if (!t.isEmpty() || n % 50 == 0) QMetaObject::invokeMethod(this, [this, t, n] { if (!t.isEmpty()) m_t->appendPlainText(t); else m_t->appendPlainText(QString("… %1 archivos").arg(n)); }, Qt::QueuedConnection);
            }
        });
        QMetaObject::invokeMethod(this, [this, n, malos] { m_b2->setText("Verificar archivos…"); m_t->appendPlainText(QString("\nListo: %1 archivos verificados, %2 con problemas.").arg(n).arg(malos)); }, Qt::QueuedConnection);
    });
}
void PaginaDiagnostico::mostrarRegistro() {
    QString t = "Archivo completo: " + Registro::unico().archivo() + "\n\n";
    static const char *n[] = {" ", "●", "✘"};
    for (const auto &s : Registro::unico().recientes()) t += QString("%1  %2  %3: %4\n").arg(QString::fromUtf8(n[s.nivel]), s.fecha.toString("dd/MM HH:mm:ss"), s.contexto, s.detalle);
    m_t->setPlainText(t);
    m_t->moveCursor(QTextCursor::End);
}
