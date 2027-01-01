// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
struct KMTPFile { uint id = 0, padre = 0, almacen = 0; QString nombre; qulonglong tamano = 0; qlonglong fecha = 0; QString tipo; };
typedef QList<KMTPFile> KMTPFileList;
Q_DECLARE_METATYPE(KMTPFile)
Q_DECLARE_METATYPE(KMTPFileList)
inline QDBusArgument &operator<<(QDBusArgument &a, const KMTPFile &f) { a.beginStructure(); a << f.id << f.padre << f.almacen << f.nombre << f.tamano << f.fecha << f.tipo; a.endStructure(); return a; }
inline const QDBusArgument &operator>>(const QDBusArgument &a, KMTPFile &f) { a.beginStructure(); a >> f.id >> f.padre >> f.almacen >> f.nombre >> f.tamano >> f.fecha >> f.tipo; a.endStructure(); return a; }
