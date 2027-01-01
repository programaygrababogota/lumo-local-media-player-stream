// SPDX-License-Identifier: GPL-3.0-or-later
#include "mpris.h"
#include "registro.h"
#include <QApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QUrl>
#include <QWidget>
#include <QWindow>

static const char *SERVICIO = "org.mpris.MediaPlayer2.lumo", *RUTA = "/org/mpris/MediaPlayer2";

void MprisRaiz::Raise() { if (m_v->isMinimized()) m_v->showNormal(); m_v->raise(); m_v->activateWindow(); }
void MprisRaiz::Quit() { QApplication::quit(); }

MprisReproductor::MprisReproductor(QObject *p, Controlador *c) : QDBusAbstractAdaptor(p), m_c(c) {
    connect(&c->motor, &Motor::estadoCambiado, this, [this] { anunciar({"PlaybackStatus"}); });
    connect(&c->motor, &Motor::pistaIniciada, this, [this] { anunciar({"Metadata", "PlaybackStatus"}); });
    connect(&c->caratulas, &CargadorCaratulas::lista, this, [this](qint64 id) { if (id == m_c->actual().id) anunciar({"Metadata"}); });
    connect(c, &Controlador::volumenCambiado, this, [this] { anunciar({"Volume"}); });
    connect(&c->cola, &Cola::ordenCambiado, this, [this] { anunciar({"Shuffle", "LoopStatus"}); });
    connect(c, &Controlador::saltoHecho, this, [this](qint64 ms) { emit Seeked(ms * 1000); });
}
QString MprisReproductor::estado() const { return m_c->motor.estado() == Motor::Reproduciendo ? "Playing" : m_c->motor.estado() == Motor::EnPausa ? "Paused" : "Stopped"; }
QString MprisReproductor::repeticion() const { return m_c->cola.repeticion() == Cola::Una ? "Track" : m_c->cola.repeticion() == Cola::Todo ? "Playlist" : "None"; }
void MprisReproductor::setRepeticion(const QString &r) { m_c->cola.setRepeticion(r == "Track" ? Cola::Una : r == "Playlist" ? Cola::Todo : Cola::Nada); }
QVariantMap MprisReproductor::datos() const {
    const Pista p = m_c->actual();
    if (!p.id) return {{"mpris:trackid", QVariant::fromValue(QDBusObjectPath("/org/mpris/MediaPlayer2/TrackList/NoTrack"))}};
    QVariantMap m{{"mpris:trackid", QVariant::fromValue(QDBusObjectPath(QString("/org/lumo/pista/%1").arg(p.id)))}, {"mpris:length", qlonglong(p.duracionMs * 1000)}, {"xesam:title", p.titulo},
        {"xesam:artist", QStringList{p.artista} + p.colaboradores.split("; ", Qt::SkipEmptyParts)}, {"xesam:album", p.album}, {"xesam:url", QUrl::fromLocalFile(p.ruta).toString(QUrl::FullyEncoded)}};
    if (auto *x = m_c->caratulas.pedir(p.id); x && !x->isNull()) m["mpris:artUrl"] = QUrl::fromLocalFile(Caratulas::miniatura(p)).toString();
    return m;
}
void MprisReproductor::anunciar(const QStringList &props) {
    QVariantMap c;
    for (const auto &p : props) c[p] = property(p.toUtf8().constData());
    QDBusMessage s = QDBusMessage::createSignal(RUTA, "org.freedesktop.DBus.Properties", "PropertiesChanged");
    s << "org.mpris.MediaPlayer2.Player" << c << QStringList();
    QDBusConnection::sessionBus().send(s);
}

bool InstanciaUnica::delegar(const QStringList &rutas) {
    QDBusConnection b = QDBusConnection::sessionBus();
    if (!b.isConnected()) return false;
    QDBusMessage m = QDBusMessage::createMethodCall(SERVICIO, RUTA, "org.lumo.Reproductor", "Abrir");
    m << rutas;
    m.setAutoStartService(false);
    return b.call(m, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage;
}
void InstanciaUnica::Abrir(const QStringList &r) {
    if (!r.isEmpty()) QMetaObject::invokeMethod(m_c, [c = m_c, r] { c->abrir(r); }, Qt::QueuedConnection); // responde de inmediato
    if (m_v->isMinimized()) m_v->showNormal();
    m_v->raise(); m_v->activateWindow();
}
void InstanciaUnica::publicar(QObject *raiz, Controlador *c, QWidget *v) {
    new MprisRaiz(raiz, v); new MprisReproductor(raiz, c); new InstanciaUnica(raiz, c, v);
    QDBusConnection b = QDBusConnection::sessionBus();
    if (!b.registerObject(RUTA, raiz) || !b.registerService(SERVICIO)) Registro::aviso("Escritorio", "Las teclas multimedia no estarán disponibles: " + b.lastError().message());
}
