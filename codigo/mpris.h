// SPDX-License-Identifier: GPL-3.0-or-later
// Integración con el escritorio: teclas multimedia, bandeja de medios de Plasma e instancia única.
#pragma once
#include "controlador.h"
#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

class MprisRaiz : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ si) Q_PROPERTY(bool CanRaise READ si) Q_PROPERTY(bool HasTrackList READ no)
    Q_PROPERTY(QString Identity READ identidad) Q_PROPERTY(QString DesktopEntry READ entrada)
    Q_PROPERTY(QStringList SupportedUriSchemes READ esquemas) Q_PROPERTY(QStringList SupportedMimeTypes READ tipos)
public:
    MprisRaiz(QObject *p, QWidget *v) : QDBusAbstractAdaptor(p), m_v(v) {}
    bool si() const { return true; }
    bool no() const { return false; }
    QString identidad() const { return "Lumo"; }
    QString entrada() const { return "org.lumo.Reproductor"; }
    QStringList esquemas() const { return {"file"}; }
    QStringList tipos() const { return {"audio/mpeg", "audio/flac", "audio/ogg", "audio/mp4", "audio/x-wav"}; }
public slots:
    void Raise();
    void Quit();
private:
    QWidget *m_v;
};

class MprisReproductor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ estado) Q_PROPERTY(QString LoopStatus READ repeticion WRITE setRepeticion) Q_PROPERTY(double Rate READ uno WRITE nada) Q_PROPERTY(bool Shuffle READ aleatorio WRITE setAleatorio)
    Q_PROPERTY(QVariantMap Metadata READ datos) Q_PROPERTY(double Volume READ volumen WRITE setVolumen) Q_PROPERTY(qlonglong Position READ posicion) Q_PROPERTY(double MinimumRate READ uno) Q_PROPERTY(double MaximumRate READ uno)
    Q_PROPERTY(bool CanGoNext READ si) Q_PROPERTY(bool CanGoPrevious READ si) Q_PROPERTY(bool CanPlay READ si) Q_PROPERTY(bool CanPause READ si) Q_PROPERTY(bool CanSeek READ si) Q_PROPERTY(bool CanControl READ si)
public:
    MprisReproductor(QObject *p, Controlador *c);
    QString estado() const;
    QString repeticion() const;
    void setRepeticion(const QString &r);
    bool aleatorio() const { return m_c->cola.aleatorio(); }
    void setAleatorio(bool a) { m_c->cola.setAleatorio(a); }
    double uno() const { return 1; }
    void nada(double) {}
    bool si() const { return true; }
    double volumen() const { return m_c->volumen(); }
    void setVolumen(double v) { m_c->setVolumen(v); }
    qlonglong posicion() const { return m_c->motor.posicionMs() * 1000; }
    QVariantMap datos() const;
public slots:
    void Next() { m_c->siguiente(); }
    void Previous() { m_c->anterior(); }
    void Pause() { m_c->motor.pausar(); }
    void PlayPause() { m_c->alternar(); }
    void Stop() { m_c->detener(); }
    void Play() { if (m_c->motor.estado() != Motor::Reproduciendo) m_c->alternar(); }
    void Seek(qlonglong us) { m_c->buscar(m_c->motor.posicionMs() + us / 1000); }
    void SetPosition(const QDBusObjectPath &, qlonglong us) { m_c->buscar(us / 1000); }
    void OpenUri(const QString &u) { m_c->abrir({QUrl(u).isLocalFile() ? QUrl(u).toLocalFile() : u}); }
signals:
    void Seeked(qlonglong Position);
private:
    void anunciar(const QStringList &props);
    Controlador *m_c;
    QString m_caratula;
};

class InstanciaUnica : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.lumo.Reproductor")
public:
    InstanciaUnica(QObject *p, Controlador *c, QWidget *v) : QDBusAbstractAdaptor(p), m_c(c), m_v(v) {}
    static bool delegar(const QStringList &rutas); // verdadero si ya había una copia abierta
    static void publicar(QObject *raiz, Controlador *c, QWidget *v);
public slots:
    void Abrir(const QStringList &rutas);
private:
    Controlador *m_c;
    QWidget *m_v;
};
