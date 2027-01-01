// SPDX-License-Identifier: GPL-3.0-or-later
// Imita el servicio de KDE que conversa con los celulares (kio-extras), con una carpeta en lugar del celular.
// Las interfaces salen de los archivos .xml originales de KDE. Uso: servicio_mtp CARPETA
#include "clases.h"
#include "daemonadaptor.h"
#include "deviceadaptor.h"
#include "storageadaptor.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMetaType>

int main(int argc, char **argv) {
    QCoreApplication a(argc, argv);
    raiz = QDir(a.arguments().value(1)).absolutePath();
    qDBusRegisterMetaType<KMTPFile>(); qDBusRegisterMetaType<KMTPFileList>();
    Servicio s; new DaemonAdaptor(&s);
    Aparato d0("Galaxy de prueba", {"/modules/kmtpd/device0/storage0"}), d1("Bloqueado", {}); new DeviceAdaptor(&d0); new DeviceAdaptor(&d1);
    Almacen m; new StorageAdaptor(&m);
    auto b = QDBusConnection::sessionBus();
    b.registerObject("/modules/kmtpd", &s); b.registerObject("/modules/kmtpd/device0", &d0); b.registerObject("/modules/kmtpd/device1", &d1); b.registerObject("/modules/kmtpd/device0/storage0", &m);
    if (!b.registerService("org.kde.kmtpd5")) return 1;
    return a.exec();
}
