// SPDX-License-Identifier: GPL-3.0-or-later
import org.lumo.movil.*;
import java.io.*;
import java.net.*;
import java.util.*;
import java.util.regex.*;
import org.json.*;

/** Prueba el cliente de la aplicación contra el servidor real de Lumo. */
public class PruebaCliente {
    static int bien, mal;
    static void ok(boolean c, String q) { if (c) bien++; else mal++; System.out.println((c ? "  bien " : "✗ FALLA ") + q); }
    interface F { Object f() throws Exception; }
    static ErrorRed falla(F f) { try { f.f(); return null; } catch (ErrorRed e) { return e; } catch (Exception e) { throw new RuntimeException(e); } }
    static String linea(BufferedReader r, String que) throws IOException { for (String l; (l = r.readLine()) != null; ) if (l.contains(que)) return l; return ""; }
    static byte[] crudo(int puerto, String pet) throws IOException { try (Socket s = new Socket("127.0.0.1", puerto)) { s.setSoTimeout(6000); s.getOutputStream().write(pet.getBytes("ISO-8859-1")); ByteArrayOutputStream b = new ByteArrayOutputStream(); try { byte[] t = new byte[8192]; for (int n; (n = s.getInputStream().read(t)) > 0; ) b.write(t, 0, n); } catch (SocketTimeoutException e) { } return b.toByteArray(); } }

    public static void main(String[] a) throws Exception {
        ProcessBuilder pb = new ProcessBuilder(a[0], "--servidor"); pb.redirectError(ProcessBuilder.Redirect.INHERIT);
        Process p = pb.start();
        BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream(), "UTF-8"));
        try {
            Matcher m = Pattern.compile("(\\d{6})$").matcher(linea(r, "Código")); m.find(); String codigo = m.group(1);
            new Thread() { public void run() { try { while (r.readLine() != null) { } } catch (IOException e) { } } }.start();
            List<Cliente.Equipo> eq = Cliente.descubrir(1500);
            ok(!eq.isEmpty() && eq.get(0).puerto == 4747, "detección automática en la red: " + eq.size());
            final String host = eq.isEmpty() ? "127.0.0.1" : eq.get(0).host;
            Cliente c = new Cliente();
            ok(falla(() -> c.conectar()).getMessage().contains("sin conexión"), "de fábrica, sin conexión"); c.permitir(true);
            ok(falla(() -> c.consultar("/api/estado")) != null, "sin emparejar no se conecta");
            Cliente intruso = new Cliente(); intruso.permitir(true);
            intruso.cargar("{\"nombre\":\"" + InetAddress.getLocalHost().getHostName() + "\",\"llave\":\"" + "0".repeat(64) + "\",\"puerto\":4747,\"direcciones\":[{\"direccion\":\"127.0.0.1\"}]}");
            ErrorRed e = falla(() -> intruso.consultar("/api/artistas?")); ok(e != null && e.codigo == 401, "llave inventada rechazada: " + (e == null ? "" : e.getMessage()));
            e = falla(() -> { c.emparejar(host, 4747, codigo.equals("000000") ? "111111" : "000000", "Prueba"); return 0; }); ok(e != null && e.codigo == 403, "código incorrecto: " + (e == null ? "" : e.getMessage()));
            c.emparejar(host, 4747, codigo, "Samsung de prueba ñ");
            ok(c.emparejado() && c.llave().length() == 64, "emparejado con " + c.nombre());
            e = falla(() -> { new Cliente().emparejar(host, 4747, codigo, "Otro"); return 0; }); ok(e != null && e.codigo == 403, "el código sirve una sola vez");
            Cliente c2 = new Cliente(); c2.permitir(true); c2.cargar(c.guardar());
            JSONObject est = c2.consultar("/api/estado"); ok(est.getInt("canciones") > 0, "sesión recuperada; canciones: " + est.getInt("canciones"));
            // una dirección muerta delante no impide conectar
            JSONObject perfil = new JSONObject(c.guardar()); JSONArray d = new JSONArray().put(new JSONObject().put("direccion", "192.0.2.77")); for (int i = 0; i < perfil.getJSONArray("direcciones").length(); i++) d.put(perfil.getJSONArray("direcciones").get(i)); perfil.put("direcciones", d);
            Cliente c3 = new Cliente(); c3.permitir(true); c3.cargar(perfil.toString()); long t0 = System.currentTimeMillis(); c3.consultar("/api/estado"); ok(System.currentTimeMillis() - t0 < 1500, "elige la dirección que responde en " + (System.currentTimeMillis() - t0) + " ms");
            JSONObject bo = c.borradas(0); JSONArray lb = bo.getJSONArray("borradas");
            ok(bo.getString("biblioteca").length() == 32 && bo.getString("biblioteca").equals(est.getString("biblioteca")) && (lb.length() == 0 || bo.getLong("ultimo") == lb.getJSONObject(lb.length() - 1).getLong("n")), "lista de canciones borradas: " + lb.length() + (lb.length() == 0 ? "" : ", la primera " + lb.getJSONObject(0)));
            ok(c.borradas(bo.getLong("ultimo")).getJSONArray("borradas").length() == 0, "después de la última no hay nada nuevo");
            e = falla(() -> intruso.consultar("/api/borradas?desde=0")); ok(e != null && e.codigo == 401, "sin emparejar no se ve lo borrado");
            List<Cancion> todas = c.canciones("buscar="); ok(todas.size() == est.getInt("canciones"), "catálogo completo: " + todas.size());
            // el cable y la identidad del computador
            ok(Cliente.enElCable() != null && Cliente.enElCable().host.equals(Cliente.CABLE), "encuentra el computador por el cable"); c3.olvidarConexion(); ok(c3.conectar(true).cable(), "se conecta solo por el cable"); ok(c3.vive(), "confirma que sigue ahí");
            c3.permitir(false); ok(!c3.conectado() && falla(() -> c3.consultar("/api/estado")).getMessage().contains("sin conexión"), "al desconectarse no sale nada más");
            ok(new String(crudo(4747, "GET /api/hola HTTP/1.1\r\nConnection: close\r\n\r\n")).contains("\"programa\":\"lumo\"") && !new String(crudo(4747, "GET /api/hola?quien=" + "ab".repeat(32) + "&reto=" + "cd".repeat(32) + " HTTP/1.1\r\nConnection: close\r\n\r\n")).contains("firma"), "a un desconocido no le firma nada");
            // la copia de la sincronización
            final String ap = "a1".repeat(32); ok(c.perfil(ap) == null, "un celular nuevo no tiene nada guardado"); StringBuilder gr = new StringBuilder(); for (int i = 0; i < 60000; i++) gr.append("Canción número ").append(i); // más de un megabyte
            ok(c.guardarPerfil(ap, new JSONObject().put("seleccion", new JSONArray().put("ñandú")).put("relleno", gr.toString())), "guarda la copia"); JSONObject pe = c.perfil(ap); ok(pe != null && pe.getJSONArray("seleccion").getString(0).equals("ñandú") && pe.getString("relleno").equals(gr.toString()), "y la devuelve igual"); ok(c.perfil("b2".repeat(32)) == null, "la de otro celular no se mezcla");
            ok(falla(() -> c.perfil("../x")).codigo == 400, "identificador no válido");
            List<Long> nn = new ArrayList<>(); for (Cancion x0 : c.canciones("buscar=")) nn.add(x0.id); nn.add(999999L); ok(c.fichas(nn).size() == nn.size() - 1 && c.fichas(new ArrayList<Long>()).isEmpty(), "dice qué canciones siguen en el computador");
            // música que ya estaba en el celular
            JSONArray ya = new JSONArray(); for (int i = 0; i < 1500; i++) ya.put(new JSONObject().put("titulo", "Ajena número " + i).put("artista", "Nadie").put("album", "Nada").put("archivo", "x" + i + ".mp3").put("tamano", 1000 + i).put("duracion", 1234 + i).put("numero", 1));
            Cancion pr = todas.get(3); ya.put(700, new JSONObject().put("titulo", pr.titulo).put("artista", pr.artista).put("album", pr.album).put("archivo", "copiada.flac").put("tamano", pr.tamano).put("duracion", pr.duracion).put("numero", pr.numero));
            ok(ya.toString().length() > 65536, "la lista pasa de 64 kilobytes: " + ya.toString().length()); JSONObject co = c.coincidencias(ya); JSONArray en = co.getJSONArray("encontradas");
            ok(en.length() == 1 && en.getJSONObject(0).getInt("archivo") == 700 && Cancion.de(en.getJSONObject(0).getJSONObject("cancion")).titulo.equals(pr.titulo) && co.getString("biblioteca").equals(est.getString("biblioteca")), "reconoce la canción copiada por cable entre 1501 archivos");
            ok(c.coincidencias(new JSONArray()).getJSONArray("encontradas").length() == 0, "lista vacía");
            e = falla(() -> intruso.coincidencias(new JSONArray())); ok(e != null && e.codigo == 401, "sin emparejar no se compara nada");
            ok(new String(crudo(4747, "POST /api/coincidencias HTTP/1.1\r\nContent-Length: 900000\r\n\r\n")).contains(" 413 "), "sin emparejar no se acepta una lista grande");
            ok(new String(crudo(4747, "POST /api/coincidencias HTTP/1.1\r\nContent-Length: 9000000\r\nAuthorization: Bearer " + c.llave() + "\r\n\r\n")).contains(" 413 "), "ni emparejado se acepta una enorme");
            ok(!pr.calidad().isEmpty() && pr.calidad().contains("kHz"), "formato para la pantalla: " + pr.calidad());
            JSONArray ar = c.consultar("/api/artistas?cuantos=500").getJSONArray("artistas"); ok(ar.length() > 0, "artistas: " + ar.length());
            String n0 = ar.getJSONObject(0).getString("nombre"); ok(c.canciones("artista=" + Cliente.codificar(n0)).size() == ar.getJSONObject(0).getInt("cantidad"), "canciones de «" + n0 + "»");
            JSONObject al = c.consultar("/api/albumes?").getJSONArray("albumes").getJSONObject(0); ok(!c.canciones("album=" + Cliente.codificar(al.getString("nombre")) + "&artista=" + Cliente.codificar(al.getString("detalle"))).isEmpty(), "canciones del álbum " + al.getString("nombre"));
            ok(c.canciones("buscar=" + Cliente.codificar("ultimo BUS")).size() > 0, "búsqueda sin tildes");
            File tmp = new File("/tmp/bajadas"); tmp.mkdirs();
            Map<String, Integer> tipos = new TreeMap<>();
            for (Cancion x : todas) {
                HttpURLConnection h = c.abrir(c.urlAudio(x.id, false), 0);
                long largo = h.getContentLengthLong(); byte[] b = Cliente.leerTodo(h.getInputStream(), 1 << 28);
                File f = new File(tmp, x.id + "." + x.extension); try (FileOutputStream o = new FileOutputStream(f)) { o.write(b); }
                if (b.length != largo || b.length < 1000) ok(false, "descarga incompleta de " + x.titulo + " " + b.length + "/" + largo);
                tipos.merge(x.extension + (x.convertida ? " (convertida)" : ""), 1, Integer::sum);
                if (x.id % 9 == 0) { // continuar a la mitad debe dar el mismo contenido
                    byte[] q = Cliente.leerTodo(c.abrir(c.urlAudio(x.id, false), largo / 2).getInputStream(), 1 << 28);
                    ok(Arrays.equals(q, Arrays.copyOfRange(b, (int) (largo / 2), b.length)), "reanudar descarga: " + x.titulo);
                }
            }
            ok(true, "descargadas " + todas.size() + ": " + tipos);
            Cancion x = todas.get(0); HttpURLConnection li = c.abrir(c.urlAudio(x.id, true), 0); byte[] lv = Cliente.leerTodo(li.getInputStream(), 1 << 28); try (FileOutputStream o = new FileOutputStream("/tmp/bajadas/liviana.opus")) { o.write(lv); } ok(new String(lv, 0, 4).equals("OggS"), "versión liviana: " + lv.length / 1024 + " kibibytes");
            try { byte[] im = Cliente.leerTodo(c.abrir(c.urlCaratula(x.id), 0).getInputStream(), 1 << 24); ok(im[0] == (byte) 0xFF && im[1] == (byte) 0xD8, "carátula"); } catch (ErrorRed z) { ok(z.codigo == 404, "sin carátula: " + z.getMessage()); }
            e = falla(() -> c.abrir(c.urlAudio(99999999, false), 0)); ok(e != null && e.codigo == 404, "canción inexistente: " + e.getMessage());
            // simultáneas
            List<Thread> hs = new ArrayList<>(); int[] fallas = {0};
            for (int i = 0; i < 24; i++) { final Cancion y = todas.get(i % todas.size()); Thread h = new Thread(() -> { try { for (int k = 0; k < 5; k++) { Cliente.leerTodo(c.abrir(c.urlAudio(y.id, false), 0).getInputStream(), 1 << 28); c.consultar("/api/albumes?"); } } catch (Exception z) { synchronized (fallas) { fallas[0]++; } } }); hs.add(h); h.start(); }
            for (Thread h : hs) h.join(); ok(fallas[0] == 0, "240 peticiones simultáneas, fallas: " + fallas[0]);
            // seguridad
            String au = "Authorization: Bearer " + c.llave() + "\r\n";
            ok(new String(crudo(4747, "GET /../../../etc/passwd HTTP/1.1\r\nConnection: close\r\n\r\n")).contains(" 401 "), "ruta fuera de la biblioteca sin llave");
            ok(new String(crudo(4747, "GET /api/audio/..%2f..%2fetc%2fpasswd HTTP/1.1\r\nConnection: close\r\n" + au + "\r\n")).contains(" 404 "), "ruta manipulada con llave");
            ok(new String(crudo(4747, "GET /api/audio/" + x.id + " HTTP/1.1\r\nConnection: close\r\nRange: bytes=999999999-\r\n" + au + "\r\n")).contains(" 416 "), "rango imposible");
            ok(new String(crudo(4747, "basura\r\n\r\n")).contains(" 400 "), "petición sin sentido");
            ok(new String(crudo(4747, "GET / HTTP/1.1\r\n" + "X: " + "a".repeat(40000) + "\r\n\r\n")).contains(" 431 "), "encabezado gigante");
            ok(new String(crudo(4747, "POST /api/emparejar HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n")).contains(" 413 "), "cuerpo gigante");
            ok(new String(crudo(4747, "DELETE /api/estado HTTP/1.1\r\nConnection: close\r\n" + au + "\r\n")).contains(" 405 "), "método no permitido");
            ok(new String(crudo(4747, "GET / HTTP/1.1\r\nConnection: close\r\n\r\n"), "UTF-8").contains("Lumo Móvil"), "página de instalación");
            Random z = new Random(1); for (int i = 0; i < 300; i++) { byte[] g = new byte[z.nextInt(600)]; z.nextBytes(g); try (Socket s = new Socket("127.0.0.1", 4747)) { s.getOutputStream().write(g); if (i % 2 == 0) s.getOutputStream().write("\r\n\r\n".getBytes()); } catch (IOException w) { } }
            c.olvidarConexion(); ok(c.consultar("/api/estado").has("nombre"), "sigue en pie tras 300 envíos de datos al azar");
            p.destroy(); p.waitFor();
            // otra aplicación del celular ocupa el lugar del cable: no debe recibir la llave
            final StringBuffer oido = new StringBuffer(); final ServerSocket falso = new ServerSocket(4747); Thread im = new Thread(() -> { try { while (true) try (Socket s = falso.accept()) { BufferedReader b = new BufferedReader(new InputStreamReader(s.getInputStream())); for (String l; (l = b.readLine()) != null && !l.isEmpty(); ) oido.append(l).append('\n'); String r0 = "{\"programa\":\"lumo\",\"nombre\":\"x\",\"conocido\":true,\"firma\":\"" + "0".repeat(64) + "\",\"canciones\":1}"; s.getOutputStream().write(("HTTP/1.1 200 OK\r\nContent-Length: " + r0.length() + "\r\nConnection: close\r\n\r\n" + r0).getBytes()); } } catch (IOException z0) { } }); im.start();
            c.olvidarConexion(); e = falla(() -> c.conectar()); falso.close(); ok(e != null && oido.indexOf("/api/hola") >= 0 && oido.indexOf("Bearer") < 0 && oido.indexOf(c.llave()) < 0, "un impostor no recibe la llave: " + (e == null ? "se conectó" : e.getMessage()));
            c.olvidarConexion(); long t1 = System.currentTimeMillis(); e = falla(() -> c.consultar("/api/estado")); ok(e != null && e.codigo == 0 && System.currentTimeMillis() - t1 < 7000, "computador apagado: " + (e == null ? "" : e.getMessage()));
            c.cargar("{{{no es un perfil"); ok(!c.emparejado(), "perfil dañado no cierra la aplicación");
            ok(Cancion.limpiar("AC/DC: ¿Qué?").equals("AC_DC_ ¿Qué_") && Cancion.limpiar("...").equals("Sin nombre"), "nombres de archivo válidos");
        } finally { p.destroy(); }
        System.out.println("\n" + bien + " comprobaciones correctas, " + mal + " fallas"); System.exit(mal == 0 ? 0 : 1);
    }
}
