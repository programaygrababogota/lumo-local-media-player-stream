// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Lo que se quiere tener siempre al día en el celular: artistas, álbumes y listas del computador. No depende de Android. */
public class Seleccion {
    public static final String ARTISTA = "artista", ALBUM = "album", LISTA = "lista";
    public static class Elegido {
        public final String tipo, nombre, artista; public final long id;
        public Elegido(String t, String n, String a, long i) { tipo = t; nombre = n; artista = a; id = i; }
        public String clave() { return tipo.equals(LISTA) ? tipo + "\n" + id : tipo + "\n" + Fonoteca.plano(nombre) + "\n" + (tipo.equals(ALBUM) ? Fonoteca.plano(artista) : ""); }
        public String filtro() { return tipo.equals(LISTA) ? "lista=" + id : tipo.equals(ALBUM) ? "album=" + Cliente.codificar(nombre) + "&artista=" + Cliente.codificar(artista) : "artista=" + Cliente.codificar(nombre); }
    }
    private final Map<String, Elegido> l = new LinkedHashMap<>();

    public synchronized List<Elegido> todos() { return new ArrayList<>(l.values()); }
    public synchronized int cuantos() { return l.size(); }
    public synchronized boolean tiene(Elegido e) { return l.containsKey(e.clave()); }
    /** Devuelve si quedó elegido. */
    public synchronized boolean alternar(Elegido e) { if (l.remove(e.clave()) != null) return false; l.put(e.clave(), e); return true; }
    public synchronized void quitar(Elegido e) { l.remove(e.clave()); }
    /** El mismo elegido con otro nombre, en el mismo lugar de la lista. */
    public synchronized void cambiar(Elegido viejo, Elegido nuevo) {
        Map<String, Elegido> n = new LinkedHashMap<>();
        for (Map.Entry<String, Elegido> e : l.entrySet()) { Elegido x = e.getKey().equals(viejo.clave()) ? nuevo : e.getValue(); if (!n.containsKey(x.clave())) n.put(x.clave(), x); }
        l.clear(); l.putAll(n);
    }
    /** Con otra biblioteca los artistas y álbumes siguen valiendo; las listas, no. */
    public synchronized void quitarListas() { java.util.Iterator<Elegido> i = l.values().iterator(); while (i.hasNext()) if (i.next().tipo.equals(LISTA)) i.remove(); }
    public synchronized String guardar() {
        JSONArray a = new JSONArray();
        try { for (Elegido e : l.values()) a.put(new JSONObject().put("tipo", e.tipo).put("nombre", e.nombre).put("artista", e.artista).put("id", e.id)); } catch (JSONException x) { throw new IllegalStateException(x); }
        return a.toString();
    }
    public synchronized void cargar(String s) {
        l.clear();
        try {
            JSONArray a = new JSONArray(s);
            for (int i = 0; i < a.length(); i++) {
                JSONObject o = a.optJSONObject(i); if (o == null) continue;
                String t = o.optString("tipo");
                if (!t.equals(ARTISTA) && !t.equals(ALBUM) && !t.equals(LISTA) || o.optString("nombre").isEmpty()) continue;
                Elegido e = new Elegido(t, o.optString("nombre"), o.optString("artista"), o.optLong("id")); l.put(e.clave(), e);
            }
        } catch (JSONException e) { /* ilegible: se empieza de nuevo */ }
    }

    /** Lo que hay que hacer para quedar al día. */
    public static class Plan {
        public final List<Cancion> faltan = new ArrayList<>(), sobran = new ArrayList<>();
        public final List<Elegido> ausentes = new ArrayList<>();         // elegidos que ya no existen en el computador
        public final Map<Elegido, List<Cancion>> esperan = new LinkedHashMap<>(); // y lo que queda de ellos en el celular
        public List<Cancion> porDecidir() { List<Cancion> r = new ArrayList<>(); Set<Long> v = new HashSet<>(); for (List<Cancion> x : esperan.values()) for (Cancion c : x) if (v.add(c.id)) r.add(c); return r; }
        public final Map<String, int[]> porElegido = new LinkedHashMap<>(); // clave → {en el celular, en total}
        public int estan, enCamino, total; public long peso;
    }
    public interface Almacen { int estado(long id); List<Cancion> sincronizadas(); }
    /** «pc»: las canciones de cada elegido, según el computador. «reintentar»: también las que fallaron antes. */
    public static Plan calcular(Map<Elegido, List<Cancion>> pc, Almacen a, boolean reintentar) {
        Plan p = new Plan(); Set<Long> vistas = new HashSet<>();
        for (Map.Entry<Elegido, List<Cancion>> e : pc.entrySet()) {
            int aqui = 0;
            if (e.getValue().isEmpty() && !e.getKey().tipo.equals(LISTA)) p.ausentes.add(e.getKey());
            for (Cancion c : e.getValue()) {
                int s = a.estado(c.id);
                if (s == Estado.LISTA) aqui++;
                if (!vistas.add(c.id)) continue;
                if (s == Estado.LISTA) p.estan++;
                else if (s == Estado.PENDIENTE || s == Estado.BAJANDO || s == Estado.FALLIDA && !reintentar) p.enCamino++;
                else { c.sincronizada = true; p.faltan.add(c); p.peso += c.tamano; }
            }
            p.porElegido.put(e.getKey().clave(), new int[]{aqui, e.getValue().size()});
        }
        p.total = vistas.size();
        // Si algo elegido no apareció, puede ser un nombre corregido: no se propone quitar nada.
        if (p.ausentes.isEmpty()) for (Cancion c : a.sincronizadas()) if (!vistas.contains(c.id)) p.sobran.add(c);
        return p;
    }
    public static final class Estado { static final int PENDIENTE = 0, BAJANDO = 1, LISTA = 2, FALLIDA = 3; private Estado() {} }
}
