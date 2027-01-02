// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** El registro de cambios: qué se borró, qué se conservó y qué cambió en la sincronización. No depende de Android. */
public class Movimientos {
    public static final int BORRADAS = 1, CONSERVADAS = 2, FALLIDAS = 3, ELECCION = 4, RECUPERADA = 5;
    private static final int TOPE = 150, NOMBRES = 300;
    public static class Movimiento {
        public long fecha; public int tipo, total; public String titulo = "", detalle = ""; public final List<String> nombres = new ArrayList<>();
    }
    public interface Queja { void fallo(Exception e); }
    private final File archivo; private final Queja queja; private final List<Movimiento> l = new ArrayList<>(); // del más nuevo al más viejo
    public Movimientos(File f, Queja q) {
        archivo = f; queja = q;
        if (f.exists()) try (FileInputStream i = new FileInputStream(f)) { leer(new JSONArray(new String(Cliente.leerTodo(i, 16 * 1024 * 1024), "UTF-8"))); } catch (IOException | JSONException e) { l.clear(); q.fallo(e); }
    }
    public synchronized List<Movimiento> todos() { return new ArrayList<>(l); }
    public synchronized Movimiento ultimo() { return l.isEmpty() ? null : l.get(0); }

    public void anotar(int tipo, String titulo, String detalle, List<String> nombres) { anotar(System.currentTimeMillis(), tipo, titulo, detalle, nombres); }
    public synchronized void anotar(long fecha, int tipo, String titulo, String detalle, List<String> nombres) {
        Movimiento m = new Movimiento(); m.fecha = fecha; m.tipo = tipo; m.titulo = titulo; m.detalle = detalle; m.total = nombres.size();
        m.nombres.addAll(nombres.subList(0, Math.min(NOMBRES, nombres.size())));
        l.add(0, m); while (l.size() > TOPE) l.remove(l.size() - 1);
        escribir();
    }
    public synchronized void vaciar() { l.clear(); escribir(); }

    /** «nombres»: cuántos se guardan por anotación, para que la copia del computador no crezca sin medida. */
    public synchronized JSONArray json(int nombres) {
        JSONArray a = new JSONArray();
        try { for (Movimiento m : l) a.put(new JSONObject().put("fecha", m.fecha).put("tipo", m.tipo).put("titulo", m.titulo).put("detalle", m.detalle).put("total", m.total).put("nombres", new JSONArray(m.nombres.subList(0, Math.min(nombres, m.nombres.size()))))); }
        catch (JSONException e) { throw new IllegalStateException(e); }
        return a;
    }
    /** Solo si aquí no hay nada: es lo que había antes de reinstalar. */
    public synchronized void recuperar(JSONArray a) { if (a == null || !l.isEmpty()) return; leer(a); escribir(); }
    private void leer(JSONArray a) {
        for (int i = 0; i < a.length() && l.size() < TOPE; i++) {
            JSONObject o = a.optJSONObject(i); if (o == null || o.optString("titulo").isEmpty()) continue;
            Movimiento m = new Movimiento(); m.fecha = o.optLong("fecha"); m.tipo = o.optInt("tipo"); m.titulo = o.optString("titulo"); m.detalle = o.optString("detalle");
            JSONArray n = o.optJSONArray("nombres"); for (int k = 0; n != null && k < n.length() && k < NOMBRES; k++) m.nombres.add(n.optString(k));
            m.total = Math.max(o.optInt("total"), m.nombres.size()); l.add(m);
        }
    }
    private void escribir() {
        File t = new File(archivo.getPath() + ".nuevo");
        try (FileOutputStream o = new FileOutputStream(t)) { o.write(json(NOMBRES).toString().getBytes("UTF-8")); } catch (IOException e) { queja.fallo(e); return; }
        if (!t.renameTo(archivo)) queja.fallo(new IOException("no se pudo guardar"));
    }
    public static List<String> nombres(List<Cancion> l) { List<String> r = new ArrayList<>(); for (Cancion c : l) r.add(c.artista.isEmpty() ? c.titulo : c.titulo + " · " + c.artista); return r; }
}
