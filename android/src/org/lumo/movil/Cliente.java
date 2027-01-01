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

    public static class Direccion {
        public final String host; public final boolean remota;
        public Direccion(String h, boolean r) { host = h; remota = r; }
    }
    public static class Equipo {
        public final String nombre, host; public final int puerto;
        public Equipo(String n, String h, int p) { nombre = n; host = h; puerto = p; }
    }

    private String nombre = "", llave = "";
    private int puerto = PUERTO;
    private final List<Direccion> direcciones = new ArrayList<>();
    private volatile Direccion activa;

    // ------------------------------------------------------------ perfil guardado

    public synchronized boolean emparejado() { return !llave.isEmpty() && !direcciones.isEmpty(); }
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
            boolean esta = h.isEmpty();
            for (Direccion x : direcciones) esta |= x.host.equals(h);
            if (!esta) { direcciones.add(new Direccion(h, o.optBoolean("remota"))); cambio = true; }
        }
        while (direcciones.size() > 12) { direcciones.remove(0); cambio = true; }
        return cambio;
    }

    // ------------------------------------------------------------ conexión

    private static String base(String host, int puerto) { return "http://" + (host.indexOf(':') >= 0 && !host.startsWith("[") ? "[" + host + "]" : host) + ":" + puerto; }

    /** Prueba todas las direcciones a la vez y se queda con la primera que responda; prefiere la de la casa. */
    public Direccion conectar() throws ErrorRed {
        Direccion ya = activa;
        if (ya != null) return ya;
        final List<Direccion> lista; final int p; final String ll;
        synchronized (this) { lista = new ArrayList<>(direcciones); p = puerto; ll = llave; }
        if (lista.isEmpty()) throw new ErrorRed("Todavía no has emparejado un computador", 0);
        ExecutorService h = Executors.newFixedThreadPool(Math.min(8, lista.size()));
        ErrorRed ultimo = null;
        try {
            CompletionService<Direccion> cs = new ExecutorCompletionService<>(h);
            for (final Direccion d : lista) cs.submit(new Callable<Direccion>() {
                @Override public Direccion call() throws Exception {
                    if (d.remota) Thread.sleep(350); // ventaja para la red local
                    JSONObject o = pedir("GET", base(d.host, p) + "/api/estado", ll, null, 3500);
                    sumar(o.optJSONArray("direcciones"));
                    return d;
                }
            });
            for (int i = 0; i < lista.size(); i++) {
                Future<Direccion> f = cs.poll(6, TimeUnit.SECONDS);
                if (f == null) break;
                try { return activa = f.get(); }
                catch (java.util.concurrent.ExecutionException e) { if (e.getCause() instanceof ErrorRed && (ultimo == null || ((ErrorRed) e.getCause()).codigo != 0)) ultimo = (ErrorRed) e.getCause(); }
            }
        } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        finally { h.shutdownNow(); }
        if (ultimo != null && ultimo.codigo == 401) throw new ErrorRed("Este celular ya no está emparejado con " + nombre() + ". Empareja de nuevo", 401);
        throw new ErrorRed("No se encontró a «" + nombre() + "». Revisa que Lumo esté abierto y compartiendo, y que estés en la misma red o en la red privada virtual", 0);
    }

    /** Consulta con un reintento: si la dirección dejó de responder se buscan las demás. */
    public JSONObject consultar(String ruta) throws ErrorRed {
        for (int intento = 0; ; intento++) {
            Direccion d = conectar();
            try { return pedir("GET", base(d.host, puerto) + ruta, llave(), null, 15000); }
            catch (ErrorRed e) {
                if (e.codigo == 401) { activa = null; throw new ErrorRed("Este celular ya no está emparejado con " + nombre() + ". Empareja de nuevo", 401); }
                if (e.codigo != 0 || intento >= 1) throw e;
                activa = null;
            }
        }
    }

    public String urlAudio(long id, boolean liviana) throws ErrorRed { return base(conectar().host, puerto) + "/api/audio/" + id + (liviana ? "?calidad=liviana" : ""); }
    public String urlCaratula(long id) throws ErrorRed { return base(conectar().host, puerto) + "/api/caratula/" + id; }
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
            direcciones.add(new Direccion(host, esRemota(host)));
            sumar(o.optJSONArray("direcciones"));
            activa = direcciones.get(0);
        }
    }

    static boolean esRemota(String h) {
        String[] p = h.split("\\.");
        try { return p.length == 4 && Integer.parseInt(p[0]) == 100 && Integer.parseInt(p[1]) >= 64 && Integer.parseInt(p[1]) < 128 || h.endsWith(".ts.net"); }
        catch (NumberFormatException e) { return false; }
    }

    /** Pregunta en la red local qué computadores tienen Lumo compartiendo. */
    public static List<Equipo> descubrir(int esperaMs) {
        Map<String, Equipo> r = new LinkedHashMap<>();
        try (DatagramSocket s = new DatagramSocket()) {
            s.setBroadcast(true);
            s.setSoTimeout(300);
            byte[] q = "LUMO?1".getBytes("UTF-8"), b = new byte[2048];
            List<InetAddress> destinos = new ArrayList<>();
            destinos.add(InetAddress.getByName("255.255.255.255"));
            for (NetworkInterface i : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!i.isUp()) continue;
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

    /** Lo que se borró en el computador después de «desde». Un Lumo anterior a la versión 1.2 no lo sabe: devuelve nulo. */
    public JSONObject borradas(long desde) throws ErrorRed {
        try { return consultar("/api/borradas?desde=" + desde); }
        catch (ErrorRed e) { if (e.codigo == 404) return null; throw e; }
    }

    /** Pregunta a qué canciones corresponde la música que ya está en el celular. Nulo: Lumo del computador es anterior a la versión 1.4. */
    public JSONObject coincidencias(JSONArray archivos) throws ErrorRed {
        try { return pedir("POST", base(conectar().host, puerto) + "/api/coincidencias", llave(), new JSONObject().put("archivos", archivos), 120000); }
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
