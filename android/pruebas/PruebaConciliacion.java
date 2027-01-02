// SPDX-License-Identifier: GPL-3.0-or-later
import java.io.File;
import java.nio.file.*;
import java.util.*;
import org.json.*;
import org.lumo.movil.*;

/** Lo elegido que ya no aparece en el computador, y el registro de cambios. */
public class PruebaConciliacion {
    static int bien, mal;
    static void ok(boolean c, String q) { if (c) bien++; else mal++; System.out.println((c ? "  bien " : "✗ FALLA ") + q); }
    static Cancion c(long id, String t, String a, String al) { Cancion x = new Cancion(); x.id = id; x.titulo = t; x.artista = x.albumArtista = a; x.album = al; x.sincronizada = true; x.uri = "content://x/" + id; return x; }
    static Seleccion.Elegido artista(String n) { return new Seleccion.Elegido(Seleccion.ARTISTA, n, "", 0); }
    static Map<Long, Cancion> fichas(Cancion... l) { Map<Long, Cancion> m = new HashMap<>(); for (Cancion x : l) m.put(x.id, x); return m; }

    public static void main(String[] z) throws Exception {
        List<Cancion> aqui = Arrays.asList(c(1, "Uno", "Viejo nombre", "A"), c(2, "Dos", "Viejo nombre", "A"), c(3, "Tres", "Borrado", "B"), c(4, "Cuatro", "Foo feat. Bar", "C"), c(5, "Cinco", "Zeta", "Disco viejo"));
        Fonoteca f = new Fonoteca(aqui); Seleccion s = new Seleccion(); final Map<String, Integer> cuantas = new HashMap<>(); cuantas.put("Nombre Nuevo", 3); cuantas.put("Foo", 300); cuantas.put("Disco nuevo", 1);
        Conciliacion.Computador pc = new Conciliacion.Computador() { public int cuantas(Seleccion.Elegido e) { return cuantas.get(e.nombre); } };
        Seleccion.Elegido viejo = artista("Viejo Nombre"), borrado = artista("Borrado"), foo = artista("Foo feat. Bar"), nada = artista("Nunca bajado"), disco = new Seleccion.Elegido(Seleccion.ALBUM, "Disco viejo", "Zeta", 0), lista = new Seleccion.Elegido(Seleccion.LISTA, "Bus", "", 7);
        for (Seleccion.Elegido e : Arrays.asList(viejo, borrado, lista, foo, nada, disco)) s.alternar(e);
        List<Seleccion.Elegido> aus = Arrays.asList(viejo, borrado, foo, nada, disco);
        Cancion uno = c(1, "Uno", "Nombre Nuevo", "A"); uno.formato = "flac"; uno.uri = "";
        Conciliacion r = Conciliacion.resolver(aus, f, fichas(uno, c(2, "Dos", "Nombre Nuevo", "A"), c(4, "Cuatro", "Foo", "C"), c(5, "Cinco", "Zeta", "Disco nuevo")), s, pc);
        ok(r.cambian.size() == 2 && r.cambian.get(viejo).nombre.equals("Nombre Nuevo") && r.cambian.get(disco).nombre.equals("Disco nuevo") && r.cambian.get(disco).artista.equals("Zeta"), "sigue a un artista y a un álbum con su nombre nuevo");
        ok(aqui.get(0).artista.equals("Nombre Nuevo") && aqui.get(0).uri.equals("content://x/1") && aqui.get(0).sincronizada && aqui.get(0).formato.equals("flac"), "corrige los datos sin perder el archivo del celular");
        ok(r.salen.contains(foo) && !aqui.get(3).sincronizada && aqui.get(3).artista.equals("Foo"), "si ahora es parte de un artista enorme, no lo trae entero y conserva lo que había");
        ok(r.salen.contains(nada) && !r.esperan.containsKey(nada), "lo que no está en ninguna parte sale solo");
        ok(r.esperan.size() == 1 && r.esperan.get(borrado).size() == 1 && r.canciones() == 1, "lo que sigue en el celular espera una decisión");
        ok(r.notas.size() == 4, "cada cambio tiene su nota: " + r.notas);
        for (Map.Entry<Seleccion.Elegido, Seleccion.Elegido> e : r.cambian.entrySet()) s.cambiar(e.getKey(), e.getValue()); ok(s.cuantos() == 6 && s.todos().get(0).nombre.equals("Nombre Nuevo") && s.todos().get(2) == lista, "el elegido conserva su lugar");
        s.cambiar(borrado, artista("nombre nuevo")); ok(s.cuantos() == 5, "dos que ahora son el mismo no se repiten");
        r = Conciliacion.resolver(Collections.singletonList(borrado), f, null, s, pc); ok(r.esperan.size() == 1 && r.salen.isEmpty(), "con un Lumo anterior en el computador, decide el dueño");
        r = Conciliacion.resolver(Collections.singletonList(artista("Zeta")), f, fichas(c(5, "Cinco", "Zeta", "Disco nuevo")), s, pc); ok(r.salen.isEmpty() && r.esperan.isEmpty() && r.cambian.isEmpty(), "si en realidad sigue igual, no se toca");

        File a = File.createTempFile("mov", ".json"); a.delete(); final List<String> quejas = new ArrayList<>(); Movimientos.Queja q = new Movimientos.Queja() { public void fallo(Exception e) { quejas.add(e.toString()); } };
        Movimientos m = new Movimientos(a, q); List<String> n = new ArrayList<>(); for (int i = 0; i < 5000; i++) n.add("Canción " + i);
        m.anotar(1000, Movimientos.BORRADAS, "5.000 canciones borradas", "detalle", n); m.anotar(2000, Movimientos.ELECCION, "Otra", "", new ArrayList<String>());
        Movimientos m2 = new Movimientos(a, q); ok(m2.todos().size() == 2 && m2.ultimo().titulo.equals("Otra") && m2.todos().get(1).total == 5000 && m2.todos().get(1).nombres.size() == 300, "el registro se guarda, con el total y una muestra de los nombres");
        for (int i = 0; i < 400; i++) m2.anotar(i, 1, "x" + i, "", n.subList(0, 3)); ok(m2.todos().size() == 150 && m2.ultimo().titulo.equals("x399"), "no crece sin medida");
        JSONArray j = m2.json(1); ok(j.getJSONObject(0).getJSONArray("nombres").length() == 1 && j.getJSONObject(0).getInt("total") == 3, "la copia es más corta"); m.vaciar(); m.recuperar(j); ok(m.todos().size() == 150 && m.ultimo().total == 3, "se recupera"); m.recuperar(new JSONArray()); ok(m.todos().size() == 150, "sin reemplazar lo que ya hay");
        Files.write(a.toPath(), "{basura".getBytes()); ok(new Movimientos(a, q).todos().isEmpty() && quejas.size() == 1, "un registro dañado no impide abrir"); a.delete();
        System.out.println(bien + " correctas, " + mal + " fallas"); System.exit(mal == 0 ? 0 : 1);
    }
}
