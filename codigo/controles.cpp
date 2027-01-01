// SPDX-License-Identifier: GPL-3.0-or-later
#include "controles.h"
#include "biblioteca.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <cmath>

// ---------------------------------------------------------------- botones

template <class T> static void prepararAnimacion(T *w, QVariantAnimation &a, double &b) {
    a.setDuration(170);
    QObject::connect(&a, &QVariantAnimation::valueChanged, w, [w, &b](const QVariant &v) { b = v.toDouble(); w->update(); });
}
static void lanzar(QVariantAnimation &a, double de, double hasta) { a.stop(); a.setStartValue(de); a.setEndValue(hasta); a.start(); }

BotonVidrio::BotonVidrio(Icono i, Forma f, const QString &n, QWidget *p) : QAbstractButton(p), m_icono(i), m_forma(f) {
    setToolTip(n); setAccessibleName(n);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    prepararAnimacion(this, m_anim, m_brillo);
}
void BotonVidrio::animar(double a) { lanzar(m_anim, m_brillo, a); }
void BotonVidrio::enterEvent(QEnterEvent *) { animar(1); }
void BotonVidrio::leaveEvent(QEvent *) { animar(0); }
void BotonVidrio::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const Piel &k = piel();
    const QRectF r = rect();
    const double br = std::max(m_brillo, hasFocus() ? 0.6 : 0.0);
    const bool activo = isChecked() || m_acento;
    if (m_forma == Esfera) {
        const double m = r.width() * 0.12;
        const QRectF e = r.adjusted(m, m, -m, -m);
        pintarEsfera(p, e, m_acento ? k.acento : mezclar(k.medio, k.acento, 0.25), br, isDown());
        const double l = e.width() * 0.46;
        QRectF q(0, 0, l, l); q.moveCenter(e.center() + QPointF(0, isDown() ? 1 : 0));
        pintarIcono(p, m_icono, q.translated(0, 1.2), QColor(0, 0, 0, 110));
        pintarIcono(p, m_icono, q, Qt::white);
    } else {
        const bool claro = k.medio.lightness() > 150;
        if (m_forma == Pildora) pintarPildora(p, r.adjusted(1, 1, -1, -1), std::min(r.width(), r.height()) / 2 - 1, activo ? k.acento : mezclar(k.medio, k.bajo, claro ? 0.15 : 0.4), br, isDown() || isChecked());
        else if (br > 0) { p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); QColor c = k.acento2; c.setAlphaF(float(0.35 * br)); p.setBrush(c); p.drawRoundedRect(r, 6, 6); }
        const double l = std::min(r.width(), r.height()) * (m_forma == Pildora ? 0.6 : 0.72);
        QRectF q(0, 0, l, l); q.moveCenter(r.center());
        const QColor c = m_forma == Pildora ? (activo ? QColor(Qt::white) : claro ? QColor("#262d38") : QColor(255, 255, 255, 215)) : (activo ? k.acento2 : k.rotulo);
        pintarIcono(p, m_icono, q, isEnabled() ? c : k.tenue);
    }
}

BotonSeccion::BotonSeccion(Icono i, const QString &t, QWidget *p) : QAbstractButton(p), m_icono(i) {
    setText(t); setCheckable(true); setAutoExclusive(true);
    setCursor(Qt::PointingHandCursor); setFocusPolicy(Qt::TabFocus);
    prepararAnimacion(this, m_anim, m_brillo);
}
void BotonSeccion::animar(double a) { lanzar(m_anim, m_brillo, a); }
void BotonSeccion::enterEvent(QEnterEvent *) { animar(1); }
void BotonSeccion::leaveEvent(QEvent *) { animar(0); }
void BotonSeccion::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Piel &k = piel();
    const QRectF r = QRectF(rect()).adjusted(2, 1, isChecked() ? 0 : -4, -1);
    const double br = std::max(m_brillo, hasFocus() ? 0.5 : 0.0);
    QColor c = k.rotulo;
    if (isChecked()) {
        // La sección activa se une al panel, como una pestaña
        QPainterPath f; f.moveTo(r.right(), r.top()); f.lineTo(r.left() + 13, r.top()); f.quadTo(r.left(), r.top(), r.left(), r.center().y()); f.quadTo(r.left(), r.bottom(), r.left() + 13, r.bottom()); f.lineTo(r.right(), r.bottom()); f.closeSubpath();
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, mezclar(k.acento, Qt::white, 0.55)); g.setColorAt(0.48, k.acento); g.setColorAt(0.5, mezclar(k.acento, Qt::black, 0.28)); g.setColorAt(1, mezclar(k.acento, k.acento2, 0.35));
        p.fillPath(f, g); p.setPen(QPen(k.borde, 1)); p.drawPath(f);
        c = Qt::white;
    } else if (br > 0) {
        QColor h = mezclar(k.acento, Qt::white, 0.4); h.setAlphaF(float(0.45 * br));
        p.setPen(Qt::NoPen); p.setBrush(h); p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    }
    const QRectF q(r.left() + 11, r.center().y() - 9, 18, 18);
    const bool sombra = c.lightness() > 150;
    if (sombra) pintarIcono(p, m_icono, q.translated(0, 1), QColor(0, 0, 0, 120));
    pintarIcono(p, m_icono, q, c);
    QFont f = font(); f.setBold(isChecked());
    while (f.pixelSize() > 9 && QFontMetricsF(f).horizontalAdvance(text()) > r.right() - q.right() - 12) f.setPixelSize(f.pixelSize() - 1);
    p.setFont(f);
    const QRectF t = r.adjusted(37, 0, -4, 0);
    if (sombra) { p.setPen(QColor(0, 0, 0, 130)); p.drawText(t.translated(0, 1), Qt::AlignVCenter | Qt::AlignLeft, text()); }
    p.setPen(c); p.drawText(t, Qt::AlignVCenter | Qt::AlignLeft, text());
    if (m_cuenta) {
        const QString n = m_cuenta > 999 ? "999+" : QString::number(m_cuenta);
        f.setPixelSize(10); f.setBold(true); p.setFont(f);
        const double a = std::max(18.0, QFontMetricsF(f).horizontalAdvance(n) + 9);
        const QRectF e(r.right() - a - (isChecked() ? 5 : 1), r.center().y() - 8, a, 16);
        p.setPen(QPen(QColor(0, 0, 0, 90), 1)); p.setBrush(QColor("#e07818")); p.drawRoundedRect(e, 8, 8);
        p.setPen(Qt::white); p.drawText(e, Qt::AlignCenter, n);
    }
}

// ---------------------------------------------------------------- deslizadores

Deslizador::Deslizador(Tipo t, const QString &n, QWidget *p) : QWidget(p), m_tipo(t) {
    setAccessibleName(n);
    setFocusPolicy(Qt::TabFocus);
    setCursor(Qt::PointingHandCursor);
}
void Deslizador::setValor(double v) {
    v = std::clamp(v, m_min, m_max);
    if (m_arrastra || v == m_valor) return;
    // Solo se repinta si el movimiento se alcanza a ver.
    const double px = (m_tipo == Banda ? height() : width()) / (m_max - m_min);
    const bool visible = std::abs(v - m_valor) * px > 0.3;
    if (visible || v == m_min || v == m_max) { m_valor = v; update(); }
}
double Deslizador::desdePunto(const QPointF &p) const {
    const double f = m_tipo == Banda ? 1 - (p.y() - 9) / std::max(1, height() - 18) : (p.x() - 9) / std::max(1, width() - 18);
    return m_min + std::clamp(f, 0.0, 1.0) * (m_max - m_min);
}
void Deslizador::fijar(double v, bool fin) {
    m_valor = std::clamp(v, m_min, m_max);
    if (m_tipo == Banda && std::abs(m_valor) < 0.35) m_valor = 0; // se detiene en el centro
    if (m_texto) QToolTip::showText(mapToGlobal(QPoint(width() / 2, m_tipo == Banda ? 0 : -34)), m_texto(m_valor), this);
    update();
    emit cambiado(m_valor);
    if (fin) emit soltado(m_valor);
}
void Deslizador::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton && isEnabled()) { m_arrastra = true; fijar(desdePunto(e->position()), false); } }
void Deslizador::mouseMoveEvent(QMouseEvent *e) {
    if (m_arrastra) fijar(desdePunto(e->position()), false);
}
void Deslizador::mouseReleaseEvent(QMouseEvent *e) { if (m_arrastra) { m_arrastra = false; fijar(desdePunto(e->position()), true); } }
void Deslizador::mouseDoubleClickEvent(QMouseEvent *e) { if (m_tipo == Banda) { m_arrastra = false; fijar(0, true); } else mousePressEvent(e); }
void Deslizador::wheelEvent(QWheelEvent *e) { if (!isEnabled()) return; const int d = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x(); fijar(m_valor + d / 120.0 * m_paso, true); e->accept(); }
void Deslizador::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Up || e->key() == Qt::Key_Right) fijar(m_valor + m_paso, true);
    else if (e->key() == Qt::Key_Down || e->key() == Qt::Key_Left) fijar(m_valor - m_paso, true);
    else QWidget::keyPressEvent(e);
}
void Deslizador::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Piel &k = piel();
    const double f = (m_valor - m_min) / (m_max - m_min), br = (m_encima || m_arrastra || hasFocus()) && isEnabled() ? 1 : 0;
    QLinearGradient luz;
    luz.setColorAt(0, mezclar(k.acento2, Qt::white, 0.5)); luz.setColorAt(0.5, k.acento2); luz.setColorAt(1, k.acento);
    if (m_tipo == Banda) {
        const double x = width() / 2.0, y0 = 9, y1 = height() - 9, y = y1 - f * (y1 - y0), c = (y0 + y1) / 2;
        for (int i = 0; i <= 8; ++i) { p.setPen(QPen(mezclar(k.panel, k.texto, i % 4 ? 0.18 : 0.4), 1)); const double q = y0 + i * (y1 - y0) / 8; p.drawLine(QPointF(x - 11, q), QPointF(x - 6, q)); p.drawLine(QPointF(x + 6, q), QPointF(x + 11, q)); }
        pintarHueco(p, QRectF(x - 3, y0 - 3, 6, y1 - y0 + 6), 3, k.ledFondo);
        if (isEnabled()) { luz.setStart(0, std::min(y, c)); luz.setFinalStop(0, std::max(y, c)); p.setPen(Qt::NoPen); p.setBrush(k.led); p.drawRoundedRect(QRectF(x - 1.5, std::min(y, c), 3, std::abs(y - c)), 1.5, 1.5); }
        pintarPildora(p, QRectF(x - 11, y - 6.5, 22, 13), 5, k.medio, br, false);
        p.setPen(QPen(isEnabled() ? k.led : k.tenue, 1.6)); p.drawLine(QPointF(x - 5, y), QPointF(x + 5, y));
        return;
    }
    const double x0 = 9, x1 = width() - 9, x = x0 + f * (x1 - x0), cy = height() / 2.0;
    if (m_tipo == Volumen) { // cuña que crece con el volumen
        const auto cuna = [&](double hasta) { const double h1 = 2, h2 = 9, h = h1 + (h2 - h1) * (hasta - x0) / std::max(1.0, x1 - x0); QPainterPath q; q.moveTo(x0, cy + 6); q.lineTo(hasta, cy + 6); q.lineTo(hasta, cy + 6 - h * 1.35); q.lineTo(x0, cy + 6 - h1); q.closeSubpath(); return q; };
        p.setPen(QPen(k.borde, 1)); p.setBrush(k.ledFondo); p.drawPath(cuna(x1));
        luz.setStart(x0, 0); luz.setFinalStop(x1, 0);
        p.setPen(Qt::NoPen); p.setBrush(k.led); QColor c = k.led; c.setAlphaF(0.9f); p.setBrush(c); p.drawPath(cuna(x));
        pintarPildora(p, QRectF(x - 5, cy - 9, 10, 18), 4, k.medio, br, m_arrastra);
        return;
    }
    pintarHueco(p, QRectF(x0 - 4, cy - 4, x1 - x0 + 8, 8), 4, k.ledFondo);
    if (f > 0) { luz.setStart(0, cy - 3); luz.setFinalStop(0, cy + 3); p.setPen(Qt::NoPen); p.setBrush(luz); p.drawRoundedRect(QRectF(x0 - 3, cy - 3, x - x0 + 3, 6), 3, 3); }
    if (isEnabled()) pintarEsfera(p, QRectF(x - 8, cy - 8, 16, 16), k.acento, br, false);
}

// ---------------------------------------------------------------- pantalla luminosa

void pintarDigitos(QPainter &p, const QString &t, const QRectF &r, const QColor &c) {
    static const int seg[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    const double h = r.height(), w = h * 0.54, g = h * 0.095;
    double x = r.left();
    QColor off = c; off.setAlphaF(0.09f);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.translate(0, r.top());
    p.shear(-0.09, 0);
    p.translate(h * 0.09, 0);
    for (const QChar ch : t) {
        if (ch == ':') { p.setBrush(c); p.drawEllipse(QPointF(x + g * 0.8, h * 0.3), g * 0.72, g * 0.72); p.drawEllipse(QPointF(x + g * 0.8, h * 0.7), g * 0.72, g * 0.72); x += g * 2.6; continue; }
        const int m = ch.isDigit() ? seg[ch.digitValue()] : ch == '-' ? 0x40 : 0;
        const auto horiz = [&](double y) { QPolygonF q; q << QPointF(x + g * 0.7, y) << QPointF(x + g * 1.2, y - g / 2) << QPointF(x + w - g * 1.2, y - g / 2) << QPointF(x + w - g * 0.7, y) << QPointF(x + w - g * 1.2, y + g / 2) << QPointF(x + g * 1.2, y + g / 2); return q; };
        const auto vert = [&](double xx, double a, double b) { QPolygonF q; q << QPointF(xx, a + g * 0.25) << QPointF(xx + g / 2, a + g * 0.75) << QPointF(xx + g / 2, b - g * 0.75) << QPointF(xx, b - g * 0.25) << QPointF(xx - g / 2, b - g * 0.75) << QPointF(xx - g / 2, a + g * 0.75); return q; };
        const double a = g / 2, b = h / 2, d = h - g / 2, l = x + g / 2, q = x + w - g / 2;
        const QPolygonF s[7] = {horiz(a), vert(q, a, b), vert(q, b, d), horiz(d), vert(l, b, d), vert(l, a, b), horiz(b)};
        for (int i = 0; i < 7; ++i) { p.setBrush(m >> i & 1 ? c : off); p.drawPolygon(s[i]); }
        x += w + g * 1.1;
    }
    p.restore();
}

PantallaLuminosa::PantallaLuminosa(QWidget *p) : QWidget(p) {
    setToolTip("Clic: tiempo transcurrido o restante");
    m_t.setInterval(40);
    connect(&m_t, &QTimer::timeout, this, [this] {
        m_desp += 1;
        if (m_desp > m_ancho + 40) m_desp = 0;
        update(QRect(0, 0, width(), height() / 2));
    });
}
void PantallaLuminosa::setTextos(const QString &t, const QString &d) { if (t == m_titulo && d == m_detalle) return; m_titulo = t; m_detalle = d; m_desp = 0; ajustar(); update(); }
void PantallaLuminosa::setTiempo(qint64 a, qint64 b) { if (a / 1000 == m_pos / 1000 && b == m_total) { m_pos = a; return; } m_pos = a; m_total = b; update(); }
void PantallaLuminosa::setMovimiento(bool m) { m_mueve = m; ajustar(); }
void PantallaLuminosa::ajustar() {
    QFont f = font(); f.setBold(true); f.setPixelSize(13);
    m_ancho = QFontMetrics(f).horizontalAdvance(m_titulo);
    const bool corre = m_mueve && isVisible() && m_ancho > width() - 24;
    if (corre && !m_t.isActive()) m_t.start();
    if (!corre) { m_t.stop(); if (m_ancho <= width() - 24) m_desp = 0; }
}
void PantallaLuminosa::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const Piel &k = piel();
    const QRectF r = rect();
    pintarHueco(p, r, 9, k.ledFondo);
    p.setRenderHint(QPainter::Antialiasing);
    QRadialGradient b(QPointF(r.center().x(), r.bottom()), r.width() * 0.6);
    QColor l = k.led; l.setAlphaF(0.13f); b.setColorAt(0, l); l.setAlpha(0); b.setColorAt(1, l);
    QPainterPath marco; marco.addRoundedRect(r.adjusted(1, 1, -1, -1), 8, 8);
    p.fillPath(marco, b);
    QFont f = font(); f.setBold(true); f.setPixelSize(13); p.setFont(f); p.setPen(k.led);
    p.save(); p.setClipRect(r.adjusted(10, 0, -10, 0));
    const double y = r.top() + 8;
    if (m_ancho > width() - 24) {
        p.drawText(QPointF(12 - m_desp, y + 11), m_titulo);
        p.drawText(QPointF(12 - m_desp + m_ancho + 40, y + 11), m_titulo);
    } else p.drawText(QPointF(12, y + 11), m_titulo);
    f.setBold(false); f.setPixelSize(11); p.setFont(f);
    QColor t = k.led; t.setAlphaF(0.72f); p.setPen(t);
    p.drawText(QRectF(12, y + 16, r.width() - 24, 15), Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(m_detalle, Qt::ElideRight, width() - 24));
    p.restore();
    const qint64 s = (m_restante && m_total > 0 ? std::max<qint64>(0, m_total - m_pos) : m_pos) / 1000;
    QString tx = s >= 3600 ? QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) : QString("%1:%2").arg(s / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    if (m_restante) tx.prepend('-');
    const double hd = std::min(24.0, r.height() * 0.32);
    pintarDigitos(p, tx, QRectF(12, r.bottom() - hd - 9, r.width(), hd), k.led);
    f.setPixelSize(10); p.setFont(f);
    QStringList lin = m_formato.split('\n'); // si no cabe, se omiten los últimos datos en vez de partir la línea
    while (QFontMetricsF(p.font()).horizontalAdvance(lin[0]) > r.width() * 0.58 - 12 && lin[0].contains(" · ")) lin[0].truncate(lin[0].lastIndexOf(" · "));
    p.drawText(QRectF(r.width() * 0.42, r.bottom() - hd - 9, r.width() * 0.58 - 12, hd), Qt::AlignRight | Qt::AlignBottom, lin.join('\n'));
    // Reflejo del vidrio
    QPainterPath v; v.moveTo(4, 4); v.lineTo(r.width() - 4, 4); v.quadTo(r.width() / 2, r.height() * 0.30, 4, r.height() * 0.42); v.closeSubpath();
    p.fillPath(v.intersected(marco), QColor(255, 255, 255, 16));
}

// ---------------------------------------------------------------- parlantes

PlanoParlantes::PlanoParlantes(Motor *m, QWidget *p) : QWidget(p), m_motor(m) {
    setMinimumSize(210, 210);
    m_t.setInterval(50);
    connect(&m_t, &QTimer::timeout, this, [this] {
        const auto n = m_motor->niveles();
        bool cambia = false;
        for (size_t i = 0; i < n.size(); ++i) { const float v = std::max(n[i], m_n[i] * 0.82f), w = v < 0.002f ? 0.f : v; cambia |= std::abs(w - m_n[i]) > 0.001f; m_n[i] = w; }
        if (cambia) update();
    });
}
void PlanoParlantes::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Piel &k = piel();
    pintarHueco(p, rect(), 10, k.ledFondo);
    const int can = m_prueba >= 0 ? 8 : m_motor->estado() == Motor::Detenido ? 0 : m_motor->canalesSalida();
    static const struct { double x, y; const char *n; } pos[8] = {{0.24, 0.17, "Frontal izquierdo"}, {0.76, 0.17, "Frontal derecho"}, {0.5, 0.12, "Central"}, {0.5, 0.33, "Subgrave"},
        {0.27, 0.80, "Trasero izquierdo"}, {0.73, 0.80, "Trasero derecho"}, {0.11, 0.53, "Lateral izquierdo"}, {0.89, 0.53, "Lateral derecho"}};
    const QPointF c(width() * 0.5, height() * 0.55);
    QColor a = k.led; a.setAlphaF(0.12f); p.setPen(QPen(a, 1)); p.setBrush(Qt::NoBrush);
    for (int i = 1; i <= 3; ++i) p.drawEllipse(c, width() * 0.13 * i, height() * 0.14 * i);
    // Oyente
    pintarEsfera(p, QRectF(c.x() - 11, c.y() - 11, 22, 22), k.acento, 0, false);
    QFont f = font(); f.setPixelSize(width() < 270 ? 9 : 10); p.setFont(f);
    for (int i = 0; i < 8; ++i) {
        const QPointF q(pos[i].x * width(), pos[i].y * height());
        const bool hay = i < can, prueba = m_prueba == i;
        const double n = prueba ? 1 : hay ? std::min(1.0, std::pow(double(m_n[size_t(i)]), 0.5)) : 0;
        if (n > 0.02) { QRadialGradient h(q, 32); QColor g = k.led; g.setAlphaF(float(0.55 * n)); h.setColorAt(0, g); g.setAlpha(0); h.setColorAt(1, g); p.setPen(Qt::NoPen); p.setBrush(h); p.drawEllipse(q, 32, 32); }
        pintarPildora(p, QRectF(q.x() - 9, q.y() - 13, 18, 26), 4, hay ? k.medio : mezclar(k.ledFondo, k.medio, 0.3), prueba, false);
        p.setPen(QPen(QColor(0, 0, 0, 150), 1)); p.setBrush(mezclar(QColor(20, 20, 24), k.led, n)); p.drawEllipse(QPointF(q.x(), q.y() + 4), 6, 6); p.drawEllipse(QPointF(q.x(), q.y() - 7), 2.6, 2.6);
        QColor t = k.led; t.setAlphaF(hay || prueba ? 1.f : 0.6f); p.setPen(t);
        const double lx = std::clamp(q.x() - 34, 3.0, width() - 71.0);
        p.drawText(QRectF(lx, q.y() + 13, 68, 24), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, QString::fromUtf8(pos[i].n));
    }
}

void CurvaEcualizador::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Piel &k = piel();
    pintarHueco(p, rect(), 8, k.ledFondo);
    const double w = width() - 12, h = height() - 12;
    QColor g = k.led; g.setAlphaF(0.16f); p.setPen(QPen(g, 1));
    for (int i = 0; i <= 4; ++i) p.drawLine(QPointF(6, 6 + h * i / 4), QPointF(6 + w, 6 + h * i / 4));
    for (float f : FRECUENCIAS) { const double x = 6 + w * std::log(f / 20.0) / std::log(1000.0); p.drawLine(QPointF(x, 6), QPointF(x, 6 + h)); }
    QPainterPath c;
    for (int x = 0; x <= int(w); x += 3) {
        const double db = std::clamp(m_a.activo ? Ecualizador::respuestaDb(m_a, 20 * std::pow(1000.0, x / w)) : 0.0, -18.0, 18.0), y = 6 + h / 2 - db / 18 * h / 2;
        x ? c.lineTo(6 + x, y) : c.moveTo(6 + x, y);
    }
    QColor l = k.led; l.setAlphaF(0.25f); p.setPen(QPen(l, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.drawPath(c);
    p.setPen(QPen(m_a.activo ? k.led : k.tenue, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.drawPath(c);
}

void CodigoLuminoso::paintEvent(QPaintEvent *) {
    QPainter p(this);
    pintarHueco(p, rect(), 10, piel().ledFondo);
    const double h = height() * 0.56, w = 6 * (h * 0.54 + h * 0.105);
    pintarDigitos(p, m_c.isEmpty() ? "------" : m_c, QRectF((width() - w) / 2, (height() - h) / 2, w, h), m_c.isEmpty() ? mezclar(piel().ledFondo, piel().led, 0.35) : piel().led);
}
