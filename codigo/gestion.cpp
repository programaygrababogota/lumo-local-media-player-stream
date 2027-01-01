// SPDX-License-Identifier: GPL-3.0-or-later
#include "gestion.h"
#include "registro.h"
#include <QButtonGroup>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QPainter>
#include <QRadioButton>
#include <QSplitter>
#include <QUrl>
#include <QVBoxLayout>

// ---------------------------------------------------------------- confirmación

static QString cuantas(qsizetype n, const char *una = "canción", const char *varias = "canciones") { return QString("%L1 %2").arg(n).arg(QString::fromUtf8(n == 1 ? una : varias)); }

static QString tamanoCorto(qint64 b) { return tamanoTexto(b).replace(" megabytes", " MB").replace(" kilobytes", " kB").replace(" gigabytes", " GB"); }

bool confirmarBorrado(QWidget *padre, Controlador *c, const QVector<qint64> &pedidas, const QHash<qint64, qint64> &reemplazos, const QString &nota) {
    if (c->ocupado()) { c->avisar("Espera a que termine la tarea en curso"); return false; }
    QVector<qint64> ids;
    QSet<qint64> vistos;
    for (qint64 id : pedidas) if (id && !vistos.contains(id)) { vistos.insert(id); ids << id; }
    QVector<Pista> v;
    if (!protegido("Borrar canciones", [&] { v = c->bib.pistas(ids); }) || v.isEmpty()) return false;
    qint64 bytes = 0;
    QSet<QString> carpetas;
    for (const Pista &p : v) { bytes += p.tamano; carpetas.insert(QFileInfo(p.ruta).absolutePath()); }

    QDialog d(padre->window());
    d.setWindowTitle("Borrar del disco");
    d.setMinimumSize(560, 380);
    auto *l = new QVBoxLayout(&d); l->setSpacing(8); l->setContentsMargins(16, 14, 16, 14);
    l->addWidget(rotulo(v.size() == 1 ? QString("¿Borrar «%1»?").arg(v[0].titulo) : QString("¿Borrar %1?").arg(cuantas(v.size())), "titulo", &d));
    l->addWidget(rotulo(QString("%1 · %2 en %3").arg(cuantas(v.size()), tamanoTexto(bytes), cuantas(carpetas.size(), "carpeta", "carpetas")), "tenue", &d));
    auto *li = new QPlainTextEdit(&d); li->setReadOnly(true); li->setLineWrapMode(QPlainTextEdit::NoWrap);
    QStringList t;
    for (qsizetype i = 0; i < v.size() && i < 500; ++i) t << v[i].ruta;
    if (v.size() > 500) t << QString("… y %L1 más").arg(v.size() - 500);
    li->setPlainText(t.join('\n')); l->addWidget(li, 1);
    auto *pa = new QRadioButton("Mover a la papelera (se pueden recuperar hasta que la vacíes)", &d), *de = new QRadioButton("Borrar para siempre y liberar el espacio ahora", &d);
    pa->setChecked(true); l->addWidget(pa); l->addWidget(de);
    QString n = nota;
    if (reemplazos.size()) n += QString(n.isEmpty() ? "" : " ") + "En tus listas y en la cola, la copia que conservas ocupa el lugar de la borrada.";
    bool celular = false;
    protegido("Borrar canciones", [&] { celular = !c->bib.dispositivos().isEmpty(); });
    if (celular) n += QString(n.isEmpty() ? "" : " ") + "El celular borrará su copia la próxima vez que se conecte.";
    if (!n.isEmpty()) l->addWidget(rotulo(n, "tenue", &d));
    auto *h = new QHBoxLayout; h->addStretch();
    auto *no = boton("Cancelar", &d), *si = boton("Mover a la papelera", &d);
    h->addWidget(no); h->addWidget(si); l->addLayout(h);
    no->setDefault(true); si->setAutoDefault(false); no->setFocus();
    QObject::connect(de, &QRadioButton::toggled, si, [si](bool x) { si->setText(x ? "Borrar para siempre" : "Mover a la papelera"); });
    QObject::connect(no, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(si, &QPushButton::clicked, &d, &QDialog::accept);
    if (d.exec() != QDialog::Accepted) return false;
    PedidoBorrado p;
    p.ids = ids; p.definitivo = de->isChecked();
    for (auto i = reemplazos.begin(); i != reemplazos.end(); ++i) if (vistos.contains(i.key()) && i.value() && !vistos.contains(i.value())) p.reemplazos.insert(i.key(), i.value());
    return c->borrar(p);
}

// ---------------------------------------------------------------- tarjeta

TarjetaCopia::TarjetaCopia(Controlador *c, QWidget *p) : QWidget(p), m_c(c) {
    setFixedHeight(118); setMinimumWidth(240);
    connect(&c->caratulas, &CargadorCaratulas::lista, this, [this](qint64 id) { if (id == m_a.ejemplo) update(); });
}
void TarjetaCopia::setCopia(const Copia *a, const Copia *o, GrupoDuplicado::Clase k, const QString &m) {
    m_hay = a; m_d.clear(); m_medalla = m;
    if (a) {
        m_a = *a;
        const auto dato = [&](const QString &t, bool mejor = false) { if (!t.isEmpty()) m_d.append({t, mejor}); };
        if (k == GrupoDuplicado::Canciones) dato(a->artista + (a->edicion.isEmpty() ? QString() : " · " + a->edicion));
        else if (k == GrupoDuplicado::Albumes) dato(a->artista + (a->anio ? QString(" · %1").arg(a->anio) : QString()));
        else dato(a->edicion);
        dato(k == GrupoDuplicado::Canciones ? duracionTexto(a->duracionMs) : cuantas(a->canciones) + " · " + duracionTexto(a->duracionMs), o && k != GrupoDuplicado::Canciones && a->canciones > o->canciones);
        dato(a->formato + " · " + tamanoCorto(a->tamano), o && a->calidad > o->calidad + 8);
        if (!a->carpeta.isEmpty()) { QString c = a->carpeta; for (const QString &r : m_c->bib.carpetas()) if (c.startsWith(r + '/')) { c = QFileInfo(r).fileName() + c.mid(r.size()); break; } dato(c); }
        setToolTip(a->carpeta);
    }
    update();
}
void TarjetaCopia::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Piel &k = piel();
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QLinearGradient g(r.topLeft(), r.bottomLeft()); g.setColorAt(0, mezclar(k.panelAlto, Qt::white, 0.08)); g.setColorAt(1, k.panel);
    p.setPen(QPen(m_medalla.isEmpty() ? mezclar(k.panel, k.texto, 0.2) : QColor("#4caf50"), m_medalla.isEmpty() ? 1 : 1.6)); p.setBrush(g); p.drawRoundedRect(r, 9, 9);
    if (!m_hay) return;
    pintarCaratula(p, QRectF(11, 11, 94, 94), m_c->caratulas.pedir(m_a.ejemplo));
    const double x = 118, w = width() - x - 10;
    double y = 9;
    if (!m_medalla.isEmpty()) {
        QFont f = font(); f.setPixelSize(10); f.setBold(true); p.setFont(f);
        const double a = std::min(w, QFontMetricsF(f).horizontalAdvance(m_medalla) + 18);
        pintarPildora(p, QRectF(x - 2, y, a, 17), 8, QColor("#3f9b43"), 0, false);
        p.setPen(Qt::white); p.drawText(QRectF(x - 2, y, a, 17), Qt::AlignCenter, m_medalla); y += 18;
    }
    QFont f = font(); f.setBold(true); f.setPixelSize(13); p.setFont(f); p.setPen(k.texto);
    p.drawText(QRectF(x, y, w, 19), Qt::AlignVCenter, QFontMetricsF(f).elidedText(m_a.titulo, Qt::ElideRight, w)); y += 19;
    for (const Dato &d : m_d) {
        f.setBold(d.mejor); f.setPixelSize(11); p.setFont(f); p.setPen(d.mejor ? (k.panel.lightness() > 128 ? QColor("#237a28") : QColor("#7fdc84")) : k.tenue);
        p.drawText(QRectF(x, y, w, 16), Qt::AlignVCenter, QFontMetricsF(f).elidedText(d.texto, d.texto.contains('/') && !d.texto.contains(" kb/s") ? Qt::ElideMiddle : Qt::ElideRight, w)); y += 16.5;
    }
}

// ---------------------------------------------------------------- comparación

void ModeloComparacion::poner(const QVector<Pista> &a, const QVector<Pista> &b) {
    beginResetModel();
    m_f.clear();
    QHash<qint64, Pista> h;
    for (const auto &p : a) h.insert(p.id, p);
    for (const auto &p : b) h.insert(p.id, p);
    if (a.size() == 1 && b.size() == 1) m_f.append({a[0], b[0]}); // en canciones, la pareja ya se decidió
    else for (const auto &[x, y] : emparejar(a, b)) m_f.append({h.value(x), h.value(y)});
    std::stable_sort(m_f.begin(), m_f.end(), [](const auto &x, const auto &y) { const Pista &p = x.first.id ? x.first : x.second, &q = y.first.id ? y.first : y.second; return std::pair(p.disco, p.numero) < std::pair(q.disco, q.numero); });
    endResetModel();
}
QVariant ModeloComparacion::data(const QModelIndex &i, int rol) const {
    if (!i.isValid()) return {};
    const auto &f = m_f[i.row()];
    const bool der = i.column() >= TituloB;
    const Pista &p = i.column() == Num ? (f.first.id ? f.first : f.second) : der ? f.second : f.first;
    if (rol == Qt::TextAlignmentRole) return QVariant(Qt::AlignVCenter | (i.column() == Num ? Qt::AlignRight : Qt::AlignLeft));
    if (rol == Qt::DisplayRole) switch (i.column()) {
        case Num: return p.numero ? QString::number(p.numero) : QString();
        case TituloA: case TituloB: return p.id ? p.titulo : QString("— no está en esta copia —");
        default: return p.id ? QString("%1 · %2 · %3").arg(duracionTexto(p.duracionMs), p.formato.toUpper(), tamanoCorto(p.tamano)) : QString();
    }
    if (rol == Qt::ToolTipRole) return p.ruta;
    if (rol == Qt::ForegroundRole && !p.id) return piel().tenue;
    if (rol == Qt::ForegroundRole && i.column() != Num && !(der ? f.first : f.second).id) return piel().panel.lightness() > 128 ? QColor("#b45a00") : QColor("#ffb45c"); // solo existe aquí
    return {};
}
QVariant ModeloComparacion::headerData(int s, Qt::Orientation o, int rol) const {
    static const char *n[] = {"N.º", "Izquierda", "Detalles", "Derecha", "Detalles"};
    if (o == Qt::Horizontal && rol == Qt::DisplayRole) return QString::fromUtf8(n[s]);
    if (o == Qt::Horizontal && rol == Qt::TextAlignmentRole) return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
    return {};
}

PaginaDuplicados::PaginaDuplicados(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(8, 6, 8, 6); l->setSpacing(6);
    auto *h = new QHBoxLayout; h->setSpacing(5);
    auto *grupo = new QButtonGroup(this); // no «autoExclusive»: Qt lo mezclaría con las secciones de la barra lateral
    for (int i = 0; i < 3; ++i) { auto *b = boton({}, this); b->setCheckable(true); grupo->addButton(b); m_tabs[size_t(i)] = b; h->addWidget(b); connect(b, &QPushButton::clicked, this, [this, i] { m_clase = i; m_firma.clear(); llenar(); }); }
    m_tabs[0]->setChecked(true);
    m_estado = rotulo({}, "tenue", this); m_estado->setWordWrap(false); h->addSpacing(8); h->addWidget(m_estado, 1);
    l->addLayout(h);
    auto *o = new QHBoxLayout;
    m_versiones = new QCheckBox("Incluir versiones en vivo, acústicas, remezclas y similares", this); m_otros = new QCheckBox("Comparar canciones de álbumes distintos", this);
    const auto op = c->opcionesDuplicados(); m_versiones->setChecked(op.versiones); m_otros->setChecked(op.otrosAlbumes);
    m_versiones->setToolTip("Una versión en vivo solo se compara con otra igual, nunca con la de estudio");
    connect(m_versiones, &QCheckBox::toggled, this, [this](bool x) { m_c->ajustes.setValue("duplicados/versiones", x); m_c->analizar(); });
    connect(m_otros, &QCheckBox::toggled, this, [this](bool x) { m_c->ajustes.setValue("duplicados/otrosAlbumes", x); m_c->analizar(); });
    o->addWidget(m_versiones); o->addSpacing(10); o->addWidget(m_otros); o->addStretch(); l->addLayout(o);

    m_vacio = rotulo({}, "tenue", this); m_vacio->setAlignment(Qt::AlignCenter); l->addWidget(m_vacio, 1);
    auto *s = new QSplitter(this); s->setHandleWidth(1); s->setChildrenCollapsible(false); m_cuerpo = s; l->addWidget(s, 1);
    auto *iz = new QWidget(s); auto *v = new QVBoxLayout(iz); v->setContentsMargins(0, 0, 4, 0); v->setSpacing(5);
    m_l = new QListWidget(iz); m_l->setMinimumWidth(180); m_l->setUniformItemSizes(true); m_l->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); m_l->setTextElideMode(Qt::ElideRight); v->addWidget(m_l, 1);
    m_seguros = boton("Marcar los seguros", iz); m_seguros->setToolTip("Marca los grupos en los que la copia recomendada contiene todo lo de las demás, con igual o mejor calidad");
    m_masivo = boton("Borrar lo sobrante…", iz); v->addWidget(m_seguros); v->addWidget(m_masivo);
    auto *de = new QWidget(s); auto *d = new QVBoxLayout(de); d->setContentsMargins(6, 0, 0, 0); d->setSpacing(5);
    auto *e = new QHBoxLayout; m_aviso = rotulo({}, "tenue", de); m_cual = new QComboBox(de); m_cual->setMinimumWidth(220); m_no = boton("No son duplicados", de);
    e->addWidget(m_aviso, 1); e->addWidget(m_cual); e->addWidget(m_no); d->addLayout(e);
    auto *g = new QGridLayout; g->setHorizontalSpacing(8); g->setVerticalSpacing(5);
    m_ta = new TarjetaCopia(c, de); m_tb = new TarjetaCopia(c, de); g->addWidget(m_ta, 0, 0); g->addWidget(m_tb, 0, 1); g->setColumnStretch(0, 1); g->setColumnStretch(1, 1);
    const auto fila = [&](QPushButton *&oir, QPushButton *&ver, QPushButton *&bor, int col) {
        auto *b = new QHBoxLayout; b->setSpacing(4);
        oir = boton("Escuchar", de); ver = boton("Ver carpeta", de); bor = boton("Borrar esta copia…", de);
        b->addWidget(oir); b->addWidget(ver); b->addStretch(); b->addWidget(bor); g->addLayout(b, 1, col);
    };
    fila(m_oirA, m_verA, m_borrarA, 0); fila(m_oirB, m_verB, m_borrarB, 1); d->addLayout(g);
    m_t = new QTableView(de); m_m = new ModeloComparacion(this); m_t->setModel(m_m);
    m_t->setShowGrid(false); m_t->setWordWrap(false); m_t->verticalHeader()->hide(); m_t->verticalHeader()->setDefaultSectionSize(22); m_t->setSelectionMode(QAbstractItemView::SingleSelection); m_t->setContextMenuPolicy(Qt::CustomContextMenu);
    m_t->horizontalHeader()->setHighlightSections(false); m_t->horizontalHeader()->setMinimumSectionSize(30);
    m_t->horizontalHeader()->setSectionResizeMode(ModeloComparacion::Num, QHeaderView::Fixed); m_t->setColumnWidth(0, 38);
    for (int i : {1, 3}) m_t->horizontalHeader()->setSectionResizeMode(i, QHeaderView::Stretch);
    for (int i : {2, 4}) { m_t->horizontalHeader()->setSectionResizeMode(i, QHeaderView::Fixed); m_t->setColumnWidth(i, 148); }
    d->addWidget(m_t, 1);
    m_conservar = new QCheckBox("Al borrar una copia, conservar las canciones que no estén en la otra", de); m_conservar->setChecked(true); d->addWidget(m_conservar);
    s->addWidget(iz); s->addWidget(de); s->setStretchFactor(1, 1); s->setSizes({230, 640});

    connect(m_l, &QListWidget::currentRowChanged, this, [this] { if (!m_llenando) { if (const auto *x = actual()) m_firma = x->firma; m_cual->setCurrentIndex(0); mostrar(); } });
    connect(m_l, &QListWidget::itemChanged, this, [this](QListWidgetItem *i) { if (m_llenando) return; const QString f = grupos()[m_l->row(i)].firma; if (i->checkState() == Qt::Checked) m_marcados.insert(f); else m_marcados.remove(f); contarMarcados(); });
    connect(m_cual, &QComboBox::currentIndexChanged, this, [this] { if (!m_llenando) mostrar(); });
    connect(m_no, &QPushButton::clicked, this, [this] { if (const auto *x = actual()) m_c->ignorarDuplicado(x->firma); });
    connect(m_borrarA, &QPushButton::clicked, this, [this] { borrarCopia(true); });
    connect(m_borrarB, &QPushButton::clicked, this, [this] { borrarCopia(false); });
    connect(m_masivo, &QPushButton::clicked, this, [this] { borrarMarcados(); });
    connect(m_seguros, &QPushButton::clicked, this, [this] { m_marcados.clear(); for (const auto &x : grupos()) if (x.seguro) m_marcados.insert(x.firma); llenar(); });
    const auto copia = [this](bool a) -> const Copia * { const auto *x = actual(); return !x ? nullptr : a ? &x->copias[0] : &x->copias[std::clamp(m_cual->currentIndex() + 1, 1, int(x->copias.size()) - 1)]; };
    for (const bool a : {true, false}) {
        connect(a ? m_oirA : m_oirB, &QPushButton::clicked, this, [this, copia, a] { if (const auto *x = copia(a)) m_c->reproducirIds(x->ids, 0); });
        connect(a ? m_verA : m_verB, &QPushButton::clicked, this, [this, copia, a] { if (const auto *x = copia(a)) protegido("Abrir carpeta", [&] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_c->bib.pista(x->ejemplo).ruta).absolutePath())); }); });
    }
    connect(m_t, &QTableView::doubleClicked, this, [this](const QModelIndex &i) { if (const qint64 id = m_m->idEn(i)) m_c->reproducirIds({id}, 0); });
    connect(m_t, &QWidget::customContextMenuRequested, this, [this](const QPoint &q) {
        const auto i = m_t->indexAt(q);
        const qint64 id = m_m->idEn(i), otra = m_m->pareja(i);
        if (!id) return;
        QMenu m(this);
        m.addAction("Reproducir", this, [this, id] { m_c->reproducirIds({id}, 0); });
        m.addAction("Ver carpeta", this, [this, id] { protegido("Abrir carpeta", [&] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_c->bib.pista(id).ruta).absolutePath())); }); });
        m.addSeparator();
        m.addAction("Borrar solo esta canción…", this, [this, id, otra] { confirmarBorrado(this, m_c, {id}, otra ? QHash<qint64, qint64>{{id, otra}} : QHash<qint64, qint64>{}); });
        m.exec(m_t->viewport()->mapToGlobal(q));
    });
    connect(c, &Controlador::duplicadosCambiados, this, [this] { llenar(); });
    connect(&c->borrador, &Borrador::avance, this, [this](int n, int t) { m_estado->setText(QString("Borrando %1 de %2…").arg(n).arg(t)); });
    llenar();
}
const QVector<GrupoDuplicado> &PaginaDuplicados::grupos() const { const auto &a = m_c->analisis(); return m_clase == 0 ? a.albumes : m_clase == 1 ? a.canciones : a.artistas; }
const GrupoDuplicado *PaginaDuplicados::actual() const { const int i = m_l->currentRow(); return i >= 0 && i < grupos().size() ? &grupos()[i] : nullptr; }
void PaginaDuplicados::refrescar() { llenar(); }

void PaginaDuplicados::llenar() {
    const auto &a = m_c->analisis();
    const char *n[] = {"Álbumes", "Canciones", "Artistas"};
    const qsizetype t[] = {a.albumes.size(), a.canciones.size(), a.artistas.size()};
    for (size_t i = 0; i < 3; ++i) m_tabs[i]->setText(QString("%1 (%L2)").arg(QString::fromUtf8(n[i])).arg(t[i]));
    const auto &g = grupos();
    m_llenando = true;
    const int antes = m_l->currentRow();
    m_l->clear();
    int fila = -1;
    for (int i = 0; i < g.size(); ++i) {
        auto *x = new QListWidgetItem(g[i].nombre + '\n' + g[i].artista);
        x->setSizeHint({120, 38});
        x->setToolTip(g[i].nombre + '\n' + g[i].artista + '\n' + g[i].motivo + (g[i].aviso.isEmpty() ? "" : '\n' + g[i].aviso));
        if (m_clase != 2) { x->setFlags(x->flags() | Qt::ItemIsUserCheckable); x->setCheckState(m_marcados.contains(g[i].firma) ? Qt::Checked : Qt::Unchecked); }
        m_l->addItem(x);
        if (g[i].firma == m_firma) fila = i;
    }
    // Si el grupo ya se resolvió, se pasa al que quedó en su lugar.
    if (fila < 0 && !g.isEmpty()) fila = std::clamp(antes, 0, int(g.size()) - 1);
    m_l->setCurrentRow(fila);
    m_llenando = false;
    if (const auto *x = actual()) m_firma = x->firma;
    m_cuerpo->setVisible(!g.isEmpty()); m_vacio->setVisible(g.isEmpty());
    m_vacio->setText(m_c->analizando() ? "Comparando tu biblioteca…" : m_clase == 2 ? "No hay artistas escritos de dos formas." : "No hay nada repetido aquí.");
    qint64 b = 0;
    for (const auto &x : g) b += x.sobrante;
    m_estado->setText(m_c->analizando() ? "Comparando…" : b ? "Sobran " + tamanoTexto(b) : QString());
    m_seguros->setVisible(m_clase != 2); m_masivo->setVisible(m_clase != 2);
    m_cual->setCurrentIndex(0);
    contarMarcados();
    mostrar();
}
void PaginaDuplicados::contarMarcados() {
    int n = 0;
    for (const auto &x : grupos()) n += m_marcados.contains(x.firma);
    m_masivo->setEnabled(n && !m_c->analizando());
    m_masivo->setText(n ? QString("Borrar lo sobrante (%1)…").arg(n) : "Borrar lo sobrante…");
}
void PaginaDuplicados::mostrar() {
    const auto *x = actual();
    if (!x) { m_ta->setCopia(nullptr, nullptr, GrupoDuplicado::Albumes, {}); m_tb->setCopia(nullptr, nullptr, GrupoDuplicado::Albumes, {}); m_m->poner({}, {}); return; }
    protegido("Comparar duplicados", [&] {
        const int n = int(x->copias.size());
        m_llenando = true;
        const int k = std::clamp(m_cual->currentIndex(), 0, std::max(0, n - 2));
        m_cual->clear();
        for (int i = 1; i < n; ++i) m_cual->addItem(QString("Comparar con la copia %1 de %2").arg(i + 1).arg(n));
        m_cual->setCurrentIndex(k); m_cual->setVisible(n > 2);
        m_llenando = false;
        const Copia &a = x->copias[0], &b = x->copias[k + 1];
        const bool art = x->clase == GrupoDuplicado::Artistas;
        m_ta->setCopia(&a, &b, x->clase, art ? QString() : "Recomendada");
        m_tb->setCopia(&b, &a, x->clase, {});
        m_aviso->setText(art ? x->motivo + ". " + x->aviso + ". Para unir los nombres usa «Organizar» con «Corregir etiquetas»." : x->motivo + ". " + (x->aviso.isEmpty() ? QString("La recomendada contiene todo lo de la otra") : x->aviso) + ".");
        rotularBotones();
        m_m->poner(m_c->bib.pistas(a.ids), m_c->bib.pistas(b.ids));
        m_conservar->setVisible(x->clase != GrupoDuplicado::Canciones);
        for (auto *q : {m_borrarA, m_borrarB, m_no}) q->setEnabled(!m_c->analizando());
    });
}
// Con poco ancho, los botones y la tabla usan textos cortos.
void PaginaDuplicados::rotularBotones() {
    const auto *x = actual();
    const bool corto = m_ta->width() < 320, art = x && x->clase == GrupoDuplicado::Artistas;
    const QString largo = art ? "Borrar este artista…" : "Borrar esta copia…";
    for (auto *b : {m_borrarA, m_borrarB}) { b->setText(corto ? "Borrar…" : largo); b->setToolTip(largo); }
    for (auto *b : {m_oirA, m_oirB}) b->setText(corto ? "Oír" : "Escuchar");
    for (auto *b : {m_verA, m_verB}) { b->setText(corto ? "Carpeta" : "Ver carpeta"); b->setToolTip("Ver la carpeta de esta copia"); }
    for (int i : {2, 4}) m_t->setColumnWidth(i, corto ? 116 : 156);
}
void PaginaDuplicados::resizeEvent(QResizeEvent *e) { Pagina::resizeEvent(e); QTimer::singleShot(0, this, [this] { rotularBotones(); }); }

QHash<qint64, qint64> PaginaDuplicados::parejas(const Copia &fuera, const Copia &queda) const {
    QHash<qint64, qint64> r;
    if (fuera.ids.size() == 1 && queda.ids.size() == 1) { r.insert(fuera.ids[0], queda.ids[0]); return r; }
    for (const auto &[a, b] : emparejar(m_c->bib.pistas(fuera.ids), m_c->bib.pistas(queda.ids))) if (a && b) r.insert(a, b);
    return r;
}
void PaginaDuplicados::borrarCopia(bool izquierda) {
    const auto *x = actual();
    if (!x) return;
    const Copia &a = x->copias[0], &b = x->copias[std::clamp(m_cual->currentIndex() + 1, 1, int(x->copias.size()) - 1)], &fuera = izquierda ? a : b, &queda = izquierda ? b : a;
    QHash<qint64, qint64> par;
    if (!protegido("Comparar duplicados", [&] { par = parejas(fuera, queda); })) return;
    QVector<qint64> ids;
    for (qint64 id : fuera.ids) if (par.contains(id) || !m_conservar->isChecked()) ids << id;
    const auto solas = fuera.ids.size() - par.size();
    if (ids.isEmpty()) { m_c->avisar("Ninguna canción de esa copia está en la otra. Para borrarla completa, quita la marca de «conservar las canciones que no estén en la otra»"); return; }
    const QString nota = solas == 0 ? QString() : m_conservar->isChecked() ? QString("Se conservan %1 que no están en la otra copia.").arg(cuantas(solas)) : QString("Atención: %1 de esta copia no están en la otra y también se borrarán.").arg(cuantas(solas));
    confirmarBorrado(this, m_c, ids, par, nota);
}
void PaginaDuplicados::borrarMarcados() {
    QVector<qint64> ids;
    QHash<qint64, qint64> par;
    qsizetype solas = 0;
    if (!protegido("Comparar duplicados", [&] {
        for (const auto &x : grupos()) {
            if (!m_marcados.contains(x.firma)) continue;
            for (qsizetype k = 1; k < x.copias.size(); ++k) {
                const auto p = parejas(x.copias[k], x.copias[0]);
                solas += x.copias[k].ids.size() - p.size();
                for (qint64 id : x.copias[k].ids) if (p.contains(id)) { ids << id; par.insert(id, p[id]); }
            }
        }
    })) return;
    if (ids.isEmpty()) { m_c->avisar("No hay nada que borrar en los grupos marcados"); return; }
    // En lote, lo que solo existe en la copia sobrante siempre se conserva.
    if (confirmarBorrado(this, m_c, ids, par, solas ? QString("Se conservan %1 que no están en la copia recomendada.").arg(cuantas(solas)) : QString())) m_marcados.clear();
}

// ---------------------------------------------------------------- organizar

QVariant ModeloPlan::data(const QModelIndex &i, int rol) const {
    if (!i.isValid()) return {};
    const FilaPlan &f = m_f[i.row()];
    const auto corta = [&](const QString &r) { return r.startsWith(m_raiz) ? r.mid(m_raiz.size()) : r; };
    if (rol == Qt::ToolTipRole) return i.column() == 0 ? f.origen : i.column() == 1 ? f.destino : f.motivo;
    if (rol == Qt::ForegroundRole && f.estado != "ordenada" && f.estado != "archivo acompañante") return piel().panel.lightness() > 128 ? QColor("#b45a00") : QColor("#ffb45c");
    if (rol != Qt::DisplayRole) return {};
    return i.column() == 0 ? corta(f.origen) : i.column() == 1 ? (f.origen == f.destino ? QString("(se queda donde está)") : corta(f.destino)) : f.motivo.isEmpty() ? f.estado : f.motivo;
}
QVariant ModeloPlan::headerData(int s, Qt::Orientation o, int rol) const {
    static const char *n[] = {"Ahora", "Quedará en", "Detalle"};
    if (o == Qt::Horizontal && rol == Qt::DisplayRole) return QString::fromUtf8(n[s]);
    if (o == Qt::Horizontal && rol == Qt::TextAlignmentRole) return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
    return {};
}

PaginaOrganizar::PaginaOrganizar(Controlador *c, QWidget *p) : Pagina(c, p) {
    auto *l = new QVBoxLayout(this); l->setContentsMargins(14, 10, 14, 10); l->setSpacing(7);
    l->addWidget(rotulo("Organizar la música", "titulo", this));
    l->addWidget(rotulo("Ganizor ordena los archivos en Artista / Álbum (Año) / 01 - Canción según sus etiquetas. No borra ni reemplaza nada: lo que no reconoce lo aparta en «organizacion manual requerida», y todo se puede deshacer.", "tenue", this));
    auto *h = new QHBoxLayout; m_carpeta = new QComboBox(this); m_carpeta->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); m_carpeta->setMinimumContentsLength(24);
    h->addWidget(new QLabel("Carpeta:", this)); h->addWidget(m_carpeta, 1); l->addLayout(h);
    auto *g = new QGridLayout; g->setHorizontalSpacing(18);
    m_car = new QCheckBox("Llevar y completar las carátulas", this); m_car->setChecked(true);
    m_vac = new QCheckBox("Reunir las carpetas que queden vacías", this); m_vac->setChecked(true);
    m_man = new QCheckBox("Revisar de nuevo lo apartado para organización manual", this);
    m_eti = new QCheckBox("Corregir etiquetas (modifica los archivos)", this); m_eti->setToolTip("Escribe en los archivos el artista, el álbum y el título corregidos. Así un mismo artista deja de aparecer con dos nombres.");
    g->addWidget(m_car, 0, 0); g->addWidget(m_vac, 0, 1); g->addWidget(m_man, 1, 0); g->addWidget(m_eti, 1, 1); g->setColumnStretch(2, 1); l->addLayout(g);
    auto *b = new QHBoxLayout; m_ver = boton("Vista previa", this); m_apl = boton("Organizar…", this); m_parar = boton("Detener", this); m_des = boton("Deshacer la última vez…", this);
    b->addWidget(m_ver); b->addWidget(m_apl); b->addWidget(m_parar); b->addStretch(); b->addWidget(m_des); l->addLayout(b);
    m_barra = new QProgressBar(this); m_barra->setRange(0, 0); m_barra->setTextVisible(false); l->addWidget(m_barra);
    m_est = rotulo({}, "", this); l->addWidget(m_est);
    m_t = new QTableView(this); m_m = new ModeloPlan(this); m_t->setModel(m_m); m_t->setShowGrid(false); m_t->setWordWrap(false); m_t->setTextElideMode(Qt::ElideMiddle); m_t->verticalHeader()->hide(); m_t->verticalHeader()->setDefaultSectionSize(22); m_t->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_t->horizontalHeader()->setHighlightSections(false); m_t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch); m_t->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch); m_t->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed); m_t->setColumnWidth(2, 150);
    l->addWidget(m_t, 1);
    const auto cambio = [this] { m_listo = false; m_m->poner({}, {}); estado(false, "Empieza por la vista previa: muestra los cambios sin mover nada."); };
    connect(m_carpeta, &QComboBox::currentIndexChanged, this, cambio);
    for (auto *x : {m_car, m_vac, m_man, m_eti}) connect(x, &QCheckBox::toggled, this, cambio);
    connect(m_ver, &QPushButton::clicked, this, [this] { m_listo = false; m_m->poner({}, {}); if (m_c->organizar(m_carpeta->currentText(), opciones(), false)) estado(true, "Leyendo las etiquetas…"); });
    connect(m_apl, &QPushButton::clicked, this, [this] {
        if (!preguntar(this, "Organizar la música", QString("Se moverán los archivos de «%1» como indica la vista previa.%2\n\nPodrás deshacerlo después. ¿Continuar?").arg(m_carpeta->currentText(), m_eti->isChecked() ? " También se corregirán las etiquetas dentro de los archivos." : ""), "Organizar")) return;
        if (m_c->organizar(m_carpeta->currentText(), opciones(), true)) estado(true, "Organizando…");
    });
    connect(m_des, &QPushButton::clicked, this, [this] { if (preguntar(this, "Deshacer", "Los archivos volverán al lugar que tenían antes de la última organización. ¿Continuar?", "Deshacer") && m_c->deshacerOrganizar()) estado(true, "Devolviendo los archivos…"); });
    connect(m_parar, &QPushButton::clicked, this, [this] { m_parar->setEnabled(false); m_est->setText("Deteniendo al terminar el archivo en curso…"); m_c->organizador.cancelar(); });
    auto *o = &c->organizador;
    connect(o, &Organizador::avance, this, [this](const QString &t) { if (m_parar->isEnabled()) m_est->setText(t); });
    connect(o, &Organizador::simulado, this, [this](const PlanOrganizar &p) {
        m_m->poner(p.filas, m_carpeta->currentText());
        m_listo = p.porMover > 0 || m_eti->isChecked();
        estado(false, p.porMover ? QString("%L1 archivos cambiarían de lugar. Se reconocen %L2 de %3%4").arg(p.porMover).arg(p.ordenadas).arg(cuantas(p.canciones), p.manuales ? QString("; %L1 quedarían para organización manual.").arg(p.manuales) : QString("."))
                                 : QString("Todo está en su sitio: %1 revisadas.").arg(cuantas(p.canciones)));
    });
    connect(o, &Organizador::aplicado, this, [this](const QVector<QPair<QString, QString>> &, const QString &t, bool bien) { m_listo = false; m_m->poner({}, {}); estado(false, t + "."); m_c->avisar(t, !bien); });
    connect(o, &Organizador::fallo, this, [this](const QString &e) { estado(false, e.isEmpty() ? QString("Detenido.") : e); if (!e.isEmpty()) m_c->avisar(e, true); });
    cambio();
    refrescar();
}
OpcionesOrganizar PaginaOrganizar::opciones() const { return {m_car->isChecked(), m_eti->isChecked(), m_man->isChecked(), m_vac->isChecked()}; }
void PaginaOrganizar::estado(bool t, const QString &s) {
    const bool hay = m_carpeta->count() > 0 && !Organizador::programa().isEmpty();
    m_barra->setVisible(t); m_parar->setVisible(t); m_parar->setEnabled(true);
    m_ver->setEnabled(!t && hay); m_apl->setEnabled(!t && hay && m_listo); m_des->setEnabled(!t && !Organizador::programa().isEmpty());
    for (QWidget *x : std::initializer_list<QWidget *>{m_carpeta, m_car, m_vac, m_man, m_eti}) x->setEnabled(!t);
    m_est->setText(Organizador::programa().isEmpty() ? "El organizador no está instalado: falta TagLib 2. Instálala y vuelve a ejecutar «instalar.sh»." : !hay ? "Primero agrega una carpeta de música en «Ajustes»." : s);
}
void PaginaOrganizar::refrescar() {
    protegido("Carpetas", [&] {
        const auto n = m_c->bib.carpetas();
        QStringList a;
        for (int i = 0; i < m_carpeta->count(); ++i) a << m_carpeta->itemText(i);
        if (a == n) return;
        const QString x = m_carpeta->currentText();
        m_carpeta->blockSignals(true); m_carpeta->clear(); m_carpeta->addItems(n); m_carpeta->setCurrentIndex(std::max(0, int(n.indexOf(x)))); m_carpeta->blockSignals(false);
        if (!m_c->organizador.ocupado()) { m_listo = false; estado(false, "Empieza por la vista previa: muestra los cambios sin mover nada."); }
    });
}
