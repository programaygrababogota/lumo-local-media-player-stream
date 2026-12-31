# Lumo

Reproductor de música para Linux con estética de los años 2000, ecualizador, sonido 7.1 y una aplicación para Android que oye y descarga tu biblioteca por la red. Es un programa nativo en C++, sin navegador incrustado.

![Lumo con cuatro de sus pieles: visualizaciones, álbumes y ecualizador](capturas/lumo.jpg)

![Lumo Móvil: visualizaciones en la pantalla «En curso» y a pantalla completa](capturas/lumo-movil.jpg)

- Cinco pieles, seis visualizaciones animadas y modo compacto.
- Ecualizador de diez bandas con preajustes y limitador.
- Salida estéreo, 5.1 y 7.1, con expansión de estéreo a ocho parlantes y prueba de cada uno.
- Canciones encadenadas sin pausa.
- Búsqueda rápida, incluso con más de cien mil canciones.
- Integración con las teclas multimedia y con Plasma.

## Instalar

    git clone https://github.com/programaygrababogota/lumo-local-media-player-stream
    cd lumo-local-media-player-stream
    bash instalar.sh

En CachyOS y Arch Linux crea un paquete normal. Para quitarlo: `sudo pacman -R lumo-reproductor`.
Si una actualización grande de FFmpeg o de Qt impide abrirlo, ejecuta de nuevo `bash instalar.sh` para compilarlo con las versiones nuevas.

## Primeros pasos

1. En **Ajustes**, agrega tu carpeta de música. Lumo solo lee los archivos: nunca los mueve, cambia ni borra.
2. En **Sonido** están el ecualizador, el dispositivo de salida y los canales.
3. En **Mi celular**, activa «Compartir» y genera un código.

## Sonido 7.1

| Modo | Qué hace |
|---|---|
| Automático | Usa los canales del archivo, hasta donde llegue el dispositivo |
| 7.1 directo | Abre ocho canales y no inventa nada: el estéreo suena solo adelante |
| 7.1 envolvente | Reparte una grabación estéreo o 5.1 entre los ocho parlantes |

El dispositivo debe tener activo el perfil 7.1 en la configuración de sonido de Plasma. «Probar los ocho parlantes» confirma que cada cable esté en su lugar.

## Celular

- Instala `lumo-movil.apk` abriendo en el navegador del celular la dirección que muestra la página «Mi celular».
- Si el celular no encuentra el computador, permite el paso en el cortafuegos:

      sudo ufw allow 4747/tcp && sudo ufw allow 4748/udp

- Fuera de la casa: instala Tailscale en ambos equipos con la misma cuenta. No abras puertos en el módem: el tráfico de Lumo no va cifrado por sí mismo y por eso rechaza conexiones de internet abierta.
- En la pantalla «En curso» del celular están las mismas visualizaciones: desliza para cambiarlas y toca para ampliarlas. Android pide para eso el permiso del micrófono, porque lo exige para leer la música que suena; Lumo no usa el micrófono, y sin el permiso muestra la carátula.
- Las descargas quedan en `Music/Lumo/Artista/Álbum`, a la vista de cualquier reproductor.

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

## En la terminal

    lumo --diagnostico            revisa sonido, decodificadores, biblioteca y red
    lumo --verificar CARPETA      lee completos los archivos e informa los dañados
    lumo --servidor               comparte la música sin abrir la ventana

El registro de errores está en `~/.local/state/lumo/registro.txt`.

## Pruebas

    cmake -B compilacion -DLUMO_PRUEBAS=ON -DLUMO_SANITIZAR=ON && cmake --build compilacion
    ./compilacion/pruebas_nucleo CARPETA_CON_ARCHIVOS_DE_PRUEBA

La aplicación de Android se compila con `android/compilar.sh`, que indica lo que necesita. Si no encuentra una llave de firma, crea una nueva en `android/firma.jks`. Una aplicación firmada con otra llave no puede actualizar a la que ya está instalada: hay que desinstalar la anterior primero.

## Limitaciones conocidas

- No reproduce archivos MIDI ni música con protección de copia.
- La conexión con el celular no va cifrada por sí misma: úsala en tu red local o dentro de una red privada virtual.

## Licencia

Licencia Pública General de GNU, versión 3 o posterior (GNU General Public License, GPL). El texto completo está en [LICENSE](LICENSE). Usa Qt y las bibliotecas de FFmpeg y PulseAudio, cada una con su propia licencia.
