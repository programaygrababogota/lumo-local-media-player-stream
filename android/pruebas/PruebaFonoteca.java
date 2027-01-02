// SPDX-License-Identifier: GPL-3.0-or-later
import java.util.*;
import org.json.*;
import org.lumo.movil.*;

/** La biblioteca del modo sin conexión y la elección de qué sincronizar. */
public class PruebaFonoteca {
    static int bien, mal;
    static void ok(boolean c, String q) { if (c) bien++; else mal++; System.out.println((c ? "  bien " : "✗ FALLA ") + q); }
    static long n;
    static Cancion c(String t, String a, String aa, String al, int disco, int num) { Cancion x = new Cancion(); x.id = ++n; x.titulo = t; x.artista = a; x.albumArtista = aa; x.album = al; x.disco = disco; x.numero = num; x.tamano = 1000; return x; }
    static String nombres(List<Cancion> l) { StringBuilder s = new StringBuilder(); for (Cancion x : l) s.append(x.titulo).append(' '); return s.toString().trim(); }
    static List<String> de(List<Fonoteca.Grupo> l) { List<String> r = new ArrayList<>(); for (Fonoteca.Grupo g : l) r.add(g.nombre); return r; }

    public static void main(String[] x) throws Exception {
        List<Cancion> l = new ArrayList<>(Arrays.asList(c("Dos", "Café Tacvba", "", "Re", 0, 2), c("uno", "Cafe Tacvba", "", "RE", 0, 1), c("Tres", "Café Tacvba", "", "Re", 2, 1), c("Once", "Otro con Café Tacvba", "Café Tacvba", "Cuatro caminos", 1, 11), c("Suelta", "", "", "", 0, 0), c("Ábaco", "Zeta", "", "Re", 0, 1), c("zorro", "ABBA", "", "Arrival", 1, 3)));
        Fonoteca f = new Fonoteca(l);
        ok(de(f.artistas("")).equals(Arrays.asList("ABBA", "Café Tacvba", "Zeta", Fonoteca.SIN_ARTISTA)), "une las formas de escribir un artista y deja al final los desconocidos: " + de(f.artistas("")));
        ok(f.artistas("").get(1).detalle.equals("2 álbumes · 4 canciones") && f.artistas("").get(0).detalle.equals("1 álbum · 1 canción"), f.artistas("").get(1).detalle);
        ok(nombres(f.deArtista("CAFE TACVBA")).equals("Once uno Dos Tres"), "canciones por álbum, disco y número: " + nombres(f.deArtista("café tacvba")));
        ok(f.albumes("").size() == 5 && nombres(f.deAlbum("Re", "Café Tacvba")).equals("uno Dos Tres") && nombres(f.deAlbum("re", "zeta")).equals("Ábaco"), "dos álbumes con el mismo nombre no se mezclan");
        ok(nombres(f.canciones("")).equals("Ábaco Dos Once Suelta Tres uno zorro"), "canciones en orden alfabético: " + nombres(f.canciones("")));
        ok(nombres(f.canciones("tacv re")).equals("Dos Tres uno") && f.artistas("cafe").size() == 1 && f.albumes("cam").size() == 1 && f.canciones("nada de esto").isEmpty() && f.artistas("canciones").isEmpty(), "busca por varias palabras y sin tildes");
        ok(nombres(f.conNumeros(Arrays.asList(7L, 99L, 1L, 7L))).equals("zorro Dos zorro"), "una lista conserva su orden y omite lo que falta");
        ok(new Fonoteca(new ArrayList<Cancion>()).artistas("").isEmpty(), "sin música no falla");
        List<Cancion> g = new ArrayList<>(); for (int i = 0; i < 20000; i++) g.add(c("Canción " + i, "Artista " + i / 40, "", "Álbum " + i / 10, 1, i % 10)); long t = System.currentTimeMillis(); Fonoteca m = new Fonoteca(g); long a = System.currentTimeMillis() - t; ok(m.artistas("").size() == 500 && a < 3000, "20 mil canciones en " + a + " milisegundos");

        // ---- elección
        Seleccion s = new Seleccion(); Seleccion.Elegido ar = new Seleccion.Elegido(Seleccion.ARTISTA, "ABBA", "", 0), al = new Seleccion.Elegido(Seleccion.ALBUM, "Re", "Café Tacvba", 0), li = new Seleccion.Elegido(Seleccion.LISTA, "Bus", "", 5);
        ok(s.alternar(ar) && s.alternar(al) && s.alternar(li) && !s.alternar(new Seleccion.Elegido(Seleccion.ARTISTA, "abba", "", 0)) && s.cuantos() == 2, "elegir y quitar, aunque cambien las mayúsculas"); s.alternar(ar);
        Seleccion q = new Seleccion(); q.cargar(s.guardar()); ok(q.cuantos() == 3 && q.tiene(al) && q.tiene(li), "se guarda y se recupera"); q.quitarListas(); ok(q.cuantos() == 2, "con otra biblioteca solo se olvidan las listas"); q.cargar("{basura"); ok(q.cuantos() == 0, "guardado dañado no falla");
        ok(al.filtro().equals("album=Re&artista=Caf%C3%A9%20Tacvba") && li.filtro().equals("lista=5"), al.filtro());
        final Map<Long, Integer> est = new HashMap<>(); final List<Cancion> trajo = new ArrayList<>();
        Seleccion.Almacen alm = new Seleccion.Almacen() { public int estado(long id) { Integer e = est.get(id); return e == null ? -1 : e; } public List<Cancion> sincronizadas() { return trajo; } };
        Cancion u = l.get(0), d = l.get(1), tr = l.get(2), zo = l.get(6); est.put(u.id, 2); est.put(d.id, 0); est.put(tr.id, 3); trajo.add(u); trajo.add(l.get(5));
        Map<Seleccion.Elegido, List<Cancion>> pc = new LinkedHashMap<>(); pc.put(al, Arrays.asList(u, d, tr)); pc.put(li, Arrays.asList(zo, u));
        Seleccion.Plan p = Seleccion.calcular(pc, alm, false); ok(p.faltan.equals(Collections.singletonList(zo)) && zo.sincronizada && p.estan == 1 && p.enCamino == 2 && p.total == 4 && p.peso == 1000, "calcula lo que falta sin contar dos veces ni reintentar lo que falló");
        ok(Seleccion.calcular(pc, alm, true).faltan.size() == 2, "a pedido, sí reintenta"); ok(p.sobran.size() == 1 && p.sobran.get(0) == l.get(5), "sobra solo lo que trajo la sincronización y ya no está elegido"); ok(Arrays.equals(p.porElegido.get(li.clave()), new int[]{1, 2}), "avance de cada elegido");
        pc.put(ar, new ArrayList<Cancion>()); p = Seleccion.calcular(pc, alm, false); ok(p.sobran.isEmpty() && p.ausentes.equals(Collections.singletonList("ABBA")), "si un nombre ya no aparece en el computador, no propone quitar nada");
        System.out.println(bien + " correctas, " + mal + " fallas"); System.exit(mal == 0 ? 0 : 1);
    }
}
