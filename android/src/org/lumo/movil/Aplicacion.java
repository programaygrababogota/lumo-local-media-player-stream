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
    interface Oyente { void cambioReproduccion(); void cambioDescargas(); void aviso(String t); void cambioCatalogo(); }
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

    // ------------------------------------------------------------ batería

    static final int NUNCA = 0, CON_EL_SISTEMA = 1, SIEMPRE = 2;
    int modoAhorro() { return ajustes.getInt("ahorro", CON_EL_SISTEMA); }
    /** Con ahorro de batería no hay animaciones. */
    boolean enAhorro() { int m = modoAhorro(); return m == SIEMPRE || m == CON_EL_SISTEMA && getSystemService(android.os.PowerManager.class).isPowerSaveMode(); }

    // ------------------------------------------------------------ borrados del computador

    private boolean sincronizando; private long ultimaVez;
    long aplazada; // espera a que termine de sonar o de bajar
    final java.util.List<Cancion> reemplazos = new java.util.ArrayList<>(); // por ofrecer en la pantalla
    /** Borra de este celular lo que se borró en el computador. Solo desde el hilo principal. */
    void sincronizar(boolean ya) {
        long t = android.os.SystemClock.elapsedRealtime();
        if (sincronizando || !cliente.emparejado() || !ajustes.getBoolean("borrarConPc", true) || !ya && ultimaVez != 0 && t - ultimaVez < (enAhorro() ? 300000 : 50000)) return;
        sincronizando = true; ultimaVez = t;
        final Cancion suena = Reproductor.actual();
        final long sonando = suena != null && (Reproductor.suena() || Reproductor.posicion() > 0) ? suena.id : 0;
        final boolean[] otra = new boolean[1];
        ejecutar(new Tarea<Sincronia.Resultado>() {
            @Override public Sincronia.Resultado hacer() throws Exception {
                Sincronia.Resultado r = new Sincronia.Resultado();
                String conocida = ajustes.getString("biblioteca", ""); r.hasta = ajustes.getLong("borradasHasta", 0);
                for (long desde = r.hasta; ; ) {
                    org.json.JSONObject o = cliente.borradas(desde);
                    String esta = o == null ? "" : o.optString("biblioteca");
                    if (esta.isEmpty()) return r;
                    if (!conocida.isEmpty() && !conocida.equals(esta)) { // otro computador, o una biblioteca nueva
                        caratulas.mudar(base.desligar()); otra[0] = true; conocida = ""; r = new Sincronia.Resultado();
                        ajustes.edit().putString("biblioteca", esta).putLong("borradasHasta", 0).apply();
                        if (desde != 0) { desde = 0; continue; }
                    }
                    Sincronia.aplicar(o.optJSONArray("borradas"), conocida.equals(esta), new Sincronia.Almacen() {
                        @Override public Cancion guardada(long id) { return base.guardada(id); }
                        @Override public boolean descargada(long id) { return base.estado(id) == Base.LISTA; }
                        @Override public boolean ocupada(long id) { return id == sonando || id == Descargas.actual; }
                        @Override public void borrar(Cancion c) { Descargas.borrar(Aplicacion.this, c); }
                    }, r);
                    ajustes.edit().putString("biblioteca", esta).putLong("borradasHasta", r.hasta).apply();
                    if (!o.optBoolean("hayMas") || o.optLong("ultimo") <= desde) return r;
                    desde = o.optLong("ultimo");
                }
            }
            @Override public void listo(Sincronia.Resultado r) {
                sincronizando = false; aplazada = r.aplazada;
                if (otra[0]) Reproductor.vaciar();
                if (!r.cambios.isEmpty()) Reproductor.sustituir(r.cambios);
                reemplazos.addAll(r.reemplazos);
                if (r.borradas > 0) avisar(2, r.borradas == 1 ? "Se borró de este celular una canción que borraste en el computador" : "Se borraron de este celular " + r.borradas + " canciones que borraste en el computador");
                if (oyente != null && (otra[0] || !r.cambios.isEmpty())) oyente.cambioCatalogo();
            }
            @Override public void fallo(Throwable e) { sincronizando = false; } // sin conexión: se intentará la próxima vez
        });
    }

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
