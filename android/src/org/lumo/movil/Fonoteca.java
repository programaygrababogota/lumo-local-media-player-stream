// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.text.Normalizer;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** La música que está en el celular, agrupada por artista y por álbum. No depende de Android. */
public class Fonoteca {
    public static class Grupo {
        public String nombre = "", detalle = ""; public int cantidad; public long ejemplo, id;
        final List<Cancion> canciones = new ArrayList<>(); final Map<String, Integer> formas = new HashMap<>(); String clave = "";
    }
    public static final String SIN_ARTISTA = "Artista desconocido", SIN_ALBUM = "Álbum desconocido";

    private final List<Cancion> todas;
    private final Map<Cancion, String> orden = new java.util.IdentityHashMap<>();
    private final List<Grupo> artistas, albumes;

    public Fonoteca(List<Cancion> l) {
        for (Cancion c : l) {
            if (c.albumArtista.trim().isEmpty()) c.albumArtista = c.artista.trim().isEmpty() ? SIN_ARTISTA : c.artista;
            if (c.artista.trim().isEmpty()) c.artista = c.albumArtista;
            if (c.album.trim().isEmpty()) c.album = SIN_ALBUM;
            orden.put(c, plano(c.titulo));
        }
        todas = new ArrayList<>(l);
        Collections.sort(todas, new Comparator<Cancion>() { @Override public int compare(Cancion a, Cancion b) { int r = orden.get(a).compareTo(orden.get(b)); return r != 0 ? r : Long.compare(a.id, b.id); } });
        Map<String, Grupo> ar = new LinkedHashMap<>(), al = new LinkedHashMap<>();
        for (Cancion c : todas) { String a = plano(c.albumArtista); sumar(ar, a, c, c.albumArtista); sumar(al, plano(c.album) + "\n" + a, c, c.album); }
        artistas = cerrar(ar, null); albumes = cerrar(al, ar);
        for (Grupo g : artistas) {
            Collections.sort(g.canciones, porDisco);
            int n = 0; String antes = null; for (Cancion c : g.canciones) { String k = plano(c.album); if (!k.equals(antes)) { n++; antes = k; } }
            g.ejemplo = g.canciones.get(0).id; g.detalle = (n == 1 ? "1 álbum" : n + " álbumes") + " · " + cuantas(g.cantidad);
        }
        for (Grupo g : albumes) { Collections.sort(g.canciones, porDisco); g.ejemplo = g.canciones.get(0).id; }
    }
    public static String cuantas(int n) { return n == 1 ? "1 canción" : String.format(Locale.GERMANY, "%,d canciones", n); }

    private static void sumar(Map<String, Grupo> m, String k, Cancion c, String nombre) {
        Grupo g = m.get(k);
        if (g == null) { g = new Grupo(); g.clave = k; m.put(k, g); }
        g.canciones.add(c); g.cantidad++;
        Integer n = g.formas.get(nombre); g.formas.put(nombre, n == null ? 1 : n + 1);
    }
    /** El nombre visible es la forma más usada: «The Beatles» y no «the beatles». */
    private static List<Grupo> cerrar(Map<String, Grupo> m, Map<String, Grupo> artistas) {
        List<Grupo> l = new ArrayList<>(m.values());
        for (Grupo g : l) {
            int mejor = 0; for (Map.Entry<String, Integer> e : g.formas.entrySet()) if (e.getValue() > mejor || e.getValue() == mejor && e.getKey().compareTo(g.nombre) < 0) { mejor = e.getValue(); g.nombre = e.getKey(); }
            if (artistas != null) g.detalle = artistas.get(plano(g.canciones.get(0).albumArtista)).nombre;
        }
        Collections.sort(l, new Comparator<Grupo>() { @Override public int compare(Grupo a, Grupo b) { boolean x = a.nombre.equals(SIN_ARTISTA) || a.nombre.equals(SIN_ALBUM), y = b.nombre.equals(SIN_ARTISTA) || b.nombre.equals(SIN_ALBUM); return x != y ? x ? 1 : -1 : a.clave.compareTo(b.clave); } });
        return l;
    }
    private static final Comparator<Cancion> porDisco = new Comparator<Cancion>() {
        @Override public int compare(Cancion a, Cancion b) {
            int r = plano(a.album).compareTo(plano(b.album));
            if (r == 0) r = Integer.compare(Math.max(1, a.disco), Math.max(1, b.disco));
            if (r == 0) r = Integer.compare(a.numero == 0 ? 9999 : a.numero, b.numero == 0 ? 9999 : b.numero);
            if (r == 0) r = plano(a.titulo).compareTo(plano(b.titulo));
            return r != 0 ? r : Long.compare(a.id, b.id);
        }
    };

    private static final Map<String, String> vistos = Collections.synchronizedMap(new LinkedHashMap<String, String>(512, 0.75f, true) { @Override protected boolean removeEldestEntry(Map.Entry<String, String> e) { return size() > 20000; } });
    /** Sin mayúsculas, tildes ni espacios de más. */
    public static String plano(String s) {
        String r = vistos.get(s);
        if (r != null) return r;
        r = s;
        boolean ascii = true; for (int i = 0; i < r.length() && ascii; i++) ascii = r.charAt(i) < 128;
        if (!ascii) r = Normalizer.normalize(r, Normalizer.Form.NFD).replaceAll("\\p{M}+", "");
        r = r.toLowerCase(Locale.ROOT).trim().replaceAll("\\s+", " ");
        vistos.put(s, r);
        return r;
    }

    public int total() { return todas.size(); }
    public List<Grupo> artistas(String buscar) { return filtrar(artistas, buscar); }
    public List<Grupo> albumes(String buscar) { return filtrar(albumes, buscar); }
    private static List<Grupo> filtrar(List<Grupo> l, String buscar) {
        String[] q = palabras(buscar);
        if (q.length == 0) return l;
        List<Grupo> r = new ArrayList<>();
        for (Grupo g : l) if (tiene(g.clave + " " + plano(g.nombre) + " " + (g.detalle.indexOf('·') < 0 ? plano(g.detalle) : ""), q)) r.add(g);
        return r;
    }
    public List<Cancion> canciones(String buscar) {
        String[] q = palabras(buscar);
        if (q.length == 0) return new ArrayList<>(todas);
        List<Cancion> r = new ArrayList<>();
        for (Cancion c : todas) if (tiene(orden.get(c) + " " + plano(c.artista) + " " + plano(c.albumArtista) + " " + plano(c.album), q)) r.add(c);
        return r;
    }
    private static String[] palabras(String s) { String p = plano(s); return p.isEmpty() ? new String[0] : p.split(" "); }
    private static boolean tiene(String en, String[] q) { for (String x : q) if (!en.contains(x)) return false; return true; }

    public List<Cancion> deArtista(String nombre) { return de(artistas, plano(nombre)); }
    public List<Cancion> deAlbum(String album, String artista) { return de(albumes, plano(album) + "\n" + plano(artista)); }
    private static List<Cancion> de(List<Grupo> l, String clave) { for (Grupo g : l) if (g.clave.equals(clave)) return new ArrayList<>(g.canciones); return new ArrayList<>(); }
    /** En el orden pedido, solo las que están. */
    public List<Cancion> conNumeros(List<Long> ids) {
        Map<Long, Cancion> m = new HashMap<>(); for (Cancion c : todas) m.put(c.id, c);
        List<Cancion> r = new ArrayList<>(); for (Long i : ids) { Cancion c = m.get(i); if (c != null) r.add(c); } return r;
    }
}
