// SPDX-License-Identifier: GPL-3.0-or-later
#include "organizador.h"
#include "registro.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <csignal>

QString Organizador::programa() {
    const QString d = QCoreApplication::applicationDirPath();
    for (const QString &r : {d + "/../lib/lumo/ganizor", d + "/ganizor", QString("/usr/lib/lumo/ganizor")}) if (QFileInfo(r).isExecutable()) return QFileInfo(r).absoluteFilePath();
    return {};
}
static QString carpetaRegistros() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/ganizor"; }
static QStringList registros() { return QDir(carpetaRegistros()).entryList({"registro-*.txt"}, QDir::Files, QDir::Name); }

Organizador::~Organizador() {
    if (!m_p) return;
    m_p->disconnect();
    ::kill(pid_t(m_p->processId()), SIGINT); // Ganizor termina el movimiento en curso y guarda su registro
    m_p->waitForFinished(15000);
}
void Organizador::cancelar() { if (m_p && m_p->processId() > 0) { m_cancelado = true; ::kill(pid_t(m_p->processId()), SIGINT); } }

void Organizador::lanzar(Accion a, const QString &carpeta, const OpcionesOrganizar &o) {
    if (m_p) return;
    const QString prog = programa();
    if (prog.isEmpty()) { emit fallo("Esta instalación de Lumo no incluye el organizador. Vuelve a ejecutar «instalar.sh»"); return; }
    m_a = a; m_salida.clear(); m_error.clear(); m_avisos.clear(); m_cancelado = false; m_previos = registros();
    QStringList l;
    if (a == Deshacer) l << "--deshacer" << "--si";
    else {
        l << carpeta;
        if (a == Aplicar) l << "--aplicar";
        if (!o.caratulas) l << "--sin-caratulas";
        if (o.etiquetas) l << "--escribir-etiquetas";
        if (o.manual) l << "--incluir-manual";
        if (!o.vacias) l << "--dejar-carpetas-vacias";
    }
    m_p = new QProcess(this);
    auto e = QProcessEnvironment::systemEnvironment();
    e.insert("GANIZOR_PROGRESO", "1");
    m_p->setProcessEnvironment(e);
    m_p->setStandardInputFile(QProcess::nullDevice());
    connect(m_p, &QProcess::readyReadStandardOutput, this, [this] { m_salida += m_p->readAllStandardOutput(); });
    connect(m_p, &QProcess::readyReadStandardError, this, [this] {
        m_error += m_p->readAllStandardError();
        for (qsizetype f; (f = m_error.indexOf('\n')) >= 0; m_error.remove(0, f + 1)) {
            const QString t = QString::fromUtf8(m_error.left(f)).trimmed();
            if (t.startsWith("@ ")) emit avance(t.mid(2));
            else if (!t.isEmpty()) { m_avisos << t; Registro::aviso("Organizar", t); }
        }
    });
    connect(m_p, &QProcess::finished, this, [this](int c, QProcess::ExitStatus s) { protegido("Organizar", [&] { alTerminar(c, s == QProcess::NormalExit); }); });
    connect(m_p, &QProcess::errorOccurred, this, [this](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) { m_p->deleteLater(); m_p = nullptr; emit fallo("No se pudo iniciar el organizador"); } });
    m_p->start(prog, l);
}

QVector<QStringList> Organizador::leerTabla(const QByteArray &csv) {
    const QString s = QString::fromUtf8(csv);
    QVector<QStringList> r;
    QStringList fila;
    QString campo;
    bool entre = false;
    for (qsizetype i = 0; i < s.size(); ++i) {
        const QChar c = s[i];
        if (entre) { if (c != '"') campo += c; else if (i + 1 < s.size() && s[i + 1] == '"') { campo += c; ++i; } else entre = false; }
        else if (c == '"') entre = true;
        else if (c == ',') { fila << campo; campo.clear(); }
        else if (c == '\n') { fila << campo; campo.clear(); r << fila; fila.clear(); }
        else campo += c;
    }
    return r;
}

QVector<QPair<QString, QString>> Organizador::leerMovidas(const QString &registro) {
    QFile f(registro);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const auto sinEscape = [](const QByteArray &b) {
        QByteArray r;
        for (qsizetype i = 0; i < b.size(); ++i) { if (b[i] == '\\' && i + 1 < b.size()) { ++i; r += b[i] == 't' ? '\t' : b[i] == 'n' ? '\n' : b[i] == 'r' ? '\r' : b[i]; } else r += b[i]; }
        return QFile::decodeName(r);
    };
    QVector<QPair<QString, QString>> plan;
    QVector<bool> hecho;
    while (!f.atEnd()) {
        QByteArray l = f.readLine();
        if (!l.endsWith('\n')) break; // una línea cortada no se usa
        l.chop(1);
        const auto c = l.split('\t');
        if (c[0] == "P" && c.size() == 4 && c[1].toLongLong() == plan.size()) { plan.append({sinEscape(c[2]), sinEscape(c[3])}); hecho << false; }
        else if (c[0] == "H" && c.size() == 2 && c[1].toLongLong() < plan.size()) hecho[c[1].toLongLong()] = true;
    }
    QVector<QPair<QString, QString>> r;
    for (qsizetype i = 0; i < plan.size(); ++i) if (hecho[i]) r << plan[i];
    return r;
}

void Organizador::alTerminar(int codigo, bool normal) {
    m_salida += m_p->readAllStandardOutput();
    m_p->deleteLater();
    m_p = nullptr;
    const QString s = QString::fromUtf8(m_salida);
    QString error;
    for (const QString &a : m_avisos) if (a.startsWith("Error: ")) error = a.mid(7);
    if (m_a == Simular) {
        if (m_cancelado) return void(emit fallo({}));
        if (!normal || codigo != 0) return void(emit fallo(error.isEmpty() ? "El organizador se detuvo antes de terminar" : error));
        static const QRegularExpression re("Reporte: (.+)");
        PlanOrganizar p;
        p.reporte = re.match(s).captured(1).trimmed();
        QFile f(p.reporte);
        if (!f.open(QIODevice::ReadOnly)) return void(emit fallo("No se pudo leer el plan del organizador"));
        auto t = leerTabla(f.readAll());
        for (qsizetype i = 1; i < t.size(); ++i) {
            if (t[i].size() < 4) continue;
            const FilaPlan x{t[i][0], t[i][1], t[i][2], t[i][3]};
            if (x.estado != "archivo acompañante") { ++p.canciones; (x.estado == "ordenada" ? p.ordenadas : p.manuales)++; }
            if (x.origen == x.destino && x.estado == "ordenada") continue;
            if (x.origen != x.destino) ++p.porMover;
            p.filas << x;
        }
        return void(emit simulado(p));
    }
    // Lo que se alcanzó a mover cuenta aunque se haya interrumpido.
    QVector<QPair<QString, QString>> movidas;
    for (const QString &r : registros()) if (!m_previos.contains(r)) movidas += leerMovidas(carpetaRegistros() + '/' + r);
    if (!normal || (codigo != 0 && codigo != 2 && codigo != 130)) { if (movidas.isEmpty()) return void(emit fallo(error.isEmpty() ? "El organizador se detuvo antes de terminar" : error)); }
    const int archivos = int(movidas.size());
    QString t = m_a == Deshacer ? QString("Archivos y carpetas devueltos a su sitio anterior: %1").arg(archivos) : QString("Archivos y carpetas ordenados: %1").arg(archivos);
    if (m_cancelado) t += ". Se detuvo a mitad de camino; puedes continuar o deshacer";
    else if (codigo == 2) t += ". Algunos no se pudieron mover; el detalle está en «Diagnóstico»";
    emit aplicado(movidas, t, codigo == 0);
}
