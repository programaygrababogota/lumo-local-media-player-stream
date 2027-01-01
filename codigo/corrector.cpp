// SPDX-License-Identifier: GPL-3.0-or-later
#include "corrector.h"
#include "organizador.h"
#include "registro.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <csignal>

QString Corrector::programa() {
    const QString d = QCoreApplication::applicationDirPath();
    for (const QString &r : {d + "/../lib/lumo/namizor", d + "/namizor", QString("/usr/lib/lumo/namizor")}) if (QFileInfo(r).isExecutable()) return QFileInfo(r).absoluteFilePath();
    return {};
}
static QString carpetaRegistros() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/namizor"; }
static QStringList registros() { return QDir(carpetaRegistros()).entryList({"registro-*.txt"}, QDir::Files, QDir::Name); }

Corrector::~Corrector() {
    if (!m_p) return;
    m_p->disconnect();
    ::kill(pid_t(m_p->processId()), SIGINT); // Namizor termina el archivo en curso y guarda su registro
    m_p->waitForFinished(15000);
}
void Corrector::cancelar() { if (m_p && m_p->processId() > 0) { m_cancelado = true; ::kill(pid_t(m_p->processId()), SIGINT); } }

bool Corrector::decidir(Decision d, const QStringList &nombres) {
    QStringList l;
    for (const QString &n : nombres) if (!n.trimmed().isEmpty()) l << (d == Separar ? "--separar" : d == Junto ? "--junto" : "--olvidar") << n;
    if (l.isEmpty() || programa().isEmpty()) return false;
    QProcess p;
    p.setStandardInputFile(QProcess::nullDevice());
    p.start(programa(), l);
    return p.waitForFinished(5000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

void Corrector::lanzar(Accion a, const QString &carpeta, const OpcionesCorregir &o) {
    if (m_p) return;
    const QString prog = programa();
    if (prog.isEmpty()) { emit fallo("Esta instalación de Lumo no incluye Namizor. Vuelve a ejecutar «instalar.sh»"); return; }
    m_a = a; m_salida.clear(); m_error.clear(); m_avisos.clear(); m_cancelado = false; m_previos = registros();
    QStringList l;
    if (a == Deshacer) l << "--deshacer" << "--si";
    else {
        l << carpeta;
        if (a == Aplicar) l << "--aplicar";
        if (!o.mover) l << "--solo-etiquetas";
        if (!o.vacias) l << "--dejar-carpetas-vacias";
    }
    m_p = new QProcess(this);
    auto e = QProcessEnvironment::systemEnvironment();
    e.insert("NAMIZOR_PROGRESO", "1");
    m_p->setProcessEnvironment(e);
    m_p->setStandardInputFile(QProcess::nullDevice());
    connect(m_p, &QProcess::readyReadStandardOutput, this, [this] { m_salida += m_p->readAllStandardOutput(); });
    connect(m_p, &QProcess::readyReadStandardError, this, [this] {
        m_error += m_p->readAllStandardError();
        for (qsizetype f; (f = m_error.indexOf('\n')) >= 0; m_error.remove(0, f + 1)) {
            const QString t = QString::fromUtf8(m_error.left(f)).trimmed();
            if (t.startsWith("@ ")) emit avance(t.mid(2));
            else if (!t.isEmpty()) { m_avisos << t; Registro::aviso("Nombres", t); }
        }
    });
    connect(m_p, &QProcess::finished, this, [this](int c, QProcess::ExitStatus s) { protegido("Nombres", [&] { alTerminar(c, s == QProcess::NormalExit); }); });
    connect(m_p, &QProcess::errorOccurred, this, [this](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) { m_p->deleteLater(); m_p = nullptr; emit fallo("No se pudo iniciar Namizor"); } });
    m_p->start(prog, l);
}

void Corrector::alTerminar(int codigo, bool normal) {
    m_salida += m_p->readAllStandardOutput();
    m_p->deleteLater();
    m_p = nullptr;
    const QString s = QString::fromUtf8(m_salida);
    QString error;
    for (const QString &a : m_avisos) if (a.startsWith("Error: ")) error = a.mid(7);
    if (error.isEmpty()) error = "Namizor se detuvo antes de terminar";
    const auto numero = [&](const QString &patron) { return QRegularExpression(patron).match(s).captured(1).toInt(); };
    if (m_a == Simular) {
        if (m_cancelado) return void(emit fallo({}));
        if (!normal || codigo != 0) return void(emit fallo(error));
        const auto tabla = [&](const QString &cual) {
            QFile f(QRegularExpression("Reporte de " + cual + ": (.+)").match(s).captured(1).trimmed());
            return f.open(QIODevice::ReadOnly) ? Organizador::leerTabla(f.readAll()) : QVector<QStringList>();
        };
        const auto a = tabla("artistas"), c = tabla("canciones");
        if (a.isEmpty() || c.isEmpty()) return void(emit fallo("No se pudo leer el plan de Namizor"));
        PlanCorregir p;
        p.canciones = numero("Canciones: (\\d+)"); p.artistasAntes = numero("Artistas: (\\d+)"); p.artistasDespues = numero("Artistas: \\d+ ahora, (\\d+)");
        p.porCorregir = numero("por corregir: (\\d+)"); p.porMover = numero("por mover: (\\d+)"); p.porRevisar = numero("Por revisar: (\\d+)");
        for (qsizetype i = 1; i < a.size(); ++i) if (a[i].size() >= 7) p.nombres.append({a[i][0], a[i][1], a[i][2], a[i][3], a[i][5], a[i][6], a[i][4].toInt()});
        for (qsizetype i = 1; i < c.size(); ++i) if (c[i].size() >= 11 && c[i][0] != "archivo acompañante") p.filas.append({c[i][0], c[i][1], c[i][2], c[i][3], c[i][4], c[i][5], c[i][6], c[i][7], c[i][8], c[i][9], c[i][10]});
        return void(emit simulado(p));
    }
    // Lo que se alcanzó a cambiar cuenta aunque se haya interrumpido.
    QVector<QPair<QString, QString>> movidas;
    for (const QString &r : registros()) if (!m_previos.contains(r)) movidas += Organizador::leerMovidas(carpetaRegistros() + '/' + r);
    if ((!normal || (codigo != 0 && codigo != 2 && codigo != 130)) && movidas.isEmpty()) return void(emit fallo(error));
    QString t = m_a == Deshacer ? QString("Etiquetas restauradas: %L1. Archivos y carpetas devueltos a su sitio: %L2").arg(numero("Etiquetas restauradas: (\\d+)")).arg(movidas.size())
                                : QString("Canciones con etiquetas corregidas: %L1. Archivos y carpetas movidos: %L2").arg(numero("etiquetas corregidas: (\\d+)")).arg(movidas.size());
    if (m_cancelado) t += ". Se detuvo a mitad de camino; puedes continuar o deshacer";
    else if (codigo == 2) t += ". Algunos no se pudieron cambiar; el detalle está en «Diagnóstico»";
    emit aplicado(movidas, t, codigo == 0);
}
