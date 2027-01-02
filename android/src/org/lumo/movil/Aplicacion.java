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
    Sonido sonido;
    Coleccion coleccion;
    final Seleccion seleccion = new Seleccion();
    final Enlace enlace = new Enlace(this);
    SharedPreferences ajustes;
    // Un solo observador por pantalla; los servicios avisan por aquí.
    interface Oyente { void cambioReproduccion(); void cambioDescargas(); void aviso(String t); void cambioCatalogo(); void borrarExternas(); void cambioEnlace(); void cambioColeccion(); void cambioSincronia(); }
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
        sonido = new Sonido(ajustes);
        coleccion = new Coleccion(this);
        seleccion.cargar(ajustes.getString("seleccion", ""));
        movimientos = new Movimientos(new java.io.File(getFilesDir(), "movimientos.json"), new Movimientos.Queja() { @Override public void fallo(Exception e) { Errores.anotar("Registro de cambios", e); } });
        leerPermiso();
        recuperarCola();
        try {
            getContentResolver().registerContentObserver(android.provider.MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, true, new android.database.ContentObserver(principal) { @Override public void onChange(boolean propio) { coleccion.cambioMedios(); principal.removeCallbacks(musicaNueva); principal.postDelayed(musicaNueva, 6000); } });
        } catch (RuntimeException e) { Errores.anotar("Vigilancia de la música del celular", e); }
        NotificationManager n = getSystemService(NotificationManager.class);
        NotificationChannel r = new NotificationChannel("musica", "Reproducción", NotificationManager.IMPORTANCE_LOW), d = new NotificationChannel("descargas", "Descargas", NotificationManager.IMPORTANCE_LOW);
        r.setShowBadge(false); d.setShowBadge(false);
        n.createNotificationChannel(r); n.createNotificationChannel(d);
        try {
            // Al cambiar de red (salir de la casa, por ejemplo) se vuelve a elegir la dirección.
            getSystemService(ConnectivityManager.class).registerDefaultNetworkCallback(new ConnectivityManager.NetworkCallback() {
                @Override public void onAvailable(Network r) { cliente.olvidarConexion(); }
                @Override public void onLost(Network r) { cliente.olvidarConexion(); principal.postDelayed(new Runnable() { @Override public void run() { enlace.vigilar(true); } }, 800); }
            });
        } catch (RuntimeException e) { Errores.anotar("Vigilancia de la red", e); }
    }
    /** ¿Suena sin el computador? */
    boolean enCelular(Cancion c) { return Coleccion.ajena(c.id) || base.estado(c.id) == Base.LISTA; }
    void guardarSeleccion() { ajustes.edit().putString("seleccion", seleccion.guardar()).apply(); respaldar(); }
    void guardarPerfil() { ajustes.edit().putString("perfil", cliente.guardar()).apply(); }
    int calidad() { return ajustes.getInt("calidad", AUTOMATICA); }
    boolean liviana() { int q = calidad(); return q == LIVIANA || q == AUTOMATICA && cliente.remota(); }

    // ------------------------------------------------------------ cola guardada

    private boolean recuperando = true; private final Runnable escribir = new Runnable() { @Override public void run() { escribirCola(); } };
    /** La cola, el orden y la posición siguen ahí al volver a abrir, como en el computador. */
    void guardarCola() { principal.removeCallbacks(escribir); principal.postDelayed(escribir, 1500); }
    private void escribirCola() {
        if (recuperando) return;
        final java.util.List<Cancion> l = new java.util.ArrayList<>(Reproductor.cola), o = Reproductor.ordenOriginal == null ? null : new java.util.ArrayList<>(Reproductor.ordenOriginal);
        final int i = Reproductor.indice;
        ajustes.edit().putLong("colaPosicion", Reproductor.posicion()).putInt("repetir", Reproductor.repetir).putBoolean("aleatorio", Reproductor.aleatorio).apply();
        ejecutar(new Tarea<Void>() {
            @Override public Void hacer() throws Exception {
                org.json.JSONArray a = new org.json.JSONArray(), b = new org.json.JSONArray();
                java.util.Map<Cancion, Integer> donde = new java.util.IdentityHashMap<>();
                for (Cancion c : l) { donde.put(c, a.length()); a.put(c.json()); }
                if (o != null) for (Cancion c : o) if (donde.containsKey(c)) b.put((int) donde.get(c));
                byte[] d = new org.json.JSONObject().put("indice", i).put("cola", a).put("orden", b).toString().getBytes("UTF-8");
                synchronized (escribir) {
                    java.io.File f = new java.io.File(getFilesDir(), "cola.json"), t = new java.io.File(getFilesDir(), "cola.nueva");
                    try (java.io.FileOutputStream s = new java.io.FileOutputStream(t)) { s.write(d); }
                    if (!t.renameTo(f)) throw new java.io.IOException("no se pudo guardar la cola");
                }
                return null;
            }
            @Override public void listo(Void r) { }
            @Override public void fallo(Throwable e) { }
        });
    }
    private void recuperarCola() {
        Reproductor.repetir = Math.max(0, Math.min(2, ajustes.getInt("repetir", 0))); Reproductor.aleatorio = ajustes.getBoolean("aleatorio", false);
        ejecutar(new Tarea<org.json.JSONObject>() {
            @Override public org.json.JSONObject hacer() throws Exception {
                java.io.File f = new java.io.File(getFilesDir(), "cola.json");
                if (!f.exists()) return null;
                try (java.io.InputStream i = new java.io.FileInputStream(f)) { return new org.json.JSONObject(new String(Cliente.leerTodo(i, 64 * 1024 * 1024), "UTF-8")); }
            }
            @Override public void listo(org.json.JSONObject o) {
                recuperando = false;
                if (o == null || !Reproductor.cola.isEmpty()) return;
                org.json.JSONArray a = o.optJSONArray("cola"), b = o.optJSONArray("orden");
                for (int i = 0; a != null && i < a.length(); i++) if (a.optJSONObject(i) != null) Reproductor.cola.add(Cancion.de(a.optJSONObject(i)));
                if (Reproductor.cola.isEmpty()) return;
                Reproductor.indice = Math.max(0, Math.min(Reproductor.cola.size() - 1, o.optInt("indice")));
                if (b != null && b.length() == Reproductor.cola.size()) { Reproductor.ordenOriginal = new java.util.ArrayList<>(); for (int i = 0; i < b.length(); i++) Reproductor.ordenOriginal.add(Reproductor.cola.get(Math.max(0, Math.min(Reproductor.cola.size() - 1, b.optInt(i))))); }
                Reproductor.retomar = Math.max(0, ajustes.getLong("colaPosicion", 0));
                avisar(0, null);
            }
            @Override public void fallo(Throwable e) { recuperando = false; }
        });
    }

    // ------------------------------------------------------------ música que ya estaba en el celular

    private final Runnable musicaNueva = new Runnable() { @Override public void run() { if (oyente == null) return; oyente.cambioColeccion(); if (Descargas.actual == 0) buscarLocales(false); } };
    private boolean buscandoLocales;
    /** Reconoce lo copiado por cable o por cualquier otro medio y lo da por descargado. */
    void buscarLocales(final boolean pedida) {
        if (!enlace.enLinea() || !Locales.permitido(this)) { luego(); return; }
        if (buscandoLocales) { if (pedida) avisar(2, "Ya se está revisando la música del celular"); return; }
        buscandoLocales = true; final java.util.Set<String> t = tumbas;
        if (pedida) avisar(2, "Revisando la música del celular…");
        ejecutar(new Tarea<Locales.Resultado>() {
            @Override public Locales.Resultado hacer() throws Exception { return Locales.buscar(Aplicacion.this, pedida, t); }
            @Override public void listo(Locales.Resultado r) {
                buscandoLocales = false;
                if (r.nuevas > 0) avisar(2, r.nuevas == 1 ? "Una canción ya estaba en este celular: quedó como descargada" : r.nuevas + " canciones ya estaban en este celular: quedaron como descargadas");
                else if (pedida) avisar(2, r.versionVieja ? "Actualiza Lumo en el computador a la versión 1.4 para reconocer esta música" : r.total > 0 ? "Nada nuevo. Ya se reconocían " + r.total + " canciones copiadas al celular" : "No hay en el celular música que también esté en el computador");
                if (r.nuevas + r.ausentes > 0) avisar(1, null);
                // Solo queda hecha la revisión completa cuando también se pudieron mirar los archivos.
                if (t != null && !r.versionVieja) { tumbas = null; ajustes.edit().putInt("revision", REVISION).apply(); }
                if (!r.huerfanas.isEmpty()) pedirPermiso(r.huerfanas, "Las borraste en el computador");
                luego();
            }
            @Override public void fallo(Throwable e) { buscandoLocales = false; if (pedida) avisar(2, Errores.explicar(e)); luego(); }
        });
    }

    // ------------------------------------------------------------ al conectarse

    private Runnable despues; // lo que espera a que se reconozca la música que ya está
    private void luego() { Runnable r = despues; despues = null; if (r != null) r.run(); }
    /** Mira primero lo que se borró y después compara lo elegido. */
    void comprobar() {
        if (!enlace.enLinea()) return;
        final Runnable antes = despues;
        despues = new Runnable() { @Override public void run() { if (antes != null) antes.run(); sincronizarSeleccion(true); } };
        if (!sincronizando && !buscandoLocales) { ultimaVez = 0; sincronizar(true); }
    }
    void trasConectar() {
        despues = new Runnable() { @Override public void run() {
            if (!enlace.enLinea()) return;
            if (base.contar(Base.PENDIENTE) > 0) Descargas.iniciar(Aplicacion.this);
            if (seleccion.cuantos() > 0) sincronizarSeleccion(Respaldo.pendiente(Aplicacion.this)); else respaldar();
        } };
        ultimaVez = 0; sincronizar(true);
    }

    // ------------------------------------------------------------ sincronización elegida

    volatile Seleccion.Plan plan; final java.util.Map<String, Long> ejemplos = new java.util.HashMap<>();
    boolean calculando; private boolean repetir;
    /** Compara lo elegido con lo que hay. Si es automática y cabe, lo que falta se empieza a bajar. */
    void sincronizarSeleccion(final boolean soloMirar) {
        if (!enlace.enLinea()) return;
        if (calculando) { repetir = true; return; }
        calculando = true; if (oyente != null) oyente.cambioSincronia();
        final java.util.List<Seleccion.Elegido> l = seleccion.todos();
        ejecutar(new Tarea<Seleccion.Plan>() {
            final java.util.Map<Seleccion.Elegido, java.util.List<Cancion>> pc = new java.util.LinkedHashMap<>();
            @Override public Seleccion.Plan hacer() throws Exception {
                for (Seleccion.Elegido e : l) pc.put(e, cliente.canciones(e.filtro()));
                Conciliacion r = conciliar(pc);
                coleccion.guardarListas(pc);
                Seleccion.Plan p = Seleccion.calcular(pc, new Seleccion.Almacen() { @Override public int estado(long id) { return base.estado(id); } @Override public java.util.List<Cancion> sincronizadas() { return base.sincronizadas(); } }, soloMirar);
                if (r != null) p.esperan.putAll(r.esperan);
                return p;
            }
            @Override public void listo(Seleccion.Plan p) {
                calculando = false; plan = p;
                for (java.util.Map.Entry<Seleccion.Elegido, java.util.List<Cancion>> e : pc.entrySet()) if (!e.getValue().isEmpty()) ejemplos.put(e.getKey().clave(), e.getValue().get(0).id);
                if (repetir) { repetir = false; sincronizarSeleccion(soloMirar); return; }
                if (!soloMirar && ajustes.getBoolean("sincronizarAlConectar", true) && !p.faltan.isEmpty()) {
                    long libre = libre();
                    if (cliente.remota()) avisar(2, "Hay " + Fonoteca.cuantas(p.faltan.size()) + " por sincronizar. Estás fuera de la casa: empieza cuando quieras en «Sincronizar»");
                    else if (p.peso > libre - 200L * 1024 * 1024) avisar(2, "No hay espacio para sincronizar lo que falta");
                    else bajar(p.faltan, "Sincronizando " + Fonoteca.cuantas(p.faltan.size()));
                }
                if (oyente != null) oyente.cambioSincronia();
                respaldar();
            }
            @Override public void fallo(Throwable e) { calculando = false; repetir = false; if (soloMirar) avisar(2, Errores.explicar(e)); if (oyente != null) oyente.cambioSincronia(); if (e instanceof ErrorRed && ((ErrorRed) e).codigo == 0) enlace.vigilar(true); }
        });
    }
    /** Los elegidos que el computador ya no tiene: se siguen con su nombre nuevo, salen de la elección o esperan una decisión. Fuera del hilo principal. */
    private Conciliacion conciliar(java.util.Map<Seleccion.Elegido, java.util.List<Cancion>> pc) throws ErrorRed {
        java.util.List<Seleccion.Elegido> aus = new java.util.ArrayList<>();
        for (java.util.Map.Entry<Seleccion.Elegido, java.util.List<Cancion>> e : pc.entrySet()) if (e.getValue().isEmpty() && !e.getKey().tipo.equals(Seleccion.LISTA)) aus.add(e.getKey());
        if (aus.isEmpty() || cliente.consultar("/api/estado").optLong("canciones") == 0) return null; // una biblioteca vacía no dice nada sobre lo elegido
        Fonoteca aqui = new Fonoteca(base.presentes()); java.util.Set<Long> ids = new java.util.LinkedHashSet<>();
        for (Seleccion.Elegido e : aus) for (Cancion c : e.tipo.equals(Seleccion.ALBUM) ? aqui.deAlbum(e.nombre, e.artista) : aqui.deArtista(e.nombre)) ids.add(c.id);
        Conciliacion r = Conciliacion.resolver(aus, aqui, cliente.fichas(new java.util.ArrayList<>(ids)), seleccion, new Conciliacion.Computador() { @Override public int cuantas(Seleccion.Elegido e) throws ErrorRed { return cliente.canciones(e.filtro()).size(); } });
        base.corregir(r.corregidas);
        for (Seleccion.Elegido e : r.salen) { seleccion.quitar(e); pc.remove(e); }
        for (java.util.Map.Entry<Seleccion.Elegido, Seleccion.Elegido> e : r.cambian.entrySet()) { seleccion.cambiar(e.getKey(), e.getValue()); pc.remove(e.getKey()); pc.put(e.getValue(), cliente.canciones(e.getValue().filtro())); }
        final int n = r.notas.size();
        if (n > 0) {
            movimientos.anotar(Movimientos.ELECCION, n == 1 ? "Un elegido cambió en el computador" : n + " elegidos cambiaron en el computador", "La elección de este celular quedó al día", r.notas);
            principal.post(new Runnable() { @Override public void run() { guardarSeleccion(); } });
            avisar(2, (n == 1 ? "Un elegido cambió en el computador" : n + " elegidos cambiaron en el computador") + ". La elección quedó al día y el detalle está en el registro de cambios");
        }
        return r;
    }
    /** Lo elegido que ya no está en el computador: se borra también de aquí o se conserva. En los dos casos deja de estar elegido. */
    void decidir(final boolean borrar) {
        final Seleccion.Plan p = plan; if (p == null || p.esperan.isEmpty()) return;
        final java.util.List<Cancion> l = p.porDecidir();
        for (Seleccion.Elegido e : p.esperan.keySet()) seleccion.quitar(e);
        p.ausentes.clear(); p.esperan.clear(); guardarSeleccion(); if (oyente != null) oyente.cambioSincronia();
        final Runnable fin = new Runnable() { @Override public void run() { sincronizarSeleccion(true); } };
        if (borrar) { borrarDelCelular(l, "Ya no están en el computador", fin); return; }
        ejecutar(new Tarea<Void>() {
            @Override public Void hacer() { for (Cancion c : l) c.sincronizada = false; base.corregir(l); return null; }
            @Override public void listo(Void v) { conservadas(l, "Ya no están en el computador"); fin.run(); }
            @Override public void fallo(Throwable e) { avisar(2, Errores.explicar(e)); fin.run(); }
        });
    }
    void conservadas(java.util.List<Cancion> l, String motivo) {
        if (l.isEmpty()) return;
        movimientos.anotar(Movimientos.CONSERVADAS, n(l.size(), "conservada en este celular", "conservadas en este celular"), motivo + ", y elegiste dejarlas aquí", Movimientos.nombres(l));
        avisar(2, n(l.size(), "conservada en este celular", "conservadas en este celular")); respaldar();
    }
    static long libre() { return new android.os.StatFs(android.os.Environment.getExternalStorageDirectory().getPath()).getAvailableBytes(); }
    void bajar(final java.util.List<Cancion> l, final String aviso) {
        ejecutar(new Tarea<Integer>() {
            @Override public Integer hacer() { return base.encolar(l); }
            @Override public void listo(Integer n) { if (n == 0) return; if (aviso != null) avisar(2, aviso); Descargas.iniciar(Aplicacion.this); avisar(1, null); }
            @Override public void fallo(Throwable e) { avisar(2, Errores.explicar(e)); }
        });
    }

    // ------------------------------------------------------------ batería

    static final int NUNCA = 0, CON_EL_SISTEMA = 1, SIEMPRE = 2;
    int modoAhorro() { return ajustes.getInt("ahorro", CON_EL_SISTEMA); }
    /** Con ahorro de batería no hay animaciones. */
    boolean enAhorro() { int m = modoAhorro(); return m == SIEMPRE || m == CON_EL_SISTEMA && getSystemService(android.os.PowerManager.class).isPowerSaveMode(); }

    // ------------------------------------------------------------ borrados del computador

    private boolean sincronizando, revisada; private long ultimaVez;
    private java.util.Set<String> tumbas; // todo lo que se borró alguna vez, mientras dura una revisión completa
    private static final int REVISION = 1; // al subirlo, la versión nueva revisa otra vez todo desde el principio
    long aplazada; // espera a que termine de sonar o de bajar
    final java.util.List<Cancion> reemplazos = new java.util.ArrayList<>(); // por ofrecer en la pantalla
    /** Borra de este celular lo que se borró en el computador. Solo desde el hilo principal. */
    void sincronizar(boolean ya) {
        long t = android.os.SystemClock.elapsedRealtime();
        if (sincronizando || !enlace.enLinea() || !ya && ultimaVez != 0 && t - ultimaVez < (enAhorro() ? 300000 : 50000)) return;
        sincronizando = true; ultimaVez = t;
        final Cancion suena = Reproductor.actual();
        final long sonando = suena != null && (Reproductor.suena() || Reproductor.posicion() > 0) ? suena.id : 0;
        final boolean[] otra = new boolean[1]; final boolean aplica = ajustes.getBoolean("borrarConPc", true), yaRevisada = revisada;
        final java.util.Set<String> todas = new java.util.HashSet<>(); final int[] cuenta = new int[2]; // canciones recuperadas y corregidas
        final boolean[] recuperada = new boolean[1], completa = new boolean[1];
        ejecutar(new Tarea<Sincronia.Resultado>() {
            @Override public Sincronia.Resultado hacer() throws Exception {
                Sincronia.Resultado r = new Sincronia.Resultado();
                String conocida = ajustes.getString("biblioteca", ""); r.hasta = ajustes.getLong("borradasHasta", 0);
                String es = cliente.consultar("/api/estado").optString("biblioteca");
                if (es.isEmpty()) return r; // un Lumo muy anterior
                // Recién instalada: lo que había antes está guardado en el computador.
                if (!ajustes.getString("perfilVisto", "").equals(es)) {
                    String a = Respaldo.aparato(Aplicacion.this);
                    if (a != null && conocida.isEmpty() && seleccion.cuantos() == 0 && base.contar(Base.LISTA) == 0) {
                        org.json.JSONObject o = cliente.perfil(a);
                        if (o != null) {
                            Respaldo.recuperar(Aplicacion.this, o, es); recuperada[0] = true;
                            if (es.equals(o.optString("biblioteca"))) { conocida = es; r.hasta = 0; Respaldo.aplazar(Aplicacion.this, o); }
                        }
                    }
                    ajustes.edit().putString("perfilVisto", es).putString("biblioteca", conocida).apply();
                }
                if (Respaldo.pendiente(Aplicacion.this) && Locales.permitido(Aplicacion.this)) { cuenta[0] = Respaldo.recuperarCanciones(Aplicacion.this, Respaldo.aplazado(Aplicacion.this)); Respaldo.atendido(Aplicacion.this); r.hasta = 0; }
                // Con una instalación o una versión nueva se revisa todo, también lo que se daba por atendido.
                completa[0] = !yaRevisada && ajustes.getInt("revision", 0) < REVISION;
                for (long desde = completa[0] ? 0 : r.hasta; ; ) {
                    org.json.JSONObject o = cliente.borradas(desde);
                    String esta = o == null ? "" : o.optString("biblioteca");
                    if (esta.isEmpty()) return r;
                    if (!conocida.isEmpty() && !conocida.equals(esta)) { // otro computador, o una biblioteca nueva
                        caratulas.mudar(base.desligar()); coleccion.olvidarListas(); otra[0] = true; conocida = ""; r = new Sincronia.Resultado(); todas.clear();
                        ajustes.edit().putString("biblioteca", esta).putLong("borradasHasta", 0).apply();
                        if (desde != 0) { desde = 0; continue; }
                    }
                    if (!aplica) { ajustes.edit().putString("biblioteca", esta).apply(); return r; }
                    org.json.JSONArray l = o.optJSONArray("borradas");
                    if (completa[0]) for (int i = 0; l != null && i < l.length(); i++) { org.json.JSONObject x = l.optJSONObject(i); if (x != null && !x.optString("titulo").isEmpty()) todas.add(Locales.clave(x.optString("titulo"), x.optString("artista"))); }
                    Sincronia.aplicar(l, conocida.equals(esta), new Sincronia.Almacen() {
                        @Override public Cancion guardada(long id) { return base.guardada(id); }
                        @Override public boolean descargada(long id) { return base.estado(id) == Base.LISTA; }
                        @Override public boolean ocupada(long id) { return id == sonando || id == Descargas.actual; }
                        @Override public int borrar(Cancion c) { return Descargas.borrar(Aplicacion.this, c); }
                    }, r);
                    ajustes.edit().putString("biblioteca", esta).putLong("borradasHasta", r.hasta).apply();
                    if (!o.optBoolean("hayMas") || o.optLong("ultimo") <= desde) break;
                    desde = o.optLong("ultimo");
                }
                if (completa[0]) {
                    java.util.List<Cancion> mias = base.presentes(), mal = new java.util.ArrayList<>(); java.util.List<Long> n = new java.util.ArrayList<>(); for (Cancion c : mias) n.add(c.id);
                    java.util.Map<Long, Cancion> f = cliente.fichas(n);
                    if (f != null) { for (Cancion c : mias) { boolean sin = c.formato.isEmpty(); Cancion h = f.get(c.id); if (h == null) continue; if (Conciliacion.corregir(c, h)) { mal.add(c); cuenta[1]++; } else if (sin) mal.add(c); } base.corregir(mal); }
                }
                return r;
            }
            @Override public void listo(Sincronia.Resultado r) {
                sincronizando = false; aplazada = r.aplazada;
                if (otra[0]) { Reproductor.vaciar(); seleccion.quitarListas(); guardarSeleccion(); plan = null; ejemplos.clear(); }
                if (!r.cambios.isEmpty()) Reproductor.sustituir(r.cambios);
                reemplazos.addAll(r.reemplazos);
                if (completa[0]) { revisada = true; tumbas = todas; }
                if (recuperada[0]) {
                    movimientos.anotar(Movimientos.RECUPERADA, "Sincronización recuperada", "La aplicación se instaló de nuevo y el computador conservaba lo que habías elegido", new java.util.ArrayList<String>());
                    avisar(2, Respaldo.pendiente(Aplicacion.this) ? "Se recuperó lo que tenías elegido. Falta el permiso de música para reconocer los archivos" : "Se recuperó lo que tenías sincronizado: " + Fonoteca.cuantas(cuenta[0]));
                }
                if (cuenta[1] > 0 && !recuperada[0]) movimientos.anotar(Movimientos.ELECCION, "Nombres corregidos en " + Fonoteca.cuantas(cuenta[1]), "Habían cambiado en el computador", new java.util.ArrayList<String>());
                contar(r.borradas, new java.util.ArrayList<Cancion>(), "Las borraste en el computador", false);
                if (!r.externas.isEmpty()) pedirPermiso(r.externas, "Las borraste en el computador");
                buscarLocales(false);
                if (oyente != null && (otra[0] || recuperada[0] || cuenta[1] > 0 || !r.cambios.isEmpty())) oyente.cambioCatalogo();
            }
            @Override public void fallo(Throwable e) { sincronizando = false; luego(); } // sin conexión: se intentará la próxima vez
        });
    }

    // ------------------------------------------------------------ borrar y dejar constancia

    Movimientos movimientos;
    final java.util.List<Cancion> porPermiso = new java.util.ArrayList<>(); // archivos que solo Android puede borrar, con permiso del dueño
    String motivoPermiso = "";
    volatile String tarea; // lo que se está haciendo, para la nota de «Sincronizar»
    private java.io.File archivoPermiso() { return new java.io.File(getFilesDir(), "permiso.json"); }
    /** Se guarda en el celular: si la aplicación está cerrada o en segundo plano, se pregunta la próxima vez que se abra. */
    void pedirPermiso(java.util.List<Cancion> l, String motivo) {
        for (Cancion c : l) { boolean esta = false; for (Cancion e : porPermiso) esta |= e.uri.equals(c.uri); if (!esta && !c.uri.isEmpty()) porPermiso.add(c); }
        motivoPermiso = motivo; guardarPermiso();
        if (oyente != null && !porPermiso.isEmpty()) oyente.borrarExternas();
    }
    void guardarPermiso() {
        try {
            if (porPermiso.isEmpty()) { archivoPermiso().delete(); return; }
            org.json.JSONArray a = new org.json.JSONArray(); for (Cancion c : porPermiso) a.put(c.json());
            try (java.io.FileOutputStream f = new java.io.FileOutputStream(archivoPermiso())) { f.write(new org.json.JSONObject().put("motivo", motivoPermiso).put("canciones", a).toString().getBytes("UTF-8")); }
        } catch (java.io.IOException | org.json.JSONException e) { Errores.anotar("Permisos pendientes", e); }
    }
    private void leerPermiso() {
        if (!archivoPermiso().exists()) return;
        try (java.io.InputStream i = new java.io.FileInputStream(archivoPermiso())) {
            org.json.JSONObject o = new org.json.JSONObject(new String(Cliente.leerTodo(i, 32 * 1024 * 1024), "UTF-8")); motivoPermiso = o.optString("motivo"); org.json.JSONArray a = o.optJSONArray("canciones");
            for (int k = 0; a != null && k < a.length(); k++) porPermiso.add(Cancion.de(a.optJSONObject(k)));
        } catch (java.io.IOException | org.json.JSONException e) { Errores.anotar("Permisos pendientes", e); }
    }
    private static String n(int n, String una, String varias) { return Fonoteca.cuantas(n) + " " + (n == 1 ? una : varias); }
    /** Dice en pantalla qué pasó con los archivos y lo deja en el registro de cambios. */
    void contar(java.util.List<Cancion> borradas, java.util.List<Cancion> fallidas, String motivo, boolean siempre) {
        if (!borradas.isEmpty()) movimientos.anotar(Movimientos.BORRADAS, n(borradas.size(), "borrada de este celular", "borradas de este celular"), motivo + ". Comprobado: " + (borradas.size() == 1 ? "el archivo ya no está aquí" : "los archivos ya no están aquí"), Movimientos.nombres(borradas));
        if (!fallidas.isEmpty()) movimientos.anotar(Movimientos.FALLIDAS, n(fallidas.size(), "no se pudo borrar", "no se pudieron borrar"), motivo + ". Android no lo permitió y " + (fallidas.size() == 1 ? "sigue" : "siguen") + " en este celular", Movimientos.nombres(fallidas));
        if (!borradas.isEmpty() || !fallidas.isEmpty()) { avisar(2, (borradas.isEmpty() ? "" : n(borradas.size(), "borrada de este celular", "borradas de este celular")) + (fallidas.isEmpty() ? "" : (borradas.isEmpty() ? "" : " y ") + n(fallidas.size(), "no se pudo borrar", "no se pudieron borrar")) + ". Quedó en el registro de cambios"); respaldar(); }
        else if (siempre) avisar(2, "Esas canciones ya no estaban en este celular");
        if (!borradas.isEmpty() || siempre) { coleccion.cambioMedios(); avisar(1, null); if (oyente != null) { oyente.cambioColeccion(); oyente.cambioSincronia(); } }
    }
    /** Borra archivos del celular, comprueba uno por uno y deja constancia. Lo que no creó esta instalación se aparta para que Android pregunte. */
    void borrarDelCelular(final java.util.List<Cancion> l, final String motivo, final Runnable fin) {
        final java.util.List<Cancion> si = new java.util.ArrayList<>(), no = new java.util.ArrayList<>(), permiso = new java.util.ArrayList<>();
        ejecutar(new Tarea<Void>() {
            @Override public Void hacer() {
                int i = 0;
                for (Cancion c : l) {
                    if (l.size() > 20 && i++ % 20 == 0) { tarea = "Borrando de este celular: " + i + " de " + l.size(); avisar(4, null); }
                    if (c.id == Descargas.actual) { no.add(c); continue; }
                    int r = c.externa ? Sincronia.SIN_PERMISO : Descargas.borrar(Aplicacion.this, c);
                    if (r == Sincronia.BORRADA) si.add(c); else if (r != Sincronia.NO_ESTABA) permiso.add(c); // Android tiene la última palabra
                }
                return null;
            }
            @Override public void listo(Void v) { tarea = null; contar(si, no, motivo, permiso.isEmpty()); if (!permiso.isEmpty()) pedirPermiso(permiso, motivo); if (fin != null) fin.run(); }
            @Override public void fallo(Throwable e) { tarea = null; contar(si, no, motivo, false); avisar(2, Errores.explicar(e)); if (fin != null) fin.run(); }
        });
    }

    // ------------------------------------------------------------ copia en el computador

    private final Runnable copiar = new Runnable() { @Override public void run() { copiarAhora(); } };
    /** Guarda en el computador lo elegido y lo descargado, para recuperarlo si se reinstala la aplicación. */
    void respaldar() { principal.removeCallbacks(copiar); principal.postDelayed(copiar, 4000); }
    private void copiarAhora() {
        if (!enlace.enLinea() || sincronizando) return;
        final String b = ajustes.getString("biblioteca", "");
        if (b.isEmpty() || !b.equals(ajustes.getString("perfilVisto", ""))) return; // primero se mira si había algo que recuperar
        ejecutar(new Tarea<Void>() {
            @Override public Void hacer() throws Exception {
                String a = Respaldo.aparato(Aplicacion.this); if (a == null || Respaldo.pendiente(Aplicacion.this)) return null;
                org.json.JSONObject o = Respaldo.armar(Aplicacion.this, b); String h = b + o.toString().hashCode() + "|" + o.toString().length();
                if (!h.equals(ajustes.getString("perfilSubido", "")) && cliente.guardarPerfil(a, o)) ajustes.edit().putString("perfilSubido", h).apply();
                return null;
            }
            @Override public void listo(Void v) { }
            @Override public void fallo(Throwable e) { } // se intenta otra vez en la próxima sincronización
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
            if (que == 0) o.cambioReproduccion(); else if (que == 1) o.cambioDescargas(); else if (que == 3) o.cambioEnlace(); else if (que == 4) o.cambioSincronia(); else o.aviso(texto);
        } });
    }
}
