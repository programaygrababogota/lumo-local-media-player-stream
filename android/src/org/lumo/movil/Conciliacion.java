// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/** Qué pasó con los artistas y álbumes elegidos que ya no aparecen en el computador: cambiaron de nombre o se borraron. No depende de Android. */
public class Conciliacion {
    public final Map<Seleccion.Elegido, Seleccion.Elegido> cambian = new LinkedHashMap<>(); // el nombre viejo → el nuevo
    public final List<Seleccion.Elegido> salen = new ArrayList<>();                          // no queda nada de ellos en ninguna parte
    public final Map<Seleccion.Elegido, List<Cancion>> esperan = new LinkedHashMap<>();      // siguen en el celular: decide el dueño
    public final List<Cancion> corregidas = new ArrayList<>();                               // con los datos que tienen hoy en el computador
    public final List<String> notas = new ArrayList<>();

    public interface Computador { int cuantas(Seleccion.Elegido e) throws ErrorRed; }

    /** «fichas»: las canciones que el computador todavía tiene, por número; nulo si su versión de Lumo no lo sabe decir. */
    public static Conciliacion resolver(List<Seleccion.Elegido> ausentes, Fonoteca celular, Map<Long, Cancion> fichas, Seleccion s, Computador pc) throws ErrorRed {
        Conciliacion r = new Conciliacion();
        for (Seleccion.Elegido e : ausentes) {
            boolean album = e.tipo.equals(Seleccion.ALBUM);
            List<Cancion> aqui = album ? celular.deAlbum(e.nombre, e.artista) : celular.deArtista(e.nombre), vivas = new ArrayList<>();
            if (aqui.isEmpty()) { r.salen.add(e); r.notas.add("«" + e.nombre + "» ya no está en el computador ni en este celular"); continue; }
            if (fichas != null) for (Cancion c : aqui) if (fichas.containsKey(c.id)) vivas.add(c);
            if (vivas.isEmpty()) { r.esperan.put(e, aqui); continue; }
            Map<String, Integer> votos = new HashMap<>(); Seleccion.Elegido nuevo = null; int mejor = 0;
            for (Cancion c : vivas) {
                Cancion f = fichas.get(c.id); Seleccion.Elegido x = new Seleccion.Elegido(e.tipo, album ? f.album : f.albumArtista, album ? f.albumArtista : "", 0);
                Integer n = votos.get(x.clave()); n = n == null ? 1 : n + 1; votos.put(x.clave(), n); if (n > mejor) { mejor = n; nuevo = x; }
            }
            if (nuevo.nombre.isEmpty() || nuevo.clave().equals(e.clave())) continue; // sigue igual: aparecerá en la próxima comparación
            String ahora = "«" + e.nombre + "» ahora es «" + nuevo.nombre + "»" + (album && !Fonoteca.plano(nuevo.artista).equals(Fonoteca.plano(e.artista)) ? " de " + nuevo.artista : "");
            int n = s.tiene(nuevo) ? 0 : pc.cuantas(nuevo);
            // Un colaborador que pasa a ser parte de un artista con cientos de canciones no debe traerlas todas sin que nadie lo pida.
            boolean cabe = n <= Math.max(aqui.size() * 2, aqui.size() + 15);
            for (Cancion c : vivas) { corregir(c, fichas.get(c.id)); if (!cabe) c.sincronizada = false; r.corregidas.add(c); }
            if (cabe) { r.cambian.put(e, nuevo); r.notas.add(ahora); }
            else { r.salen.add(e); r.notas.add(ahora + ", que tiene " + Fonoteca.cuantas(n) + ". Las de este celular se conservan; elígelo si las quieres todas"); }
        }
        return r;
    }
    /** Pone los datos que tiene hoy el computador, sin tocar lo que describe al archivo del celular. Devuelve si algo cambió. */
    public static boolean corregir(Cancion c, Cancion f) {
        if (c.formato.isEmpty()) { c.formato = f.formato; c.frecuencia = f.frecuencia; c.bits = f.bits; c.tasa = f.tasa; c.canales = f.canales; }
        if (c.titulo.equals(f.titulo) && c.artista.equals(f.artista) && c.albumArtista.equals(f.albumArtista) && c.album.equals(f.album) && c.numero == f.numero && c.disco == f.disco) return false;
        c.titulo = f.titulo; c.artista = f.artista; c.albumArtista = f.albumArtista; c.album = f.album; c.numero = f.numero; c.disco = f.disco; return true;
    }
    public int canciones() { int n = 0; for (List<Cancion> l : esperan.values()) n += l.size(); return n; }
}
