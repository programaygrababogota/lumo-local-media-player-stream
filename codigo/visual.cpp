// SPDX-License-Identifier: GPL-3.0-or-later
#include "visual.h"
#include "piel.h"
#include "registro.h"
#include <QContextMenuEvent>
#include <QMenu>
#include <QPainter>
#include <QWheelEvent>
#include <cmath>
#include <cstring>

QString PanelVisual::nombre(int t) {
    static const char *n[] = {"Barras y picos", "Onda líquida", "Vórtice", "Caleidoscopio", "Chispas", "Carátula"};
    return QString::fromUtf8(n[std::clamp(t, 0, int(Cuantos) - 1)]);
}

PanelVisual::PanelVisual(Motor *m, QWidget *p) : QWidget(p), m_motor(m), m_a(size_t(A * B)), m_b(size_t(A * B)), m_mapa(size_t(A * B)) {
    setMinimumSize(60, 30);
    setAttribute(Qt::WA_OpaquePaintEvent); // así no se redibuja toda la ventana en cada cuadro
    crearColores();
    m_colAct = m_col = m_colMeta;
    crearMapa();
    m_t.setTimerType(Qt::PreciseTimer);
    m_t.setInterval(16);
    connect(&m_t, &QTimer::timeout, this, [this] { cuadro(); });
    connect(m, &Motor::estadoCambiado, this, [this] { revisar(); });
    m_reloj.start();
}
void PanelVisual::revisar() {
    // Sin música o sin estar a la vista no se gasta nada.
    m_quieto = 0;
    if (isVisible() && m_motor->estado() == Motor::Reproduciendo) { if (!m_t.isActive()) { m_reloj.restart(); m_t.start(); } }
    update();
}
void PanelVisual::setTipo(int t) {
    t = (t % Cuantos + Cuantos) % Cuantos;
    if (t == m_tipo) return;
    m_tipo = t;
    std::fill(m_a.begin(), m_a.end(), 0);
    m_chispas.clear();
    crearMapa();
    emit tipoCambiado(t);
    revisar();
}
void PanelVisual::setPista(const QString &t, const QString &d) { m_titulo = t; m_detalle = d; m_rotulo = m_seg; update(); }
void PanelVisual::pielCambiada() { m_fondoBarras = QPixmap(); crearColores(); m_col = m_colAct = m_colMeta; update(); }
void PanelVisual::wheelEvent(QWheelEvent *e) { if (!m_sencillo && e->angleDelta().y()) setTipo(m_tipo + (e->angleDelta().y() < 0 ? 1 : -1)); }
void PanelVisual::contextMenuEvent(QContextMenuEvent *e) {
    QMenu m(this);
    for (int i = 0; i < Cuantos; ++i) { auto *a = m.addAction(nombre(i)); a->setCheckable(true); a->setChecked(i == m_tipo); connect(a, &QAction::triggered, this, [this, i] { setTipo(i); }); }
    m.exec(e->globalPos());
}
void PanelVisual::setCaratula(const QImage &im) {
    m_caratula = im.isNull() ? QPixmap() : QPixmap::fromImage(im);
    m_reflejo = QPixmap();
    if (!im.isNull()) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        QImage r = im.flipped(Qt::Vertical).convertToFormat(QImage::Format_ARGB32_Premultiplied);
#else
        QImage r = im.mirrored(false, true).convertToFormat(QImage::Format_ARGB32_Premultiplied);
#endif
        QPainter p(&r);
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        QLinearGradient g(0, 0, 0, r.height() * 0.45);
        g.setColorAt(0, QColor(0, 0, 0, 95)); g.setColorAt(1, QColor(0, 0, 0, 0));
        p.fillRect(r.rect(), g);
        p.end();
        m_reflejo = QPixmap::fromImage(r);
    }
    update();
}

void PanelVisual::cuadro() {
    if (!protegido("Visualización", [this] {
        const double dt = std::min(0.1, double(m_reloj.restart()) / 1000);
        m_seg += dt;
        analizar(dt);
        if (m_tipo == Vortice || m_tipo == Caleidoscopio || m_tipo == Chispas) avanzarFluido(dt);
        update();
        // Al pausar, el dibujo se apaga suavemente y luego se detiene el reloj.
        if (m_motor->estado() != Motor::Reproduciendo) { m_quieto += dt; if (m_quieto > 2.5) m_t.stop(); }
        else m_quieto = 0;
    })) m_t.stop();
}

void PanelVisual::analizar(double dt) {
    m_motor->copiarOnda(m_i.data(), m_d.data(), Espectro::N);
    for (size_t i = 0; i < m_mono.size(); ++i) m_mono[i] = 0.5f * (m_i[i] + m_d[i]);
    m_esp.calcular(m_mono.data(), m_mag.data());
    const double fs = m_motor->frecuencia();
    for (int b = 0; b < NB; ++b) {
        const double f0 = 40 * std::pow(16000.0 / 40, double(b) / NB), f1 = 40 * std::pow(16000.0 / 40, double(b + 1) / NB);
        const double k0 = f0 * Espectro::N / fs, k1 = std::max(k0 + 1, f1 * Espectro::N / fs);
        float v = 0;
        if (k1 - k0 < 2) { // en los graves se interpola entre líneas del espectro
            const int k = int(k0); const float q = float(k0 - k);
            v = m_mag[size_t(k)] * (1 - q) + m_mag[size_t(std::min(k + 1, Espectro::N / 2 - 1))] * q;
        } else for (int k = int(k0); k < std::min(int(k1), Espectro::N / 2); ++k) v = std::max(v, m_mag[size_t(k)]);
        v = std::clamp(v * (0.86f + 0.34f * float(b) / NB), 0.f, 1.f);
        auto &h = m_barra[size_t(b)];
        h = v > h ? h + (v - h) * float(std::min(1.0, dt * 38)) : std::max(v, h - float(dt * 1.5));
        auto &pk = m_pico[size_t(b)]; auto &ca = m_caida[size_t(b)];
        if (h >= pk) { pk = h; ca = -0.25f; } else { ca += float(dt * 1.6); if (ca > 0) pk = std::max(h, pk - ca * float(dt)); }
    }
    m_grave = (m_barra[2] + m_barra[4] + m_barra[6] + m_barra[8]) / 4;
    m_graveMedio += (m_grave - m_graveMedio) * float(std::min(1.0, dt * 1.6));
    float n = 0; for (float x : m_mono) n += x * x;
    m_nivel += (std::sqrt(n / float(m_mono.size())) - m_nivel) * float(std::min(1.0, dt * 12));
    m_golpe = std::max(0.f, m_golpe - float(dt * 3));
    if (m_grave > m_graveMedio * 1.16f + 0.03f && m_seg - m_ultimoGolpe > 0.22) { m_golpe = 1; m_ultimoGolpe = m_seg; }
}

// ---------------------------------------------------------------- efectos fluidos

void PanelVisual::crearColores() {
    const auto &k = piel();
    const QVector<QVector<QColor>> juegos{{QColor(0, 0, 0), mezclar(k.acento, Qt::black, 0.72), k.acento, k.acento2, Qt::white}, {QColor(0, 0, 0), QColor("#2b0a5e"), QColor("#c02a8c"), QColor("#ff9d3c"), QColor("#fff6cf")},
        {QColor(0, 0, 0), QColor("#052f3a"), QColor("#0b8f7a"), QColor("#9bea4c"), QColor("#fbffe0")}, {QColor(0, 0, 0), QColor("#10195e"), QColor("#3f6cff"), QColor("#d989ff"), QColor("#ffffff")}};
    const auto &j = m_colMeta.isEmpty() ? juegos[0] : juegos[int(m_azar() % unsigned(juegos.size()))];
    m_colMeta.resize(256);
    for (int i = 0; i < 256; ++i) {
        const double t = std::pow(i / 255.0, 0.85) * (j.size() - 1);
        const int a = std::min(int(t), int(j.size()) - 2);
        m_colMeta[i] = mezclar(j[a], j[a + 1], t - a).rgb();
    }
}

void PanelVisual::crearMapa() {
    const int c = m_tipo == Chispas ? 5 : m_tipo == Caleidoscopio ? (m_cualMapa % 2 ? 0 : 3) : m_cualMapa % 5;
    ++m_cualMapa;
    const double giro = (m_azar() % 2 ? 1 : -1) * (0.02 + double(m_azar() % 100) / 3500), cx = A / 2.0 - 0.5, cy = B / 2.0 - 0.5;
    for (int y = 0; y < B; ++y)
        for (int x = 0; x < A; ++x) {
            const double dx = x - cx, dy = y - cy, r = std::hypot(dx, dy) / (B / 2.0), an = std::atan2(dy, dx);
            double z = 0.972, g = giro, ox = 0, oy = 0;
            switch (c) {
            case 0: z = 0.975 - 0.012 * r; g = giro * 0.8; break;                                  // túnel
            case 1: z = 0.985; g = giro * 1.7 / (0.35 + r); break;                                    // remolino
            case 2: z = 0.98 + 0.014 * std::sin(r * 9); g = giro * std::cos(r * 4); break;             // ondas de agua
            case 3: z = 0.965 + 0.02 * std::cos(an * 4); g = giro * 0.6; break;                        // flor
            case 4: z = 0.99; g = 0; ox = 1.6 * std::sin(y * 0.045); oy = 1.2 * std::sin(x * 0.035); break; // marea
            case 5: z = 0.996; g = 0; oy = -0.55; break;                                                // chispas que ascienden
            }
            const double s = std::sin(g), q = std::cos(g);
            const double sx = std::clamp(cx + (dx * q - dy * s) * z + ox, 0.0, A - 1.01), sy = std::clamp(cy + (dx * s + dy * q) * z + oy, 0.0, B - 1.01);
            const int ix = int(sx), iy = int(sy);
            m_mapa[size_t(y * A + x)] = uint32_t(iy * A + ix) << 10 | uint32_t((sx - ix) * 31.99) << 5 | uint32_t((sy - iy) * 31.99);
        }
    m_proximoMapa = m_seg + 9 + m_azar() % 8;
}

void PanelVisual::avanzarFluido(double dt) {
    if (m_seg > m_proximoMapa || (m_golpe == 1 && m_azar() % 26 == 0)) crearMapa();
    if (m_seg > m_proximoColor) { crearColores(); m_proximoColor = m_seg + 14 + m_azar() % 10; }
    for (int i = 0; i < 256; ++i) { // los colores se funden de un juego a otro
        const auto f = [&](int a, int b) { return a == b ? a : a + (b > a ? 1 : -1) * std::max(1, std::abs(b - a) / 40); };
        m_colAct[i] = qRgb(f(qRed(m_colAct[i]), qRed(m_colMeta[i])), f(qGreen(m_colAct[i]), qGreen(m_colMeta[i])), f(qBlue(m_colAct[i]), qBlue(m_colMeta[i])));
    }
    // Cada punto toma el valor del lugar de donde «viene», con interpolación entre cuatro vecinos.
    const int apaga = m_tipo == Chispas ? 243 : 248;
    for (size_t i = 0; i < m_mapa.size(); ++i) {
        const uint32_t m = m_mapa[i], fx = m >> 5 & 31, fy = m & 31;
        const uint8_t *s = m_a.data() + (m >> 10);
        const uint32_t v = (s[0] * (32 - fx) + s[1] * fx) * (32 - fy) + (s[A] * (32 - fx) + s[A + 1] * fx) * fy;
        m_b[i] = uint8_t((v * uint32_t(apaga)) >> 18);
    }
    std::swap(m_a, m_b);

    QImage im(m_a.data(), A, B, A, QImage::Format_Grayscale8);
    QPainter p(&im);
    p.setRenderHint(QPainter::Antialiasing);
    const double cx = A / 2.0, cy = B / 2.0, fuerza = std::min(1.0, 0.35 + m_nivel * 2.2 + m_golpe * 0.4);
    const auto tono = [&](double f) { const int v = int(255 * std::clamp(f, 0.0, 1.0)); return QColor(v, v, v); };
    if (m_nivel < 0.0008f) return;
    if (m_tipo == Vortice) {
        const int modo = int(m_seg / 11) % 3;
        QPainterPath c;
        constexpr int n = 220;
        if (modo == 2) { // dos ondas que cruzan el lienzo
            for (int lado = 0; lado < 2; ++lado) {
                QPainterPath q; const auto &o = lado ? m_d : m_i;
                for (int i = 0; i < n; ++i) { const double x = double(i) / (n - 1) * A, y = cy + (lado ? 26 : -26) + o[size_t(i * 6)] * 75; i ? q.lineTo(x, y) : q.moveTo(x, y); }
                p.setPen(QPen(tono(fuerza), 1.8)); p.drawPath(q);
            }
        } else {
            for (int i = 0; i <= n; ++i) {
                const double t = double(i % n) / n, mez = std::min(1.0, std::min(t, 1 - t) * 8); // cierra la curva sin salto
                const double r = 34 + 12 * m_golpe + m_mono[size_t((i % n) * 7)] * 70 * mez, a = t * 2 * M_PI + m_seg * 0.4;
                const double k = modo ? 1 + 0.35 * std::sin(3 * a) : 1;
                const QPointF q(cx + r * k * std::cos(a), cy + r * k * std::sin(a));
                i ? c.lineTo(q) : c.moveTo(q);
            }
            p.setPen(QPen(tono(fuerza), 2.2)); p.drawPath(c);
        }
        if (m_golpe > 0.9) { p.setPen(Qt::NoPen); p.setBrush(tono(0.9)); const double a = m_seg * 2.3; for (int k = 0; k < 3; ++k) p.drawEllipse(QPointF(cx + 62 * std::cos(a + k * 2.09), cy + 62 * std::sin(a + k * 2.09)), 5, 5); }
    } else if (m_tipo == Caleidoscopio) {
        const int n = 6;
        for (int s = 0; s < n * 2; ++s) {
            p.save(); p.translate(cx, cy); p.rotate(s / 2 * 360.0 / n + m_seg * 14); if (s % 2) p.scale(1, -1);
            QPainterPath c;
            for (int i = 0; i < 48; ++i) { const double x = 6 + i * 2.1, y = 3 + i * 0.32 + std::abs(m_mono[size_t(i * 18)]) * 60 * i / 48; i ? c.lineTo(x, y) : c.moveTo(x, y); }
            p.setPen(QPen(tono(fuerza * 0.9), 1.5)); p.drawPath(c);
            p.setPen(Qt::NoPen);
            for (int b = 4; b < NB; b += 9) { const double h = m_barra[size_t(b)]; if (h > 0.35) { p.setBrush(tono(h)); p.drawEllipse(QPointF(18 + b * 1.9, 8 + h * 9), h * 3.4, h * 3.4); } }
            p.restore();
        }
    } else {
        const auto lanzar = [&](double x, double y, int n, double v) { for (int i = 0; i < n && m_chispas.size() < 900; ++i) { const double a = double(m_azar() % 6283) / 1000, q = v * (0.3 + double(m_azar() % 100) / 130); m_chispas.push_back({float(x), float(y), float(std::cos(a) * q), float(std::sin(a) * q), float(0.7 + double(m_azar() % 100) / 110)}); } };
        if (m_golpe == 1) lanzar(50 + m_azar() % (A - 100), 35 + m_azar() % (B / 2), 70, 95);
        for (int b = 0; b < NB; ++b) if (m_barra[size_t(b)] > 0.55f && m_azar() % 9 == 0) m_chispas.push_back({float((b + 0.5) * A / NB), float(B - 4), float(int(m_azar() % 20) - 10), -60 - 130 * m_barra[size_t(b)], 0.9f});
        p.setPen(Qt::NoPen);
        for (auto &c : m_chispas) {
            c.x += c.vx * float(dt); c.y += c.vy * float(dt); c.vy += 70 * float(dt); c.vida -= float(dt * 0.85);
            if (c.vida > 0) { p.setBrush(tono(0.45 + c.vida * 0.6)); p.drawEllipse(QPointF(c.x, c.y), 0.7 + c.vida, 0.7 + c.vida); }
        }
        std::erase_if(m_chispas, [](const Chispa &c) { return c.vida <= 0 || c.y > B + 5; });
    }
}

// ---------------------------------------------------------------- dibujo

void PanelVisual::paintEvent(QPaintEvent *) {
    QElapsedTimer costo;
    costo.start();
    protegido("Dibujo de la visualización", [this] {
        QPainter p(this);
        if (m_sencillo) { QPainterPath r; r.addRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 8, 8); p.setRenderHint(QPainter::Antialiasing); p.setClipPath(r); }
        p.fillRect(rect(), piel().ledFondo);
        // Las esquinas se tapan al final: recortar cada trazo contra una curva sería mucho más costoso.
        const auto esquinas = [&] {
            if (isFullScreen() || m_sencillo) return;
            QPainterPath m; m.addRect(rect()); m.addRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 8, 8);
            p.setRenderHint(QPainter::Antialiasing);
            p.fillPath(m, piel().panel);
        };
        p.setRenderHint(QPainter::Antialiasing);
        if (m_motor->estado() == Motor::Detenido && !m_t.isActive()) {
            if (!m_sencillo) { const int l = std::clamp(std::min(width(), height()) / 3, 40, 160); p.setOpacity(0.55); p.drawPixmap((width() - l) / 2, (height() - l) / 2, logotipo(l)); p.setOpacity(1); }
            esquinas();
            return;
        }
        switch (m_tipo) {
        case Barras: pintarBarras(p); break;
        case Onda: pintarOnda(p); break;
        case Caratula: pintarCaratula(p); break;
        default: pintarFluido(p);
        }
        if (!m_sencillo) pintarRotulo(p);
        esquinas();
    });
    // En pantallas muy grandes o equipos modestos baja sola de 60 a 30 cuadros por segundo.
    m_costo += (double(costo.nsecsElapsed()) / 1e6 - m_costo) * 0.05;
    if (m_costo > 6 && m_t.interval() < 30) m_t.setInterval(33);
    else if (m_costo < 2.5 && m_t.interval() > 20) m_t.setInterval(16);
}

void PanelVisual::pintarBarras(QPainter &p) {
    const Piel &k = piel();
    // Todo se alinea a píxeles enteros: copiar sin escalar es varias veces más rápido.
    const int n = m_sencillo ? 24 : NB, base = m_sencillo ? height() - 3 : int(height() * 0.78), paso = std::max(2, (width() - 12) / n), an = std::max(1, paso - std::max(1, paso / 6));
    const int seg = std::max(2, (base - 10) / 34), niveles = std::max(1, (base - 10) / seg), alto = seg * niveles, x0 = (width() - paso * n) / 2;
    const qreal d = devicePixelRatioF();
    if (m_fondoBarras.isNull()) {
        // Columna encendida, dibujada una vez y recortada en cada cuadro
        m_fondoBarras = QPixmap(QSize(int(std::ceil(an * d)), int(std::ceil(alto * d))));
        m_fondoBarras.setDevicePixelRatio(d);
        m_fondoBarras.fill(k.ledFondo);
        QPainter q(&m_fondoBarras);
        for (int i = 0; i < niveles; ++i) {
            const double t = double(i) / niveles;
            const QColor c = t < 0.5 ? mezclar(k.acento, k.acento2, t * 2) : mezclar(k.acento2, Qt::white, (t - 0.5) * 1.5);
            QLinearGradient g(0, 0, an, 0); g.setColorAt(0, mezclar(c, Qt::white, 0.35)); g.setColorAt(0.5, c); g.setColorAt(1, mezclar(c, Qt::black, 0.35));
            q.fillRect(QRect(0, alto - (i + 1) * seg, an, seg - 1), g);
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);
    const QColor pico = mezclar(k.led, Qt::white, 0.4);
    for (int i = 0; i < n; ++i) {
        const size_t j = size_t(i * NB / n);
        const int h = std::clamp(int(std::ceil(m_barra[j] * float(niveles))), 0, niveles) * seg, x = x0 + i * paso;
        if (h > 0) p.drawPixmap(QRect(x, base - h, an, h), m_fondoBarras, QRect(0, int((alto - h) * d), int(an * d), int(h * d)));
        p.fillRect(QRect(x, base - int(m_pico[j] * float(alto)) - 3, an, 2), pico);
        if (!m_sencillo && h > 0) { // reflejo sobre el piso
            const int r = std::min(h * 3 / 10, height() - base - 4);
            p.setOpacity(0.22);
            p.drawPixmap(QRect(x, base + 4, an, r), m_fondoBarras, QRect(0, int((alto - r) * d), int(an * d), int(r * d)));
            p.setOpacity(1);
        }
    }
    p.setRenderHint(QPainter::Antialiasing);
}

void PanelVisual::pintarOnda(QPainter &p) {
    const Piel &k = piel();
    const double w = width(), h = height();
    for (int l = 0; l < 2; ++l) {
        const auto &o = l ? m_d : m_i;
        // Se busca un cruce por cero para que la onda no tiemble.
        size_t ini = 0;
        for (size_t i = 1; i < 700; ++i) if (o[i - 1] <= 0 && o[i] > 0) { ini = i; break; }
        const double cy = m_sencillo ? h / 2 : h * (l ? 0.68 : 0.34), am = h * (m_sencillo ? 0.45 : 0.27);
        constexpr int n = 170;
        QPainterPath c;
        QPointF prev;
        for (int i = 0; i < n; ++i) {
            const double b = std::sin(M_PI * i / (n - 1));
            const QPointF q(w * i / (n - 1), cy - std::clamp(double(o[ini + size_t(i * 7)]) * 1.25, -1.0, 1.0) * am * std::sqrt(b));
            if (i) c.quadTo(prev, (prev + q) / 2); else c.moveTo(q);
            prev = q;
        }
        c.lineTo(prev);
        if (!m_sencillo) { // superficie líquida bajo la línea
            QPainterPath s = c; s.lineTo(w, cy + am); s.lineTo(0, cy + am); s.closeSubpath();
            QLinearGradient g(0, cy - am * 0.6, 0, cy + am); QColor a = l ? k.acento2 : k.acento; a.setAlphaF(0.42f); g.setColorAt(0, a); a.setAlpha(0); g.setColorAt(1, a);
            p.setRenderHint(QPainter::Antialiasing, false); p.fillPath(s, g); p.setRenderHint(QPainter::Antialiasing);
        }
        QColor a = l ? k.acento2 : mezclar(k.acento, Qt::white, 0.25);
        a.setAlphaF(0.22f); p.setPen(QPen(a, 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.drawPath(c);
        a.setAlphaF(1); p.setPen(QPen(mezclar(a, Qt::white, 0.45), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.drawPath(c);
        if (m_sencillo) break;
    }
}

void PanelVisual::pintarFluido(QPainter &p) {
    QImage im(m_a.data(), A, B, A, QImage::Format_Indexed8);
    im.setColorTable(m_colAct);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    // Cubre todo el panel sin deformar
    const double e = std::max(double(width()) / A, double(height()) / B);
    const QSizeF t(width() / e, height() / e);
    p.drawImage(QRectF(rect()), im.convertToFormat(QImage::Format_RGB32), QRectF((A - t.width()) / 2, (B - t.height()) / 2, t.width(), t.height()));
}

void PanelVisual::pintarCaratula(QPainter &p) {
    const Piel &k = piel();
    QRadialGradient g(QPointF(width() / 2.0, height() * 0.45), width() * 0.6);
    g.setColorAt(0, mezclar(k.ledFondo, k.acento, 0.35 + 0.4 * std::min(1.f, m_nivel * 2 + m_golpe * 0.25f))); g.setColorAt(1, k.ledFondo);
    p.fillRect(rect(), g);
    const double l = std::min(width() * 0.6, height() * 0.62);
    const QRectF r((width() - l) / 2, height() * 0.1, l, l);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (m_caratula.isNull()) { p.drawPixmap(QRectF(r), logotipo(int(l)), QRectF(0, 0, int(l) * 2, int(l) * 2)); return; }
    p.drawPixmap(r, m_caratula, QRectF(m_caratula.rect()));
    p.drawPixmap(r.translated(0, l + 3), m_reflejo, QRectF(m_reflejo.rect()));
    p.setPen(QPen(QColor(255, 255, 255, 90), 1)); p.setBrush(Qt::NoBrush); p.drawRect(r);
    QPainterPath v; v.moveTo(r.topLeft()); v.lineTo(r.topRight()); v.lineTo(r.right(), r.top() + l * 0.25); v.quadTo(r.center().x(), r.top() + l * 0.42, r.left(), r.top() + l * 0.55); v.closeSubpath();
    p.fillPath(v, QColor(255, 255, 255, 26));
}

void PanelVisual::pintarRotulo(QPainter &p) {
    // El título entra deslizándose, permanece unos segundos y se desvanece.
    const double t = m_seg - m_rotulo;
    if (m_titulo.isEmpty() || (t > 5.5 && m_t.isActive()) || t < 0) return;
    const double a = !m_t.isActive() ? 1 : t < 0.5 ? t / 0.5 : t > 4.5 ? 5.5 - t : 1;
    const double dx = t < 0.5 && m_t.isActive() ? (1 - t / 0.5) * -40 : 0;
    p.setOpacity(std::clamp(a, 0.0, 1.0));
    QFont f = font(); f.setBold(true); f.setPixelSize(std::clamp(width() / 32, 15, 40)); p.setFont(f);
    const double y = height() - f.pixelSize() * 2.6;
    const auto escribir = [&](const QString &s, double yy, const QColor &c) {
        const QRectF r(18 + dx, yy, width() - 36, f.pixelSize() * 1.4);
        const QString e = QFontMetricsF(p.font()).elidedText(s, Qt::ElideRight, r.width());
        p.setPen(QColor(0, 0, 0, 190)); for (const QPointF o : {QPointF(1, 1), QPointF(-1, 1), QPointF(0, 2)}) p.drawText(r.translated(o), Qt::AlignLeft | Qt::AlignVCenter, e);
        p.setPen(c); p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, e);
    };
    escribir(m_titulo, y, Qt::white);
    QFont g = f; g.setBold(false); g.setPixelSize(int(f.pixelSize() * 0.72)); p.setFont(g);
    escribir(m_detalle, y + f.pixelSize() * 1.15, mezclar(piel().acento2, Qt::white, 0.4));
    p.setOpacity(1);
}
