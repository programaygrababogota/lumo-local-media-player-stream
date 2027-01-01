// SPDX-License-Identifier: GPL-3.0-or-later
#include "modelos.h"
#include "piel.h"
#include "registro.h"
#include <QDataStream>
#include <QIODevice>
#include <QMimeData>
#include <QPainter>
#include <QUrl>

const QSet<qint64> *ModeloPistas::repetidas = nullptr;
void ModeloPistas::setIds(const QVector<qint64> &ids) { beginResetModel(); m_ids = ids; m_paginas.clear(); endResetModel(); }
Pista ModeloPistas::pistaEn(int f) const {
    if (f < 0 || f >= m_ids.size()) return {};
    const int pg = f / TAM;
    QVector<Pista> *v = m_paginas.object(pg);
    if (!v) {
        v = new QVector<Pista>;
        protegido("Lectura de canciones", [&] { *v = m_b->pistas(m_ids.mid(pg * TAM, TAM)); });
        m_paginas.insert(pg, v);
    }
    return v->value(f % TAM);
}
static QString nombreFormatoVisible(const Pista &p) {
    QString f = p.formato.toUpper();
    if (p.formato == "vorbis") f = "Ogg Vorbis"; else if (p.formato == "opus") f = "Opus"; else if (p.formato == "wavpack") f = "WavPack"; else if (p.formato == "ape") f = "Monkey’s Audio"; else if (p.formato.startsWith("adpcm")) f = "Ondas comprimidas"; else if (p.formato == "pcm") f = "Sin comprimir";
    if (p.canales > 2) f += p.canales == 6 ? " 5.1" : p.canales == 8 ? " 7.1" : QString(" · %1 canales").arg(p.canales);
    return f;
}
QVariant ModeloPistas::data(const QModelIndex &i, int rol) const {
    if (!i.isValid()) return {};
    if (rol == Qt::TextAlignmentRole) return QVariant(Qt::AlignVCenter | (i.column() == Numero || i.column() == Duracion ? Qt::AlignRight : Qt::AlignLeft));
    const bool suena = m_sonando && m_ids[i.row()] == m_sonando;
    if (rol == Qt::FontRole && suena) { QFont f; f.setBold(true); return f; }
    if (rol == Qt::ForegroundRole && suena) return piel().texto.lightness() > 150 ? piel().acento2 : piel().acento;
    const bool rep = i.column() == Titulo && repetidas && repetidas->contains(m_ids[i.row()]);
    if (rol == Qt::DecorationRole && rep) return icono(Icono::Duplicados, QColor("#f0902a"), 14);
    if (rol != Qt::DisplayRole && rol != Qt::ToolTipRole) return {};
    const Pista p = pistaEn(i.row());
    if (rol == Qt::ToolTipRole) return i.column() == Titulo ? (rep ? "Posible duplicado: compáralo en «Duplicados»\n" : "") + p.ruta : i.column() == Artista && !p.colaboradores.isEmpty() ? QVariant(artistaCompleto(p)) : QVariant();
    switch (i.column()) {
    case Numero: return p.numero ? QString::number(p.numero) : QString();
    case Titulo: return p.id ? p.titulo : QString("(ya no está en la biblioteca)");
    case Artista: return p.artista;
    case Album: return p.album;
    case Duracion: return p.id ? duracionTexto(p.duracionMs) : QString();
    case Anio: return p.anio ? QString::number(p.anio) : QString();
    case Formato: return nombreFormatoVisible(p);
    }
    return {};
}
QVariant ModeloPistas::headerData(int s, Qt::Orientation o, int rol) const {
    static const char *n[] = {"N.º", "Título", "Artista", "Álbum", "Duración", "Año", "Formato", ""};
    if (o == Qt::Horizontal && rol == Qt::DisplayRole && s < Columnas) return QString::fromUtf8(n[s]);
    if (o == Qt::Horizontal && rol == Qt::TextAlignmentRole) return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
    return {};
}
static QVector<int> filasDe(const QModelIndexList &l) {
    QSet<int> s;
    for (const auto &i : l) s.insert(i.row());
    QVector<int> v(s.begin(), s.end());
    std::sort(v.begin(), v.end());
    return v;
}
QMimeData *ModeloPistas::mimeData(const QModelIndexList &l) const {
    auto *m = new QMimeData;
    QVector<qint64> ids;
    for (int f : filasDe(l)) ids << m_ids[f];
    QByteArray b; QDataStream d(&b, QIODevice::WriteOnly); d << ids;
    m->setData("application/x-lumo-pistas", b);
    return m;
}

// ---------------------------------------------------------------- cola

void Cola::reemplazar(const QVector<qint64> &ids, int actual) {
    beginResetModel();
    m_ids = ids; m_paginas.clear(); m_fallidas.clear();
    m_fichas.clear(); m_fichas.reserve(ids.size());
    for (qsizetype i = 0; i < ids.size(); ++i) m_fichas << m_proxima++;
    m_actual = m_fichas.value(actual);
    m_sonando = m_ids.value(actual);
    endResetModel();
    barajar();
    emit ordenCambiado();
}
void Cola::insertar(int donde, const QVector<qint64> &ids) {
    if (ids.isEmpty()) return;
    donde = std::clamp(donde, 0, int(m_ids.size()));
    beginInsertRows({}, donde, donde + int(ids.size()) - 1);
    m_paginas.clear();
    m_ids.insert(donde, ids.size(), 0);
    m_fichas.insert(donde, ids.size(), 0);
    const auto pos = m_orden.indexOf(m_actual) + 1;
    for (qsizetype i = 0; i < ids.size(); ++i) {
        m_ids[donde + i] = ids[i];
        m_fichas[donde + i] = m_proxima++;
        if (m_aleatorio) m_orden.insert(pos + qsizetype(m_azar() % size_t(m_orden.size() - pos + 1)), m_fichas[donde + i]);
    }
    endInsertRows();
    emit ordenCambiado();
}
void Cola::despues(const QVector<qint64> &ids) {
    const int a = actual() + 1;
    const qint64 primera = m_proxima;
    const bool al = m_aleatorio;
    m_aleatorio = false;
    insertar(a, ids);
    m_aleatorio = al;
    if (al) { const auto pos = m_orden.indexOf(m_actual) + 1; for (qsizetype i = 0; i < ids.size(); ++i) m_orden.insert(pos + i, primera + i); emit ordenCambiado(); }
}
void Cola::quitar(QVector<int> f) {
    std::sort(f.begin(), f.end(), std::greater<>());
    // Por bloques contiguos, de abajo arriba
    for (qsizetype i = 0; i < f.size();) {
        qsizetype j = i;
        while (j + 1 < f.size() && f[j + 1] == f[j] - 1) ++j;
        const int a = f[j], n = int(j - i) + 1;
        if (a >= 0 && a + n <= m_ids.size()) {
            beginRemoveRows({}, a, a + n - 1);
            for (int k = a; k < a + n; ++k) m_orden.removeOne(m_fichas[k]);
            m_paginas.clear(); m_ids.remove(a, n); m_fichas.remove(a, n);
            endRemoveRows();
        }
        i = j + 1;
    }
    emit ordenCambiado();
}
void Cola::cambiarIds(const QHash<qint64, qint64> &n) {
    if (n.isEmpty()) return;
    for (qint64 &id : m_ids) id = n.value(id, id);
    m_sonando = n.value(m_sonando, m_sonando);
    olvidar();
}
void Cola::vaciar() { reemplazar({}, -1); }
void Cola::revolver() {
    if (m_ids.size() < 2) return;
    beginResetModel();
    for (size_t i = size_t(m_ids.size()) - 1; i > 0; --i) { const auto j = qsizetype(m_azar() % (i + 1)); std::swap(m_ids[qsizetype(i)], m_ids[j]); std::swap(m_fichas[qsizetype(i)], m_fichas[j]); }
    m_paginas.clear();
    endResetModel();
    emit ordenCambiado();
}
void Cola::setActual(qint64 fi) {
    m_actual = fi;
    m_sonando = m_ids.value(filaDe(fi));
    refrescar();
}
void Cola::barajar() {
    m_orden.clear();
    if (!m_aleatorio) return;
    m_orden = m_fichas;
    std::shuffle(m_orden.begin(), m_orden.end(), m_azar);
    if (const auto p = m_orden.indexOf(m_actual); p > 0) std::swap(m_orden[0], m_orden[p]);
}
void Cola::setAleatorio(bool a) { if (a == m_aleatorio) return; m_aleatorio = a; barajar(); emit ordenCambiado(); }
int Cola::siguiente(qint64 desde, bool automatico) const {
    if (m_ids.isEmpty()) return -1;
    const int f = filaDe(desde);
    if (automatico && m_rep == Una && f >= 0) return fallida(f) ? -1 : f;
    const auto &o = m_aleatorio ? m_orden : m_fichas;
    const qsizetype p = o.indexOf(desde), n = o.size();
    for (qsizetype k = 1; k <= n; ++k) { // se saltan las que ya fallaron
        const qsizetype q = p + k;
        if (q >= n && m_rep == Nada) return -1;
        const qint64 fi = o[q % n];
        if (!m_fallidas.contains(fi)) return filaDe(fi);
    }
    return -1;
}
int Cola::anterior() const {
    const auto &o = m_aleatorio ? m_orden : m_fichas;
    const qsizetype p = o.indexOf(m_actual), n = o.size();
    if (n == 0) return -1;
    if (p > 0) return filaDe(o[p - 1]);
    return m_rep == Todo ? filaDe(o[n - 1]) : p == 0 ? filaDe(o[0]) : 0;
}
qint64 Cola::duracionTotal() const {
    if (m_ids.size() > 3000) return 0; // en colas enormes no vale la pena sumarla
    qint64 s = 0;
    protegido("Duración de la cola", [&] { for (const auto &p : m_b->pistas(m_ids)) s += p.duracionMs; });
    return s;
}
QMimeData *Cola::mimeData(const QModelIndexList &l) const {
    QMimeData *m = ModeloPistas::mimeData(l);
    QByteArray b; QDataStream d(&b, QIODevice::WriteOnly); d << filasDe(l);
    m->setData("application/x-lumo-filas", b);
    return m;
}
bool Cola::canDropMimeData(const QMimeData *d, Qt::DropAction, int, int, const QModelIndex &) const { return d->hasFormat("application/x-lumo-pistas") || d->hasUrls(); }
bool Cola::dropMimeData(const QMimeData *d, Qt::DropAction, int fila, int, const QModelIndex &p) {
    const int donde = fila >= 0 ? fila : p.isValid() ? p.row() : int(m_ids.size());
    if (d->hasFormat("application/x-lumo-filas")) {
        QVector<int> f; QDataStream s(d->data("application/x-lumo-filas")); s >> f;
        mover(f, donde);
        return false; // ya se movieron: la vista no debe borrar nada
    }
    if (d->hasFormat("application/x-lumo-pistas")) {
        QVector<qint64> ids; QDataStream s(d->data("application/x-lumo-pistas")); s >> ids;
        insertar(donde, ids);
        return true;
    }
    QStringList r;
    for (const QUrl &u : d->urls()) if (u.isLocalFile()) r << u.toLocalFile();
    if (!r.isEmpty()) emit archivosSoltados(r, donde);
    return !r.isEmpty();
}
void Cola::mover(QVector<int> f, int donde) {
    std::sort(f.begin(), f.end());
    QVector<qint64> ids, fi;
    for (int x : f) if (x >= 0 && x < m_ids.size()) { ids << m_ids[x]; fi << m_fichas[x]; }
    if (ids.isEmpty()) return;
    beginResetModel();
    int d = donde;
    for (auto i = f.crbegin(); i != f.crend(); ++i) if (*i >= 0 && *i < m_ids.size()) { m_ids.removeAt(*i); m_fichas.removeAt(*i); if (*i < donde) --d; }
    d = std::clamp(d, 0, int(m_ids.size()));
    for (qsizetype k = 0; k < ids.size(); ++k) { m_ids.insert(d + k, ids[k]); m_fichas.insert(d + k, fi[k]); }
    m_paginas.clear();
    endResetModel();
    emit ordenCambiado();
}

QVariant ModeloGrupos::data(const QModelIndex &i, int rol) const {
    if (!i.isValid() || i.row() >= m_g.size()) return {};
    const Grupo &g = m_g[i.row()];
    if (rol == Qt::DisplayRole) return g.nombre;
    if (rol == Qt::UserRole) return g.detalle;
    if (rol == Qt::UserRole + 1) return g.ejemplo;
    if (rol == Qt::UserRole + 2) return m_rep && m_rep(g);
    if (rol == Qt::UserRole + 5) return g.cantidad;
    if (rol == Qt::UserRole + 3) return QVariant::fromValue(g.otros);
    if (rol == Qt::UserRole + 4) return (g.otros.isEmpty() && g.id > 0 ? QString("%1 · ").arg(g.id) : QString()) + (g.otros.isEmpty() ? QString("%L1 %2").arg(g.cantidad).arg(g.cantidad == 1 ? "canción" : "canciones") : QString());
    if (rol == Qt::ToolTipRole) return g.nombre + "\n" + g.detalle + (m_rep && m_rep(g) ? "\nPosible duplicado: compáralo en «Duplicados»" : "");
    return {};
}

// ---------------------------------------------------------------- carátulas

CargadorCaratulas::CargadorCaratulas(Biblioteca *b, QObject *p) : QObject(p), m_b(b) { m_hilos.setMaxThreadCount(2); }
CargadorCaratulas::~CargadorCaratulas() { m_hilos.clear(); m_hilos.waitForDone(); }
QPixmap *CargadorCaratulas::pedir(qint64 id) {
    if (QPixmap *p = m_cache.object(id)) return p;
    if (m_pedidas.contains(id) || !id) return nullptr;
    m_pedidas.insert(id);
    Pista t;
    protegido("Carátula", [&] { t = m_b->pista(id); });
    m_hilos.start([this, t, id, ep = m_epoca] {
        QImage im;
        protegido("Carátula", [&] { if (t.id) im = Caratulas::cargar(t, 260); });
        QMetaObject::invokeMethod(this, [this, im, id, ep] { m_pedidas.remove(id); if (ep != m_epoca) { emit lista(id); return; } m_cache.insert(id, new QPixmap(im.isNull() ? QPixmap() : QPixmap::fromImage(im))); emit lista(id); }, Qt::QueuedConnection);
    });
    return nullptr;
}

void CargadorCaratulas::olvidar(const QVector<qint64> &v) {
    ++m_epoca;
    for (qint64 id : v) m_cache.remove(id);
    if (!v.isEmpty()) emit lista(v[0]); // las vistas se redibujan y la piden de nuevo
}

// ---------------------------------------------------------------- dibujo de filas

void pintarSeleccion(QPainter *p, const QRectF &r, bool sel, bool encima) {
    if (!sel && !encima) return;
    const Piel &k = piel();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (sel) {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, mezclar(k.acento, Qt::white, 0.3)); g.setColorAt(0.5, k.acento); g.setColorAt(0.51, mezclar(k.acento, Qt::black, 0.25)); g.setColorAt(1, k.acento);
        p->setPen(Qt::NoPen); p->setBrush(g);
    } else { QColor c = k.acento; c.setAlphaF(0.22f); p->setPen(Qt::NoPen); p->setBrush(c); }
    p->drawRoundedRect(r.adjusted(2, 1, -2, -1), 6, 6);
    p->restore();
}
static void dosLineas(QPainter *p, const QRectF &r, const QString &a, const QString &b, const QColor &ca, const QColor &cb, bool negrita) {
    QFont f = p->font(); f.setBold(negrita); p->setFont(f); p->setPen(ca);
    p->drawText(QRectF(r.left(), r.top(), r.width(), r.height() / 2), Qt::AlignLeft | Qt::AlignBottom, QFontMetricsF(f).elidedText(a, Qt::ElideRight, r.width()));
    f.setBold(false); f.setPixelSize(10); p->setFont(f); p->setPen(cb);
    p->drawText(QRectF(r.left(), r.top() + r.height() / 2 + 1, r.width(), r.height() / 2), Qt::AlignLeft | Qt::AlignTop, QFontMetricsF(f).elidedText(b, Qt::ElideRight, r.width()));
}
void DelegadoCola::paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const {
    const auto *c = qobject_cast<const Cola *>(i.model());
    if (!c) return;
    const Piel &k = piel();
    const Pista t = c->pistaEn(i.row());
    const bool sel = o.state & QStyle::State_Selected, suena = i.row() == c->actual(), mal = c->fallida(i.row());
    p->save();
    p->setFont(o.font);
    pintarSeleccion(p, o.rect, sel, o.state & QStyle::State_MouseOver);
    const QRectF r = QRectF(o.rect).adjusted(6, 2, -8, -2);
    const QColor ac = k.texto.lightness() > 150 ? k.acento2 : k.acento, c1 = sel ? QColor(Qt::white) : mal ? QColor("#ff7a6b") : suena ? ac : k.texto, c2 = sel ? QColor(255, 255, 255, 200) : k.tenue;
    const QRectF n(r.left(), r.top(), 24, r.height());
    if (suena) pintarIcono(*p, Icono::Reproducir, QRectF(n.center().x() - 7, n.center().y() - 7, 14, 14), c1);
    else { p->setPen(c2); QFont f = o.font; f.setPixelSize(10); p->setFont(f); p->drawText(n, Qt::AlignCenter, QString::number(i.row() + 1)); p->setFont(o.font); }
    const QString d = duracionTexto(t.duracionMs);
    p->setPen(c2);
    p->drawText(r, Qt::AlignRight | Qt::AlignVCenter, d);
    dosLineas(p, r.adjusted(28, 0, -QFontMetricsF(o.font).horizontalAdvance(d) - 8, 0), t.id ? t.titulo : "(no disponible)", mal ? "No se pudo reproducir" : artistaCompleto(t), c1, c2, suena);
    p->restore();
}
void DelegadoGrupo::paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const {
    const Piel &k = piel();
    const bool sel = o.state & QStyle::State_Selected;
    p->save();
    p->setFont(o.font);
    pintarSeleccion(p, o.rect, sel, o.state & QStyle::State_MouseOver);
    const bool rep = i.data(Qt::UserRole + 2).toBool();
    if (rep) pintarIcono(*p, Icono::Duplicados, QRectF(o.rect.right() - 24, o.rect.center().y() - 7, 15, 15), sel ? QColor(Qt::white) : QColor("#f0902a"));
    dosLineas(p, QRectF(o.rect).adjusted(12, 2, rep ? -28 : -8, -2), i.data().toString(), i.data(Qt::UserRole).toString(), sel ? QColor(Qt::white) : k.texto, sel ? QColor(255, 255, 255, 200) : k.tenue, false);
    p->restore();
}
void pintarCaratula(QPainter &p, const QRectF &r, const QPixmap *m) {
    const Piel &k = piel();
    p.save();
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.setPen(Qt::NoPen);
    for (int i = 4; i > 0; --i) { p.setBrush(QColor(0, 0, 0, 22)); p.drawRoundedRect(r.adjusted(-i + 1, -i + 3, i + 1, i + 3), 5, 5); }
    QPainterPath c; c.addRoundedRect(r, 4, 4);
    p.setClipPath(c, Qt::IntersectClip);
    if (m && !m->isNull()) p.drawPixmap(r, *m, QRectF(m->rect()));
    else {
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0, mezclar(k.medio, Qt::white, 0.25)); g.setColorAt(1, mezclar(k.bajo, Qt::black, 0.2));
        p.fillRect(r, g);
        const double l = r.width() * 0.5;
        pintarIcono(p, Icono::Album, QRectF(r.center().x() - l / 2, r.center().y() - l / 2, l, l), QColor(255, 255, 255, 120));
    }
    // Lomo y brillo diagonal del estuche
    p.fillRect(QRectF(r.left(), r.top(), r.width() * 0.035, r.height()), QColor(0, 0, 0, 70));
    p.fillRect(QRectF(r.left() + r.width() * 0.035, r.top(), 1, r.height()), QColor(255, 255, 255, 90));
    QPainterPath v; v.moveTo(r.topLeft()); v.lineTo(r.right(), r.top()); v.lineTo(r.right(), r.top() + r.height() * 0.12); v.quadTo(r.center().x(), r.top() + r.height() * 0.35, r.left(), r.top() + r.height() * 0.62); v.closeSubpath();
    QLinearGradient b(r.topLeft(), r.bottomLeft()); b.setColorAt(0, QColor(255, 255, 255, 85)); b.setColorAt(0.7, QColor(255, 255, 255, 8));
    p.fillPath(v, b);
    p.setPen(QPen(QColor(255, 255, 255, 70), 1)); p.setBrush(Qt::NoBrush); p.drawPath(c);
    p.restore();
}
// Un artista se muestra como una pila con sus álbumes; adelante va el primero que tenga carátula.
void pintarPila(QPainter &p, const QRectF &r, CargadorCaratulas *c, const QVector<qint64> &otros, qint64 ejemplo) {
    if (otros.size() < 2) { pintarCaratula(p, r, c->pedir(otros.isEmpty() ? ejemplo : otros[0])); return; }
    QVector<qint64> v;
    QVector<qint64> sin;
    for (qint64 id : otros) { const QPixmap *x = c->pedir(id); (x && x->isNull() ? sin : v) << id; }
    v += sin;
    const int n = int(std::min<qsizetype>(3, v.size()));
    const double paso = r.width() * 0.085, lado = r.width() - paso * (n - 1);
    for (int k = n - 1; k >= 0; --k) {
        const QRectF q(r.left() + paso * k, r.top() + paso * (n - 1 - k), lado, lado);
        pintarCaratula(p, q, c->pedir(v[k]));
        if (k) p.fillRect(q, QColor(0, 0, 0, 40 * k));
    }
}
void DelegadoAlbum::paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const {
    const Piel &k = piel();
    const bool sel = o.state & QStyle::State_Selected, rep = i.data(Qt::UserRole + 2).toBool();
    const auto otros = i.data(Qt::UserRole + 3).value<QVector<qint64>>();
    const qint64 ej = i.data(Qt::UserRole + 1).toLongLong();
    const QColor c1 = sel ? QColor(Qt::white) : k.texto, c2 = sel ? QColor(255, 255, 255, 200) : k.tenue;
    p->save();
    p->setFont(o.font);
    pintarSeleccion(p, o.rect, sel, o.state & QStyle::State_MouseOver);
    if (m_lista) {
        pintarPila(*p, QRectF(o.rect.left() + 10, o.rect.top() + 5, 40, 40), m_c, otros, ej);
        const QString d = i.data(Qt::UserRole + 4).toString();
        const double a = d.isEmpty() ? 0 : QFontMetricsF(o.font).horizontalAdvance(d) + 14;
        const QRectF r = QRectF(o.rect).adjusted(62, 6, -14, -6);
        p->setPen(c2); p->drawText(r, Qt::AlignRight | Qt::AlignVCenter, d);
        if (rep) pintarIcono(*p, Icono::Duplicados, QRectF(r.right() - a - 18, r.center().y() - 8, 16, 16), sel ? QColor(Qt::white) : QColor("#f0902a"));
        dosLineas(p, r.adjusted(0, 0, -a - (rep ? 24 : 0), 0), i.data().toString(), i.data(Qt::UserRole).toString(), c1, c2, true);
        p->restore();
        return;
    }
    const QRectF r(o.rect.left() + (o.rect.width() - m_lado) / 2.0, o.rect.top() + 10, m_lado, m_lado);
    pintarPila(*p, r, m_c, otros, ej);
    if (rep) {
        // Etiqueta en la esquina de la carátula
        const QRectF e(r.right() - 66, r.top() + 6, 72, 18);
        pintarPildora(*p, e, 9, QColor("#f0902a"), 0, false);
        QFont f = o.font; f.setPixelSize(10); f.setBold(true); p->setFont(f); p->setPen(Qt::white); p->drawText(e, Qt::AlignCenter, "Repetido"); p->setFont(o.font);
    }
    dosLineas(p, QRectF(o.rect.left() + 10, r.bottom() + 9, o.rect.width() - 20, 34), i.data().toString(), i.data(Qt::UserRole).toString(), c1, c2, true);
    p->restore();
}
void DelegadoPuesto::paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const {
    const Piel &k = piel();
    const bool sel = o.state & QStyle::State_Selected;
    const QColor c1 = sel ? QColor(Qt::white) : k.texto, c2 = sel ? QColor(255, 255, 255, 200) : k.tenue;
    p->save();
    p->setFont(o.font); p->setRenderHint(QPainter::Antialiasing);
    pintarSeleccion(p, o.rect, sel, o.state & QStyle::State_MouseOver);
    const QRectF r(o.rect);
    QFont f = o.font; f.setPixelSize(i.row() < 3 ? 20 : 15); f.setBold(true); p->setFont(f);
    p->setPen(i.row() < 3 && !sel ? (k.texto.lightness() > 150 ? k.acento2 : k.acento) : c2);
    p->drawText(QRectF(r.left() + 4, r.top(), 40, r.height()), Qt::AlignCenter, QString::number(i.row() + 1));
    p->setFont(o.font);
    pintarPila(*p, QRectF(r.left() + 48, r.top() + 6, 42, 42), m_c, i.data(Qt::UserRole + 3).value<QVector<qint64>>(), i.data(Qt::UserRole + 1).toLongLong());
    const int n = i.data(Qt::UserRole + 5).toInt();
    const double barra = r.width() > 460 ? std::min(190.0, r.width() * 0.28) : 0, veces = 74;
    dosLineas(p, QRectF(r.left() + 104, r.top() + 8, r.width() - 104 - barra - veces - 22, r.height() - 16), i.data().toString(), i.data(Qt::UserRole).toString(), c1, c2, true);
    if (barra > 0) {
        const QRectF b(r.right() - veces - barra - 10, r.center().y() - 6, barra, 12);
        pintarHueco(*p, b, 6, k.ledFondo);
        QRectF l = b.adjusted(1.5, 1.5, -1.5, -1.5); l.setWidth(std::max(9.0, l.width() * n / m_mayor));
        pintarPildora(*p, l, 4.5, k.acento, 0.2, false);
    }
    p->setPen(c2); p->drawText(QRectF(r.right() - veces - 4, r.top(), veces - 6, r.height()), Qt::AlignRight | Qt::AlignVCenter, QString("%L1 %2").arg(n).arg(n == 1 ? "vez" : "veces"));
    p->restore();
}
