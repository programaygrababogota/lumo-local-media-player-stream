// SPDX-License-Identifier: GPL-3.0-or-later
// Biblioteca musical: base de datos local, exploración de carpetas y carátulas.
#pragma once
#include <QHash>
#include <QImage>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QSqlDatabase>
#include <QStringList>
#include <QThread>
#include <QVector>
#include <atomic>

struct Pista {
    qint64 id = 0;
    QString ruta, titulo, artista, albumArtista, album, genero, formato, colaboradores;
    int anio = 0, disco = 0, numero = 0, canales = 0, frecuencia = 0, bits = 0;
    qint64 duracionMs = 0, tamano = 0, tasa = 0;
};
Q_DECLARE_METATYPE(Pista)

struct Grupo { QString nombre, detalle; int cantidad = 0; qint64 ejemplo = 0; qint64 id = 0; QVector<qint64> otros; }; // otros: más álbumes del artista, para dibujarlos en pila

QString normalizar(const QString &s); // minúsculas y sin tildes, para buscar y ordenar
QString tamanoTexto(qint64 bytes);
QString duracionTexto(qint64 ms);
QString artistaCompleto(const Pista &p); // «Calvin Harris con Dua Lipa, Young Thug»
const QStringList &extensionesAudio();
bool esAudio(const QString &ruta);

// Una conexión por hilo; cada instancia pertenece al hilo que la crea.
class Biblioteca {
public:
    enum Orden { PorArtista, PorTitulo, PorAlbum, PorDuracion, PorAnio, PorFormato };
    explicit Biblioteca(const QString &archivo);
    ~Biblioteca();
    Biblioteca(const Biblioteca &) = delete;

    static QString archivoPredeterminado();
    // Comprueba la integridad; si está dañada la aparta y empieza una nueva. Devuelve verdadero si la reemplazó.
    static bool repararSiHaceFalta(const QString &archivo);

    QStringList carpetas() const;
    void agregarCarpeta(const QString &c);
    void quitarCarpeta(const QString &c);

    int total() const;
    QVector<qint64> ids(const QString &busqueda, Orden orden, bool descendente = false) const;
    QVector<qint64> idsDeArtista(const QString &artista) const;
    QVector<qint64> idsDeAlbum(const QString &album, const QString &artista) const;
    QVector<qint64> idsDeGenero(const QString &genero) const;
    QVector<qint64> idsDeLista(qint64 lista) const;
    QVector<Pista> pistas(const QVector<qint64> &ids) const; // conserva el orden pedido
    Pista pista(qint64 id) const;
    qint64 idDeRuta(const QString &ruta) const;

    QVector<Grupo> artistas(const QString &busqueda = {}) const;
    QVector<Grupo> generos(const QString &busqueda = {}) const;
    QVector<Grupo> albumes(const QString &busqueda = {}, const QString &artista = {}) const; // nombre=álbum, detalle=artista

    QVector<Grupo> listas() const;
    qint64 crearLista(const QString &nombre);
    void renombrarLista(qint64 id, const QString &nombre);
    void borrarLista(qint64 id);
    void agregarALista(qint64 id, const QVector<qint64> &pistas);
    void quitarDeLista(qint64 id, const QVector<int> &posiciones);

    // Registra archivos sueltos (abiertos a mano) sin mezclarlos con la biblioteca.
    qint64 registrarSuelto(const QString &ruta);
    void guardar(const Pista &p, qint64 mtime, bool suelta);

    // Dispositivos emparejados
    struct Dispositivo { qint64 id; QString nombre, ultimo; };
    void agregarDispositivo(const QString &nombre, const QByteArray &huella);
    qint64 dispositivoPorHuella(const QByteArray &huella) const;
    QByteArray huellaPorResumen(const QByteArray &resumen) const; // resumen: SHA-256 de la huella; no la revela
    void tocarDispositivo(qint64 id);
    QVector<Dispositivo> dispositivos() const;
    // Lo que cada celular tiene elegido y descargado, para recuperarlo si se reinstala la aplicación.
    QByteArray perfil(const QString &aparato) const;
    void guardarPerfil(const QString &aparato, qint64 dispositivo, const QByteArray &datos);
    void quitarDispositivo(qint64 id);

    // ---- Borrado: cada canción borrada a propósito deja constancia, para que el celular borre su copia.
    struct Borrada { qint64 n, id; QString titulo, artista; qint64 reemplazo; };
    QString identidad();                                       // distingue esta biblioteca de cualquier otra
    qint64 anunciarBorrado(const Pista &p, qint64 reemplazo);  // antes de tocar el archivo
    void confirmarBorrado(qint64 n);                           // el archivo ya no está
    void cancelarBorrado(qint64 n);
    void conciliarBorrados();                                  // termina lo que un cierre inesperado dejó a medias
    QVector<Borrada> borradasDesde(qint64 n, int cuantas) const;
    // Los archivos cambiaron de lugar: conservan identidad, listas y copia en el celular.
    int cambiarRutas(const QVector<QPair<QString, QString>> &movidas);

    // ---- Escuchas: una por cada canción oída al menos hasta la mitad (o cuatro minutos).
    void anotarEscucha(const Pista &p);
    // cantidad: veces; ejemplo: canción. dias=0: desde siempre. Solo lo que sigue en la biblioteca.
    QVector<Grupo> masEscuchadas(int dias, int tope = 200) const;
    QVector<Grupo> artistasMasEscuchados(int dias, int tope = 100) const;
    void olvidarEscuchas();

    void ignorarDuplicado(const QString &firma);
    void olvidarIgnorados();
    QSet<QString> ignorados() const;
    QVector<Pista> todas() const;

    QSqlDatabase &base() { return m_db; }
    static Pista leerArchivo(const QString &ruta);

private:
    void ejecutar(const QString &sql) const;
    QVector<qint64> consultarIds(const QString &sql, const QVariantList &v) const;
    QString m_conexion;
    mutable QSqlDatabase m_db;
};

class Explorador : public QThread {
    Q_OBJECT
public:
    explicit Explorador(const QString &base, QObject *padre = nullptr) : QThread(padre), m_base(base) {}
    ~Explorador() override { detener(); }
    void detener() { m_parar = true; wait(); }
    int fallidos() const { return m_fallidos; }
signals:
    void avance(int revisados, int nuevos, const QString &actual);
    void hayCambios();
    void terminado(int total, int nuevos, int quitados, int fallidos);
protected:
    void run() override;
private:
    void explorar();
    QString m_base;
    std::atomic<bool> m_parar{false};
    std::atomic<int> m_fallidos{0};
};

// Busca la carátula (incrustada o en la carpeta) y guarda una miniatura.
class Caratulas {
public:
    static QImage cargar(const Pista &p, int lado = 360);
    static QString miniatura(const Pista &p);
    static QString carpetaMiniaturas();
    // Imágenes que puso Lumo: «.elegida» manda sobre las del archivo; «.descargada» solo suple la que falta.
    static QString propia(const Pista &p);
    static void olvidar(const QVector<Pista> &album); // la próxima vez se vuelve a buscar
private:
    static QString clave(const Pista &p);
    static QByteArray original(const Pista &p);
};
