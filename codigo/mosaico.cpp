// SPDX-License-Identifier: GPL-3.0-or-later
// Vistas en lista y en bloques, y elección de carátulas.
#include "paginas.h"
#include "gestion.h"
#include "registro.h"
#include <QButtonGroup>
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QScrollBar>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <algorithm>

static constexpr int LADO_MIN = 110, LADO_MAX = 230;
static int ladoDe(Controlador *c) { return std::clamp(c->ajustes.value("vistas/lado", 122).toInt(), LADO_MIN, LADO_MAX); }

// ---------------------------------------------------------------- barra

BarraVista::BarraVista(Controlador *c, const QString &ajuste, const QVector<QPair<Icono, QString>> &vistas, int inicial, QWidget *p) : QWidget(p), m_c(c), m_ajuste("vistas/" + ajuste) {
    auto *h = new QHBoxLayout(this); h->setContentsMargins(6, 2, 6, 2); h->setSpacing(4);
    m_v = std::clamp(c->ajustes.value(m_ajuste, inicial).toInt(), 0, int(vistas.size()) - 1);
    for (int i = 0; i < vistas.size(); ++i) {
        auto *b = new BotonVidrio(vistas[i].first, BotonVidrio::Pildora, vistas[i].second, this);
        b->setFixedSize(34, 22); b->setAcento(i == m_v); h->addWidget(b); m_b << b;
        connect(b, &QAbstractButton::clicked, this, [this, i] {
            if (i == m_v) return;
            m_v = i; m_c->ajustes.setValue(m_ajuste, i);
            for (int k = 0; k < m_b.size(); ++k) m_b[k]->setAcento(k == i);
            setBloques(i > 0);
            emit elegida(i);
        });
    }
    h->addSpacing(6);
    m_lado = new Deslizador(Deslizador::Avance, "Tamaño de los bloques", this); m_lado->setRango(LADO_MIN, LADO_MAX); m_lado->setPaso(12.0 / (LADO_MAX - LADO_MIN)); m_lado->setFixedSize(96, 20); m_lado->setToolTip("Tamaño de los bloques");
    m_lado->setTexto([](double v) { return QString("%1 puntos").arg(int(v)); });
    connect(m_lado, &Deslizador::cambiado, this, [this](double v) { m_c->ajustes.setValue("vistas/lado", int(v)); emit ladoCambiado(); });
    h->addWidget(m_lado);
    m_av = rotulo({}, "tenue", this); m_av->setWordWrap(false); m_av->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); m_av->setAlignment(Qt::AlignRight | Qt::AlignVCenter); h->addWidget(m_av, 1);
    m_car = boton("Carátulas…", this); h->addWidget(m_car);
    connect(m_car, &QPushButton::clicked, this, &BarraVista::menuCaratulas);
    connect(&c->portadas, &Portadas::avance, this, [this](int n, int t, const QString &q, int p) { m_av->setText(QString("Carátulas: %L1 de %L2 · %L3 %4").arg(n).arg(t).arg(p).arg(p == 1 ? "nueva" : "nuevas")); m_av->setToolTip(q); m_car->setText("Detener"); });
    connect(c, &Controlador::caratulasBuscadas, this, [this] { m_av->clear(); m_av->setToolTip({}); m_car->setText("Carátulas…"); });
    setBloques(m_v > 0);
}
void BarraVista::showEvent(QShowEvent *e) { QWidget::showEvent(e); if (const int l = ladoDe(m_c); l != int(m_lado->valor())) { m_lado->setValor(l); emit ladoCambiado(); } }
void BarraVista::menuCaratulas() {
    if (m_c->portadas.isRunning()) { m_c->portadas.detener(); m_av->setText("Deteniendo…"); return; }
    if (!preguntar(this, "Descargar carátulas", QString("Lumo buscará en MusicBrainz la carátula de los álbumes que no la tienen. Por internet solo se envían el nombre del artista y el del álbum.\\n\\nMusicBrainz atiende una consulta por segundo, así que una biblioteca grande tarda; puedes seguir usando Lumo mientras tanto.%1").arg(m_c->caratulasEnCarpeta() ? "\\n\\nCada imagen queda como cover.jpg en la carpeta de su álbum, sin reemplazar ninguna. Puedes cambiarlo en «Ajustes»." : "").replace("\\n", "\n"), "Descargar")) return;
    if (m_c->descargarCaratulas()) { m_av->setText("Revisando álbumes…"); m_car->setText("Detener"); }
}

// ---------------------------------------------------------------- mosaico

QListView *Mosaico::vista(ModeloGrupos *m, QWidget *p) {
    auto *l = new QListView(p);
    l->setModel(m); l->setMovement(QListView::Static); l->setUniformItemSizes(true); l->setMouseTracking(true);
    l->setLayoutMode(QListView::Batched); l->setBatchSize(400); l->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); l->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(&m_c->caratulas, &CargadorCaratulas::lista, l->viewport(), qOverload<>(&QWidget::update));
    connect(m_c, &Controlador::duplicadosCambiados, l->viewport(), qOverload<>(&QWidget::update));
    return l;
}
QWidget *Mosaico::cabecera(QLabel **im, QLabel **t, QLabel **d, QPushButton **extra, const QString &textoExtra, const std::function<void()> &volver) {
    auto *w = new QWidget(this); auto *h = new QHBoxLayout(w); h->setContentsMargins(6, 4, 6, 4);
    *im = new QLabel(w); (*im)->setFixedSize(112, 114);
    auto *tx = new QVBoxLayout; tx->setSpacing(3); *t = rotulo({}, "titulo", w); *d = rotulo({}, "tenue", w);
    auto *bs = new QHBoxLayout; auto *rep = boton("Reproducir", w), *agr = boton("A la cola", w), *vol = boton("Volver", w); *extra = boton(textoExtra, w);
    for (auto *x : {rep, agr, *extra, vol}) bs->addWidget(x);
    bs->addStretch();
    tx->addStretch(); tx->addWidget(*t); tx->addWidget(*d); tx->addSpacing(4); tx->addLayout(bs); tx->addStretch();
    h->addWidget(*im); h->addSpacing(8); h->addLayout(tx, 1);
    connect(vol, &QPushButton::clicked, this, volver);
    const bool artista = im == &m_im[0];
    connect(rep, &QPushButton::clicked, this, [this, artista] { m_c->reproducirIds(artista ? ids(m_artista, true) : m_t->modelo()->ids(), 0); });
    connect(agr, &QPushButton::clicked, this, [this, artista] { m_c->cola.agregar(artista ? ids(m_artista, true) : m_t->modelo()->ids()); });
    return w;
}
Mosaico::Mosaico(Controlador *c, QWidget *p) : QWidget(p), m_c(c) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(0, 0, 0, 0);
    m_p = new QStackedWidget(this); l->addWidget(m_p);
    for (int i : {0, 1}) {
        m_g[i] = new ModeloGrupos(this);
        m_g[i]->setRepetido([this, i](const Grupo &g) { return i == 0 && m_k == Artistas ? m_c->analisis().nombresArtistas.contains(g.nombre) : m_c->analisis().claveAlbumes.contains(g.nombre + '\n' + g.detalle); });
        m_l[i] = vista(m_g[i], this); m_d[i] = new DelegadoAlbum(&c->caratulas, this); m_l[i]->setItemDelegate(m_d[i]);
        connect(m_l[i], &QListView::activated, this, [this, i](const QModelIndex &x) { abrir(m_g[i]->grupo(x.row()), i == 0 && m_k == Artistas); });
        connect(m_l[i], &QWidget::customContextMenuRequested, this, [this, i](const QPoint &q) { if (const auto x = m_l[i]->indexAt(q); x.isValid()) menu(m_g[i]->grupo(x.row()), i == 0 && m_k == Artistas, m_l[i]->viewport()->mapToGlobal(q)); });
    }
    m_p->addWidget(m_l[0]);
    // Un artista y sus álbumes
    auto *a = new QWidget(this); auto *v = new QVBoxLayout(a); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(2);
    v->addWidget(cabecera(&m_im[0], &m_tit[0], &m_det[0], &m_extra[0], "Ver canciones", [this] { m_p->setCurrentIndex(0); })); v->addWidget(m_l[1], 1); m_p->addWidget(a);
    connect(m_extra[0], &QPushButton::clicked, this, [this] { m_todas = true; m_desdeArtista = true; mostrarAlbum(); m_p->setCurrentIndex(2); });
    // Un álbum, o todas las canciones del artista
    auto *b = new QWidget(this); auto *w = new QVBoxLayout(b); w->setContentsMargins(0, 0, 0, 0); w->setSpacing(2);
    w->addWidget(cabecera(&m_im[1], &m_tit[1], &m_det[1], &m_extra[1], "Carátula…", [this] { m_p->setCurrentIndex(m_desdeArtista ? 1 : 0); })); m_t = new TablaPistas(c, b); w->addWidget(m_t->marco(), 1); m_p->addWidget(b);
    connect(m_extra[1], &QPushButton::clicked, this, [this] { elegirCaratula(this, m_c, m_album.nombre, m_album.detalle); });
    connect(&c->caratulas, &CargadorCaratulas::lista, this, [this](qint64 id) {
        if (m_p->currentIndex() == 1 && (id == m_artista.ejemplo || m_artista.otros.contains(id))) retrato(m_im[0], m_artista);
        if (m_p->currentIndex() == 2) { const Grupo &g = m_todas ? m_artista : m_album; if (id == g.ejemplo || g.otros.contains(id)) retrato(m_im[1], g); }
    });
    formar();
}
void Mosaico::formar() {
    for (int i : {0, 1}) {
        const bool lista = m_enLista;
        m_d[i]->setForma(lista, ladoDe(m_c));
        m_l[i]->setViewMode(lista ? QListView::ListMode : QListView::IconMode);
        m_l[i]->setResizeMode(QListView::Adjust); m_l[i]->setMovement(QListView::Static); // setViewMode los devuelve a su valor inicial
        m_l[i]->setSpacing(0); m_l[i]->setDragEnabled(false);
        m_l[i]->verticalScrollBar()->setSingleStep(40);
        const auto x = m_l[i]->currentIndex();
        m_l[i]->doItemsLayout();
        if (x.isValid()) m_l[i]->scrollTo(x);
    }
}
QVector<qint64> Mosaico::ids(const Grupo &g, bool artista) const { QVector<qint64> v; protegido("Biblioteca", [&] { v = artista ? m_c->bib.idsDeArtista(g.nombre) : m_c->bib.idsDeAlbum(g.nombre, g.detalle); }); return v; }
void Mosaico::retrato(QLabel *l, const Grupo &g) {
    const qreal d = devicePixelRatioF();
    QPixmap m(QSize(112, 114) * d); m.setDevicePixelRatio(d); m.fill(Qt::transparent);
    qint64 id = g.ejemplo;
    for (qint64 x : g.otros) { const QPixmap *y = m_c->caratulas.pedir(x); if (y && !y->isNull()) { id = x; break; } }
    { QPainter p(&m); ::pintarCaratula(p, QRectF(4, 3, 102, 102), m_c->caratulas.pedir(id)); }
    l->setPixmap(m);
}
void Mosaico::abrir(const Grupo &g, bool artista) {
    if (artista) { m_artista = g; mostrarArtista(); m_l[1]->scrollToTop(); m_p->setCurrentIndex(1); return; }
    m_desdeArtista = m_p->currentIndex() == 1; m_todas = false; m_album = g;
    mostrarAlbum(); m_p->setCurrentIndex(2);
}
void Mosaico::mostrarArtista() {
    protegido("Artista", [&] {
        const auto v = m_c->bib.albumes({}, m_artista.nombre);
        if (v.isEmpty()) { m_p->setCurrentIndex(0); return; }
        const int y = m_l[1]->verticalScrollBar()->value();
        m_g[1]->setGrupos(v); m_l[1]->doItemsLayout(); m_l[1]->verticalScrollBar()->setValue(y);
        m_artista.otros.clear(); int n = 0;
        for (const auto &a : v) { n += a.cantidad; if (m_artista.otros.size() < 4) m_artista.otros << a.ejemplo; }
        m_artista.ejemplo = v[0].ejemplo;
        m_tit[0]->setText(m_artista.nombre);
        m_det[0]->setText(QString("%L1 %2 · %L3 %4").arg(v.size()).arg(v.size() == 1 ? "álbum" : "álbumes").arg(n).arg(n == 1 ? "canción" : "canciones"));
        retrato(m_im[0], m_artista);
    });
}
void Mosaico::mostrarAlbum() {
    protegido("Álbum", [&] {
        const Grupo &g = m_todas ? m_artista : m_album;
        const auto v = ids(g, m_todas);
        if (v.isEmpty()) { m_p->setCurrentIndex(m_desdeArtista && !m_todas ? 1 : 0); return; }
        qint64 ms = 0; for (const auto &p : m_c->bib.pistas(v)) ms += p.duracionMs;
        m_t->setIds(v);
        m_tit[1]->setText(g.nombre);
        const QString c = QString("%L1 %2 · %3").arg(v.size()).arg(v.size() == 1 ? "canción" : "canciones", duracionTexto(ms));
        m_det[1]->setText(m_todas ? "Todas sus canciones · " + c : g.detalle + (g.id ? " · " + QString::number(g.id) : QString()) + " · " + c);
        m_extra[1]->setVisible(!m_todas);
        retrato(m_im[1], g);
    });
}
void Mosaico::refrescar(const QString &busqueda) {
    const auto g = m_k == Artistas ? m_c->bib.artistas(busqueda) : m_c->bib.albumes(busqueda);
    const int y = m_l[0]->verticalScrollBar()->value();
    m_g[0]->setGrupos(g);
    m_l[0]->doItemsLayout();
    m_l[0]->verticalScrollBar()->setValue(y);
    // Lo que esté abierto se actualiza sin salir de ahí.
    if (m_p->currentIndex() == 2) { if (m_desdeArtista) mostrarArtista(); if (m_p->currentIndex() == 2) mostrarAlbum(); }
    else if (m_p->currentIndex() == 1) mostrarArtista();
}
void Mosaico::menu(const Grupo &g, bool artista, const QPoint &p) {
    const auto v = ids(g, artista);
    if (v.isEmpty()) return;
    QMenu m(this);
    m.addAction("Reproducir", this, [this, v] { m_c->reproducirIds(v, 0); });
    TablaPistas::menuComun(m, m_c, v, this);
    if (!artista) { m.addSeparator(); m.addAction("Cambiar la carátula…", this, [this, g] { elegirCaratula(this, m_c, g.nombre, g.detalle); }); }
    m.exec(p);
}

// ---------------------------------------------------------------- elegir la carátula

void elegirCaratula(QWidget *padre, Controlador *c, const QString &album, const QString &artista) {
    QDialog d(padre->window());
    d.setWindowTitle("Carátula del álbum"); d.resize(640, 520);
    auto *l = new QVBoxLayout(&d); l->setContentsMargins(16, 14, 16, 14); l->setSpacing(8);
    l->addWidget(rotulo(album, "titulo", &d));
    auto *f = new QHBoxLayout; auto *ea = new QLineEdit(artista, &d), *eb = new QLineEdit(MusicBrainz::sinEdicion(album), &d); auto *bu = boton("Buscar", &d);
    ea->setPlaceholderText("Artista"); eb->setPlaceholderText("Álbum"); ea->setCursorPosition(0); eb->setCursorPosition(0);
    f->addWidget(ea, 1); f->addWidget(eb, 1); f->addWidget(bu); l->addLayout(f);
    auto *g = new QListWidget(&d); g->setViewMode(QListView::IconMode); g->setMovement(QListView::Static); g->setResizeMode(QListView::Adjust); g->setIconSize({130, 130}); g->setGridSize({148, 176}); g->setWordWrap(true); g->setTextElideMode(Qt::ElideRight); g->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    l->addWidget(g, 1);
    auto *e = rotulo("Escribe otro nombre si no aparece. Solo se envían el artista y el álbum a MusicBrainz.", "tenue", &d); l->addWidget(e);
    auto *h = new QHBoxLayout; auto *ar = boton("Elegir un archivo…", &d), *qu = boton("Quitar la de Lumo", &d), *no = boton("Cancelar", &d), *si = boton("Usar esta", &d);
    qu->setToolTip("Vuelve a la imagen que traiga el archivo o la carpeta, si hay");
    h->addWidget(ar); h->addWidget(qu); h->addStretch(); h->addWidget(no); h->addWidget(si); l->addLayout(h);
    for (auto *b : {ar, qu, no, si}) b->setAutoDefault(false);
    bu->setDefault(true); si->setEnabled(false);
    Candidatas t(&d);
    const auto buscar = [&] {
        if (eb->text().trimmed().isEmpty()) return;
        g->clear(); si->setEnabled(false); e->setText("Buscando en MusicBrainz…");
        t.buscar(ea->text().trimmed(), eb->text().trimmed());
    };
    const auto usar = [&] {
        auto *x = g->currentItem(); if (!x) return;
        si->setEnabled(false); e->setText("Descargando la imagen en buena calidad…");
        t.traer(x->data(Qt::UserRole).toString(), x->data(Qt::UserRole + 1).toString());
    };
    const auto poner = [&](const QByteArray &b) { if (c->ponerCaratula(album, artista, b)) d.accept(); else e->setText("No se pudo usar esa imagen."); };
    QObject::connect(&t, &Candidatas::candidata, &d, [&](const Hallazgo &x, const QString &k, const QString &id, const QByteArray &b) {
        const QImage im = QImage::fromData(b);
        if (im.isNull()) return;
        auto *i = new QListWidgetItem(QIcon(QPixmap::fromImage(im.scaled(260, 260, Qt::KeepAspectRatio, Qt::SmoothTransformation))), x.titulo + (x.fecha.size() >= 4 ? "\n" + x.artista + " · " + x.fecha.left(4) : "\n" + x.artista), g);
        i->setData(Qt::UserRole, k); i->setData(Qt::UserRole + 1, id); i->setToolTip(i->text());
    });
    QObject::connect(&t, &Candidatas::imagen, &d, poner);
    QObject::connect(&t, &Candidatas::fin, &d, [&](const QString &x, int n) {
        si->setEnabled(g->currentItem());
        if (d.result() == QDialog::Accepted) return;
        e->setText(!x.isEmpty() ? x + "." : n == 0 ? QString("No apareció ninguna carátula con ese nombre. Prueba con otro, o elige un archivo.") : QString("%1 %2. Elige una y pulsa «Usar esta».").arg(n).arg(n == 1 ? "carátula" : "carátulas"));
    });
    QObject::connect(g, &QListWidget::currentItemChanged, &d, [&](QListWidgetItem *x) { si->setEnabled(x); });
    QObject::connect(g, &QListWidget::itemDoubleClicked, &d, usar);
    QObject::connect(bu, &QPushButton::clicked, &d, buscar); QObject::connect(si, &QPushButton::clicked, &d, usar); QObject::connect(no, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(qu, &QPushButton::clicked, &d, [&] { if (c->quitarCaratula(album, artista)) d.accept(); else e->setText("Este álbum no tiene una carátula puesta por Lumo."); });
    QObject::connect(ar, &QPushButton::clicked, &d, [&] {
        const QString r = QFileDialog::getOpenFileName(&d, "Elige una imagen", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "Imágenes (*.jpg *.jpeg *.png *.webp *.bmp)");
        if (r.isEmpty()) return;
        QFile x(r);
        if (x.size() > 40 * 1024 * 1024 || !x.open(QIODevice::ReadOnly)) { e->setText("No se pudo leer esa imagen."); return; }
        poner(x.readAll());
    });
    QTimer::singleShot(0, &d, buscar);
    d.exec();
    t.parar();
}

// ---------------------------------------------------------------- artistas sugeridos

TarjetaArtista::TarjetaArtista(Controlador *c, QWidget *p) : QAbstractButton(p), m_c(c) { setMouseTracking(true); setCursor(Qt::PointingHandCursor); setFixedHeight(60); setFocusPolicy(Qt::TabFocus); connect(&c->caratulas, &CargadorCaratulas::lista, this, [this](qint64 id) { if (id == m_s.artista.ejemplo || m_s.artista.otros.contains(id)) update(); }); }
void TarjetaArtista::poner(const Sugerido &s) { m_s = s; setAccessibleName(s.artista.nombre); setToolTip(QString("%1\n%2\n%L3 %4 en tu biblioteca").arg(s.artista.nombre, s.motivo).arg(s.artista.cantidad).arg(s.artista.cantidad == 1 ? "canción" : "canciones")); update(); }
void TarjetaArtista::mouseMoveEvent(QMouseEvent *e) { const bool x = caratula().contains(e->position()); if (x != m_enCaratula) { m_enCaratula = x; update(); } QAbstractButton::mouseMoveEvent(e); }
void TarjetaArtista::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && isDown() && caratula().contains(e->position())) { setDown(false); emit reproducir(); return; }
    QAbstractButton::mouseReleaseEvent(e);
}
void TarjetaArtista::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const Piel &k = piel();
    pintarSeleccion(&p, rect(), false, underMouse() || hasFocus());
    pintarPila(p, caratula(), &m_c->caratulas, m_s.artista.otros, m_s.artista.ejemplo);
    if (underMouse()) pintarEsfera(p, QRectF(caratula().center().x() - 12, caratula().center().y() - 12, 24, 24), k.acento, m_enCaratula ? 1 : 0.2, isDown() && m_enCaratula), pintarIcono(p, Icono::Reproducir, QRectF(caratula().center().x() - 6, caratula().center().y() - 7, 14, 14), Qt::white);
    const QRectF r(61, 10, width() - 66, 20);
    QFont f = font(); f.setBold(true); p.setFont(f); p.setPen(k.texto); p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(f).elidedText(m_s.artista.nombre, Qt::ElideRight, r.width()));
    f.setBold(false); f.setPixelSize(10); p.setFont(f); p.setPen(k.tenue); p.drawText(r.translated(0, 18), Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(f).elidedText(m_s.motivo, Qt::ElideRight, r.width()));
}

CintaSugeridos::CintaSugeridos(Controlador *c, QWidget *p) : QWidget(p), m_c(c) {
    m_hilos.setMaxThreadCount(1);
    auto *l = new QVBoxLayout(this); l->setContentsMargins(8, 2, 8, 0); l->setSpacing(0);
    auto *h = new QHBoxLayout; auto *t = rotulo("Artistas sugeridos", "", this); QFont f = t->font(); f.setBold(true); t->setFont(f); h->addWidget(t, 1);
    auto *b = boton("Reproducir una mezcla", this); b->setToolTip("Unas canciones de cada artista sugerido, mezcladas"); h->addWidget(b); l->addLayout(h);
    connect(b, &QPushButton::clicked, this, &CintaSugeridos::mezcla);
    m_fila = new QWidget(this); m_fila->setFixedHeight(62); l->addWidget(m_fila);
    hide();
    connect(c, &Controlador::pistaCambiada, this, &CintaSugeridos::buscar);
}
void CintaSugeridos::setActiva(bool a) { m_activa = a; if (a) buscar(); else { ++m_pedido; hide(); } }
void CintaSugeridos::buscar() {
    const Pista p = m_c->actual();
    const int n = ++m_pedido;
    if (!m_activa) return;
    if (!p.id) { hide(); return; }
    m_hilos.clear();
    m_hilos.start([this, p, n, base = m_c->base()] {
        QVector<Sugerido> v;
        protegido("Artistas sugeridos", [&] { Biblioteca b(base); v = sugerirArtistas(b, p, 12, quint32(p.id)); });
        QMetaObject::invokeMethod(this, [this, v, n] { if (n != m_pedido) return; m_v = v; repartir(); setVisible(!v.isEmpty()); }, Qt::QueuedConnection);
    });
}
void CintaSugeridos::repartir() {
    const int w = std::max(1, width() - 16), caben = std::max(1, w / 168), n = int(std::min<qsizetype>(caben, m_v.size()));
    while (m_t.size() < n) {
        auto *t = new TarjetaArtista(m_c, m_fila);
        connect(t, &QAbstractButton::clicked, this, [this, t] { emit abrirArtista(t->sugerido().artista.nombre); });
        connect(t, &TarjetaArtista::reproducir, this, [this, t] { protegido("Artistas sugeridos", [&] { m_c->reproducirIds(m_c->bib.idsDeArtista(t->sugerido().artista.nombre), -1); }); });
        m_t << t;
    }
    for (int i = 0; i < m_t.size(); ++i) {
        m_t[i]->setVisible(i < n);
        if (i < n) { m_t[i]->poner(m_v[i]); m_t[i]->setGeometry(w * i / caben, 1, w / caben - 4, 60); }
    }
}
void CintaSugeridos::mezcla() {
    protegido("Artistas sugeridos", [&] {
        QVector<qint64> q; auto *azar = QRandomGenerator::global();
        for (const auto &s : m_v) { auto v = m_c->bib.idsDeArtista(s.artista.nombre); std::shuffle(v.begin(), v.end(), *azar); q += v.mid(0, 4); }
        std::shuffle(q.begin(), q.end(), *azar);
        m_c->reproducirIds(q, 0);
    });
}

// ---------------------------------------------------------------- más escuchados

PaginaMas::PaginaMas(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(8, 6, 8, 4); l->setSpacing(4);
    auto *h = new QHBoxLayout; h->setSpacing(5);
    m_ar = boton("Artistas", this); m_ca = boton("Canciones", this); auto *gr = new QButtonGroup(this); for (auto *b : {m_ar, m_ca}) { b->setCheckable(true); gr->addButton(b); h->addWidget(b); }
    m_canciones = c->ajustes.value("vistas/masCanciones", false).toBool(); (m_canciones ? m_ca : m_ar)->setChecked(true);
    m_per = new QComboBox(this); for (const auto &[t, d] : {std::pair("Últimos 7 días", 7), std::pair("Últimos 30 días", 30), std::pair("Último año", 365), std::pair("Desde siempre", 0)}) m_per->addItem(QString::fromUtf8(t), d);
    m_per->setCurrentIndex(std::clamp(c->ajustes.value("vistas/masPeriodo", 3).toInt(), 0, 3)); m_per->setMinimumWidth(130);
    h->addSpacing(8); h->addWidget(m_per); h->addStretch(); m_rep = boton("Reproducir", this); h->addWidget(m_rep); l->addLayout(h);
    m_l = new QListView(this); m_g = new ModeloGrupos(this); m_d = new DelegadoPuesto(&c->caratulas, this); m_l->setModel(m_g); m_l->setItemDelegate(m_d); m_l->setUniformItemSizes(true); m_l->setMouseTracking(true); m_l->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); m_l->setContextMenuPolicy(Qt::CustomContextMenu);
    l->addWidget(m_l, 1);
    m_nada = rotulo({}, "tenue", this); m_nada->setAlignment(Qt::AlignCenter); l->addWidget(m_nada, 1);
    connect(&c->caratulas, &CargadorCaratulas::lista, m_l->viewport(), qOverload<>(&QWidget::update));
    connect(m_ar, &QPushButton::clicked, this, [this] { m_canciones = false; m_c->ajustes.setValue("vistas/masCanciones", false); refrescar(); m_l->scrollToTop(); });
    connect(m_ca, &QPushButton::clicked, this, [this] { m_canciones = true; m_c->ajustes.setValue("vistas/masCanciones", true); refrescar(); m_l->scrollToTop(); });
    connect(m_per, &QComboBox::activated, this, [this](int i) { m_c->ajustes.setValue("vistas/masPeriodo", i); refrescar(); m_l->scrollToTop(); });
    connect(m_rep, &QPushButton::clicked, this, [this] {
        protegido("Más escuchados", [&] {
            QVector<qint64> v;
            for (const auto &g : m_canciones ? m_g->grupos() : m_c->bib.masEscuchadas(m_per->currentData().toInt())) v << g.ejemplo;
            m_c->reproducirIds(v, 0);
        });
    });
    connect(m_l, &QListView::activated, this, [this](const QModelIndex &i) {
        if (!m_canciones) { emit abrirArtista(m_g->grupo(i.row()).nombre); return; }
        QVector<qint64> v; for (const auto &g : m_g->grupos()) v << g.ejemplo;
        m_c->reproducirIds(v, i.row());
    });
    connect(m_l, &QWidget::customContextMenuRequested, this, [this](const QPoint &q) {
        const auto i = m_l->indexAt(q); if (!i.isValid()) return;
        const auto v = idsDe(m_g->grupo(i.row())); if (v.isEmpty()) return;
        QMenu m(this); m.addAction("Reproducir", this, [this, v] { m_c->reproducirIds(v, 0); }); TablaPistas::menuComun(m, m_c, v, this); m.exec(m_l->viewport()->mapToGlobal(q));
    });
}
QVector<qint64> PaginaMas::idsDe(const Grupo &g) const { QVector<qint64> v; protegido("Biblioteca", [&] { if (m_canciones) v << g.ejemplo; else v = m_c->bib.idsDeArtista(g.nombre); }); return v; }
void PaginaMas::refrescar() {
    protegido("Más escuchados", [&] {
        const int dias = m_per->currentData().toInt(), y = m_l->verticalScrollBar()->value();
        const auto g = m_canciones ? m_c->bib.masEscuchadas(dias) : m_c->bib.artistasMasEscuchados(dias);
        m_d->setMayor(g.isEmpty() ? 1 : g[0].cantidad);
        m_g->setGrupos(g);
        m_l->verticalScrollBar()->setValue(y);
        m_nada->setText(dias ? "No hay escuchas en este período." : "Aquí aparecerá lo que más escuches en Lumo.\nUna canción cuenta cuando suena al menos hasta la mitad.");
        m_l->setVisible(!g.isEmpty()); m_nada->setVisible(g.isEmpty()); m_rep->setEnabled(!g.isEmpty());
    });
}
