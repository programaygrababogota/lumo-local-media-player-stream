// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.app.Notification;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ServiceInfo;
import android.graphics.Bitmap;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.MediaPlayer;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.IBinder;
import android.os.PowerManager;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/** Reproducción en segundo plano, con controles en la notificación, los audífonos y la pantalla de bloqueo. */
public class Reproductor extends Service implements AudioManager.OnAudioFocusChangeListener {
    static final int NADA = 0, TODO = 1, UNA = 2;
    static Reproductor yo; // solo se toca desde el hilo principal
    // La cola sobrevive aunque Android cierre el servicio.
    static final List<Cancion> cola = new ArrayList<>();
    static List<Cancion> ordenOriginal;
    static int indice = -1, repetir = NADA;
    static boolean aleatorio;
    static long retomar; // dónde seguir cuando aún no hay nada abierto
    static int sesionSonido; // la misma para todas las canciones: así las animaciones siguen al encadenar

    private MediaPlayer mp, siguiente;
    private int indiceSiguiente = -1;
    private boolean listo, siguienteLista, quiereSonar, perdioFoco;
    private int fallosSeguidos;
    private long turno;
    private MediaSession sesion;
    private AudioManager audio;
    private AudioFocusRequest foco;
    private WifiManager.WifiLock wifi;
    private boolean registrado;
    private final BroadcastReceiver desconexion = new BroadcastReceiver() { @Override public void onReceive(Context c, Intent i) { pausar(); } };

    // ------------------------------------------------------------ entrada

    static void orden(Context c, String accion) {
        try { c.startForegroundService(new Intent(c, Reproductor.class).setAction(accion)); }
        catch (RuntimeException e) { Errores.anotar("Inicio de la reproducción", e); }
    }
    static void reproducir(Context c, List<Cancion> l, int i) {
        cola.clear(); cola.addAll(l); ordenOriginal = null; indice = Math.max(0, Math.min(i, l.size() - 1)); retomar = 0;
        if (aleatorio) mezclar();
        orden(c, "sonar");
    }
    static void mezclar() {
        if (cola.isEmpty()) return;
        ordenOriginal = new ArrayList<>(cola);
        Cancion a = indice >= 0 && indice < cola.size() ? cola.remove(indice) : null;
        Collections.shuffle(cola);
        if (a != null) { cola.add(0, a); indice = 0; }
        if (yo != null) yo.prepararSiguiente();
    }
    static void setAleatorio(boolean a) {
        aleatorio = a;
        if (a) mezclar();
        else if (ordenOriginal != null) {
            Cancion c = actual();
            List<Cancion> resto = new ArrayList<>(ordenOriginal);
            for (Cancion x : cola) if (!resto.contains(x)) resto.add(x); // agregadas después de mezclar
            cola.clear(); cola.addAll(resto); indice = Math.max(0, cola.indexOf(c)); ordenOriginal = null;
            if (yo != null) yo.prepararSiguiente();
        }
        Aplicacion.yo.avisar(0, null);
    }
    static void agregar(List<Cancion> l, boolean enseguida) {
        cola.addAll(enseguida ? Math.min(cola.size(), indice + 1) : cola.size(), l);
        if (indice < 0) indice = 0;
        if (yo != null) yo.prepararSiguiente();
        Aplicacion.yo.avisar(0, null);
    }
    /** Saca de la cola lo que se borró en el computador, o pone en su lugar la copia conservada. */
    static void sustituir(java.util.Map<Long, Cancion> cambios) {
        boolean toco = false;
        for (int i = cola.size() - 1; i >= 0; i--) {
            long id = cola.get(i).id;
            if (!cambios.containsKey(id) || i == indice && yo != null && yo.mp != null) continue; // la que suena termina en paz
            Cancion n = cambios.get(id); toco = true;
            if (n != null) cola.set(i, n); else { cola.remove(i); if (i < indice) indice--; }
        }
        if (ordenOriginal != null) for (int i = ordenOriginal.size() - 1; i >= 0; i--) if (cambios.containsKey(ordenOriginal.get(i).id) && ordenOriginal.get(i) != actual()) { Cancion n = cambios.get(ordenOriginal.get(i).id); if (n != null) ordenOriginal.set(i, n); else ordenOriginal.remove(i); }
        if (indice >= cola.size()) indice = cola.size() - 1;
        if (toco) { if (yo != null) yo.prepararSiguiente(); Aplicacion.yo.avisar(0, null); }
    }
    static void vaciar() { cola.clear(); ordenOriginal = null; indice = -1; retomar = 0; if (yo != null) yo.detener(); Aplicacion.yo.avisar(0, null); }
    static Cancion actual() { return indice >= 0 && indice < cola.size() ? cola.get(indice) : null; }
    static boolean suena() { return yo != null && yo.quiereSonar; }
    static boolean cargando() { return yo != null && yo.quiereSonar && !yo.listo; }
    static long posicion() { try { return yo != null && yo.listo && yo.mp != null ? yo.mp.getCurrentPosition() : retomar; } catch (IllegalStateException e) { return retomar; } }
    static long duracion() { Cancion c = actual(); return c == null ? 0 : c.duracion; }

    // ------------------------------------------------------------ ciclo del servicio

    @Override public IBinder onBind(Intent i) { return null; }
    @Override public void onCreate() {
        super.onCreate();
        yo = this;
        audio = getSystemService(AudioManager.class);
        foco = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN).setAudioAttributes(atributos()).setOnAudioFocusChangeListener(this).build();
        if (sesionSonido <= 0) sesionSonido = Math.max(0, audio.generateAudioSessionId());
        sesion = new MediaSession(this, "Lumo");
        sesion.setSessionActivity(PendingIntent.getActivity(this, 0, new Intent(this, Principal.class), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
        sesion.setCallback(new MediaSession.Callback() {
            @Override public void onPlay() { reanudar(); }
            @Override public void onPause() { pausar(); }
            @Override public void onStop() { detener(); }
            @Override public void onSkipToNext() { mover(1, false); }
            @Override public void onSkipToPrevious() { anterior(); }
            @Override public void onSeekTo(long p) { saltar(p); }
        });
        sesion.setActive(true);
        wifi = getApplicationContext().getSystemService(WifiManager.class).createWifiLock(WifiManager.WIFI_MODE_FULL_HIGH_PERF, "lumo:musica");
        wifi.setReferenceCounted(false);
    }
    private static AudioAttributes atributos() { return new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build(); }

    @Override public int onStartCommand(Intent i, int f, int id) {
        try { startForeground(1, notificacion(), ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK); }
        catch (RuntimeException e) { Errores.anotar("Servicio de reproducción", e); }
        String a = i == null || i.getAction() == null ? "" : i.getAction();
        switch (a) {
            case "sonar": fallosSeguidos = 0; sonar(0); break;
            case "alternar": if (quiereSonar) pausar(); else reanudar(); break;
            case "siguiente": mover(1, false); break;
            case "anterior": anterior(); break;
            case "detener": detener(); break;
            case "cerrar": recordarYDetener(); break;
            default: if (mp == null) detener();
        }
        return START_NOT_STICKY;
    }
    @Override public void onTaskRemoved(Intent i) { if (!quiereSonar) recordarYDetener(); }
    private void recordarYDetener() { long p = posicion(); detener(); retomar = p; Aplicacion.yo.guardarCola(); }
    @Override public void onDestroy() {
        if (listo) retomar = posicion();
        Aplicacion.yo.principal.removeCallbacks(anotar);
        soltar(); Aplicacion.yo.sonido.soltar();
        if (registrado) { unregisterReceiver(desconexion); registrado = false; }
        audio.abandonAudioFocusRequest(foco);
        if (wifi.isHeld()) wifi.release();
        sesion.release();
        yo = null;
        Aplicacion.yo.avisar(0, null);
        super.onDestroy();
    }

    // ------------------------------------------------------------ reproducción

    private void soltar() {
        turno++;
        listo = false;
        if (siguiente != null) { siguiente.release(); siguiente = null; }
        siguienteLista = false; indiceSiguiente = -1;
        if (mp != null) { try { mp.setNextMediaPlayer(null); } catch (RuntimeException e) { /* aún no estaba preparado */ } mp.release(); mp = null; }
    }

    /** Resuelve de dónde sale el audio: la copia descargada o el computador. */
    private void abrir(final Cancion c, final MediaPlayer m, final long mio, final Runnable preparado, final Runnable fallo) {
        final Cancion local = Coleccion.ajena(c.id) ? c : Aplicacion.yo.base.descargada(c.id);
        try { if (sesionSonido > 0) m.setAudioSessionId(sesionSonido); } catch (RuntimeException e) { Errores.anotar("Sesión de sonido", e); }
        m.setAudioAttributes(atributos());
        m.setWakeMode(getApplicationContext(), PowerManager.PARTIAL_WAKE_LOCK);
        Aplicacion.yo.ejecutar(new Aplicacion.Tarea<Uri>() {
            @Override public Uri hacer() throws Exception {
                if (local != null) {
                    Uri u = Uri.parse(local.uri);
                    try (android.os.ParcelFileDescriptor p = getContentResolver().openFileDescriptor(u, "r")) { if (p != null) return u; }
                    catch (IOException | RuntimeException e) { Aplicacion.yo.base.quitar(c.id); } // la borraron por fuera: se usa la del computador
                    if (local == c) throw new IOException("La canción ya no está en el celular");
                }
                Cliente cl = Aplicacion.yo.cliente;
                cl.conectar(); // decide primero si se está dentro o fuera de la casa
                return Uri.parse(cl.urlAudio(c.id, Aplicacion.yo.liviana()));
            }
            @Override public void listo(Uri u) {
                if (mio != turno || m != mp && m != siguiente) return;
                try {
                    if ("content".equals(u.getScheme())) m.setDataSource(Reproductor.this, u);
                    else m.setDataSource(Reproductor.this, u, Aplicacion.yo.cliente.encabezados());
                    m.setOnPreparedListener(new MediaPlayer.OnPreparedListener() { @Override public void onPrepared(MediaPlayer x) { if (mio == turno) preparado.run(); } });
                    m.prepareAsync();
                } catch (IOException | RuntimeException e) { fallo(e); }
            }
            @Override public void fallo(Throwable e) {
                if (mio != turno) return;
                if (!(e instanceof ErrorRed) || Aplicacion.yo.cliente.permitido()) Errores.anotar("No se pudo abrir " + c.titulo, e);
                if (m == mp && e instanceof ErrorRed && !Aplicacion.yo.cliente.permitido()) { // sin conexión: se busca en la cola una que sí esté aquí
                    int n = otraDelCelular();
                    if (n >= 0) { Aplicacion.yo.avisar(2, "«" + c.titulo + "» no está en este celular: se pasa a la siguiente que sí"); indice = n; sonar(0); return; }
                    quiereSonar = false; actualizar(); Aplicacion.yo.avisar(2, "«" + c.titulo + "» no está en este celular. Conéctate a tu computador para oírla"); return;
                }
                if (e instanceof ErrorRed && ((ErrorRed) e).codigo <= 0 && m == mp) { // sin computador: no tiene sentido saltar toda la cola
                    quiereSonar = false; actualizar(); Aplicacion.yo.avisar(2, e.getMessage()); return;
                }
                fallo.run();
            }
        });
    }

    private void sonar(final long desde) {
        final Cancion c = actual();
        if (c == null) { detener(); return; }
        soltar();
        retomar = desde;
        quiereSonar = pedirFoco();
        if (!quiereSonar) { Aplicacion.yo.avisar(2, "Otra aplicación está usando el sonido"); actualizar(); return; }
        if (!registrado) { registerReceiver(desconexion, new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY)); registrado = true; }
        if (!wifi.isHeld()) wifi.acquire();
        final long mio = turno;
        final MediaPlayer m = mp = new MediaPlayer();
        Aplicacion.yo.sonido.aplicar(sesionSonido);
        escuchar(m, mio);
        abrir(c, m, mio, new Runnable() { @Override public void run() {
            listo = true; fallosSeguidos = 0;
            if (desde > 0) m.seekTo(desde, MediaPlayer.SEEK_CLOSEST);
            if (quiereSonar) m.start();
            actualizar();
            prepararSiguiente();
        } }, new Runnable() { @Override public void run() { fallar(c, "no se pudo abrir"); } });
        actualizar();
    }

    private void escuchar(final MediaPlayer m, final long mio) {
        m.setOnErrorListener(new MediaPlayer.OnErrorListener() { @Override public boolean onError(MediaPlayer x, int que, int extra) {
            Errores.anotar("Reproductor de Android: " + que + " / " + extra, null);
            if (x == mp) {
                Cancion c = actual();
                final long pos = posicionSegura();
                // Un corte de red se intenta retomar una vez en el mismo punto.
                if (c != null && fallosSeguidos == 0 && pos > 0) { fallosSeguidos++; Aplicacion.yo.cliente.olvidarConexion(); sonar(pos); }
                else if (c != null) fallar(c, "el celular no la pudo reproducir");
            } else if (x == siguiente) { x.release(); siguiente = null; siguienteLista = false; indiceSiguiente = -1; }
            return true;
        } });
        m.setOnCompletionListener(new MediaPlayer.OnCompletionListener() { @Override public void onCompletion(MediaPlayer x) {
            if (x != mp) return;
            if (siguiente != null && siguienteLista) { // Android ya empezó la siguiente, sin pausa
                MediaPlayer viejo = mp;
                mp = siguiente; indice = indiceSiguiente;
                siguiente = null; siguienteLista = false; indiceSiguiente = -1; listo = true;
                viejo.release();
                actualizar();
                prepararSiguiente();
            } else mover(1, true);
        } });
    }
    private long ultima;
    private long posicionSegura() { return ultima; }

    private int otraDelCelular() {
        for (int k = 1; k < cola.size(); k++) { int i = indice + k; if (i >= cola.size()) { if (repetir != TODO) return -1; i %= cola.size(); } if (Aplicacion.yo.enCelular(cola.get(i))) return i; }
        return -1;
    }
    private int proximo(boolean automatico) {
        if (cola.isEmpty()) return -1;
        if (automatico && repetir == UNA) return indice;
        if (indice + 1 < cola.size()) return indice + 1;
        return repetir == TODO ? 0 : -1;
    }

    /** Abre con anticipación la canción que sigue para encadenarla. */
    void prepararSiguiente() {
        if (siguiente != null) { try { if (mp != null) mp.setNextMediaPlayer(null); } catch (RuntimeException e) { /* aún no estaba preparado */ } siguiente.release(); siguiente = null; siguienteLista = false; indiceSiguiente = -1; }
        final int n = proximo(true);
        if (mp == null || !listo || n < 0 || n >= cola.size()) return;
        final MediaPlayer m = siguiente = new MediaPlayer();
        indiceSiguiente = n;
        escuchar(m, turno);
        abrir(cola.get(n), m, turno, new Runnable() { @Override public void run() {
            if (m != siguiente || mp == null) return;
            try { mp.setNextMediaPlayer(m); siguienteLista = true; } catch (RuntimeException e) { Errores.anotar("Encadenar la siguiente", e); }
        } }, new Runnable() { @Override public void run() { if (m == siguiente) { m.release(); siguiente = null; siguienteLista = false; indiceSiguiente = -1; } } });
    }

    private void fallar(Cancion c, String porque) {
        Aplicacion.yo.avisar(2, "«" + c.titulo + "»: " + porque);
        if (++fallosSeguidos >= Math.min(5, cola.size()) || proximo(false) < 0) { quiereSonar = false; retomar = 0; soltar(); actualizar(); return; }
        indice = proximo(false);
        int f = fallosSeguidos; sonar(0); fallosSeguidos = f;
    }

    void mover(int d, boolean automatico) {
        int n = d > 0 ? proximo(automatico) : Math.max(0, indice - 1);
        if (n < 0) { // se acabó la cola: queda lista para empezar de nuevo
            quiereSonar = false; retomar = 0; soltar(); indice = cola.isEmpty() ? -1 : 0; actualizar(); stopForeground(false); return;
        }
        indice = n; fallosSeguidos = 0; sonar(0);
    }
    void anterior() { if (posicion() > 3000) saltar(0); else mover(-1, false); }
    void irA(int i) { if (i >= 0 && i < cola.size()) { indice = i; fallosSeguidos = 0; sonar(0); } }
    void saltar(long p) {
        if (mp == null || !listo) { retomar = Math.max(0, p); actualizar(); return; }
        try { mp.seekTo(Math.max(0, p), MediaPlayer.SEEK_CLOSEST); ultima = p; } catch (IllegalStateException e) { Errores.anotar("Salto", e); }
        actualizar();
    }
    void pausar() {
        quiereSonar = false;
        try { if (mp != null && listo && mp.isPlaying()) mp.pause(); } catch (IllegalStateException e) { Errores.anotar("Pausa", e); }
        if (wifi.isHeld()) wifi.release();
        actualizar();
        stopForeground(false); // permite descartar la notificación mientras está en pausa
    }
    void reanudar() {
        if (mp == null || !listo) { sonar(retomar); return; }
        if (!pedirFoco()) return;
        quiereSonar = true; perdioFoco = false;
        try { startForeground(1, notificacion(), ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK); } catch (RuntimeException e) { Errores.anotar("Servicio de reproducción", e); }
        if (!wifi.isHeld()) wifi.acquire();
        try { mp.start(); } catch (IllegalStateException e) { Errores.anotar("Reanudar", e); sonar(ultima); return; }
        actualizar();
    }
    /** Para del todo: la canción vuelve al principio y la cola se conserva. */
    void detener() { quiereSonar = false; retomar = 0; soltar(); Aplicacion.yo.sonido.soltar(); stopForeground(true); stopSelf(); Aplicacion.yo.avisar(0, null); }

    private boolean pedirFoco() { return audio.requestAudioFocus(foco) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED; }
    @Override public void onAudioFocusChange(int c) {
        try {
            switch (c) {
                case AudioManager.AUDIOFOCUS_GAIN: if (mp != null) mp.setVolume(1, 1); if (perdioFoco) { perdioFoco = false; reanudar(); } break;
                case AudioManager.AUDIOFOCUS_LOSS: perdioFoco = false; pausar(); break;
                case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT: perdioFoco = quiereSonar; pausar(); break;
                case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK: if (mp != null) mp.setVolume(0.25f, 0.25f); break;
            }
        } catch (IllegalStateException e) { Errores.anotar("Turno de sonido", e); }
    }

    // ------------------------------------------------------------ estado visible

    private void actualizar() {
        final Cancion c = actual();
        ultima = posicion();
        sesion.setPlaybackState(new PlaybackState.Builder()
            .setActions(PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_SKIP_TO_NEXT | PlaybackState.ACTION_SKIP_TO_PREVIOUS | PlaybackState.ACTION_SEEK_TO | PlaybackState.ACTION_STOP)
            .setState(quiereSonar ? listo ? PlaybackState.STATE_PLAYING : PlaybackState.STATE_BUFFERING : c == null ? PlaybackState.STATE_NONE : PlaybackState.STATE_PAUSED, ultima, quiereSonar && listo ? 1f : 0f).build());
        if (c != null) {
            metadatos(c, Aplicacion.yo.caratulas.ya(c.id));
            if (Aplicacion.yo.caratulas.ya(c.id) == null) Aplicacion.yo.caratulas.pedir(c.id, new Caratulas.Entrega() { @Override public void lista(long id, Bitmap b) { if (b != null && yo == Reproductor.this && actual() == c) { metadatos(c, b); notificar(); } } });
        }
        notificar();
        Aplicacion.yo.avisar(0, null);
        Aplicacion.yo.guardarCola();
        Aplicacion.yo.principal.removeCallbacks(anotar); if (quiereSonar) Aplicacion.yo.principal.postDelayed(anotar, 15000);
    }
    /** La posición se guarda de vez en cuando, por si el sistema cierra la aplicación. */
    private final Runnable anotar = new Runnable() { @Override public void run() { Aplicacion.yo.ajustes.edit().putLong("colaPosicion", posicion()).apply(); if (quiereSonar) Aplicacion.yo.principal.postDelayed(this, 15000); } };
    private void metadatos(Cancion c, Bitmap b) {
        MediaMetadata.Builder m = new MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, c.titulo).putString(MediaMetadata.METADATA_KEY_ARTIST, c.artista).putString(MediaMetadata.METADATA_KEY_ALBUM, c.album).putLong(MediaMetadata.METADATA_KEY_DURATION, c.duracion);
        if (b != null) m.putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, b);
        sesion.setMetadata(m.build());
    }
    private void notificar() { try { if (actual() != null) getSystemService(NotificationManager.class).notify(1, notificacion()); } catch (RuntimeException e) { Errores.anotar("Notificación", e); } }
    private PendingIntent accion(String a, int n) { return PendingIntent.getForegroundService(this, n, new Intent(this, Reproductor.class).setAction(a), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT); }
    private Notification notificacion() {
        Cancion c = actual();
        Notification.Builder b = new Notification.Builder(this, "musica").setSmallIcon(R.drawable.aviso).setContentTitle(c == null ? "Lumo Móvil" : c.titulo).setContentText(c == null ? "" : c.artista).setOngoing(quiereSonar).setOnlyAlertOnce(true).setVisibility(Notification.VISIBILITY_PUBLIC)
            .setContentIntent(PendingIntent.getActivity(this, 0, new Intent(this, Principal.class), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT)).setDeleteIntent(accion("cerrar", 14))
            .addAction(new Notification.Action.Builder(android.graphics.drawable.Icon.createWithResource(this, android.R.drawable.ic_media_previous), "Anterior", accion("anterior", 11)).build())
            .addAction(new Notification.Action.Builder(android.graphics.drawable.Icon.createWithResource(this, quiereSonar ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play), quiereSonar ? "Pausar" : "Reproducir", accion("alternar", 12)).build())
            .addAction(new Notification.Action.Builder(android.graphics.drawable.Icon.createWithResource(this, android.R.drawable.ic_media_next), "Siguiente", accion("siguiente", 13)).build())
            .setStyle(new Notification.MediaStyle().setMediaSession(sesion.getSessionToken()).setShowActionsInCompactView(0, 1, 2));
        Bitmap a = c == null ? null : Aplicacion.yo.caratulas.ya(c.id);
        if (a != null) b.setLargeIcon(a);
        return b.build();
    }
}
