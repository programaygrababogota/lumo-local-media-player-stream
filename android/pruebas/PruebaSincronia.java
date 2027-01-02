// SPDX-License-Identifier: GPL-3.0-or-later
import org.lumo.movil.*;
import java.util.*;
import org.json.*;

/** Qué se borra del celular, y sobre todo qué no. */
public class PruebaSincronia {
    static int mal, bien;
    static void ok(boolean c, String q) { if (c) bien++; else mal++; System.out.println((c ? "  bien " : "✗ FALLA ") + q); }
    static Cancion cancion(long id, String t, String a) throws JSONException { return Cancion.de(new JSONObject().put("id", id).put("titulo", t).put("artista", a)); }
    static class Celular implements Sincronia.Almacen {
        final Map<Long, Cancion> todo = new HashMap<>(); final Set<Long> bajadas = new HashSet<>(); long usada; final List<Long> fuera = new ArrayList<>();
        Celular con(Cancion c, boolean bajada) { todo.put(c.id, c); if (bajada) bajadas.add(c.id); return this; }
        public Cancion guardada(long id) { return todo.get(id); }
        public boolean descargada(long id) { return bajadas.contains(id); }
        public boolean ocupada(long id) { return id == usada; }
        int respuesta = Sincronia.BORRADA;
        public int borrar(Cancion c) { if (respuesta != Sincronia.BORRADA) return respuesta; todo.remove(c.id); bajadas.remove(c.id); fuera.add(c.id); return Sincronia.BORRADA; }
    }
    static JSONObject borrada(long n, long id, String t, String a, Cancion queda) throws JSONException { JSONObject o = new JSONObject().put("n", n).put("id", id).put("titulo", t).put("artista", a); if (queda != null) o.put("reemplazo", queda.json()); return o; }

    public static void main(String[] x) throws Exception {
        Cancion u = cancion(1, "Uno", "A"), d = cancion(2, "Dos", "A"), t = cancion(3, "Tres", "B"), k = cancion(9, "Uno", "A");
        JSONArray b = new JSONArray().put(borrada(1, 1, "Uno", "A", k)).put(borrada(2, 7, "Ajena", "Z", null)).put(borrada(3, 3, "Tres", "B", null));
        Celular c = new Celular().con(u, true).con(d, true).con(t, false); Sincronia.Resultado r = new Sincronia.Resultado(); Sincronia.aplicar(b, true, c, r);
        ok(c.fuera.equals(Arrays.asList(1L, 3L)) && c.bajadas.contains(2L), "borra solo lo que se borró en el computador");
        ok(r.borradas.size() == 1 && r.hasta == 3, "cuenta descargas, no las que estaban en espera; avanza hasta el final");
        ok(r.reemplazos.size() == 1 && r.reemplazos.get(0).id == 9, "ofrece la copia que se conservó");
        r = new Sincronia.Resultado(); Sincronia.aplicar(b, true, c, r); ok(r.borradas.isEmpty() && r.reemplazos.isEmpty(), "repetir no borra nada más");
        c = new Celular().con(cancion(1, "Otra canción", "Otro artista"), true); r = new Sincronia.Resultado(); Sincronia.aplicar(b, false, c, r);
        ok(c.fuera.isEmpty() && r.hasta == 3, "biblioteca desconocida: el mismo número con otro título no se borra");
        c = new Celular().con(cancion(1, "Título cambiado", "A"), true); r = new Sincronia.Resultado(); Sincronia.aplicar(b, true, c, r);
        ok(c.fuera.size() == 1, "biblioteca conocida: se borra aunque le hayan corregido el título");
        c = new Celular().con(u, true).con(t, true); c.usada = 1; r = new Sincronia.Resultado(); Sincronia.aplicar(b, true, c, r);
        ok(c.fuera.equals(Collections.singletonList(3L)) && r.aplazada == 1 && r.hasta == 0 && !r.cambios.containsKey(1L), "la que suena se deja para después y no se da por atendida");
        c.usada = 0; r = new Sincronia.Resultado(); Sincronia.aplicar(b, true, c, r); ok(c.todo.isEmpty() && r.hasta == 3, "y se borra cuando termina");
        c = new Celular().con(u, true); r = new Sincronia.Resultado(); Sincronia.aplicar(new JSONArray().put(borrada(1, 1, "Uno", "A", k)).put(borrada(2, 9, "Uno", "A", null)), true, c, r);
        ok(r.reemplazos.isEmpty(), "no ofrece una copia que también se borró");
        c = new Celular().con(u, true).con(k, true); r = new Sincronia.Resultado(); Sincronia.aplicar(new JSONArray().put(borrada(1, 1, "Uno", "A", k)), true, c, r); ok(r.reemplazos.isEmpty(), "no ofrece la que ya está en el celular");
        c = new Celular().con(cancion(-4, "Uno", "A"), true); r = new Sincronia.Resultado(); Sincronia.aplicar(new JSONArray().put(borrada(1, -4, "Uno", "A", null)).put("basura").put(JSONObject.NULL), true, c, r); ok(c.fuera.isEmpty(), "ignora datos sin sentido");
        Cancion ex = cancion(5, "Por cable", "C"); ex.externa = true; c = new Celular().con(ex, true).con(u, true); r = new Sincronia.Resultado();
        Sincronia.aplicar(new JSONArray().put(borrada(1, 5, "Por cable", "C", null)).put(borrada(2, 1, "Uno", "A", null)), true, c, r);
        ok(c.fuera.equals(Collections.singletonList(1L)) && r.externas.size() == 1 && r.externas.get(0).id == 5 && r.borradas.size() == 1 && r.hasta == 2, "lo copiado por cable no se borra sin permiso: se aparta para preguntar");
        ok(Cancion.de(ex.json()).externa && !Cancion.de(u.json()).externa, "recuerda cuáles copió el usuario");
        for (int q : new int[]{Sincronia.SIN_PERMISO, Sincronia.FALLO}) { c = new Celular().con(u, true); c.respuesta = q; r = new Sincronia.Resultado(); Sincronia.aplicar(new JSONArray().put(borrada(1, 1, "Uno", "A", null)), true, c, r); ok(r.borradas.isEmpty() && r.externas.size() == 1, "lo que no se pudo borrar no se cuenta como borrado: se pide permiso"); }
        r = new Sincronia.Resultado(); Sincronia.aplicar(null, true, c, r); ok(r.hasta == 0, "respuesta vacía");
        System.out.println(bien + " correctas, " + mal + " fallas"); System.exit(mal == 0 ? 0 : 1);
    }
}
