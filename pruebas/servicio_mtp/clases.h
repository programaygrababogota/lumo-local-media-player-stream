// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "tipos.h"
#include <QDir>
#include <QObject>
#include <QTimer>
#include <unistd.h>

inline QString raiz;
class Almacen : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString description READ description)
    Q_PROPERTY(qulonglong maxCapacity READ maxCapacity)
    Q_PROPERTY(qulonglong freeSpaceInBytes READ maxCapacity)
public:
    QString description() const { return "Almacenamiento interno"; }
    qulonglong maxCapacity() const { return 64000000000ULL; }
    static KMTPFile de(const QFileInfo &f) { KMTPFile r; if (!f.exists()) return r; r.id = 1 + qHash(f.absoluteFilePath()) % 1000000; r.nombre = f.fileName(); r.tamano = f.isDir() ? 0 : f.size(); r.tipo = f.isDir() ? "inode/directory" : "audio/mpeg"; return r; }
public slots:
    KMTPFileList getFilesAndFolders(const QString &p, int &e) { e = 0; KMTPFileList l; const QDir d(raiz + p); if (!d.exists()) { e = QFileInfo::exists(raiz + p) ? 2 : 1; return l; } for (const auto &f : d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot)) l << de(f); return l; }
    QDBusObjectPath getFilesAndFolders2(const QString &) { return QDBusObjectPath("/"); }
    KMTPFile getFileMetadata(const QString &p) { return de(QFileInfo(raiz + p)); }
    int getFileToHandler(const QString &) { return 1; }
    int getFileToFileDescriptor(const QDBusUnixFileDescriptor &, const QString &) { return 1; }
    int setFileName(const QString &, const QString &) { return 1; }
    int createFolder(const QString &p) {
        for (const auto &f : QDir(QFileInfo(raiz + p).absolutePath()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot)) if (f.fileName().compare(QFileInfo(p).fileName(), Qt::CaseInsensitive) == 0) return f.isDir() ? -1 : -2;
        return QDir().mkdir(raiz + p) ? 77 : 0;
    }
    int deleteObject(const QString &p) { return QFile::remove(raiz + p) ? 0 : 1; }
    int sendFileFromFileDescriptor(const QDBusUnixFileDescriptor &d, const QString &p) {
        if (!QFileInfo(QFileInfo(raiz + p).absolutePath()).isDir()) return 2;
        QTimer::singleShot(0, this, [this, d, p] {
            QFile o, x(raiz + p);
            ::lseek(d.fileDescriptor(), 0, SEEK_SET);
            if (!o.open(d.fileDescriptor(), QIODevice::ReadOnly) || !x.open(QIODevice::WriteOnly)) { emit copyFinished(1); return; }
            const QByteArray b = o.readAll();
            const bool falla = QFile::exists(raiz + "/.fallar");
            x.write(falla ? b.left(b.size() / 2) : b); x.close();
            emit copyProgress(qulonglong(b.size() / 2), qulonglong(b.size()));
            if (QFile::exists(raiz + "/.morir")) ::_exit(0);
            emit copyFinished(falla ? 1 : 0);
        });
        return 0;
    }
signals:
    void dataReady(const QByteArray &);
    void copyProgress(qulonglong, qulonglong);
    void copyFinished(int);
};
class Aparato : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString udi READ udi)
    Q_PROPERTY(QString friendlyName READ friendlyName)
public:
    Aparato(const QString &n, const QStringList &a) : m_n(n), m_a(a) {}
    QString udi() const { return "x"; }
    QString friendlyName() const { return m_n; }
public slots:
    int setFriendlyName(const QString &) { return 1; }
    QList<QDBusObjectPath> listStorages() { QList<QDBusObjectPath> l; for (const auto &a : m_a) l << QDBusObjectPath(a); return l; }
    bool devicesUpdated() { return false; }
private:
    QString m_n; QStringList m_a;
};
class Servicio : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version)
public:
    QString version() const { return "1"; }
public slots:
    QList<QDBusObjectPath> listDevices() { return {QDBusObjectPath("/modules/kmtpd/device0"), QDBusObjectPath("/modules/kmtpd/device1")}; }
signals:
    void devicesChanged();
};
