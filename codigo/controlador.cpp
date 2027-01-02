// SPDX-License-Identifier: GPL-3.0-or-later
#include "controlador.h"
#include "registro.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <malloc.h>

static QString archivoAjustes() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/lumo/lumo.conf"; }

Controlador::Controlador(const QString &base, QObject *p)
    : QObject(p), bib(base), cola(&bib, nullptr), caratulas(&bib, nullptr), explorador(base), borrador(base, nullptr), copiador(base, nullptr), portadas(base, nullptr), ajustes(archivoAjustes(), QSettings::IniFormat), m_base(base) {
    if (ajustes.status() != QSettings::NoError) {
        // Un archivo de ajustes ilegible no debe impedir que el programa abra.
        Registro::error("Ajustes", "El archivo de ajustes estaba dañado; se usan los valores iniciales");
        ajustes.clear();
    }
    connect(&motor, &Motor::pistaIniciada, this, [this](qint64 f, const InfoAudio &) {
        protegido("Cambio de canción", [&] {
            cola.setActual(f);
            m_pista = cola.pistaEn(cola.actual());
            m_oido = 0; m_contada = false;
            emit pistaCambiada(m_pista);
            m_preparada = 0;
            preparar();
            m_guardar.start();
        });
    });
    connect(&motor, &Motor::colaTerminada, this, [this] {
        protegido("Fin de la cola", [&] {
            // Puede quedar algo por sonar si la siguiente falló al prepararse.
            const int s = cola.siguiente(cola.fichaActual(), true);
            if (s >= 0 && cola.rowCount() > 0) reproducirFila(s);
        });
    });
    connect(&motor, &Motor::errorPista, this, &Controlador::alFallar);
    connect(&motor, &Motor::busquedaPendiente, this, [this](qint64 ms) { if (const int f = cola.actual(); f >= 0) reproducirFila(f, ms); });
    connect(&motor, &Motor::errorSalida, this, [this](const QString &e) { avisar(e, true); });
    connect(&motor, &Motor::salidaRecuperada, this, [this] { avisar("El sonido volvió a funcionar"); });
    connect(&cola, &Cola::ordenCambiado, this, [this] { m_guardar.start(); if (motor.estado() != Motor::Detenido) preparar(); });
    connect(&cola, &Cola::archivosSoltados, this, [this](const QStringList &r, int d) { protegido("Archivos soltados", [&] { cola.insertar(d, resolver(r)); }); });
    connect(&explorador, &Explorador::hayCambios, this, [this] { emit bibliotecaCambiada(); });
    connect(&explorador, &Explorador::terminado, this, [this](int t, int n, int q, int f) {
        emit bibliotecaCambiada();
        cola.olvidar();
        if (n || q || m_analisis.total() == 0) analizar();
        if (n && ajustes.value("caratulas/automatico", false).toBool()) descargarCaratulas();
        if (n || q || f) avisar(QString("Biblioteca actualizada: %1 canciones, %2 nuevas o modificadas, %3 retiradas%4").arg(t).arg(n).arg(q).arg(f ? QString(", %1 archivos dañados omitidos").arg(f) : QString()), f > 0);
    });
    protegido("Borrar canciones", [&] { bib.conciliarBorrados(); });
    qRegisterMetaType<ResultadoBorrado>();
    ModeloPistas::repetidas = &m_analisis.ids;
    m_hilos.setMaxThreadCount(1);
    m_tAnalisis.setSingleShot(true); m_tAnalisis.setInterval(1500);
    connect(&m_tAnalisis, &QTimer::timeout, this, &Controlador::analizar);
    qRegisterMetaType<ResultadoCopia>();
    connect(&copiador, &Copiador::terminado, this, [this](const ResultadoCopia &r) {
        copiador.wait();
        QString t = r.copiadas ? QString("%L1 %2 a %3").arg(r.copiadas).arg(r.copiadas == 1 ? "canción copiada" : "canciones copiadas", r.celular) : QString("No se copió ninguna canción nueva");
        if (r.estaban) t += QString(". %L1 ya %2 en el celular").arg(r.estaban).arg(r.estaban == 1 ? "estaba" : "estaban");
        if (r.distintas) t += QString(". %L1 ya %2 con otro tamaño y no se %3").arg(r.distintas).arg(r.distintas == 1 ? "estaba" : "estaban", r.distintas == 1 ? "tocó" : "tocaron");
        if (!r.errores.isEmpty()) t += ". " + r.errores.last();
        else if (r.detenida) t += ". Se detuvo antes de terminar";
        else if (r.copiadas) t += ". Abre Lumo Móvil para que las reconozca";
        avisar(t, !r.errores.isEmpty());
        emit copiaTerminada(r);
        explorar();
    });
    qRegisterMetaType<ResultadoPortadas>(); qRegisterMetaType<Hallazgo>(); qRegisterMetaType<QVector<qint64>>();
    connect(&portadas, &Portadas::puesta, this, &Controlador::caratulaNueva);
    connect(&portadas, &Portadas::terminado, this, [this](const ResultadoPortadas &r) {
        portadas.wait();
        QString t = r.puestas ? QString("%L1 %2").arg(r.puestas).arg(r.puestas == 1 ? "carátula descargada" : "carátulas descargadas") : r.sin || r.antes ? QString("No aparecieron carátulas nuevas") : QString("Todos los álbumes revisados tienen carátula");
        if (r.sin) t += QString(". %L1 %2 en MusicBrainz").arg(r.sin).arg(r.sin == 1 ? "álbum no apareció" : "álbumes no aparecieron");
        if (r.antes) t += QString(". %L1 ya se %2 este mes sin resultado").arg(r.antes).arg(r.antes == 1 ? "había buscado" : "habían buscado");
        if (!r.error.isEmpty()) t += ". " + r.error; else if (r.detenida) t += ". Se detuvo antes de terminar";
        if (r.puestas || r.sin || r.antes || !r.error.isEmpty()) avisar(t, !r.error.isEmpty());
        emit caratulasBuscadas(r);
    });
    connect(&borrador, &Borrador::terminado, this, [this](const ResultadoBorrado &r) { borrador.wait(); protegido("Borrar canciones", [&] { alBorrar(r); }); });
    connect(&organizador, &Organizador::aplicado, this, [this](const QVector<QPair<QString, QString>> &m, const QString &, bool) { alMover(m); });
    connect(&organizador, &Organizador::simulado, this, [this] { explorar(); });
    connect(&organizador, &Organizador::fallo, this, [this] { explorar(); });
    connect(&corrector, &Corrector::aplicado, this, [this](const QVector<QPair<QString, QString>> &m, const QString &, bool) { alMover(m); });
    connect(&corrector, &Corrector::simulado, this, [this] { explorar(); });
    connect(&corrector, &Corrector::fallo, this, [this] { explorar(); });
    m_tOido.setInterval(1000);
    connect(&m_tOido, &QTimer::timeout, this, [this] {
        if (m_contada || !m_pista.id || motor.estado() != Motor::Reproduciendo) return;
        m_oido += 1000;
        const qint64 d = std::max(motor.infoActual().duracionMs, m_pista.duracionMs), meta = d > 0 ? std::clamp<qint64>(d / 2, 5000, 240000) : 60000;
        if (m_oido < meta) return;
        m_contada = true;
        protegido("Escuchas", [&] { bib.anotarEscucha(m_pista); emit escuchaAnotada(); });
    });
    connect(&motor, &Motor::estadoCambiado, this, [this](int e) { if (e == Motor::Reproduciendo) { if (!m_tOido.isActive()) m_tOido.start(); } else m_tOido.stop(); }); // en silencio no gasta nada
    m_guardar.setSingleShot(true);
    m_guardar.setInterval(3000);
    connect(&m_guardar, &QTimer::timeout, this, &Controlador::guardarSesion);

    servidor = new Servidor(base, QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/lumo/conversiones");
    connect(servidor, &Servidor::estado, this, [this](bool a, const QString &d) { if (a) puente.iniciar(d.toInt()); else puente.detener(); });
    servidor->moveToThread(&m_hiloServidor);
    m_hiloServidor.start();
}

Controlador::~Controlador() {
    guardarSesion();
    explorador.detener();
    borrador.detener();
    copiador.detener(); copiador.wait();
    portadas.detener(); portadas.wait();
    puente.detener();
    m_pararAnalisis = true;
    m_hilos.waitForDone();
    ModeloPistas::repetidas = nullptr;
    QMetaObject::invokeMethod(servidor, [s = servidor] { delete s; }, Qt::BlockingQueuedConnection);
    m_hiloServidor.quit();
    m_hiloServidor.wait();
}

void Controlador::avisar(const QString &t, bool e) { emit aviso(t, e); }

void Controlador::reproducirIds(const QVector<qint64> &ids, int i) {
    if (ids.isEmpty()) return;
    cola.reemplazar(ids, cola.aleatorio() && i < 0 ? int(QRandomGenerator::global()->bounded(ids.size())) : std::max(0, i));
    reproducirFila(std::max(0, cola.actual()));
}

void Controlador::reproducirFila(int f, qint64 ms, bool enPausa) {
    if (f < 0 || f >= cola.rowCount()) return;
    const Pista p = cola.pistaEn(f);
    const qint64 fi = cola.ficha(f);
    cola.setActual(fi);
    if (!p.id) { alFallar(fi, "La canción ya no está en la biblioteca", 0); return; }
    m_pista = p;
    m_preparada = 0;
    motor.reproducir(p.ruta, fi, ms, enPausa);
    preparar();
}

// Entrega al motor la canción que sigue, para que la encadene sin pausa.
void Controlador::preparar() {
    const int s = cola.siguiente(cola.fichaActual(), true);
    const qint64 fi = s >= 0 ? cola.ficha(s) : 0;
    if (fi == m_preparada && fi) { if (cola.repeticion() != Cola::Una) return; }
    m_preparada = fi;
    motor.prepararSiguiente(s >= 0 ? cola.pistaEn(s).ruta : QString(), fi);
}

void Controlador::alFallar(qint64 ficha, const QString &detalle, int etapa) {
    protegido("Canción con problemas", [&] {
        const int f = cola.filaDe(ficha);
        const Pista p = cola.pistaEn(f);
        Registro::error("Reproducción", (p.ruta.isEmpty() ? QString("Canción") : p.ruta) + ": " + detalle);
        avisar(QString("«%1» no se pudo reproducir: %2").arg(p.titulo.isEmpty() ? "Canción" : p.titulo, detalle), true);
        cola.marcarFallida(ficha);
        if (etapa == 1) { m_preparada = 0; preparar(); return; }
        if (etapa == 2) return; // el motor sigue solo con la que ya tenía preparada
        const int s = cola.siguiente(ficha, false);
        if (s >= 0) QMetaObject::invokeMethod(this, [this, s] { reproducirFila(s); }, Qt::QueuedConnection);
        else { motor.detener(); avisar("No queda ninguna canción de la cola que se pueda reproducir", true); }
    });
}

void Controlador::alternar() {
    switch (motor.estado()) {
    case Motor::Reproduciendo: motor.pausar(); break;
    case Motor::EnPausa: motor.reanudar(); break;
    case Motor::Detenido:
        cola.limpiarFallidas();
        if (cola.rowCount() > 0) reproducirFila(std::max(0, cola.actual()));
        else if (const auto ids = bib.ids({}, Biblioteca::PorArtista); !ids.isEmpty()) reproducirIds(ids, cola.aleatorio() ? -1 : 0);
        break;
    }
}
void Controlador::siguiente() { if (const int s = cola.siguiente(cola.fichaActual(), false); s >= 0) reproducirFila(s); else motor.detener(); }
void Controlador::anterior() {
    // Como en los reproductores clásicos: primero vuelve al inicio de la canción.
    if (motor.estado() != Motor::Detenido && motor.posicionMs() > 3000) { buscar(0); return; }
    if (const int s = cola.anterior(); s >= 0) reproducirFila(s);
}
void Controlador::buscar(qint64 ms) { motor.buscar(std::max<qint64>(0, ms)); emit saltoHecho(ms); m_guardar.start(); }

static void leerLista(const QString &archivo, QStringList &salida, int nivel);
static void reunir(const QString &r, QStringList &salida, int nivel = 0) {
    const QFileInfo f(r);
    const QString e = f.suffix().toLower();
    if (f.isDir()) {
        QStringList l;
        QDirIterator it(r, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) { const QString x = it.next(); if (esAudio(x)) l << x; }
        l.sort(Qt::CaseInsensitive);
        salida << l;
    } else if (e == "m3u" || e == "m3u8" || e == "pls") leerLista(r, salida, nivel);
    else salida << f.absoluteFilePath();
}
static void leerLista(const QString &archivo, QStringList &salida, int nivel) {
    QFile f(archivo);
    if (nivel > 3) return;
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error(("No se pudo leer la lista " + archivo).toStdString());
    const QByteArray b = f.read(8 * 1024 * 1024);
    QString t = QString::fromUtf8(b);
    if (t.contains(QChar(0xFFFD))) t = QString::fromLatin1(b);
    const QDir d = QFileInfo(archivo).absoluteDir();
    const bool pls = archivo.endsWith(".pls", Qt::CaseInsensitive);
    for (QString l : t.split('\n')) {
        l = l.trimmed();
        if (l.startsWith(QChar(0xFEFF))) l.remove(0, 1);
        if (pls) { if (!l.startsWith("File", Qt::CaseInsensitive)) continue; l = l.section('=', 1); }
        if (l.isEmpty() || l.startsWith('#')) continue;
        if (l.startsWith("file:")) l = QUrl(l).toLocalFile();
        else if (l.contains("://")) { Registro::aviso("Lista de reproducción", "Se omitió una dirección de internet: " + l); continue; }
        reunir(d.absoluteFilePath(l), salida, nivel + 1);
    }
}

QVector<qint64> Controlador::resolver(const QStringList &rutas) {
    QStringList l;
    for (const QString &r : rutas) protegido("Apertura de archivos", [&] { reunir(r, l); });
    QVector<qint64> ids;
    if (l.size() > 1) bib.base().transaction();
    for (const QString &r : l) protegido("Apertura de archivos", [&] { if (const qint64 id = bib.registrarSuelto(r)) ids << id; });
    if (l.size() > 1) bib.base().commit();
    if (ids.isEmpty() && !rutas.isEmpty()) avisar("No se encontró audio en lo que abriste", true);
    return ids;
}
void Controlador::abrir(const QStringList &rutas, bool r) {
    protegido("Apertura de archivos", [&] {
        const auto ids = resolver(rutas);
        if (ids.isEmpty()) return;
        if (r) reproducirIds(ids, 0); else cola.agregar(ids);
    });
}

void Controlador::setVolumen(double v) {
    m_volumen = std::clamp(v, 0.0, 1.0);
    motor.setVolumen(float(m_volumen));
    if (m_silencio && v > 0) setSilencio(false);
    ajustes.setValue("sonido/volumen", m_volumen);
    emit volumenCambiado(m_volumen, m_silencio);
}
void Controlador::setSilencio(bool s) { m_silencio = s; motor.setSilencio(s); emit volumenCambiado(m_volumen, s); }
void Controlador::setEcualizador(const AjusteEcualizador &a) {
    m_eq = a;
    motor.setEcualizador(a);
    ajustes.setValue("ecualizador/activo", a.activo);
    ajustes.setValue("ecualizador/preamplificacion", a.preamplificacion);
    QStringList g;
    for (float x : a.ganancia) g << QString::number(x, 'f', 1);
    ajustes.setValue("ecualizador/bandas", g);
}
void Controlador::setModo(ModoCanales m) { m_modo = m; motor.setModo(m); ajustes.setValue("sonido/canales", int(m)); }
void Controlador::setSalida(const QString &s) { motor.setSalida(s); ajustes.setValue("sonido/salida", s); }

QString Controlador::archivoSesion() const { return QFileInfo(m_base).absolutePath() + "/sesion.json"; }

void Controlador::guardarSesion() {
    protegido("Guardar la sesión", [&] {
        QJsonArray a;
        for (qint64 id : cola.ids()) a.append(id);
        QSaveFile f(archivoSesion()); // escritura atómica: un corte de energía no daña la anterior
        if (!f.open(QIODevice::WriteOnly)) throw std::runtime_error(f.errorString().toStdString());
        f.write(QJsonDocument(QJsonObject{{"cola", a}, {"fila", cola.actual()}, {"posicion", motor.estado() == Motor::Detenido ? 0 : motor.posicionMs()}, {"aleatorio", cola.aleatorio()}, {"repeticion", int(cola.repeticion())}}).toJson(QJsonDocument::Compact));
        if (!f.commit()) throw std::runtime_error(f.errorString().toStdString());
        ajustes.sync();
    });
}

void Controlador::restaurar() {
    protegido("Restaurar la sesión", [&] {
        setSalida(ajustes.value("sonido/salida").toString());
        setModo(ModoCanales(std::clamp(ajustes.value("sonido/canales", 0).toInt(), 0, 4)));
        setVolumen(ajustes.value("sonido/volumen", 0.8).toDouble());
        AjusteEcualizador e;
        e.activo = ajustes.value("ecualizador/activo", false).toBool();
        e.preamplificacion = std::clamp(ajustes.value("ecualizador/preamplificacion", 0).toFloat(), -12.f, 12.f);
        const auto g = ajustes.value("ecualizador/bandas").toStringList();
        for (int i = 0; i < BANDAS && i < g.size(); ++i) e.ganancia[size_t(i)] = std::clamp(g[i].toFloat(), -12.f, 12.f);
        setEcualizador(e);
        QFile f(archivoSesion());
        if (!f.open(QIODevice::ReadOnly)) return;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        QVector<qint64> ids;
        for (const auto &v : o["cola"].toArray()) ids << v.toInteger();
        cola.setAleatorio(o["aleatorio"].toBool());
        cola.setRepeticion(Cola::Repeticion(std::clamp(o["repeticion"].toInt(), 0, 2)));
        const int fila = o["fila"].toInt(-1);
        cola.reemplazar(ids, fila);
        // Se retoma en pausa, donde había quedado.
        if (fila >= 0 && fila < ids.size() && QFile::exists(cola.pistaEn(fila).ruta)) reproducirFila(fila, o["posicion"].toInteger(), true);
    });
    emit restaurada();
}

void Controlador::explorar() {
    if (explorador.isRunning() || ocupado() || bib.carpetas().isEmpty()) return;
    explorador.start(QThread::LowPriority);
}

void Controlador::activarServidor(bool a) {
    ajustes.setValue("servidor/activo", a);
    const int p = puerto();
    if (!a) puente.detener();
    QMetaObject::invokeMethod(servidor, [s = servidor, a, p] { a ? s->iniciar(p) : s->detener(); }, Qt::QueuedConnection);
}

// ---------------------------------------------------------------- borrar, organizar y duplicados

bool Controlador::libre() {
    if (ocupado()) { avisar("Espera a que termine la tarea en curso"); return false; }
    m_exploracionCortada |= explorador.isRunning();
    explorador.detener();
    return true;
}
bool Controlador::borrar(const PedidoBorrado &p) {
    if (p.ids.isEmpty() || !libre()) return false;
    borrador.empezar(p);
    return true;
}
void Controlador::alBorrar(const ResultadoBorrado &r) {
    if (!r.borradas.isEmpty()) {
        // En la cola, la copia conservada sigue en el lugar de la borrada.
        cola.cambiarIds(r.reemplazos);
        const QSet<qint64> fuera(r.borradas.begin(), r.borradas.end());
        const bool sonaba = motor.estado() != Motor::Detenido && fuera.contains(cola.idEn(cola.actual()));
        const bool pausa = motor.estado() == Motor::EnPausa;
        qint64 sigue = 0;
        if (sonaba) for (int f = cola.actual() + 1; f < cola.rowCount() && !sigue; ++f) if (!fuera.contains(cola.idEn(f))) sigue = cola.ficha(f);
        QVector<int> filas;
        for (int f = 0; f < cola.rowCount(); ++f) if (fuera.contains(cola.idEn(f))) filas << f;
        if (!filas.isEmpty()) cola.quitar(filas);
        cola.olvidar();
        if (sonaba) { if (sigue) reproducirFila(cola.filaDe(sigue), 0, pausa); else motor.detener(); }
        else if (const qint64 n = r.reemplazos.value(m_pista.id)) { m_pista = bib.pista(n); emit pistaCambiada(m_pista); volverAPreparar(); }
        else volverAPreparar();
        // El conteo cambia ya; el repaso completo viene después, sin detener nada.
        protegido("Duplicados", [&] { podarAnalisis(m_analisis, fuera, [this](const QVector<qint64> &v) { return bib.pistas(v); }, bib.ignorados(), opcionesDuplicados()); });
        emit bibliotecaCambiada();
        emit duplicadosCambiados();
        if (m_analizando) analizar(); else m_tAnalisis.start();
        m_guardar.start();
    }
    if (m_exploracionCortada) { m_exploracionCortada = false; explorar(); }
    const auto n = r.borradas.size();
    QString t = n ? QString("%L1 %2. Espacio %3: %4").arg(n).arg(r.definitivo ? (n == 1 ? "canción borrada" : "canciones borradas") : (n == 1 ? "canción movida a la papelera" : "canciones movidas a la papelera"), r.definitivo ? "liberado" : "que se libera al vaciarla", tamanoTexto(r.bytes)) : QString("No se borró ninguna canción");
    if (!r.errores.isEmpty()) t += QString(". %1 sin borrar: %2").arg(r.errores.size()).arg(r.errores[0].section(": ", 1));
    avisar(t, !r.errores.isEmpty());
    emit borradoTerminado(r);
}
bool Controlador::descargarCaratulas() {
    if (portadas.isRunning()) return false;
    portadas.empezar(caratulasEnCarpeta());
    return true;
}
bool Controlador::ponerCaratula(const QString &album, const QString &artista, const QByteArray &im) {
    bool si = false;
    protegido("Carátulas", [&] { si = Portadas::guardar(bib, album, artista, im, true, caratulasEnCarpeta()); if (si) caratulaNueva(bib.idsDeAlbum(album, artista)); });
    if (!si) avisar("No se pudo usar esa imagen", true);
    return si;
}
bool Controlador::quitarCaratula(const QString &album, const QString &artista) {
    bool si = false;
    protegido("Carátulas", [&] { si = Portadas::quitar(bib, album, artista); if (si) caratulaNueva(bib.idsDeAlbum(album, artista)); });
    return si;
}
void Controlador::caratulaNueva(const QVector<qint64> &ids) {
    caratulas.olvidar(ids);
    if (m_pista.id && ids.contains(m_pista.id)) caratulas.pedir(m_pista.id);
}
bool Controlador::copiarAlCelular(const Celular &a, const QVector<qint64> &ids) {
    if (ids.isEmpty() || !libre()) return false;
    copiador.empezar(a, ids);
    return true;
}
bool Controlador::organizar(const QString &c, const OpcionesOrganizar &o, bool aplicar) {
    if (!libre()) return false;
    aplicar ? organizador.aplicar(c, o) : organizador.simular(c, o);
    return true;
}
bool Controlador::corregir(const QString &c, const OpcionesCorregir &o, bool aplicar) {
    if (!libre()) return false;
    aplicar ? corrector.aplicar(c, o) : corrector.simular(c, o);
    return true;
}
bool Controlador::deshacerCorregir() { if (!libre()) return false; corrector.deshacer(); return true; }
// Los archivos cambiaron de lugar o de etiquetas: cada canción conserva su identidad y se vuelve a leer.
void Controlador::alMover(const QVector<QPair<QString, QString>> &movidas) {
    protegido("Mover canciones", [&] { bib.cambiarRutas(movidas); });
    cola.limpiarFallidas();
    cola.olvidar();
    volverAPreparar();
    emit bibliotecaCambiada();
    explorar();
}
bool Controlador::deshacerOrganizar() { if (!libre()) return false; organizador.deshacer(); return true; }

OpcionesDuplicados Controlador::opcionesDuplicados() const { return {ajustes.value("duplicados/versiones", false).toBool(), ajustes.value("duplicados/otrosAlbumes", false).toBool()}; }
void Controlador::analizar() {
    if (m_analizando) { m_analizarOtra = true; m_pararAnalisis = true; return; }
    m_tAnalisis.stop();
    m_analizando = true; m_analizarOtra = false; m_pararAnalisis = false;
    emit duplicadosCambiados();
    m_hilos.start([this, o = opcionesDuplicados()] {
        auto a = std::make_shared<Analisis>();
        protegido("Buscar duplicados", [&] { Biblioteca b(m_base); *a = analizarDuplicados(b.todas(), b.ignorados(), o, &m_pararAnalisis); });
        malloc_trim(0); // la lista completa solo se necesita durante el análisis
        QMetaObject::invokeMethod(this, [this, a] {
            m_analizando = false;
            if (m_analizarOtra) return analizar();
            m_analisis = std::move(*a);
            emit duplicadosCambiados();
        }, Qt::QueuedConnection);
    }, -1);
}
void Controlador::ignorarDuplicado(const QString &f) {
    protegido("Duplicados", [&] {
        bib.ignorarDuplicado(f);
        for (auto *g : {&m_analisis.albumes, &m_analisis.canciones, &m_analisis.artistas}) g->erase(std::remove_if(g->begin(), g->end(), [&](const GrupoDuplicado &x) { return x.firma == f; }), g->end());
        podarAnalisis(m_analisis, {}, {}, {}, {});
        emit duplicadosCambiados();
        if (m_analizando) analizar(); else m_tAnalisis.start();
    });
}
