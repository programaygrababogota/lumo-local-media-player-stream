// SPDX-License-Identifier: GPL-3.0-or-later
#include "piel.h"
#include <QApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <cmath>

const QVector<Piel> &pieles() {
    static const QVector<Piel> v{
        {"Océano", QColor("#5f93e0"), QColor("#2a56b0"), QColor("#122a63"), QColor("#081433"), QColor("#cfe4ff"), QColor("#0c1a3a"), QColor("#152a58"), QColor("#e6f0ff"), QColor("#8fb0e2"),
         QColor("#ffffff"), QColor("#3d8bff"), QColor("#8fe0ff"), QColor("#7df5ff"), QColor("#04101f"), false, 0},
        {"Plata", QColor("#f4f6f9"), QColor("#c3c9d2"), QColor("#8b929e"), QColor("#454b55"), QColor("#ffffff"), QColor("#f7f9fb"), QColor("#e4e9f0"), QColor("#1f2630"), QColor("#66707f"),
         QColor("#262d38"), QColor("#2f7fd6"), QColor("#7cc4ff"), QColor("#b8f04a"), QColor("#1c2416"), true, 1},
        {"Obsidiana", QColor("#565b62"), QColor("#24272c"), QColor("#0a0b0d"), QColor("#000000"), QColor("#9aa3ad"), QColor("#0b0d0f"), QColor("#171a1e"), QColor("#e3e8ea"), QColor("#87929a"),
         QColor("#eef2f3"), QColor("#4fb52b"), QColor("#b6ff6a"), QColor("#86ff3d"), QColor("#050a03"), true, 2},
        {"Mandarina", QColor("#ffc163"), QColor("#f07a14"), QColor("#9a3a05"), QColor("#4a1a02"), QColor("#fff0d2"), QColor("#2b1408"), QColor("#4a230d"), QColor("#fff1df"), QColor("#e3a877"),
         QColor("#ffffff"), QColor("#ff8a1f"), QColor("#ffe08a"), QColor("#ffcf4a"), QColor("#1f0d02"), false, 1},
        {"Uva", QColor("#b79be8"), QColor("#6a3fb0"), QColor("#2c1458"), QColor("#14082b"), QColor("#eee2ff"), QColor("#170c2c"), QColor("#2a174c"), QColor("#f1e8ff"), QColor("#ad95d6"),
         QColor("#ffffff"), QColor("#9a5bff"), QColor("#ff9ff3"), QColor("#ff8ef2"), QColor("#12051f"), false, 0},
    };
    return v;
}
static int g_piel = 0;
const Piel &piel() { return pieles()[g_piel]; }
void usarPiel(int i) { g_piel = std::clamp(i, 0, int(pieles().size()) - 1); }
int indicePiel() { return g_piel; }

QColor mezclar(const QColor &a, const QColor &b, double t) {
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t), float(a.blueF() + (b.blueF() - a.blueF()) * t), float(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
}

QString hojaDeEstilo(const Piel &p) {
    const QString sel1 = mezclar(p.acento, Qt::white, 0.25).name(), sel2 = mezclar(p.acento, Qt::black, 0.25).name();
    const QString linea = mezclar(p.panel, p.texto, 0.14).name(), boton1 = mezclar(p.medio, Qt::white, 0.45).name(), boton2 = mezclar(p.medio, Qt::black, 0.12).name();
    const QString rot = p.medio.lightness() > 150 ? "#1f2630" : "#ffffff";
    QString s = R"(
QWidget { color: %TEXTO%; }
QToolTip { background: #ffffe1; color: #202020; border: 1px solid #606060; padding: 3px; }
QAbstractItemView, QTextEdit, QPlainTextEdit { background: transparent; border: none; outline: 0; selection-background-color: %SEL2%; selection-color: white; }
QTableView { gridline-color: transparent; }
QTableView::item, QListView::item { padding: 2px 6px; border: none; }
QTableView::item:selected, QListView::item:selected { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %SEL1%, stop:0.5 %ACENTO%, stop:0.51 %SEL2%, stop:1 %ACENTO%); color: white; }
QHeaderView { background: transparent; border: none; }
QHeaderView::section { color: %TEXTO%; border: none; border-right: 1px solid %LINEA%; border-bottom: 1px solid %LINEA%; padding: 4px 6px; background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %PANEL2%, stop:1 %PANEL%); }
QHeaderView::up-arrow, QHeaderView::down-arrow { width: 0; }
QScrollBar:vertical { background: transparent; width: 14px; margin: 0; }
QScrollBar::handle:vertical { min-height: 28px; margin: 2px; border-radius: 5px; border: 1px solid %BORDE%; background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 %B1%, stop:0.45 %MEDIO%, stop:0.5 %B2%, stop:1 %MEDIO%); }
QScrollBar:horizontal { background: transparent; height: 14px; margin: 0; }
QScrollBar::handle:horizontal { min-width: 28px; margin: 2px; border-radius: 5px; border: 1px solid %BORDE%; background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %B1%, stop:0.45 %MEDIO%, stop:0.5 %B2%, stop:1 %MEDIO%); }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QAbstractScrollArea::corner { background: transparent; }
QPushButton { color: %ROT%; border: 1px solid %BORDE%; border-radius: 10px; padding: 4px 14px; min-height: 14px; background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %B1%, stop:0.48 %MEDIO%, stop:0.5 %B2%, stop:1 %MEDIO%); }
QPushButton:hover { border-color: %ACENTO2%; background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 white, stop:0.48 %SEL1%, stop:0.5 %ACENTO%, stop:1 %SEL1%); color: %ROTHOVER%; }
QPushButton:pressed { background: %SEL2%; color: white; }
QPushButton:checked { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %SEL1%, stop:0.48 %ACENTO%, stop:0.5 %SEL2%, stop:1 %ACENTO2%); color: white; border-color: %TENUE%; }
QPushButton:disabled { color: %TENUE%; }
QPushButton:focus { border-color: %ACENTO2%; }
QLineEdit, QComboBox, QSpinBox { color: %LED%; background: %LEDF%; border: 1px solid %BORDE%; border-radius: 9px; padding: 3px 9px; selection-background-color: %ACENTO%; }
QLineEdit:focus, QComboBox:focus { border-color: %ACENTO2%; }
QComboBox::drop-down { border: none; width: 20px; }
QComboBox::down-arrow { image: none; width: 0; height: 0; border-left: 4px solid %LEDF%; border-right: 4px solid %LEDF%; border-top: 6px solid %LED%; margin-right: 8px; }
QComboBox QAbstractItemView, QMenu { color: %TEXTO%; background: %PANEL2%; border: 1px solid %BORDE%; padding: 3px; selection-background-color: %ACENTO%; selection-color: white; }
QComboBox QAbstractItemView::item { min-height: 20px; color: %TEXTO%; }
QComboBox QAbstractItemView::item:selected { color: white; background: %SEL2%; }
QMenu::item { padding: 5px 22px 5px 14px; border-radius: 4px; }
QMenu::item:selected { background: %ACENTO%; color: white; }
QMenu::item:disabled { color: %TENUE%; }
QMenu::separator { height: 1px; background: %LINEA%; margin: 4px 6px; }
QCheckBox { spacing: 7px; }
QRadioButton { spacing: 7px; }
QRadioButton::indicator { width: 13px; height: 13px; border-radius: 7px; border: 1px solid %TENUE%; background: %LEDF%; }
QCheckBox::indicator, QListView::indicator, QTableView::indicator { width: 13px; height: 13px; border-radius: 4px; border: 1px solid %TENUE%; background: %LEDF%; }
QCheckBox::indicator:checked, QListView::indicator:checked, QTableView::indicator:checked, QRadioButton::indicator:checked { background: qradialgradient(cx:0.5,cy:0.4,radius:0.6, stop:0 white, stop:0.35 %LED%, stop:1 %LEDF%); }
QLabel#titulo { font-size: 17px; font-weight: bold; color: %TEXTO%; }
QLabel#tenue { color: %TENUE%; }
QSplitter::handle { background: %LINEA%; }
QDialog, QMessageBox, QInputDialog { background: %PANEL2%; }
QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }
QProgressBar { border: 1px solid %BORDE%; border-radius: 6px; background: %LEDF%; height: 10px; text-align: center; }
QProgressBar::chunk { background: %ACENTO%; border-radius: 5px; }
)";
    const QList<QPair<QString, QString>> c{{"%TEXTO%", p.texto.name()}, {"%TENUE%", p.tenue.name()}, {"%PANEL%", p.panel.name()}, {"%PANEL2%", p.panelAlto.name()}, {"%BORDE%", p.borde.name()}, {"%ACENTO%", p.acento.name()},
        {"%ACENTO2%", p.acento2.name()}, {"%SEL1%", sel1}, {"%SEL2%", sel2}, {"%LINEA%", linea}, {"%B1%", boton1}, {"%B2%", boton2}, {"%MEDIO%", p.medio.name()}, {"%ROT%", rot}, {"%ROTHOVER%", "#0b1524"},
        {"%LED%", p.led.name()}, {"%LEDF%", p.ledFondo.name()}};
    for (const auto &[a, b] : c) s.replace(a, b);
    return s;
}

void pintarIcono(QPainter &p, Icono i, const QRectF &r, const QColor &c) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(r.topLeft());
    p.scale(r.width() / 24, r.height() / 24);
    const QPen trazo(c, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const auto lleno = [&] { p.setPen(Qt::NoPen); p.setBrush(c); };
    const auto linea = [&] { p.setPen(trazo); p.setBrush(Qt::NoBrush); };
    const auto poli = [&](std::initializer_list<QPointF> v) { p.drawPolygon(QPolygonF(QList<QPointF>(v))); };
    const auto quebrada = [&](std::initializer_list<QPointF> v) { p.drawPolyline(QPolygonF(QList<QPointF>(v))); };
    switch (i) {
    case Icono::Reproducir: lleno(); poli({{7, 4}, {20, 12}, {7, 20}}); break;
    case Icono::Pausa: lleno(); p.drawRoundedRect(QRectF(6, 4, 4.5, 16), 1, 1); p.drawRoundedRect(QRectF(13.5, 4, 4.5, 16), 1, 1); break;
    case Icono::Detener: lleno(); p.drawRoundedRect(QRectF(6, 6, 12, 12), 1.5, 1.5); break;
    case Icono::Anterior: lleno(); p.drawRect(QRectF(4, 6, 2.6, 12)); poli({{13, 6}, {7, 12}, {13, 18}}); poli({{20, 6}, {14, 12}, {20, 18}}); break;
    case Icono::Siguiente: lleno(); p.drawRect(QRectF(17.4, 6, 2.6, 12)); poli({{11, 6}, {17, 12}, {11, 18}}); poli({{4, 6}, {10, 12}, {4, 18}}); break;
    case Icono::Aleatorio: linea(); quebrada({{3, 7}, {8, 7}, {15, 17}, {20, 17}}); quebrada({{3, 17}, {8, 17}, {10, 14.2}}); quebrada({{12.8, 10}, {15, 7}, {20, 7}}); quebrada({{17.5, 4.5}, {20, 7}, {17.5, 9.5}}); quebrada({{17.5, 14.5}, {20, 17}, {17.5, 19.5}}); break;
    case Icono::Repetir: case Icono::RepetirUna: {
        linea();
        QPainterPath a; a.moveTo(4, 12); a.quadTo(4, 7, 9, 7); a.lineTo(19, 7); p.drawPath(a);
        QPainterPath b; b.moveTo(20, 12); b.quadTo(20, 17, 15, 17); b.lineTo(5, 17); p.drawPath(b);
        quebrada({{16.5, 4.5}, {19, 7}, {16.5, 9.5}}); quebrada({{7.5, 14.5}, {5, 17}, {7.5, 19.5}});
        if (i == Icono::RepetirUna) { p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap)); quebrada({{11, 11}, {12.5, 10}, {12.5, 14.4}}); }
        break; }
    case Icono::Altavoz: case Icono::Silencio:
        lleno(); poli({{3, 9}, {7, 9}, {12, 4.5}, {12, 19.5}, {7, 15}, {3, 15}}); linea();
        if (i == Icono::Altavoz) { p.drawArc(QRectF(11, 8, 6, 8), -60 * 16, 120 * 16); p.drawArc(QRectF(11, 5, 10, 14), -58 * 16, 116 * 16); }
        else { p.drawLine(QPointF(15.5, 9), QPointF(21, 15)); p.drawLine(QPointF(21, 9), QPointF(15.5, 15)); }
        break;
    case Icono::Cerrar: linea(); p.drawLine(6, 6, 18, 18); p.drawLine(18, 6, 6, 18); break;
    case Icono::Minimizar: linea(); p.drawLine(6, 17, 18, 17); break;
    case Icono::Maximizar: linea(); p.drawRect(QRectF(6, 6, 12, 12)); break;
    case Icono::Compacto: linea(); p.drawRoundedRect(QRectF(4, 5, 16, 14), 2, 2); lleno(); p.drawRoundedRect(QRectF(11, 12, 7, 5), 1, 1); break;
    case Icono::Ecualizador: linea(); for (int k = 0; k < 3; ++k) { const double x = 6 + 6 * k, y = k == 1 ? 15 : 9; p.drawLine(QPointF(x, 4), QPointF(x, 20)); p.setBrush(c); p.drawEllipse(QPointF(x, y), 1.8, 1.8); } break;
    case Icono::Visual: lleno(); { const double h[] = {6, 12, 17, 10, 5}; for (int k = 0; k < 5; ++k) p.drawRoundedRect(QRectF(3 + k * 3.8, 20.5 - h[k], 2.7, h[k]), 0.8, 0.8); } break;
    case Icono::Artista: lleno(); p.drawEllipse(QPointF(12, 8), 4, 4.4); { QPainterPath a; a.moveTo(4, 20); a.quadTo(5, 13.5, 12, 13.5); a.quadTo(19, 13.5, 20, 20); a.closeSubpath(); p.drawPath(a); } break;
    case Icono::Album: linea(); p.drawEllipse(QPointF(12, 12), 8.5, 8.5); lleno(); p.drawEllipse(QPointF(12, 12), 2.8, 2.8); break;
    case Icono::Cancion: lleno(); p.drawEllipse(QPointF(8.2, 17.6), 3.4, 2.6); p.drawRect(QRectF(9.8, 5, 1.9, 12.4)); { QPainterPath a; a.moveTo(9.8, 4); a.quadTo(17, 6, 17.5, 12); a.quadTo(15, 8.5, 9.8, 9); a.closeSubpath(); p.drawPath(a); } break;
    case Icono::Genero: linea(); { QPainterPath a; a.moveTo(4, 4); a.lineTo(12, 4); a.lineTo(20, 12); a.lineTo(12, 20); a.lineTo(4, 12); a.closeSubpath(); p.drawPath(a); } p.setBrush(c); p.drawEllipse(QPointF(8.4, 8.4), 0.8, 0.8); break;
    case Icono::Lista: case Icono::Cola: linea(); p.drawLine(4, 7, 20, 7); p.drawLine(4, 12, 20, 12); p.drawLine(4, 17, i == Icono::Cola ? 12 : 20, 17); if (i == Icono::Cola) { lleno(); poli({{15, 14}, {21, 17.5}, {15, 21}}); } break;
    case Icono::Celular: linea(); p.drawRoundedRect(QRectF(7, 3, 10, 18), 2, 2); p.drawLine(QPointF(11, 18), QPointF(13, 18)); break;
    case Icono::Ajustes: linea(); p.drawEllipse(QPointF(12, 12), 4, 4); for (int k = 0; k < 8; ++k) { const double a = k * M_PI / 4; p.drawLine(QPointF(12 + 6.4 * std::cos(a), 12 + 6.4 * std::sin(a)), QPointF(12 + 8.6 * std::cos(a), 12 + 8.6 * std::sin(a))); } break;
    case Icono::Diagnostico: linea(); quebrada({{3, 13}, {7, 13}, {10, 5}, {14, 19}, {16.5, 13}, {21, 13}}); break;
    case Icono::PantallaCompleta: linea(); quebrada({{9, 4}, {4, 4}, {4, 9}}); quebrada({{15, 4}, {20, 4}, {20, 9}}); quebrada({{9, 20}, {4, 20}, {4, 15}}); quebrada({{15, 20}, {20, 20}, {20, 15}}); break;
    case Icono::Izquierda: linea(); quebrada({{15, 5}, {8, 12}, {15, 19}}); break;
    case Icono::Derecha: linea(); quebrada({{9, 5}, {16, 12}, {9, 19}}); break;
    case Icono::Duplicados: linea(); p.drawRoundedRect(QRectF(4, 4, 11, 11), 2, 2); quebrada({{18.5, 9}, {20, 9}, {20, 20}, {9, 20}, {9, 18.5}}); break;
    case Icono::Organizar: linea(); { QPainterPath a; a.moveTo(3, 19); a.lineTo(3, 5); a.lineTo(9, 5); a.lineTo(11, 8); a.lineTo(21, 8); a.lineTo(21, 19); a.closeSubpath(); p.drawPath(a); } quebrada({{8, 13.5}, {16, 13.5}}); quebrada({{13.5, 11}, {16, 13.5}, {13.5, 16}}); break;
    case Icono::Nombres: linea(); { QPainterPath a; a.moveTo(4, 20); a.lineTo(5, 15.5); a.lineTo(15.5, 5); a.lineTo(19, 8.5); a.lineTo(8.5, 19); a.closeSubpath(); p.drawPath(a); } p.drawLine(QPointF(13, 7.5), QPointF(16.5, 11)); p.drawLine(QPointF(14, 20), QPointF(20, 20)); break;
    case Icono::Estrella: lleno(); { QPolygonF e; for (int k = 0; k < 10; ++k) { const double a = -M_PI / 2 + k * M_PI / 5, l = k % 2 ? 4.1 : 9.6; e << QPointF(12 + l * std::cos(a), 12.6 + l * std::sin(a)); } p.drawPolygon(e); } break;
    case Icono::Bloques: lleno(); for (int y = 0; y < 2; ++y) for (int x = 0; x < 2; ++x) p.drawRoundedRect(QRectF(4 + x * 9, 4 + y * 9, 7, 7), 1.4, 1.4); break;
    case Icono::Buscar: linea(); p.drawEllipse(QPointF(10.5, 10.5), 6, 6); p.drawLine(QPointF(15, 15), QPointF(20, 20)); break;
    }
    p.restore();
}

QIcon icono(Icono i, const QColor &c, int lado) {
    QPixmap m(lado * 2, lado * 2);
    m.setDevicePixelRatio(2);
    m.fill(Qt::transparent);
    QPainter p(&m);
    pintarIcono(p, i, QRectF(0, 0, lado, lado), c);
    return QIcon(m);
}

void pintarEsfera(QPainter &p, const QRectF &r, const QColor &base, double brillo, bool hundida) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF c = r.center();
    const double R = r.width() / 2;
    // Halo que se enciende al pasar el cursor
    if (brillo > 0.01) {
        QRadialGradient h(c, R * 1.28);
        QColor a = piel().acento2; a.setAlphaF(float(0.75 * brillo));
        QColor z = a; z.setAlpha(0);
        h.setColorAt(0.74, a); h.setColorAt(1, z);
        p.setPen(Qt::NoPen); p.setBrush(h);
        p.drawEllipse(c, R * 1.28, R * 1.28);
    }
    // Aro metálico
    QLinearGradient aro(r.topLeft(), r.bottomLeft());
    aro.setColorAt(0, mezclar(piel().filo, Qt::white, 0.4)); aro.setColorAt(0.5, mezclar(piel().medio, Qt::white, 0.25)); aro.setColorAt(1, mezclar(piel().bajo, Qt::black, 0.35));
    p.setPen(QPen(piel().borde, 1)); p.setBrush(aro);
    p.drawEllipse(c, R, R);
    // Vidrio
    const double r2 = R * 0.87;
    QRadialGradient v(QPointF(c.x(), c.y() + r2 * 0.75), r2 * 1.7);
    const QColor luz = mezclar(base, Qt::white, 0.45 + 0.2 * brillo), sombra = mezclar(base, Qt::black, 0.45);
    v.setColorAt(0, hundida ? base : luz); v.setColorAt(0.45, hundida ? mezclar(base, Qt::black, 0.25) : base); v.setColorAt(1, sombra);
    p.setPen(QPen(mezclar(base, Qt::black, 0.65), 1)); p.setBrush(v);
    p.drawEllipse(c, r2, r2);
    // Reflejo superior
    if (!hundida) {
        QPainterPath e; e.addEllipse(QRectF(c.x() - r2 * 0.74, c.y() - r2 * 0.95, r2 * 1.48, r2 * 1.02));
        QLinearGradient b(0, c.y() - r2 * 0.95, 0, c.y() + r2 * 0.07);
        b.setColorAt(0, QColor(255, 255, 255, 225)); b.setColorAt(1, QColor(255, 255, 255, 18));
        p.fillPath(e, b);
    }
    p.restore();
}

void pintarPildora(QPainter &p, const QRectF &r, double radio, const QColor &base, double brillo, bool hundida) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor b = mezclar(base, piel().acento, 0.55 * brillo);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    if (hundida) { g.setColorAt(0, mezclar(b, Qt::black, 0.45)); g.setColorAt(1, b); }
    else { g.setColorAt(0, mezclar(b, Qt::white, 0.55)); g.setColorAt(0.48, mezclar(b, Qt::white, 0.12)); g.setColorAt(0.5, mezclar(b, Qt::black, 0.12)); g.setColorAt(1, mezclar(b, Qt::white, 0.22)); }
    p.setPen(QPen(piel().borde, 1)); p.setBrush(g);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), radio, radio);
    p.setPen(QPen(QColor(255, 255, 255, hundida ? 30 : 95), 1)); p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), radio - 1, radio - 1);
    p.restore();
}

void pintarHueco(QPainter &p, const QRectF &r, double radio, const QColor &fondo) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255, 70));
    p.drawRoundedRect(r.adjusted(0, 1, 0, 1), radio, radio);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, mezclar(fondo, Qt::black, 0.35)); g.setColorAt(std::min(1.0, 14 / std::max(15.0, r.height())), fondo); g.setColorAt(1, mezclar(fondo, Qt::white, 0.05));
    p.setPen(QPen(piel().borde, 1)); p.setBrush(g);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), radio, radio);
    p.restore();
}

QPainterPath siluetaVentana(const QRectF &r, int s, bool maximizada) {
    QPainterPath c;
    if (maximizada) { c.addRect(r); return c; }
    const double x = r.left(), y = r.top(), w = r.width(), h = r.height();
    if (s == 1) { // cápsula: esquinas amplias
        c.addRoundedRect(r, 24, 24);
    } else if (s == 2) { // angular: esquinas cortadas
        const double k = 16;
        c.moveTo(x + k, y); c.lineTo(x + w * 0.34, y); c.lineTo(x + w * 0.34 + 8, y + 5); c.lineTo(x + w * 0.66 - 8, y + 5); c.lineTo(x + w * 0.66, y); c.lineTo(x + w - k, y);
        c.lineTo(x + w, y + k); c.lineTo(x + w, y + h - k); c.lineTo(x + w - k, y + h); c.lineTo(x + k, y + h); c.lineTo(x, y + h - k); c.lineTo(x, y + k); c.closeSubpath();
    } else { // curva: hombros suaves y base ondulada
        const double k = 15;
        c.moveTo(x + k, y); c.lineTo(x + w - k, y); c.quadTo(x + w, y, x + w, y + k);
        c.lineTo(x + w, y + h - 44); c.cubicTo(x + w, y + h - 14, x + w - 22, y + h - 6, x + w - 70, y + h - 5);
        c.cubicTo(x + w * 0.72, y + h - 4, x + w * 0.62, y + h, x + w * 0.5, y + h);
        c.cubicTo(x + w * 0.38, y + h, x + w * 0.28, y + h - 4, x + 70, y + h - 5);
        c.cubicTo(x + 22, y + h - 6, x, y + h - 14, x, y + h - 44);
        c.lineTo(x, y + k); c.quadTo(x, y, x + k, y); c.closeSubpath();
    }
    return c;
}

QPixmap texturaMetal() {
    static QPixmap t;
    if (t.isNull()) {
        QImage im(256, 128, QImage::Format_ARGB32_Premultiplied);
        QRandomGenerator g(11);
        for (int y = 0; y < im.height(); ++y) {
            auto *l = reinterpret_cast<QRgb *>(im.scanLine(y));
            double v = 0;
            const int tono = g.bounded(26);
            for (int x = 0; x < im.width(); ++x) {
                v = v * 0.93 + (g.bounded(100) - 50) * 0.07;
                const int a = std::clamp(int(tono + v * 1.4), 0, 40);
                l[x] = y % 2 ? qRgba(a, a, a, a) : qRgba(0, 0, 0, a / 2);
            }
        }
        t = QPixmap::fromImage(im);
    }
    return t;
}

QPixmap logotipo(int lado) {
    QPixmap m(lado * 2, lado * 2);
    m.setDevicePixelRatio(2);
    m.fill(Qt::transparent);
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(lado * 0.06, lado * 0.06, lado * 0.88, lado * 0.88);
    pintarEsfera(p, r, piel().acento, 0, false);
    // Tres barras de ecualizador grabadas en la esfera
    p.setPen(Qt::NoPen);
    const double b = lado * 0.1, h[] = {0.24, 0.42, 0.31};
    for (int k = 0; k < 3; ++k) {
        const QRectF q(lado * (0.29 + 0.16 * k), lado * (0.72 - h[k]), b, lado * h[k]);
        p.setBrush(QColor(0, 0, 0, 80)); p.drawRoundedRect(q.translated(0, lado * 0.02), b / 3, b / 3);
        p.setBrush(Qt::white); p.drawRoundedRect(q, b / 3, b / 3);
    }
    return m;
}
