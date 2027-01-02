// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.app.Notification;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.net.Uri;
import android.os.IBinder;
import android.os.PowerManager;
import android.provider.MediaStore;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;

/** Descarga las canciones pendientes, una por una, aunque la aplicación esté cerrada. */
public class Descargas extends Service {
    static volatile long actual; static volatile int porcentaje;
    private volatile boolean parar;
    private static volatile boolean alto; // se pasó al modo sin conexión: lo que falte queda en espera
    static void parar() { alto = true; }
    private Thread hilo;
    private long ultimoAviso;

    static void iniciar(Context c) {
        alto = false;
        try { c.startForegroundService(new Intent(c, Descargas.class)); }
        catch (RuntimeException e) { Errores.anotar("Inicio de descargas", e); Aplicacion.yo.avisar(2, "Android no permitió iniciar las descargas; abre la aplicación e inténtalo de nuevo"); }
    }
    @Override public IBinder onBind(Intent i) { return null; }
    @Override public int onStartCommand(Intent i, int f, int id) {
        try { startForeground(2, notificacion("Preparando descargas…", 0), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC); }
        catch (RuntimeException e) { Errores.anotar("Servicio de descargas", e); stopSelf(); return START_NOT_STICKY; }
        if (i != null && "detener".equals(i.getAction())) { parar = true; if (hilo == null) terminar(); return START_NOT_STICKY; }
        if (hilo == null) {
            parar = false;
            hilo = new Thread("Descargas") { @Override public void run() { trabajar(); } };
            hilo.start();
        }
        return START_NOT_STICKY;
    }
    @Override public void onDestroy() { parar = true; super.onDestroy(); }
    /** Android limita el tiempo de este tipo de servicio; lo que falte queda pendiente. */
    @Override public void onTimeout(int id) { parar = true; terminar(); }

    private void terminar() { stopForeground(true); stopSelf(); }

    private Notification notificacion(String t, int p) {
        PendingIntent abrir = PendingIntent.getActivity(this, 1, new Intent(this, Principal.class), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        PendingIntent alto = PendingIntent.getService(this, 2, new Intent(this, Descargas.class).setAction("detener"), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        int faltan = Aplicacion.yo.base.contar(Base.PENDIENTE);
        return new Notification.Builder(this, "descargas").setSmallIcon(R.drawable.aviso).setContentTitle(t).setContentText(faltan > 0 ? "Faltan " + faltan : null).setProgress(100, p, p == 0).setOngoing(true).setOnlyAlertOnce(true)
            .setContentIntent(abrir).addAction(new Notification.Action.Builder(null, "Detener", alto).build()).build();
    }
    private void avisar(Cancion c, int p, boolean ya) {
        long t = System.currentTimeMillis();
        porcentaje = p;
        if (!ya && t - ultimoAviso < 700) return;
        ultimoAviso = t;
        try { getSystemService(NotificationManager.class).notify(2, notificacion(c.titulo, p)); } catch (RuntimeException e) { Errores.anotar("Notificación", e); }
        Aplicacion.yo.avisar(1, null);
    }

    private void trabajar() {
        PowerManager.WakeLock w = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "lumo:descargas");
        w.acquire(6 * 60 * 60 * 1000L);
        Base b = Aplicacion.yo.base;
        int bien = 0, mal = 0, sinRed = 0;
        try {
            for (Base.Descarga d; !parar && !alto && (d = b.siguiente()) != null; ) {
                Cancion c = d.c;
                if (!Aplicacion.yo.cliente.permitido()) break;
                actual = c.id; porcentaje = 0;
                b.cambiar(c, Base.BAJANDO, null);
                avisar(c, 0, true);
                try { bajar(c); b.cambiar(c, Base.LISTA, null); bien++; sinRed = 0; }
                catch (ErrorRed e) {
                    if (parar || alto) { b.cambiar(c, Base.PENDIENTE, null); break; }
                    // Si el computador no aparece se detiene todo y queda pendiente, en vez de marcar cada canción como fallida.
                    if (e.codigo == 0 || e.codigo == 401) { b.cambiar(c, Base.PENDIENTE, null); if (e.codigo == 401 || ++sinRed >= 3) { Aplicacion.yo.avisar(2, "Descargas en espera: " + e.getMessage()); break; } Thread.sleep(3000L * sinRed); continue; }
                    b.cambiar(c, Base.FALLIDA, e.getMessage()); mal++;
                } catch (IOException | RuntimeException e) {
                    if (parar || alto) { b.cambiar(c, Base.PENDIENTE, null); break; }
                    Errores.anotar("Descarga de " + c.titulo, e);
                    b.cambiar(c, Base.FALLIDA, Errores.explicar(e)); mal++;
                    if (String.valueOf(e.getMessage()).contains("ENOSPC")) { Aplicacion.yo.avisar(2, "No queda espacio en el celular"); break; }
                }
                avisar(c, 100, true);
            }
        } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        catch (RuntimeException e) { Errores.anotar("Descargas", e); }
        finally {
            actual = 0;
            if (w.isHeld()) w.release();
            final int bi = bien, ma = mal;
            Aplicacion.yo.principal.post(new Runnable() { @Override public void run() {
                hilo = null;
                if (!parar && !alto && Aplicacion.yo.base.contar(Base.PENDIENTE) > 0 && bi > 0) { onStartCommand(null, 0, 0); return; } // llegaron más mientras terminaba
                if (bi + ma > 0) Aplicacion.yo.avisar(2, bi + (bi == 1 ? " canción descargada" : " canciones descargadas") + (ma > 0 ? ", " + ma + " con errores" : ""));
                Aplicacion.yo.avisar(1, null); if (bi > 0) Aplicacion.yo.respaldar();
                terminar();
            } });
        }
    }

    private void bajar(Cancion c) throws IOException {
        ContentResolver r = getContentResolver();
        ContentValues v = new ContentValues();
        v.put(MediaStore.Audio.Media.DISPLAY_NAME, c.nombreArchivo());
        v.put(MediaStore.Audio.Media.MIME_TYPE, c.tipo());
        v.put(MediaStore.Audio.Media.RELATIVE_PATH, "Music/Lumo/" + Cancion.limpiar(c.albumArtista) + "/" + Cancion.limpiar(c.album));
        v.put(MediaStore.Audio.Media.IS_PENDING, 1);
        Uri u;
        try { u = r.insert(MediaStore.Audio.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY), v); }
        catch (IllegalArgumentException | IllegalStateException e) { throw new IOException("El celular no aceptó el archivo: " + e.getMessage(), e); }
        if (u == null) throw new IOException("El celular no permitió crear el archivo");
        boolean completa = false;
        try {
            Cliente cl = Aplicacion.yo.cliente;
            try (OutputStream o = r.openOutputStream(u, "w")) {
                if (o == null) throw new IOException("El celular no permitió escribir el archivo");
                long escrito = 0, total = -1;
                byte[] t = new byte[64 * 1024];
                for (int intento = 0; ; ) {
                    HttpURLConnection h = null;
                    try {
                        h = cl.abrir(cl.urlAudio(c.id, false), escrito);
                        long l = h.getContentLengthLong();
                        if (l < 0) throw new ErrorRed("El computador no indicó el tamaño del archivo", -1);
                        if (total >= 0 && escrito + l != total) throw new ErrorRed("El archivo cambió en el computador durante la descarga", -1);
                        total = escrito + l;
                        try (InputStream i = h.getInputStream()) {
                            for (int n; (n = i.read(t)) > 0; ) {
                                if (parar || alto) throw new ErrorRed("Descarga detenida", 0);
                                try { o.write(t, 0, n); } catch (IOException e) { throw new EscrituraFallida(e); }
                                escrito += n;
                                avisar(c, total > 0 ? (int) (escrito * 100 / total) : 0, false);
                            }
                        }
                        if (escrito >= total) break;
                        throw new IOException("Conexión interrumpida");
                    } catch (EscrituraFallida e) { throw e; }
                    catch (IOException e) {
                        // Un corte de red se reanuda desde donde iba, hasta cinco veces.
                        if (parar || alto || e instanceof ErrorRed && ((ErrorRed) e).codigo != 0 || ++intento >= 5) throw e;
                        cl.olvidarConexion();
                        try { Thread.sleep(1000L * intento); } catch (InterruptedException x) { throw e; }
                    } finally { if (h != null) h.disconnect(); }
                }
                if (total == 0) throw new ErrorRed("El archivo está vacío en el computador", -1);
            }
            ContentValues f = new ContentValues();
            f.put(MediaStore.Audio.Media.IS_PENDING, 0);
            r.update(u, f, null, null);
            c.uri = u.toString();
            completa = true;
        } finally { if (!completa) try { r.delete(u, null, null); } catch (RuntimeException e) { Errores.anotar("Limpieza de descarga", e); } }
    }
    private static class EscrituraFallida extends IOException { EscrituraFallida(IOException e) { super(e.getMessage(), e); } }

    /** Borra la copia del celular y comprueba que el archivo ya no esté; el original del computador no se toca. Ver las constantes de Sincronia. */
    static int borrar(Context x, Cancion c) {
        Base b = Aplicacion.yo.base; Cancion d = b.guardada(c.id);
        if (d == null) return Sincronia.NO_ESTABA;
        if (d.externa) return Sincronia.SIN_PERMISO; // la borra Android, con permiso: ver Principal.borrarExternas
        if (b.estado(c.id) != Base.LISTA || d.uri.isEmpty()) { b.quitar(c.id); return Sincronia.NO_ESTABA; }
        int n = 0;
        try { n = x.getContentResolver().delete(Uri.parse(d.uri), null, null); }
        catch (SecurityException e) { return Sincronia.SIN_PERMISO; } // el archivo es de una instalación anterior
        catch (RuntimeException e) { Errores.anotar("Borrar descarga", e); }
        if (existe(x, d.uri)) return Sincronia.FALLO;
        if (n == 0 && !Locales.permitido(x)) return Sincronia.SIN_PERMISO; // puede seguir ahí sin que se vea
        b.quitar(c.id);
        return n > 0 ? Sincronia.BORRADA : Sincronia.NO_ESTABA;
    }
    static boolean existe(Context x, String uri) {
        try (android.database.Cursor q = x.getContentResolver().query(Uri.parse(uri), new String[]{MediaStore.Audio.Media._ID}, null, null, null)) { return q != null && q.moveToNext(); }
        catch (RuntimeException e) { Errores.anotar("Comprobar un archivo", e); return true; } // sin poder comprobarlo no se da por borrado
    }
}
