// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.app.Application;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.Network;
import android.os.Handler;
import android.os.Looper;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;

public class Aplicacion extends Application {
    static final int AUTOMATICA = 0, ORIGINAL = 1, LIVIANA = 2;
    static Aplicacion yo;
    final Cliente cliente = new Cliente();
    final Handler principal = new Handler(Looper.getMainLooper());
    private final ExecutorService hilos = Executors.newFixedThreadPool(4);
    Base base;
    Caratulas caratulas;
    SharedPreferences ajustes;
    // Un solo observador por pantalla; los servicios avisan por aquí.
    interface Oyente { void cambioReproduccion(); void cambioDescargas(); void aviso(String t); }
    Oyente oyente;

    @Override public void onCreate() {
        super.onCreate();
        yo = this;
        Errores.iniciar(this);
        ajustes = getSharedPreferences("lumo", MODE_PRIVATE);
        cliente.cargar(ajustes.getString("perfil", ""));
        try { base = new Base(this); }
        catch (android.database.sqlite.SQLiteException e) { Errores.anotar("Base de datos dañada: se crea de nuevo", e); deleteDatabase("lumo.db"); base = new Base(this); }
        caratulas = new Caratulas(this);
        NotificationManager n = getSystemService(NotificationManager.class);
        NotificationChannel r = new NotificationChannel("musica", "Reproducción", NotificationManager.IMPORTANCE_LOW), d = new NotificationChannel("descargas", "Descargas", NotificationManager.IMPORTANCE_LOW);
        r.setShowBadge(false); d.setShowBadge(false);
        n.createNotificationChannel(r); n.createNotificationChannel(d);
        try {
            // Al cambiar de red (salir de la casa, por ejemplo) se vuelve a elegir la dirección.
            getSystemService(ConnectivityManager.class).registerDefaultNetworkCallback(new ConnectivityManager.NetworkCallback() {
                @Override public void onAvailable(Network r) { cliente.olvidarConexion(); }
                @Override public void onLost(Network r) { cliente.olvidarConexion(); }
            });
        } catch (RuntimeException e) { Errores.anotar("Vigilancia de la red", e); }
    }
    void guardarPerfil() { ajustes.edit().putString("perfil", cliente.guardar()).apply(); }
    int calidad() { return ajustes.getInt("calidad", AUTOMATICA); }
    boolean liviana() { int q = calidad(); return q == LIVIANA || q == AUTOMATICA && cliente.remota(); }

    interface Tarea<T> { T hacer() throws Exception; void listo(T r); void fallo(Throwable e); }
    /** Trabajo fuera de la pantalla, con entrega segura del resultado o del error. */
    <T> void ejecutar(final Tarea<T> t) {
        try {
            hilos.execute(new Runnable() {
                @Override public void run() {
                    try {
                        final T r = t.hacer();
                        principal.post(new Runnable() { @Override public void run() { try { t.listo(r); } catch (RuntimeException e) { Errores.anotar("Entrega de resultado", e); } } });
                    } catch (final Throwable e) {
                        if (!(e instanceof ErrorRed)) Errores.anotar("Tarea", e);
                        principal.post(new Runnable() { @Override public void run() { try { t.fallo(e); } catch (RuntimeException x) { Errores.anotar("Entrega de error", x); } } });
                    }
                }
            });
        } catch (RejectedExecutionException e) { Errores.anotar("Tarea rechazada", e); }
    }
    void avisar(final int que, final String texto) {
        principal.post(new Runnable() { @Override public void run() {
            Oyente o = oyente;
            if (o == null) return;
            if (que == 0) o.cambioReproduccion(); else if (que == 1) o.cambioDescargas(); else o.aviso(texto);
        } });
    }
}
