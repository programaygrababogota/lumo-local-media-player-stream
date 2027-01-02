// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.net.SocketTimeoutException;
import java.net.URL;
import java.net.URLEncoder;
import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.Callable;
import java.util.concurrent.CompletionService;
import java.util.concurrent.ExecutorCompletionService;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Comunicación con el computador. No depende de Android, así se puede probar por separado. */
public class Cliente {
    public static final int PUERTO = 4747;
    public static final String CABLE = "127.0.0.1";

    public static class Direccion {
        public final String host; public final boolean remota;
        public Direccion(String h, boolean r) { host = h; remota = r; }
        /** El cable: el camino directo de la depuración, o la red que aparece al compartir internet por USB. */
        public boolean cable() { return host.equals(CABLE) || redDeCable(host); }
    }
    public static class Equipo {
        public final String nombre, host; public final int puerto;
        public Equipo(String n, String h, int p) { nombre = n; host = h; puerto = p; }
    }

    private String nombre = "", llave = "";
    private int puerto = PUERTO;
    private final List<Direccion> direcciones = new ArrayList<>();
    private volatile Direccion activa;
    /** En modo sin conexión no se hace ninguna petición. */
    private volatile boolean permitido;
    public void permitir(boolean p) { permitido = p; if (!p) activa = null; }
    public boolean permitido() { return permitido; }

    // ------------------------------------------------------------ perfil guardado

    public synchronized boolean emparejado() { return !llave.isEmpty(); }
    public synchronized String nombre() { return nombre; }
    public synchronized String llave() { return llave; }
    public boolean remota() { Direccion a = activa; return a != null && a.remota; }
    public boolean conectado() { return activa != null; }
    public void olvidarConexion() { activa = null; }

    public synchronized String guardar() {
        try {
            JSONArray d = new JSONArray();
            for (Direccion x : direcciones) d.put(new JSONObject().put("direccion", x.host).put("remota", x.remota));
            return new JSONObject().put("nombre", nombre).put("llave", llave).put("puerto", puerto).put("direcciones", d).toString();
        } catch (JSONException e) { throw new IllegalStateException(e); }
    }
    public synchronized void cargar(String s) {
        activa = null; nombre = llave = ""; direcciones.clear(); puerto = PUERTO;
        if (s == null || s.isEmpty()) return;
        try {
            JSONObject o = new JSONObject(s);
            nombre = o.optString("nombre"); llave = o.optString("llave"); puerto = o.optInt("puerto", PUERTO);
            JSONArray d = o.optJSONArray("direcciones");
            for (int i = 0; d != null && i < d.length(); i++) direcciones.add(new Direccion(d.getJSONObject(i).getString("direccion"), d.getJSONObject(i).optBoolean("remota")));
        } catch (JSONException e) { nombre = llave = ""; direcciones.clear(); } // perfil ilegible: se empareja de nuevo
    }

    /** Suma direcciones nuevas sin perder las que ya funcionaban (por ejemplo, la remota). */
    private synchronized boolean sumar(JSONArray d) {
        boolean cambio = false;
        for (int i = 0; d != null && i < d.length(); i++) {
            JSONObject o = d.optJSONObject(i);
            if (o == null) continue;
            String h = o.optString("direccion");
            boolean esta = h.isEmpty() || h.equals(CABLE);
            for (Direccion x : direcciones) esta |= x.host.equals(h);
            if (!esta) { direcciones.add(new Direccion(h, o.optBoolean("remota"))); cambio = true; }
        }
        while (direcciones.size() > 12) { direcciones.remove(0); cambio = true; }
        return cambio;
    }

    // ------------------------------------------------------------ conexión

    private static String base(String host, int puerto) { return "http://" + (host.indexOf(':') >= 0 && !host.startsWith("[") ? "[" + host + "]" : host) + ":" + puerto; }

    private int puertoDe(String host) { return host.equals(CABLE) ? PUERTO : puerto; }

    private static byte[] resumen(byte[] b) { try { return java.security.MessageDigest.getInstance("SHA-256").digest(b); } catch (java.security.NoSuchAlgorithmException e) { throw new IllegalStateException(e); } }
    private static String hex(byte[] b) { StringBuilder s = new StringBuilder(); for (byte x : b) s.append(Character.forDigit(x >> 4 & 15, 16)).append(Character.forDigit(x & 15, 16)); return s.toString(); }
    /** Comprueba que ahí responde el computador emparejado, sin mostrarle la llave. Verdadero: lo demostró. Falso: es un Lumo anterior a la versión 1.5, que no sabe hacerlo. */
    private static boolean reconocer(String host, int puerto, String llave, String nombre, int espera) throws ErrorRed {
        byte[] reto = new byte[32]; new java.security.SecureRandom().nextBytes(reto);
        try {
            byte[] huella = resumen(llave.getBytes("UTF-8"));
            JSONObject o;
            try { o = pedir("GET", base(host, puerto) + "/api/hola?quien=" + hex(resumen(huella)) + "&reto=" + hex(reto), null, null, espera); }
            catch (ErrorRed e) { if (e.codigo == 401 || e.codigo == 404) return false; throw e; }
            if (!"lumo".equals(o.optString("programa"))) throw new ErrorRed("Ahí no responde Lumo", 0);
            if (!o.optBoolean("conocido")) throw new ErrorRed("Ese computador no tiene emparejado este celular", o.optString("nombre").equals(nombre) ? 401 : 0);
            javax.crypto.Mac m = javax.crypto.Mac.getInstance("HmacSHA256"); m.init(new javax.crypto.spec.SecretKeySpec(huella, "HmacSHA256"));
            if (!hex(m.doFinal(reto)).equals(o.optString("firma"))) throw new ErrorRed("El computador no pudo demostrar que es el emparejado", 0);
            return true;
        } catch (java.security.GeneralSecurityException | java.io.UnsupportedEncodingException e) { throw new IllegalStateException(e); }
    }

    /** ¿Esa dirección está al otro lado del cable? Con «compartir internet por USB» el celular crea su propia interfaz de red. */
    static boolean redDeCable(String host) {
        try {
            byte[] h = InetAddress.getByName(host).getAddress();
            for (NetworkInterface i : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!esDeCable(i.getName())) continue;
                for (InterfaceAddress a : i.getInterfaceAddresses()) if (mismaRed(a.getAddress().getAddress(), h, a.getNetworkPrefixLength())) return true;
            }
        } catch (IOException | RuntimeException e) { /* sin esa información se trata como red */ }
        return false;
    }
    static boolean esDeCable(String interfaz) { return interfaz.matches("(rndis|usb|ncm|ecm)\\d.*"); }
    static boolean mismaRed(byte[] a, byte[] b, int bits) {
        if (a.length != b.length || bits <= 0) return false;
        for (int i = 0; i < bits; i++) if ((a[i / 8] >> (7 - i % 8) & 1) != (b[i / 8] >> (7 - i % 8) & 1)) return false;
        return true;
    }
    public static boolean hayRedDeCable() {
        try { for (NetworkInterface i : Collections.list(NetworkInterface.getNetworkInterfaces())) if (i.isUp() && esDeCable(i.getName())) return true; } catch (IOException | RuntimeException e) { /* no se sabe */ }
        return false;
    }

    private Callable<Direccion> probar(final Direccion d, final String ll, final int ventaja) {
        return new Callable<Direccion>() {
            @Override public Direccion call() throws Exception {
                if (ventaja > 0) Thread.sleep(ventaja);
                int p = puertoDe(d.host);
                // Por el cable solo se habla con quien demuestre ser el computador: en el celular, otra aplicación podría estar ocupando ese lugar.
                if (!reconocer(d.host, p, ll, nombre(), 3500) && d.host.equals(CABLE)) throw new ErrorRed("Ese no es el computador emparejado", 0);
                JSONObject o = pedir("GET", base(d.host, p) + "/api/estado", ll, null, 3500);
                sumar(o.optJSONArray("direcciones"));
                return d;
            }
        };
    }

    /** Prueba todos los caminos a la vez y se queda con el primero que responda: el cable, la casa y, por último, la red privada. */
    public Direccion conectar() throws ErrorRed { return conectar(false); }
    public Direccion conectar(boolean soloCable) throws ErrorRed {
        if (!permitido) throw new ErrorRed("Estás en modo sin conexión", 0);
        Direccion ya = activa;
        if (ya != null) return ya;
        final List<Direccion> lista = new ArrayList<>(); final String ll;
        synchronized (this) { ll = llave; if (!soloCable) lista.addAll(direcciones); }
        if (ll.isEmpty()) throw new ErrorRed("Todavía no has emparejado un computador", 0);
        lista.add(0, new Direccion(CABLE, false));
        ExecutorService h = Executors.newFixedThreadPool(Math.min(14, lista.size() + 1));
        ErrorRed ultimo = null;
        try {
            CompletionService<Direccion> cs = new ExecutorCompletionService<>(h);
            boolean cable = hayRedDeCable();
            // El cable lleva una ventaja corta: si está disponible, es el más rápido.
            for (Direccion d : lista) cs.submit(probar(d, ll, d.host.equals(CABLE) ? 0 : d.cable() ? 50 : d.remota ? 900 : 400));
            int pendientes = lista.size();
            if (cable || !soloCable) { // la dirección pudo cambiar: se pregunta también en la red, y se confirma que sea el mismo computador
                pendientes++;
                final boolean solo = soloCable;
                cs.submit(new Callable<Direccion>() {
                    @Override public Direccion call() throws Exception {
                        ErrorRed e = new ErrorRed("No apareció en la red", 0);
                        for (Equipo q : descubrir(1500, solo)) { Direccion d = new Direccion(q.host, false); boolean esta = false; for (Direccion x : lista) esta |= x.host.equals(q.host); if (!esta) try { return probar(d, ll, 0).call(); } catch (ErrorRed x) { e = x; } }
                        throw e;
                    }
                });
            }
            for (; pendientes > 0; pendientes--) {
                Future<Direccion> f = cs.poll(8, TimeUnit.SECONDS);
                if (f == null) break;
                try { Direccion d = f.get(); if (!permitido) throw new ErrorRed("Estás en modo sin conexión", 0); recordar(d); return activa = d; }
                catch (java.util.concurrent.ExecutionException e) { if (e.getCause() instanceof ErrorRed && (ultimo == null || ((ErrorRed) e.getCause()).codigo != 0)) ultimo = (ErrorRed) e.getCause(); }
            }
        } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        finally { h.shutdownNow(); }
        if (ultimo != null && ultimo.codigo == 401) throw new ErrorRed("Este celular ya no está emparejado con " + nombre() + ". Empareja de nuevo", 401);
        throw new ErrorRed("No se encontró a «" + nombre() + "». Revisa que Lumo esté abierto y compartiendo, y que el celular esté en la misma red o conectado por cable", 0);
    }
    /** La que funcionó pasa al final, para que no sea la primera en olvidarse. */
    private synchronized void recordar(Direccion d) {
        if (d.host.equals(CABLE)) return;
        java.util.Iterator<Direccion> i = direcciones.iterator(); while (i.hasNext()) if (i.next().host.equals(d.host)) i.remove();
        direcciones.add(d); while (direcciones.size() > 12) direcciones.remove(0);
    }
    /** ¿El computador sigue ahí? No cambia de camino. */
    public boolean vive() {
        Direccion d = activa;
        if (d == null) return false;
        try { pedir("GET", base(d.host, puertoDe(d.host)) + "/api/estado", llave(), null, 4000); return true; }
        catch (ErrorRed e) { return e.codigo > 0 && e.codigo != 401; }
    }

    /** Consulta con un reintento: si la dirección dejó de responder se buscan las demás. */
    public JSONObject consultar(String ruta) throws ErrorRed {
        for (int intento = 0; ; intento++) {
            Direccion d = conectar();
            try { return pedir("GET", base(d.host, puertoDe(d.host)) + ruta, llave(), null, 15000); }
            catch (ErrorRed e) {
                if (e.codigo == 401) { activa = null; throw new ErrorRed("Este celular ya no está emparejado con " + nombre() + ". Empareja de nuevo", 401); }
                if (e.codigo != 0 || intento >= 1) throw e;
                activa = null;
            }
        }
    }

    private String raiz() throws ErrorRed { String h = conectar().host; return base(h, puertoDe(h)); }
    public String urlAudio(long id, boolean liviana) throws ErrorRed { return raiz() + "/api/audio/" + id + (liviana ? "?calidad=liviana" : ""); }
    public String urlCaratula(long id) throws ErrorRed { return raiz() + "/api/caratula/" + id; }
    public Map<String, String> encabezados() { Map<String, String> m = new LinkedHashMap<>(); m.put("Authorization", "Bearer " + llave()); return m; }

    /** Abre una descarga, con posibilidad de continuar desde un punto. */
    public HttpURLConnection abrir(String url, long desde) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(8000);
        c.setReadTimeout(120000); // convertir un archivo largo puede tardar antes del primer dato
        c.setInstanceFollowRedirects(false);
        c.setRequestProperty("Authorization", "Bearer " + llave());
        c.setRequestProperty("Accept-Encoding", "identity");
        if (desde > 0) c.setRequestProperty("Range", "bytes=" + desde + "-");
        int r;
        try { r = c.getResponseCode(); } catch (IOException e) { c.disconnect(); throw e; }
        if (r != 200 && r != 206) { String m = mensaje(c, r); c.disconnect(); throw new ErrorRed(m, r); }
        if (desde > 0 && r != 206) { c.disconnect(); throw new ErrorRed("El computador no pudo continuar la descarga", r); }
        return c;
    }

    public static byte[] leerTodo(InputStream e, int maximo) throws IOException {
        ByteArrayOutputStream b = new ByteArrayOutputStream();
        byte[] t = new byte[16384];
        for (int n; (n = e.read(t)) > 0; ) { b.write(t, 0, n); if (b.size() > maximo) throw new IOException("Respuesta demasiado grande"); }
        return b.toByteArray();
    }

    private static String mensaje(HttpURLConnection c, int r) {
        try (InputStream e = c.getErrorStream()) { if (e != null) { String m = new JSONObject(new String(leerTodo(e, 65536), "UTF-8")).optString("error"); if (!m.isEmpty()) return m; } }
        catch (IOException | JSONException x) { /* sin detalle: se usa el código */ }
        return "El computador respondió con el error " + r;
    }

    private static JSONObject pedir(String metodo, String url, String llave, JSONObject cuerpo, int espera) throws ErrorRed {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(url).openConnection();
            c.setRequestMethod(metodo);
            c.setConnectTimeout(Math.min(espera, 5000));
            c.setReadTimeout(espera);
            c.setInstanceFollowRedirects(false);
            if (llave != null) c.setRequestProperty("Authorization", "Bearer " + llave);
            if (cuerpo != null) {
                byte[] b = cuerpo.toString().getBytes("UTF-8");
                c.setDoOutput(true);
                c.setRequestProperty("Content-Type", "application/json");
                c.setFixedLengthStreamingMode(b.length);
                c.getOutputStream().write(b);
            }
            int r = c.getResponseCode();
            if (r != 200) throw new ErrorRed(mensaje(c, r), r);
            try (InputStream e = c.getInputStream()) { return new JSONObject(new String(leerTodo(e, 32 * 1024 * 1024), "UTF-8")); }
        } catch (ErrorRed e) { throw e; }
        catch (SocketTimeoutException e) { throw new ErrorRed("El computador tardó demasiado en responder", 0); }
        catch (IOException e) { throw new ErrorRed("Se perdió la conexión con el computador", 0); }
        catch (JSONException e) { throw new ErrorRed("El computador envió una respuesta que no se entiende", -1); }
        catch (RuntimeException e) { throw new ErrorRed("La dirección no es válida", -1); }
        finally { if (c != null) c.disconnect(); }
    }

    // ------------------------------------------------------------ emparejamiento y detección

    public void emparejar(String host, int puertoNuevo, String codigo, String nombreCelular) throws ErrorRed {
        JSONObject o;
        try { o = pedir("POST", base(host, puertoNuevo) + "/api/emparejar", null, new JSONObject().put("codigo", codigo).put("nombre", nombreCelular), 8000); }
        catch (JSONException e) { throw new ErrorRed("Código no válido", -1); }
        String ll = o.optString("llave");
        if (ll.length() < 32) throw new ErrorRed("La respuesta del computador no es válida", -1);
        synchronized (this) {
            llave = ll; nombre = o.optString("nombre", host); puerto = puertoNuevo;
            direcciones.clear();
            if (!host.equals(CABLE)) direcciones.add(new Direccion(host, esRemota(host)));
            sumar(o.optJSONArray("direcciones"));
            permitido = true; activa = new Direccion(host, esRemota(host));
        }
    }

    static boolean esRemota(String h) {
        String[] p = h.split("\\.");
        try { return p.length == 4 && Integer.parseInt(p[0]) == 100 && Integer.parseInt(p[1]) >= 64 && Integer.parseInt(p[1]) < 128 || h.endsWith(".ts.net"); }
        catch (NumberFormatException e) { return false; }
    }

    /** Pregunta en la red local qué computadores tienen Lumo compartiendo. */
    public static List<Equipo> descubrir(int esperaMs) { return descubrir(esperaMs, false); }
    static List<Equipo> descubrir(int esperaMs, boolean soloCable) {
        Map<String, Equipo> r = new LinkedHashMap<>();
        try (DatagramSocket s = new DatagramSocket()) {
            s.setBroadcast(true);
            s.setSoTimeout(300);
            byte[] q = "LUMO?1".getBytes("UTF-8"), b = new byte[2048];
            List<InetAddress> destinos = new ArrayList<>();
            if (!soloCable) destinos.add(InetAddress.getByName("255.255.255.255"));
            for (NetworkInterface i : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!i.isUp() || soloCable && !esDeCable(i.getName())) continue;
                for (InterfaceAddress a : i.getInterfaceAddresses()) if (a.getBroadcast() != null) destinos.add(a.getBroadcast());
            }
            long fin = System.currentTimeMillis() + esperaMs, proximo = 0;
            while (System.currentTimeMillis() < fin) {
                if (System.currentTimeMillis() >= proximo) {
                    for (InetAddress d : destinos) try { s.send(new DatagramPacket(q, q.length, d, PUERTO + 1)); } catch (IOException e) { /* interfaz sin difusión */ }
                    proximo = System.currentTimeMillis() + 900;
                }
                DatagramPacket p = new DatagramPacket(b, b.length);
                try {
                    s.receive(p);
                    JSONObject o = new JSONObject(new String(p.getData(), 0, p.getLength(), "UTF-8"));
                    int pt = o.optInt("puerto");
                    if ("lumo".equals(o.optString("programa")) && pt > 0 && pt < 65536) { String h = p.getAddress().getHostAddress(); r.put(h, new Equipo(o.optString("nombre", h), h, pt)); }
                } catch (SocketTimeoutException e) { /* se sigue esperando */ }
                catch (JSONException e) { /* respuesta ajena */ }
            }
        } catch (IOException e) { /* sin red: lista vacía */ }
        return new ArrayList<>(r.values());
    }

    /** ¿Hay un computador al otro lado del cable, por el camino directo? Para emparejar sin red. */
    public static Equipo enElCable() {
        try { JSONObject o = pedir("GET", base(CABLE, PUERTO) + "/api/hola", null, null, 1500); return "lumo".equals(o.optString("programa")) ? new Equipo(o.optString("nombre", "Computador"), CABLE, PUERTO) : null; }
        catch (ErrorRed e) { return null; }
    }

    /** Lo que se borró en el computador después de «desde». Un Lumo anterior a la versión 1.2 no lo sabe: devuelve nulo. */
    public JSONObject borradas(long desde) throws ErrorRed {
        try { return consultar("/api/borradas?desde=" + desde); }
        catch (ErrorRed e) { if (e.codigo == 404) return null; throw e; }
    }

    /** Cómo figuran hoy esas canciones en el computador. Faltan las que ya no tiene. Nulo: Lumo del computador es anterior a la versión 1.5.1. */
    public java.util.Map<Long, Cancion> fichas(List<Long> ids) throws ErrorRed {
        java.util.Map<Long, Cancion> r = new java.util.HashMap<>();
        for (int i = 0; i < ids.size(); i += 250) {
            StringBuilder s = new StringBuilder(); for (Long x : ids.subList(i, Math.min(ids.size(), i + 250))) s.append(s.length() == 0 ? "" : ",").append(x);
            JSONObject o; try { o = consultar("/api/fichas?ids=" + s); } catch (ErrorRed e) { if (e.codigo == 404) return null; throw e; }
            JSONArray a = o.optJSONArray("canciones"); for (int k = 0; a != null && k < a.length(); k++) { Cancion c = Cancion.de(a.optJSONObject(k)); r.put(c.id, c); }
        }
        return r;
    }
    /** Lo que este celular había dejado guardado en el computador; nulo si no hay nada o si su versión de Lumo es anterior. */
    public JSONObject perfil(String aparato) throws ErrorRed {
        try { return consultar("/api/perfil?aparato=" + aparato).optJSONObject("perfil"); } catch (ErrorRed e) { if (e.codigo == 404) return null; throw e; }
    }
    /** Devuelve falso si Lumo del computador es anterior y no sabe guardarlo. */
    public boolean guardarPerfil(String aparato, JSONObject o) throws ErrorRed {
        try { pedir("POST", raiz() + "/api/perfil?aparato=" + aparato, llave(), o, 30000); return true; } catch (ErrorRed e) { if (e.codigo == 404 || e.codigo == 405 || e.codigo == 413) return false; throw e; }
    }

    /** Pregunta a qué canciones corresponde la música que ya está en el celular. Nulo: Lumo del computador es anterior a la versión 1.4. */
    public JSONObject coincidencias(JSONArray archivos) throws ErrorRed {
        try { return pedir("POST", raiz() + "/api/coincidencias", llave(), new JSONObject().put("archivos", archivos), 120000); }
        catch (JSONException e) { throw new ErrorRed("No se pudo preparar la lista de música", -1); }
        catch (ErrorRed e) { if (e.codigo == 404 || e.codigo == 405 || e.codigo == 413) return null; throw e; }
    }

    // ------------------------------------------------------------ catálogo

    public static String codificar(String s) {
        try { return URLEncoder.encode(s, "UTF-8").replace("+", "%20"); } catch (java.io.UnsupportedEncodingException e) { throw new IllegalStateException(e); }
    }

    /** Todas las canciones de una consulta, página por página. */
    public List<Cancion> canciones(String filtro) throws ErrorRed {
        List<Cancion> l = new ArrayList<>();
        for (int total = 1; l.size() < total; ) {
            JSONObject o = consultar("/api/canciones?" + filtro + "&cuantos=500&desde=" + l.size());
            total = o.optInt("total");
            JSONArray a = o.optJSONArray("canciones");
            if (a == null || a.length() == 0) break;
            for (int i = 0; i < a.length(); i++) l.add(Cancion.de(a.optJSONObject(i)));
        }
        return l;
    }
}
