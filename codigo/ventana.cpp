// SPDX-License-Identifier: GPL-3.0-or-later
#include "ventana.h"
#include "gestion.h"
#include "registro.h"
#include <QApplication>
#include <QCloseEvent>
#include <QFileDialog>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QWindow>

static constexpr int TIT = 36, LAT = 158, CUB = 124, COLA = 272;
enum { PVisual, PArtistas, PAlbumes, PCanciones, PGeneros, PListas, PSonido, PCelular, PAjustes, PDiagnostico, PDuplicados, POrganizar, PNombres, PMas }; // las nuevas van al final para no cambiar los atajos ni la página guardada

Aviso::Aviso(QWidget *p) : QWidget(p) {
    hide();
    setCursor(Qt::PointingHandCursor);
    m_a.setDuration(260);
    connect(&m_a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_op = v.toDouble(); update(); if (m_op <= 0.01 && m_a.endValue().toDouble() == 0) hide(); });
    m_t.setSingleShot(true);
    connect(&m_t, &QTimer::timeout, this, [this] { m_a.stop(); m_a.setStartValue(m_op); m_a.setEndValue(0.0); m_a.start(); });
}
void Aviso::mostrar(const QString &t, bool e) {
    m_texto = t; m_error = e;
    const int w = std::min(parentWidget()->width() - 60, 560);
    const int h = QFontMetrics(font()).boundingRect(0, 0, w - 58, 400, Qt::TextWordWrap, t).height() + 20;
    setGeometry((parentWidget()->width() - w) / 2, parentWidget()->height() - CUB - h - 14, w, h);
    show(); raise();
    m_a.stop(); m_a.setStartValue(m_op); m_a.setEndValue(1.0); m_a.start();
    m_t.start(e ? 8000 : 4500);
}
void Aviso::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(m_op * 0.96);
    // Globo de aviso
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QLinearGradient g(r.topLeft(), r.bottomLeft()); g.setColorAt(0, QColor("#fffff4")); g.setColorAt(1, m_error ? QColor("#ffe3cf") : QColor("#dcebff"));
    p.setPen(QPen(QColor("#404040"), 1)); p.setBrush(g); p.drawRoundedRect(r, 9, 9);
    const QRectF i(12, r.center().y() - 10, 20, 20);
    pintarEsfera(p, i, m_error ? QColor("#d84020") : QColor("#2f7fd6"), 0, false);
    QFont f = font(); f.setBold(true); p.setFont(f); p.setPen(Qt::white); p.drawText(i, Qt::AlignCenter, m_error ? "!" : "i");
    p.setFont(font()); p.setPen(QColor("#202020")); p.drawText(r.adjusted(42, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, m_texto);
}

Ventana::Ventana(Controlador *c) : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint), m_c(c) {
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle("Lumo");
    setMouseTracking(true);
    setAcceptDrops(true);
    setMinimumSize(880, 560);

    const auto bot = [this](Icono i, BotonVidrio::Forma f, const char *n) { return new BotonVidrio(i, f, QString::fromUtf8(n), this); };
    m_logo = bot(Icono::Ecualizador, BotonVidrio::Esfera, "Menú"); m_logo->setAcento(true);
    m_cerrar = bot(Icono::Cerrar, BotonVidrio::Pildora, "Cerrar"); m_max = bot(Icono::Maximizar, BotonVidrio::Pildora, "Maximizar"); m_min = bot(Icono::Minimizar, BotonVidrio::Pildora, "Minimizar"); m_comp = bot(Icono::Compacto, BotonVidrio::Pildora, "Modo compacto (Ctrl+M)");
    m_play = bot(Icono::Reproducir, BotonVidrio::Esfera, "Reproducir (barra espaciadora)"); m_play->setAcento(true);
    m_ant = bot(Icono::Anterior, BotonVidrio::Esfera, "Anterior"); m_sig = bot(Icono::Siguiente, BotonVidrio::Esfera, "Siguiente"); m_det = bot(Icono::Detener, BotonVidrio::Esfera, "Detener");
    m_alea = bot(Icono::Aleatorio, BotonVidrio::Pildora, "Orden aleatorio"); m_rep = bot(Icono::Repetir, BotonVidrio::Pildora, "Repetir");
    m_mudo = bot(Icono::Altavoz, BotonVidrio::Pildora, "Silenciar"); m_eq = bot(Icono::Ecualizador, BotonVidrio::Pildora, "Encender o apagar el ecualizador"); m_verCola = bot(Icono::Cola, BotonVidrio::Pildora, "Mostrar u ocultar la cola");
    m_avance = new Deslizador(Deslizador::Avance, "Posición de la canción", this); m_avance->setPaso(5000); m_avance->setTexto([](double v) { return v < 1000 ? QString("0:00") : duracionTexto(qint64(v)); });
    m_vol = new Deslizador(Deslizador::Volumen, "Volumen", this); m_vol->setPaso(0.04); m_vol->setTexto([](double v) { return QString("Volumen: %1 %").arg(int(std::round(v * 100))); });
    m_led = new PantallaLuminosa(this);
    m_mini = new PanelVisual(&c->motor, this); m_mini->setSencillo(true); m_mini->hide();
    m_buscar = new QLineEdit(this); m_buscar->setPlaceholderText("Buscar en la biblioteca"); m_buscar->setClearButtonEnabled(true); m_buscar->setAccessibleName("Buscar en la biblioteca");

    m_pila = new QStackedWidget(this);
    m_visual = new PaginaVisual(c, m_pila);
    auto *aj = new PaginaAjustes(c, m_pila);
    m_pag = {m_visual, new PaginaGrupos(PaginaGrupos::Artistas, c, m_pila), new PaginaAlbumes(c, m_pila), new PaginaCanciones(c, m_pila), new PaginaGrupos(PaginaGrupos::Generos, c, m_pila), new PaginaGrupos(PaginaGrupos::Listas, c, m_pila),
             new PaginaSonido(c, m_pila), new PaginaCelular(c, m_pila), aj, new PaginaDiagnostico(c, m_pila), new PaginaDuplicados(c, m_pila), new PaginaOrganizar(c, m_pila), new PaginaNombres(c, m_pila), new PaginaMas(c, m_pila)};
    m_vieja = QVector<bool>(m_pag.size(), true);
    const QPair<Icono, const char *> s[] = {{Icono::Visual, "En curso"}, {Icono::Artista, "Artistas"}, {Icono::Album, "Álbumes"}, {Icono::Cancion, "Canciones"}, {Icono::Genero, "Géneros"}, {Icono::Lista, "Listas"}, {Icono::Ecualizador, "Sonido"}, {Icono::Celular, "Mi celular"}, {Icono::Ajustes, "Ajustes"}, {Icono::Diagnostico, "Diagnóstico"}, {Icono::Duplicados, "Duplicados"}, {Icono::Organizar, "Organizar"}, {Icono::Nombres, "Nombres"}, {Icono::Estrella, "Más escuchados"}};
    for (int i = 0; i < m_pag.size(); ++i) {
        m_pila->addWidget(m_pag[i]);
        auto *b = new BotonSeccion(s[i].first, QString::fromUtf8(s[i].second), this);
        m_sec << b;
        connect(b, &QAbstractButton::clicked, this, [this, i] { irA(i); });
    }
    const auto verArtista = [this](const QString &n) { m_buscar->clear(); m_tBusca.stop(); m_vieja[PArtistas] = true; irA(PArtistas); static_cast<PaginaGrupos *>(m_pag[PArtistas])->abrirArtista(n); };
    connect(m_visual, &PaginaVisual::abrirArtista, this, verArtista);
    connect(static_cast<PaginaMas *>(m_pag[PMas]), &PaginaMas::abrirArtista, this, verArtista);
    connect(c, &Controlador::escuchaAnotada, this, [this] { m_vieja[PMas] = true; if (m_pila->currentIndex() == PMas) { m_vieja[PMas] = false; m_pag[PMas]->refrescar(); } });
    connect(aj, &PaginaAjustes::pielElegida, this, &Ventana::elegirPiel);
    connect(c, &Controlador::duplicadosCambiados, this, [this] { const int n = m_c->analisis().repetidas(); m_sec[PDuplicados]->setCuenta(n); m_sec[PDuplicados]->setToolTip(n ? QString("%L1 %2").arg(n).arg(n == 1 ? "canción repetida por revisar" : "canciones repetidas por revisar") : QString()); });

    m_cola = new QListView(this); m_cola->setModel(&c->cola); m_cola->setItemDelegate(new DelegadoCola(this)); m_cola->setUniformItemSizes(true); m_cola->setMouseTracking(true);
    m_cola->setSelectionMode(QAbstractItemView::ExtendedSelection); m_cola->setDragDropMode(QAbstractItemView::DragDrop); m_cola->setDefaultDropAction(Qt::MoveAction); m_cola->setDropIndicatorShown(true); m_cola->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); m_cola->setContextMenuPolicy(Qt::CustomContextMenu); m_cola->setAccessibleName("Cola de reproducción");
    m_colaTit = new QLabel("A continuación", this); m_colaTit->setObjectName("titulo"); m_colaRes = new QLabel(this); m_colaRes->setObjectName("tenue");
    m_colaAbrir = new QPushButton("Abrir…", this); m_colaGuardar = new QPushButton("Guardar", this); m_colaVaciar = new QPushButton("Vaciar", this);
    m_colaGuardar->setToolTip("Guardar la cola como una lista");
    m_aviso = new Aviso(this);

    // ---- conexiones
    connect(m_logo, &QAbstractButton::clicked, this, &Ventana::menuPrincipal);
    connect(m_cerrar, &QAbstractButton::clicked, this, &QWidget::close);
    connect(m_min, &QAbstractButton::clicked, this, &QWidget::showMinimized);
    connect(m_max, &QAbstractButton::clicked, this, [this] { isMaximized() ? showNormal() : showMaximized(); });
    connect(m_comp, &QAbstractButton::clicked, this, [this] { setCompacto(!m_compacto); });
    connect(m_play, &QAbstractButton::clicked, c, &Controlador::alternar);
    connect(m_det, &QAbstractButton::clicked, c, &Controlador::detener);
    connect(m_ant, &QAbstractButton::clicked, c, &Controlador::anterior);
    connect(m_sig, &QAbstractButton::clicked, c, &Controlador::siguiente);
    connect(m_alea, &QAbstractButton::clicked, this, [this] { m_c->cola.setAleatorio(!m_c->cola.aleatorio()); mostrarEstado(); });
    connect(m_rep, &QAbstractButton::clicked, this, [this] { m_c->cola.setRepeticion(Cola::Repeticion((int(m_c->cola.repeticion()) + 1) % 3)); mostrarEstado(); });
    connect(m_mudo, &QAbstractButton::clicked, this, [this] { m_c->setSilencio(!m_c->silencio()); });
    connect(m_eq, &QAbstractButton::clicked, this, [this] { auto a = m_c->ecualizador(); a.activo = !a.activo; m_c->setEcualizador(a); m_pag[PSonido]->refrescar(); mostrarEstado(); });
    connect(m_verCola, &QAbstractButton::clicked, this, [this] { bool &v = enGestion() ? m_colaEnGestion : m_colaVisible; v = !v; moverCola(); });
    connect(m_avance, &Deslizador::soltado, this, [this](double v) { m_c->buscar(qint64(v)); });
    connect(m_vol, &Deslizador::cambiado, this, [this](double v) { m_c->setVolumen(v); });
    connect(c, &Controlador::volumenCambiado, this, [this](double v, bool) { m_vol->setValor(v); mostrarEstado(); });
    connect(c, &Controlador::pistaCambiada, this, &Ventana::mostrarPista);
    connect(c, &Controlador::saltoHecho, this, [this] { QTimer::singleShot(80, this, &Ventana::latido); });
    connect(c, &Controlador::aviso, m_aviso, &Aviso::mostrar);
    connect(c, &Controlador::restaurada, this, [this] { m_pag[PSonido]->refrescar(); mostrarEstado(); resumenCola(); });
    connect(&c->motor, &Motor::estadoCambiado, this, [this] { mostrarEstado(); });
    connect(&c->motor, &Motor::salidaAbierta, this, [this] { mostrarEstado(); });
    connect(&c->motor, &Motor::pistaIniciada, this, [this] { mostrarEstado(); });
    connect(c, &Controlador::bibliotecaCambiada, this, [this] {
        for (int i = PArtistas; i <= PListas; ++i) m_vieja[i] = true;
        m_vieja[PMas] = true;
        const int a = m_pila->currentIndex();
        if ((a >= PArtistas && a <= PListas) || a == PMas) { m_vieja[a] = false; m_pag[a]->refrescar(); }
    });
    connect(&c->caratulas, &CargadorCaratulas::lista, this, [this](qint64 id) { if (id == m_caratulaDe) if (auto *p = m_c->caratulas.pedir(id)) m_visual->panel()->setCaratula(p->toImage()); });
    connect(&c->cola, &Cola::ordenCambiado, this, &Ventana::resumenCola);
    connect(&c->cola, &QAbstractItemModel::modelReset, this, &Ventana::resumenCola);
    connect(m_cola, &QListView::doubleClicked, this, [this](const QModelIndex &i) { m_c->cola.limpiarFallidas(); m_c->reproducirFila(i.row()); });
    connect(m_cola, &QWidget::customContextMenuRequested, this, &Ventana::menuCola);
    connect(m_colaAbrir, &QPushButton::clicked, this, &Ventana::abrirArchivos);
    connect(m_colaVaciar, &QPushButton::clicked, this, [this] { m_c->detener(); m_c->cola.vaciar(); });
    connect(m_colaGuardar, &QPushButton::clicked, this, &Ventana::guardarCola);
    m_tBusca.setSingleShot(true); m_tBusca.setInterval(220);
    connect(m_buscar, &QLineEdit::textChanged, &m_tBusca, qOverload<>(&QTimer::start));
    connect(&m_tBusca, &QTimer::timeout, this, [this] {
        if (!m_pag[m_pila->currentIndex()]->admiteBusqueda()) { if (m_buscar->text().isEmpty()) return; irA(PCanciones); }
        m_pag[m_pila->currentIndex()]->buscar(m_buscar->text());
    });
    m_t.setInterval(200);
    connect(&m_t, &QTimer::timeout, this, &Ventana::latido);
    m_animCola.setDuration(260); m_animCola.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_animCola, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_anchoCola = v.toDouble(); distribuir(); update(); });
    m_animTam.setDuration(320); m_animTam.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&m_animTam, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { resize(v.toSize()); });
    connect(&m_animTam, &QVariantAnimation::finished, this, [this] { if (m_compacto) setFixedSize(size()); else { setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX); setMinimumSize(880, 560); } });

    atajos();
    elegirPiel(c->ajustes.value("apariencia/piel", 0).toInt());
    m_visual->panel()->setTipo(c->ajustes.value("apariencia/visualizacion", 0).toInt());
    m_mini->setTipo(PanelVisual::Barras);
    resize(c->ajustes.value("apariencia/tamano", QSize(1080, 680)).toSize().expandedTo(QSize(880, 560)));
    m_colaVisible = c->ajustes.value("apariencia/cola", true).toBool(); m_anchoCola = m_colaVisible ? 1 : 0;
    mostrarPista({}); mostrarEstado(); resumenCola();
    irA(c->bib.carpetas().isEmpty() ? int(PAjustes) : c->ajustes.value("apariencia/pagina", int(PVisual)).toInt());
    distribuir();
}

void Ventana::atajos() {
    const auto a = [this](const QKeySequence &k, auto f) { auto *s = new QShortcut(k, this); connect(s, &QShortcut::activated, this, f); };
    a(Qt::Key_Space, [this] { m_c->alternar(); });
    a(QKeySequence("Ctrl+Right"), [this] { m_c->siguiente(); });
    a(QKeySequence("Ctrl+Left"), [this] { m_c->anterior(); });
    a(QKeySequence("Alt+Right"), [this] { m_c->buscar(m_c->motor.posicionMs() + 10000); });
    a(QKeySequence("Alt+Left"), [this] { m_c->buscar(m_c->motor.posicionMs() - 10000); });
    a(QKeySequence("Ctrl+Up"), [this] { m_c->setVolumen(m_c->volumen() + 0.04); });
    a(QKeySequence("Ctrl+Down"), [this] { m_c->setVolumen(m_c->volumen() - 0.04); });
    a(QKeySequence("Ctrl+F"), [this] { if (!m_compacto) { m_buscar->setFocus(); m_buscar->selectAll(); } });
    a(QKeySequence("Ctrl+O"), [this] { abrirArchivos(); });
    a(QKeySequence("Ctrl+M"), [this] { setCompacto(!m_compacto); });
    a(QKeySequence("Ctrl+Q"), [] { QApplication::quit(); });
    a(Qt::Key_F11, [this] { if (!m_compacto) { irA(PVisual); m_visual->pantallaCompleta(); } });
    for (int i = 0; i < 10; ++i) a(QKeySequence(QString("Ctrl+%1").arg((i + 1) % 10)), [this, i] { if (!m_compacto) irA(i); });
    auto *q = new QShortcut(Qt::Key_Delete, m_cola); q->setContext(Qt::WidgetShortcut);
    connect(q, &QShortcut::activated, this, [this] { QVector<int> f; for (const auto &i : m_cola->selectionModel()->selectedIndexes()) f << i.row(); m_c->cola.quitar(f); });
}

// Comparar y organizar necesitan espacio: ahí la cola se recoge, salvo que se pida verla.
bool Ventana::enGestion() const { const int i = m_pila->currentIndex(); return (i == PDuplicados || i == POrganizar || i == PNombres) && width() < 1500; }
void Ventana::moverCola() {
    const double d = (enGestion() ? m_colaEnGestion : m_colaVisible) ? 1.0 : 0.0;
    mostrarEstado();
    if (std::abs((m_animCola.state() == QAbstractAnimation::Running ? m_animCola.endValue().toDouble() : m_anchoCola) - d) < 0.01) return;
    if (!isVisible()) { m_anchoCola = d; distribuir(); return; }
    m_animCola.stop(); m_animCola.setStartValue(m_anchoCola); m_animCola.setEndValue(d); m_animCola.start();
}

void Ventana::irA(int i) {
    i = std::clamp(i, 0, int(m_pag.size()) - 1);
    m_sec[i]->setChecked(true);
    m_pila->setCurrentIndex(i);
    moverCola();
    if (m_pag[i]->admiteBusqueda() && !m_buscar->text().isEmpty()) { m_vieja[i] = false; m_pag[i]->buscar(m_buscar->text()); }
    else if (m_vieja[i]) { m_vieja[i] = false; m_pag[i]->admiteBusqueda() ? m_pag[i]->buscar({}) : m_pag[i]->refrescar(); }
    // Si se borró la búsqueda, la página se relee la próxima vez.
    for (int k = PArtistas; k <= PGeneros; ++k) if (k != i && !m_buscar->text().isEmpty()) m_vieja[k] = true;
}

void Ventana::elegirPiel(int i) {
    usarPiel(i);
    m_c->ajustes.setValue("apariencia/piel", indicePiel());
    qApp->setStyleSheet(hojaDeEstilo(piel()));
    const QPixmap l = logotipo(64);
    setWindowIcon(QIcon(l));
    for (auto *p : m_pag) p->pielCambiada();
    m_mini->pielCambiada();
    m_fondo = QPixmap();
    update();
    for (auto *w : findChildren<QWidget *>()) w->update();
}

// ---------------------------------------------------------------- distribución y dibujo

QRectF Ventana::rectCubierta() const { return m_compacto ? QRectF(0, 0, width(), height()) : QRectF(0, height() - CUB, width(), CUB); }

void Ventana::distribuir() {
    const int w = width(), h = height();
    const bool g = !m_compacto;
    for (QWidget *x : std::initializer_list<QWidget *>{m_pila, m_buscar, m_det, m_alea, m_rep, m_vol, m_mudo, m_eq, m_verCola, m_max}) x->setVisible(g);
    for (auto *x : m_sec) x->setVisible(g);
    const bool cola = g && m_anchoCola > 0.02;
    for (QWidget *x : std::initializer_list<QWidget *>{m_cola, m_colaTit, m_colaRes, m_colaAbrir, m_colaVaciar, m_colaGuardar}) x->setVisible(cola);
    m_mini->setVisible(m_compacto);
    m_logo->setGeometry(8, 4, 32, 32);
    int x = w - 14;
    for (auto *b : {m_cerrar, m_max, m_min, m_comp}) { if (!g && b == m_max) continue; x -= 26; b->setGeometry(x, 9, 24, 18); x -= 2; }
    if (m_compacto) {
        m_led->setGeometry(16, 42, 250, 76);
        m_ant->setGeometry(282, 60, 38, 38); m_play->setGeometry(320, 48, 62, 62); m_sig->setGeometry(382, 60, 38, 38);
        m_mini->setGeometry(434, 42, w - 450, 76);
        m_avance->setGeometry(16, 122, w - 32, 18);
        return;
    }
    m_buscar->setGeometry(x - 236, 6, 224, 24);
    int y = TIT + 10;
    static const int orden[] = {PVisual, PArtistas, PAlbumes, PCanciones, PGeneros, PListas, PMas, PDuplicados, PNombres, POrganizar, PSonido, PCelular, PAjustes, PDiagnostico};
    const int paso = std::clamp((h - TIT - CUB - 10 - 24) / int(std::size(orden)), 25, 33);
    for (int i : orden) { if (i == PDuplicados || i == PSonido) y += 8; m_sec[i]->setGeometry(8, y, LAT - 8, paso - 2); y += paso; }
    const int ac = int(COLA * m_anchoCola), xc = w - 12 - ac;
    m_pila->setGeometry(LAT + 5, TIT + 9, (ac ? xc - 8 : w - 12) - LAT - 9, h - TIT - CUB - 18);
    if (cola) {
        const int q = w - 12 - ac + 8, a = COLA - 16;
        m_colaTit->setGeometry(q, TIT + 12, a, 22); m_colaRes->setGeometry(q, TIT + 33, a, 16);
        m_cola->setGeometry(q - 5, TIT + 54, a + 10, h - TIT - CUB - 54 - 46);
        const int yb = h - CUB - 38;
        m_colaAbrir->setGeometry(q, yb, 80, 24); m_colaGuardar->setGeometry(q + 86, yb, 84, 24); m_colaVaciar->setGeometry(q + 176, yb, 76, 24);
    }
    const int t = h - CUB, cx = w / 2;
    m_avance->setGeometry(20, t + 6, w - 40, 20);
    m_led->setGeometry(24, t + 32, std::clamp(cx - 24 - 158, 220, 380), 74);
    m_play->setGeometry(cx - 38, t + 28, 76, 76);
    m_ant->setGeometry(cx - 86, t + 44, 46, 46); m_sig->setGeometry(cx + 40, t + 44, 46, 46); m_det->setGeometry(cx - 124, t + 50, 36, 36);
    m_alea->setGeometry(cx + 96, t + 44, 34, 20); m_rep->setGeometry(cx + 96, t + 70, 34, 20);
    const int xv = w - 24 - 190;
    m_mudo->setGeometry(xv, t + 44, 30, 22); m_vol->setGeometry(xv + 34, t + 40, 156, 30);
    m_eq->setGeometry(xv + 92, t + 76, 46, 22); m_verCola->setGeometry(xv + 144, t + 76, 46, 22);
}

void Ventana::paintEvent(QPaintEvent *) {
    protegido("Dibujo de la ventana", [this] {
        const qreal d = devicePixelRatioF();
        if (m_fondo.isNull() || m_fondo.size() != size() * d) {
            m_fondo = QPixmap(size() * d);
            m_fondo.setDevicePixelRatio(d);
            m_fondo.fill(Qt::transparent);
            QPainter p(&m_fondo);
            p.setRenderHint(QPainter::Antialiasing);
            const Piel &k = piel();
            const bool mx = isMaximized() || isFullScreen();
            const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
            const QPainterPath s = siluetaVentana(r, m_compacto && k.silueta == 0 ? 1 : k.silueta, mx);
            QLinearGradient g(0, 0, 0, height());
            const double c = 1.0 - double(CUB) / height();
            g.setColorAt(0, k.alto); g.setColorAt(m_compacto ? 0.25 : double(TIT) / height(), k.medio);
            if (!m_compacto) { g.setColorAt(c * 0.6, mezclar(k.medio, k.bajo, 0.45)); g.setColorAt(c, mezclar(k.medio, k.alto, 0.25)); g.setColorAt(c + 0.06, k.medio); }
            g.setColorAt(1, k.bajo);
            p.fillPath(s, g);
            p.save();
            p.setClipPath(s);
            if (k.metal) { p.setOpacity(k.medio.lightness() > 150 ? 0.9 : 0.6); p.drawTiledPixmap(rect(), texturaMetal()); p.setOpacity(1); }
            // Brillo de la barra de título
            QPainterPath b; b.moveTo(0, 0); b.lineTo(width(), 0); b.lineTo(width(), TIT * 0.42); b.cubicTo(width() * 0.7, TIT * 0.62, width() * 0.3, TIT * 0.40, 0, TIT * 0.66); b.closeSubpath();
            QLinearGradient bl(0, 0, 0, TIT * 0.66); bl.setColorAt(0, QColor(255, 255, 255, 150)); bl.setColorAt(1, QColor(255, 255, 255, 35)); p.fillPath(b, bl);
            if (!m_compacto) {
                // La cubierta inferior sube en una curva alrededor del botón de reproducir
                const double t = height() - CUB, cx = width() / 2.0;
                QPainterPath q; q.moveTo(-2, t + 30); q.lineTo(cx - 190, t + 30); q.cubicTo(cx - 120, t + 30, cx - 105, t + 22, cx - 60, t + 22); q.lineTo(cx + 60, t + 22); q.cubicTo(cx + 105, t + 22, cx + 120, t + 30, cx + 190, t + 30); q.lineTo(width() + 2, t + 30);
                QPainterPath z = q; z.lineTo(width() + 2, height() + 2); z.lineTo(-2, height() + 2); z.closeSubpath();
                QLinearGradient zg(0, t + 22, 0, height()); QColor z0 = mezclar(k.alto, Qt::white, 0.1), z1 = k.bajo; z0.setAlphaF(0.42f); z1.setAlphaF(0.55f); zg.setColorAt(0, z0); zg.setColorAt(0.35, mezclar(z0, z1, 0.6)); zg.setColorAt(1, z1); p.fillPath(z, zg);
                p.setPen(QPen(QColor(0, 0, 0, 90), 1)); p.setBrush(Qt::NoBrush); p.drawPath(q); p.setPen(QPen(QColor(255, 255, 255, 95), 1)); p.drawPath(q.translated(0, 1));
                // Aro donde descansa el botón
                p.setPen(Qt::NoPen); QRadialGradient hh(QPointF(cx, t + 66), 50); hh.setColorAt(0.7, QColor(0, 0, 0, 110)); hh.setColorAt(1, QColor(0, 0, 0, 0)); p.setBrush(hh); p.drawEllipse(QPointF(cx, t + 67), 50, 50);
            }
            p.restore();
            p.setBrush(Qt::NoBrush);
            if (!mx) { p.setPen(QPen(k.borde, 1)); p.drawPath(s); QColor f = k.filo; f.setAlphaF(0.75f); p.setPen(QPen(f, 1.2)); p.save(); p.translate(1.3, 1.3); p.scale((width() - 2.6) / width(), (height() - 2.6) / height()); p.drawPath(s); p.restore(); }
            QFont f = font(); f.setBold(true); f.setPixelSize(15); f.setLetterSpacing(QFont::AbsoluteSpacing, 0.6); p.setFont(f);
            const QRectF tr(46, 3, 200, TIT - 4);
            const bool claro = k.rotulo.lightness() > 150;
            p.setPen(claro ? QColor(0, 0, 0, 120) : QColor(255, 255, 255, 170)); p.drawText(tr.translated(0, 1), Qt::AlignVCenter, "Lumo");
            p.setPen(k.rotulo); p.drawText(tr, Qt::AlignVCenter, "Lumo");
        }
        QPainter p(this);
        p.drawPixmap(0, 0, m_fondo);
        if (!m_compacto) {
            const int ac = int(COLA * m_anchoCola);
            const QColor &f = piel().panel;
            pintarHueco(p, QRectF(LAT, TIT + 4, (ac ? width() - 12 - ac - 6 : width() - 10) - LAT, height() - TIT - CUB - 8), 10, f);
            if (ac > 4) pintarHueco(p, QRectF(width() - 10 - ac, TIT + 4, ac, height() - TIT - CUB - 8), 10, f);
        }
    });
}
void Ventana::resizeEvent(QResizeEvent *) { distribuir(); }
void Ventana::changeEvent(QEvent *e) { if (e->type() == QEvent::WindowStateChange) { m_fondo = QPixmap(); m_max->setToolTip(isMaximized() ? "Restaurar" : "Maximizar"); update(); mostrarEstado(); } QWidget::changeEvent(e); }

Qt::Edges Ventana::borde(const QPoint &p) const {
    Qt::Edges e;
    if (isMaximized() || m_compacto) return e;
    if (p.x() < 7) e |= Qt::LeftEdge;
    if (p.x() > width() - 8) e |= Qt::RightEdge;
    if (p.y() < 5) e |= Qt::TopEdge;
    if (p.y() > height() - 9) e |= Qt::BottomEdge;
    return e;
}
void Ventana::mouseMoveEvent(QMouseEvent *e) {
    const auto b = borde(e->position().toPoint());
    if (b == (Qt::LeftEdge | Qt::TopEdge) || b == (Qt::RightEdge | Qt::BottomEdge)) setCursor(Qt::SizeFDiagCursor);
    else if (b == (Qt::RightEdge | Qt::TopEdge) || b == (Qt::LeftEdge | Qt::BottomEdge)) setCursor(Qt::SizeBDiagCursor);
    else if (b & (Qt::LeftEdge | Qt::RightEdge)) setCursor(Qt::SizeHorCursor);
    else if (b) setCursor(Qt::SizeVerCursor);
    else unsetCursor();
}
void Ventana::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton || !windowHandle()) return;
    // Solo el cuerpo de la ventana la mueve; un clic en un espacio vacío de los paneles no.
    const QPoint q = e->position().toPoint();
    if (!m_compacto && q.y() > TIT + 4 && q.y() < height() - CUB && q.x() > LAT) if (!borde(q)) return;
    if (const auto b = borde(e->position().toPoint())) windowHandle()->startSystemResize(b);
    else windowHandle()->startSystemMove();
}
void Ventana::mouseDoubleClickEvent(QMouseEvent *e) { if (m_compacto) setCompacto(false); else if (e->position().y() < TIT) isMaximized() ? showNormal() : showMaximized(); }

void Ventana::setCompacto(bool c, bool animar) {
    if (c == m_compacto) return;
    if (c && isMaximized()) showNormal();
    if (c) m_antes = geometry();
    m_compacto = c;
    m_fondo = QPixmap();
    setMinimumSize(200, 100); setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    const QSize d = c ? QSize(600, 150) : (m_antes.isValid() ? m_antes.size() : QSize(1080, 680));
    m_animTam.stop();
    if (animar) { m_animTam.setStartValue(size()); m_animTam.setEndValue(d); m_animTam.start(); }
    else { resize(d); if (c) setFixedSize(d); else setMinimumSize(880, 560); }
    m_comp->setToolTip(c ? "Volver a la ventana completa (Ctrl+M)" : "Modo compacto (Ctrl+M)");
    distribuir();
    update();
}

// ---------------------------------------------------------------- estado

void Ventana::mostrarPista(const Pista &p) {
    if (!p.id) { m_led->setTextos("Lumo", "Listo para sonar"); return; }
    m_led->setTextos(p.titulo, artistaCompleto(p) + " · " + p.album);
    m_visual->panel()->setPista(p.titulo, artistaCompleto(p) + " · " + p.album);
    setWindowTitle(p.titulo + " – " + p.artista);
    m_caratulaDe = p.id;
    m_visual->panel()->setCaratula({});
    if (auto *x = m_c->caratulas.pedir(p.id)) m_visual->panel()->setCaratula(x->toImage());
    const int f = m_c->cola.actual();
    if (f >= 0) m_cola->scrollTo(m_c->cola.index(f, 0));
}
void Ventana::mostrarEstado() {
    const auto e = m_c->motor.estado();
    const bool suena = e == Motor::Reproduciendo;
    m_play->setIcono(suena ? Icono::Pausa : Icono::Reproducir);
    m_play->setToolTip(suena ? "Pausar (barra espaciadora)" : "Reproducir (barra espaciadora)"); m_play->setAccessibleName(suena ? "Pausar" : "Reproducir");
    m_alea->setAcento(m_c->cola.aleatorio()); m_alea->setToolTip(m_c->cola.aleatorio() ? "Orden aleatorio: activado" : "Orden aleatorio: desactivado");
    const auto r = m_c->cola.repeticion();
    m_rep->setAcento(r != Cola::Nada); m_rep->setIcono(r == Cola::Una ? Icono::RepetirUna : Icono::Repetir); m_rep->setToolTip(r == Cola::Una ? "Repetir: una canción" : r == Cola::Todo ? "Repetir: toda la cola" : "Repetir: no");
    m_mudo->setIcono(m_c->silencio() ? Icono::Silencio : Icono::Altavoz); m_mudo->setToolTip(m_c->silencio() ? "Volver a oír" : "Silenciar"); m_vol->setValor(m_c->volumen());
    m_eq->setAcento(m_c->ecualizador().activo); m_verCola->setAcento(enGestion() ? m_colaEnGestion : m_colaVisible);
    m_led->setMovimiento(suena && !isMinimized());
    m_avance->setEnabled(e != Motor::Detenido);
    // Sin música en marcha o minimizado, este reloj se detiene.
    if (suena && !isMinimized()) { if (!m_t.isActive()) m_t.start(); } else m_t.stop();
    QString f;
    if (e != Motor::Detenido) {
        const auto i = m_c->motor.infoActual();
        const int s = m_c->motor.canalesSalida();
        if (i.frecuencia) f = QString("%1 · %2 kHz%3").arg(i.sinPerdida ? "Sin pérdida" : i.tasa ? QString("%1 kb/s").arg(i.tasa / 1000) : "Con pérdida").arg(i.frecuencia / 1000.0, 0, 'g', 4).arg(i.sinPerdida && i.bits ? QString(" · %1 bits").arg(i.bits) : QString())
                             + "\n" + (s == 8 ? "Salida 7.1" : s == 6 ? "Salida 5.1" : "Salida estéreo");
    }
    m_led->setFormato(f);
    latido();
}
void Ventana::latido() {
    const auto e = m_c->motor.estado();
    const qint64 p = e == Motor::Detenido ? 0 : m_c->motor.posicionMs(), t = e == Motor::Detenido ? 0 : std::max(m_c->motor.infoActual().duracionMs, m_c->actual().duracionMs);
    m_led->setTiempo(p, t);
    if (!m_avance->arrastrando()) { m_avance->setRango(0, double(std::max<qint64>(t, 1))); m_avance->setValor(double(p)); }
}
void Ventana::resumenCola() {
    const int n = m_c->cola.rowCount();
    const qint64 d = m_c->cola.duracionTotal();
    m_colaRes->setText(n == 0 ? "La cola está vacía" : QString("%L1 %2%3").arg(n).arg(n == 1 ? "canción" : "canciones").arg(d ? " · " + duracionTexto(d) : QString()));
    m_colaVaciar->setEnabled(n); m_colaGuardar->setEnabled(n);
}

// ---------------------------------------------------------------- menús y archivos

void Ventana::abrirArchivos() {
    QStringList f; for (const auto &e : extensionesAudio()) f << "*." + e;
    const QStringList r = QFileDialog::getOpenFileNames(this, "Abrir archivos de audio", QDir::homePath(), "Audio (" + f.join(' ') + " *.m3u *.m3u8 *.pls);;Todos los archivos (*)");
    if (!r.isEmpty()) m_c->abrir(r);
}
void Ventana::menuPrincipal() {
    QMenu m(this);
    m.addAction("Abrir archivos…\tCtrl+O", this, &Ventana::abrirArchivos);
    m.addAction("Abrir una carpeta…", this, [this] { const QString d = QFileDialog::getExistingDirectory(this, "Abrir una carpeta", QDir::homePath()); if (!d.isEmpty()) m_c->abrir({d}); });
    m.addSeparator();
    QMenu *p = m.addMenu("Piel");
    for (int i = 0; i < pieles().size(); ++i) { auto *a = p->addAction(pieles()[i].nombre, this, [this, i] { elegirPiel(i); m_pag[PAjustes]->refrescar(); }); a->setCheckable(true); a->setChecked(i == indicePiel()); }
    m.addAction(m_compacto ? "Ventana completa\tCtrl+M" : "Modo compacto\tCtrl+M", this, [this] { setCompacto(!m_compacto); });
    m.addAction("Visualización a pantalla completa\tF11", this, [this] { if (m_compacto) setCompacto(false, false); irA(PVisual); m_visual->pantallaCompleta(); });
    m.addSeparator();
    m.addAction("Acerca de Lumo", this, [this] { QMessageBox::about(this, "Lumo", QString("<b>Lumo %1</b><br>Reproductor de música para Linux.<br>Usa Qt %2 y las bibliotecas de FFmpeg.").arg(LUMO_VERSION, qVersion())); });
    m.addAction("Salir\tCtrl+Q", qApp, &QApplication::quit);
    m.exec(m_logo->mapToGlobal(QPoint(0, m_logo->height())));
}
void Ventana::menuCola(const QPoint &q) {
    QVector<int> f; QVector<qint64> ids;
    for (const auto &i : m_cola->selectionModel()->selectedIndexes()) f << i.row();
    std::sort(f.begin(), f.end());
    for (int x : f) ids << m_c->cola.idEn(x);
    QMenu m(this);
    if (!f.isEmpty()) {
        m.addAction("Reproducir", this, [this, f] { m_c->cola.limpiarFallidas(); m_c->reproducirFila(f[0]); });
        TablaPistas::menuComun(m, m_c, ids, this);
        m.addAction("Quitar de la cola", this, [this, f] { m_c->cola.quitar(f); });
        m.addSeparator();
    }
    m.addAction("Mezclar la cola", this, [this] { m_c->cola.revolver(); });
    m.exec(m_cola->viewport()->mapToGlobal(q));
}
void Ventana::guardarCola() {
    bool ok = false;
    const QString n = QInputDialog::getText(this, "Guardar la cola", "Nombre de la lista:", QLineEdit::Normal, {}, &ok).trimmed();
    if (ok && !n.isEmpty()) protegido("Listas", [&] { m_c->bib.agregarALista(m_c->bib.crearLista(n), m_c->cola.ids()); emit m_c->bibliotecaCambiada(); m_c->avisar("Lista guardada: " + n); });
}
void Ventana::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void Ventana::dropEvent(QDropEvent *e) { QStringList r; for (const auto &u : e->mimeData()->urls()) if (u.isLocalFile()) r << u.toLocalFile(); if (!r.isEmpty()) { e->acceptProposedAction(); m_c->abrir(r); } }
void Ventana::closeEvent(QCloseEvent *e) {
    if (!m_compacto && !isMaximized()) m_c->ajustes.setValue("apariencia/tamano", size());
    m_c->ajustes.setValue("apariencia/cola", m_colaVisible);
    m_c->ajustes.setValue("apariencia/pagina", m_pila->currentIndex());
    e->accept();
    QApplication::quit();
}
