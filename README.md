# Lumo

Reproductor de música para Linux con estética de los años 2000, ecualizador, sonido 7.1 y una aplicación para Android que oye y descarga tu biblioteca por la red. Es un programa nativo en C++, sin navegador incrustado.

![Lumo con cuatro de sus pieles: visualizaciones, álbumes y ecualizador](capturas/lumo.jpg)

![Artistas en bloques, artistas sugeridos en «En curso» y lo más escuchado](capturas/biblioteca.jpg)

![Página «Duplicados»: dos copias de un álbum comparadas canción por canción](capturas/duplicados.jpg)

![Página «Nombres»: artistas con colaboradores separados y un nombre por decidir](capturas/nombres.jpg)

![Lumo Móvil con las pieles Océano, Obsidiana, Mandarina y Uva](capturas/lumo-movil.jpg)

![Lumo Móvil sin conexión, conectado por cable, eligiendo qué sincronizar y dos pieles de los ajustes](capturas/lumo-movil-modos.jpg)

![Lumo Móvil: canción en curso con volumen, y ecualizador de diez bandas](capturas/lumo-movil-sonido.jpg)

- Cinco pieles, seis visualizaciones animadas y modo compacto.
- Ecualizador de diez bandas con preajustes y limitador.
- Salida estéreo, 5.1 y 7.1, con expansión de estéreo a ocho parlantes y prueba de cada uno.
- Canciones encadenadas sin pausa.
- Vista en lista o en bloques con carátula, por artista o por álbum.
- Descarga las carátulas que falten, con los datos de [MusicBrainz](https://musicbrainz.org) y las imágenes de [Cover Art Archive](https://coverartarchive.org).
- Artistas sugeridos según lo que suena, y una clasificación de lo más escuchado.
- Copia música al celular por cable o por la red, y reconoce la que ya está allí.
- En el celular funciona sin conexión con toda la música que tengas ahí, y sincroniza solo los artistas, álbumes y listas que elijas.
- Encuentra canciones, álbumes y artistas repetidos, y los compara lado a lado.
- Corrige los nombres de artistas, álbumes y canciones con [Namizor](https://github.com/programaygrababogota/namizor-name-fix-compacter-for-music), y pasa a los colaboradores a los metadatos.
- Organiza los archivos en carpetas con [Ganizor](https://github.com/programaygrababogota/music-organizer-ganizor), y puede deshacerlo.
- Búsqueda rápida, incluso con más de cien mil canciones.
- Integración con las teclas multimedia y con Plasma.

## Instalar

    git clone https://github.com/programaygrababogota/lumo-local-media-player-stream
    cd lumo-local-media-player-stream
    bash instalar.sh

En CachyOS y Arch Linux crea un paquete normal. Para quitarlo: `sudo pacman -R lumo-reproductor`.
Si una actualización grande de FFmpeg o de Qt impide abrirlo, ejecuta de nuevo `bash instalar.sh` para compilarlo con las versiones nuevas.

## Primeros pasos

1. En **Ajustes**, agrega tu carpeta de música. Lumo no mueve, cambia ni borra ningún archivo por su cuenta: eso solo pasa cuando lo pides y confirmas en «Borrar del disco», «Duplicados», «Nombres» u «Organizar».
2. En **Sonido** están el ecualizador, el dispositivo de salida y los canales.
3. En **Mi celular**, activa «Compartir» y genera un código.

## Vistas y carátulas

Los botones de la esquina superior de **Artistas**, **Álbumes** y **Canciones** cambian entre lista y bloques; el deslizador ajusta el tamaño. En **Canciones** los bloques pueden ser por álbum o por artista. Un artista se ve como una pila con sus álbumes.

**Carátulas…** busca las que faltan. Solo se envían a internet el nombre del artista y el del álbum, o el número de MusicBrainz si el archivo ya lo trae.

- Si la coincidencia no es segura, el álbum se queda sin carátula. Para elegirla a mano: clic derecho sobre el álbum y **Cambiar la carátula…**, donde también puedes usar una imagen tuya o quitar la que puso Lumo.
- La imagen queda como `cover.jpg` en la carpeta del álbum. Nunca reemplaza una que ya esté ahí. En «Ajustes» puedes pedir que no escriba en tus carpetas, o que busque sola las de los álbumes nuevos.
- MusicBrainz atiende una consulta por segundo: mil álbumes tardan cerca de media hora. Lo que no aparece no se vuelve a preguntar durante un mes.
- El celular muestra las mismas carátulas.

## Sugeridos y más escuchados

- **En curso** muestra debajo de la visualización artistas de tu biblioteca que van con lo que suena: los que han grabado juntos, los del mismo género y época, y los que compartes en tus listas. Funciona sin internet. Un clic en la carátula los reproduce; en el nombre, los abre. El botón con la silueta los oculta.
- **Más escuchados** clasifica artistas y canciones por semana, mes, año o desde siempre. Una canción cuenta cuando suena hasta la mitad, o cuatro minutos si es larga. Las cuentas empiezan con la versión 1.4 y se quedan en tu computador. Lo que oyes en el celular todavía no suma.

## Borrar canciones

Clic derecho sobre canciones, un artista, un género o un álbum y **Borrar del disco…** (o Mayús + Supr en una lista de canciones). Para elegir varias canciones usa las casillas de la izquierda; con Mayús se marca todo un tramo, y el encabezado las marca todas. Antes de borrar se muestra la lista completa de archivos. Lo normal es que vayan a la papelera; también se puede borrar para siempre.

- Si un archivo cambió desde la última exploración, no se borra.
- Una carpeta que queda sin música se retira con su carátula. Si tiene cualquier otra cosa, se respeta.
- Un celular emparejado borra su copia la próxima vez que se conecte.

## Duplicados

Lumo compara la biblioteca en segundo plano y marca lo repetido en las listas. La página **Duplicados** muestra las copias lado a lado para escucharlas, ver sus carpetas y borrar la que sobre.

- Compara artista, título, álbum y duración, sin tener en cuenta mayúsculas, tildes ni signos.
- Las versiones en vivo, acústicas, remezclas, demos y similares no se tratan como repeticiones, salvo que actives esa opción. Aun así, una versión en vivo solo se compara con otra igual.
- Recomienda conservar la edición más completa (especial, extendida, de lujo), luego la que tiene más canciones y luego la de mejor sonido. Avisa si la otra copia tiene algo que la recomendada no.
- **Marcar los seguros** elige los grupos en los que la copia recomendada contiene todo lo demás con calidad igual o similar, para borrar lo sobrante de una vez. Las canciones que solo existan en la copia sobrante se conservan.

- Para borrar canciones puntuales, márcalas con un clic en cualquiera de los dos lados y usa **Borrar las marcadas**. La página se queda en ese álbum hasta que elijas otro.
- El número junto a «Duplicados» es la cantidad de canciones repetidas por revisar, y baja a medida que las borras.

Los duplicados se detectan por sus etiquetas: revisa la comparación antes de borrar.

## Nombres

La página **Nombres** usa Namizor para que cada artista tenga un solo nombre y una sola carpeta. `Calvin Harris ft. Rihanna` y `Calvin Harris, Dua Lipa` pasan a ser `Calvin Harris`, y las colaboradoras quedan en los metadatos.

1. **Vista previa** muestra cada cambio sin tocar nada: por artista y por canción.
2. Los nombres en naranja están por decidir, porque pueden ser un dúo. Elígelos y usa «Son varios artistas: separar» o «Es un solo artista: no dividir». Lumo recuerda la decisión. Si no decides, quedan como están.
3. **Corregir** aplica los cambios y **Deshacer la última vez** devuelve las etiquetas y los archivos a como estaban.

- El artista principal es el que tiene más archivos en el mismo álbum y, si hay empate, en toda la biblioteca.
- También limpia los títulos: quita `(feat. …)`, `[Official Video]` y similares, y repara las tildes dañadas.
- Los colaboradores se ven en la canción en curso y en la cola, y la búsqueda los encuentra.
- Sin la opción «Reunir a cada artista en una sola carpeta», solo se corrigen los metadatos.

## Organizar

La página **Organizar** usa Ganizor para ordenar los archivos en `Artista / Álbum (Año) / 01 - Canción`. La vista previa muestra cada cambio sin mover nada, y «Deshacer la última vez» devuelve todo a su lugar. Las canciones conservan su puesto en las listas, en la cola y en el celular.

## Sonido 7.1

| Modo | Qué hace |
|---|---|
| Automático | Usa los canales del archivo, hasta donde llegue el dispositivo |
| 7.1 directo | Abre ocho canales y no inventa nada: el estéreo suena solo adelante |
| 7.1 envolvente | Reparte una grabación estéreo o 5.1 entre los ocho parlantes |

El dispositivo debe tener activo el perfil 7.1 en la configuración de sonido de Plasma. «Probar los ocho parlantes» confirma que cada cable esté en su lugar.

## Celular

Instala `lumo-movil.apk` abriendo en el navegador del celular la dirección que muestra la página «Mi celular».

### Sin conexión y con conexión

Lumo Móvil empieza siempre **sin conexión**: muestra y reproduce toda la música del celular, descargada con Lumo o no, y no envía nada por la red. Para eso pide permiso de leer tu música.

La franja de arriba indica el modo. **Conectar** busca el computador, por cable o por la red, y agrega dos pestañas: **Sincronizar** y **Descargas**. Mientras dura la conexión, Artistas, Álbumes, Canciones y Listas muestran la biblioteca del computador, que puedes oír sin descargar. **Desconectar** vuelve a la música del celular. También se desconecta solo cinco minutos después de salir de la aplicación, si no está sonando ni descargando nada del computador, o cuando este deja de responder.

La primera vez se empareja con el código de la página «Mi celular».

### Conectar por cable

Hay dos maneras, y sirven sin red inalámbrica:

- **Compartir internet por USB.** En el celular: Ajustes, Conexión compartida, «Compartir Internet por USB». Lumo se conecta al activarlo. Mientras esté activo, el computador puede usar los datos móviles del celular. El cortafuegos debe permitir el paso, como se indica más abajo.
- **Depuración USB.** Necesita el paquete `android-tools` en el computador y la opción «Depuración USB» de las opciones de desarrollador del celular. Lumo abre el camino solo al conectar el cable; la primera vez, el celular pide autorizar el computador. No usa datos móviles ni pasa por el cortafuegos.

### Sincronizar solo lo que elijas

1. Conéctate y abre **Sincronizar**, **Elegir…**.
2. Marca artistas, álbumes o listas. Antes de descargar se muestra cuántas canciones faltan, cuánto pesan y cuánto espacio queda.
3. Al conectarte de nuevo, lo que hayas agregado en el computador a esos artistas, álbumes o listas se descarga solo. Se puede desactivar.

Si un artista o un álbum elegido cambia de nombre en el computador, Lumo Móvil lo sigue con el nombre nuevo. Si lo borraste desde Lumo, también sale del celular. Si desapareció por otra vía, pregunta si borras sus canciones o las conservas.

Si quitas algo de la elección, Lumo ofrece borrar sus canciones del celular, pero no lo hace sin preguntar. Lo que descargaste a mano o copiaste tú no entra en esa oferta. Las listas sincronizadas también se ven sin conexión.

### Registro de cambios

Cada borrado se comprueba: Lumo mira que el archivo ya no esté en el celular y lo anota en **Ajustes, Registro de cambios**, junto con lo que se conservó, lo que no se pudo borrar y los elegidos que cambiaron. Al tocar una anotación se ven las canciones. En la pestaña «Sincronizar» solo queda lo que necesita una decisión.

![Lo que espera una decisión, todo al día, el registro de cambios y la recuperación tras reinstalar](capturas/lumo-movil-registro.jpg)

### Al reinstalar o actualizar

Una versión nueva instalada encima conserva todo. Si desinstalas Lumo Móvil, Android borra sus datos, pero no la música; por eso el computador guarda una copia de lo elegido, de la lista de canciones descargadas y del registro. Al emparejar otra vez el mismo celular, con un código nuevo, se recupera todo y se revisa lo que se borró mientras tanto.

- Da el permiso de música cuando lo pida. Sin él no se reconocen los archivos que ya estaban, y no se baja nada automáticamente.
- Android pedirá confirmar los borrados de archivos anteriores a la reinstalación, porque para él son de otra aplicación.
- La copia necesita Lumo 1.5.1 en el computador y que el celular se haya conectado al menos una vez con esa versión.

### Ajustes

El botón del engranaje abre los ajustes: conexión, sincronización, sonido, piel, ahorro de batería y biblioteca.

- **Conectar al enchufarlo** viene activado y solo usa el cable. **Conectar al abrir Lumo** viene desactivado.
- Las cinco pieles son las mismas del computador.
- **Ahorro de batería** apaga todas las animaciones: siempre, o solo cuando el celular active su propio ahorro. Lo segundo viene activado.

### Otros detalles

- Lumo Móvil reconoce las canciones que ya estaban en el celular y las marca como descargadas, aunque las hayas copiado por cable o estén en otro formato. Así no se bajan dos veces.
- La pantalla «En curso» tiene detener, volumen, silencio y el mismo ecualizador de diez bandas del computador, con los mismos preajustes. También hay sonido envolvente para audífonos si el celular lo ofrece. La cola se puede ordenar, vaciar y descargar, y sigue ahí al volver a abrir la aplicación.
- Ahí mismo están las visualizaciones: desliza para cambiarlas y toca para ampliarlas. Android pide para eso el permiso del micrófono, porque lo exige para leer la música que suena; Lumo no usa el micrófono, y sin el permiso muestra la carátula.
- Lo que borres desde Lumo en el computador también se borra de las descargas del celular la próxima vez que se conecte. Si borraste una copia repetida que tenías en el celular, te ofrece descargar la que conservaste. Se puede desactivar en los ajustes. Lo que borres por fuera de Lumo, por ejemplo con Dolphin, no se borra del celular.
- Las descargas quedan en `Music/Lumo/Artista/Álbum`, a la vista de cualquier reproductor.
- Si el celular no encuentra el computador, permite el paso en el cortafuegos:

      sudo ufw allow 4747/tcp && sudo ufw allow 4748/udp

- Fuera de la casa: instala Tailscale en ambos equipos con la misma cuenta. No abras puertos en el módem: el tráfico de Lumo no va cifrado por sí mismo y por eso rechaza conexiones de internet abierta.

### Copiar archivos por cable

Es otra manera de llevar música, desde el computador y sin abrir Lumo Móvil.

1. Conecta el celular, desbloquéalo y, en el aviso de USB, elige «Transferir archivos».
2. En el computador, haz clic derecho sobre canciones, álbumes, artistas o listas y elige **Copiar al celular por cable…**. Para copiarlo todo: «Mi celular», «Copiar toda la música…».

Las canciones quedan en `Music/Lumo/Artista/Álbum`. Las que ya estén no se copian de nuevo, y nunca se reemplaza ni se borra música del celular. Los formatos que Android no lee se convierten. En KDE Plasma usa la conexión que ya abre Dolphin (paquete `kio-extras`); en otros escritorios, la carpeta donde aparezca el celular. Cuando abras Lumo Móvil, reconocerá lo copiado.

Android solo deja borrar lo que tú copiaste si lo confirmas en su propia ventana, así que Lumo Móvil pregunta antes de borrar esas canciones.

## Atajos

| Tecla | Acción |
|---|---|
| Espacio | Reproducir o pausar |
| Ctrl + flechas izquierda y derecha | Anterior y siguiente |
| Alt + flechas izquierda y derecha | Retroceder o adelantar diez segundos |
| Ctrl + flechas arriba y abajo | Volumen |
| Ctrl + F | Buscar |
| Ctrl + M | Modo compacto |
| F11 | Visualización a pantalla completa |
| Mayús + Supr | Borrar del disco las canciones seleccionadas |

## En la terminal

    lumo --diagnostico            revisa sonido, decodificadores, biblioteca y red
    lumo --verificar CARPETA      lee completos los archivos e informa los dañados
    lumo --duplicados             muestra lo que parece repetido, sin borrar nada
    lumo --celulares              muestra los celulares conectados por cable
    lumo --servidor               comparte la música sin abrir la ventana

El registro de errores está en `~/.local/state/lumo/registro.txt`.

## Pruebas

    cmake -B compilacion -DLUMO_PRUEBAS=ON -DLUMO_SANITIZAR=ON && cmake --build compilacion
    ./compilacion/pruebas_nucleo CARPETA_CON_ARCHIVOS_DE_PRUEBA

Cierra cualquier otro programa que esté sonando: las pruebas del motor escuchan la salida de sonido.

Las pruebas de carátulas necesitan el servicio simulado, `python3 pruebas/musicbrainz_falso.py 4900 registro.txt`, con `LUMO_MUSICBRAINZ=http://127.0.0.1:4900/ws/2` y `LUMO_CARATULAS=http://127.0.0.1:4900`. Las de copia por cable usan `servicio_mtp CARPETA`, que imita al de KDE, con `LUMO_MTP=CARPETA`. Sin ellos, esas partes se omiten. La parte `congelado` detiene unos segundos el servidor de sonido del usuario.

La aplicación de Android se compila con `android/compilar.sh`, que indica lo que necesita. Si no encuentra una llave de firma, crea una nueva en `android/firma.jks`. Una aplicación firmada con otra llave no puede actualizar a la que ya está instalada: hay que desinstalar la anterior primero.

## Limitaciones conocidas

- No reproduce archivos MIDI ni música con protección de copia.
- La conexión con el celular no va cifrada por sí misma: úsala en tu red local o dentro de una red privada virtual.

## Licencia

Licencia Pública General de GNU, versión 3 o posterior (GNU General Public License, GPL). El texto completo está en [LICENSE](LICENSE). El organizador de la carpeta [ganizor](ganizor) y el corrector de nombres de la carpeta [namizor](namizor) tienen licencia del Instituto Tecnológico de Massachusetts (MIT) ([texto](namizor/LICENSE)) y necesitan TagLib 2 o posterior; sin esa biblioteca, Lumo se compila sin las páginas «Organizar» y «Nombres» activas. Usa Qt y las bibliotecas de FFmpeg y PulseAudio, cada una con su propia licencia.
