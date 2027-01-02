// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.sqlite.SQLiteDatabase;
import android.database.sqlite.SQLiteOpenHelper;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import org.json.JSONException;
import org.json.JSONObject;

/** Canciones descargadas y pendientes. */
public class Base extends SQLiteOpenHelper {
    static final int PENDIENTE = 0, BAJANDO = 1, LISTA = 2, FALLIDA = 3;
    static class Descarga { Cancion c; int estado; String error; }
    private final Map<Long, Integer> estados = new HashMap<>(); // copia en memoria para dibujar las listas sin consultar

    Base(Context c) {
        super(c, "lumo.db", null, 1);
        // Lo que quedó a medias se vuelve a intentar.
        ContentValues v = new ContentValues(); v.put("estado", PENDIENTE);
        getWritableDatabase().update("descargas", v, "estado=" + BAJANDO, null);
        try (Cursor q = getReadableDatabase().rawQuery("SELECT id,estado FROM descargas", null)) { while (q.moveToNext()) estados.put(q.getLong(0), q.getInt(1)); }
    }
    @Override public void onCreate(SQLiteDatabase d) { d.execSQL("CREATE TABLE descargas(id INTEGER PRIMARY KEY, datos TEXT NOT NULL, estado INTEGER NOT NULL, error TEXT, orden INTEGER, artista TEXT, album TEXT)"); }
    @Override public void onUpgrade(SQLiteDatabase d, int a, int b) { }

    synchronized int estado(long id) { Integer e = estados.get(id); return e == null ? -1 : e; }
    synchronized int contar(int estado) { int n = 0; for (int e : estados.values()) if (e == estado) n++; return n; }

    synchronized int encolar(List<Cancion> l) {
        SQLiteDatabase d = getWritableDatabase();
        int n = 0; long orden = System.currentTimeMillis() * 1000;
        d.beginTransaction();
        try {
            for (Cancion c : l) {
                int e = estado(c.id);
                if (e == LISTA || e == PENDIENTE || e == BAJANDO) continue;
                guardar(d, c, PENDIENTE, null, orden + n);
                n++;
            }
            d.setTransactionSuccessful();
        } finally { d.endTransaction(); }
        return n;
    }
    /** Anota como descargadas las canciones que ya estaban en el celular. */
    synchronized int reconocer(List<Cancion> l) {
        SQLiteDatabase d = getWritableDatabase(); int n = 0;
        d.beginTransaction();
        try {
            for (Cancion c : l) { int e = estado(c.id); if (e == LISTA || e == BAJANDO) continue; guardar(d, c, LISTA, null, 0); n++; }
            d.setTransactionSuccessful();
        } finally { d.endTransaction(); }
        return n;
    }
    /** Cuántas canciones de un artista («» como álbum) o de un álbum están en el celular. */
    synchronized int cuantas(String artista, String album) {
        if (porGrupo == null) {
            porGrupo = new HashMap<>();
            try (Cursor q = getReadableDatabase().rawQuery("SELECT artista,album,count(*) FROM descargas WHERE estado=" + LISTA + " AND id>0 GROUP BY artista,album", null)) {
                while (q.moveToNext()) { int n = q.getInt(2); String a = q.getString(0); porGrupo.put(a + "\n" + q.getString(1), n); Integer t = porGrupo.get(a + "\n"); porGrupo.put(a + "\n", n + (t == null ? 0 : t)); }
            }
        }
        Integer n = porGrupo.get(artista + "\n" + album); return n == null ? 0 : n;
    }
    private Map<String, Integer> porGrupo; // se rehace cuando algo cambia
    private volatile long version;
    long version() { return version; }
    private void cambio() { porGrupo = null; version++; }
    /** Las que trajo la sincronización y siguen aquí. */
    synchronized List<Cancion> sincronizadas() { List<Cancion> l = new ArrayList<>(); for (Descarga d : todas()) if (d.estado == LISTA && d.c.sincronizada && !d.c.externa) l.add(d.c); return l; }
    synchronized long peso() { long n = 0; for (Descarga d : todas()) if (d.estado == LISTA && !d.c.externa) n += d.c.tamano; return n; }
    private void guardar(SQLiteDatabase d, Cancion c, int estado, String error, long orden) {
        ContentValues v = new ContentValues();
        v.put("id", c.id); v.put("datos", c.json().toString()); v.put("estado", estado); v.put("error", error); v.put("artista", c.albumArtista); v.put("album", c.album); v.put("orden", orden);
        d.insertWithOnConflict("descargas", null, v, SQLiteDatabase.CONFLICT_REPLACE);
        estados.put(c.id, estado); cambio();
    }
    synchronized void cambiar(Cancion c, int estado, String error) {
        ContentValues v = new ContentValues(); v.put("estado", estado); v.put("error", error); v.put("datos", c.json().toString());
        if (getWritableDatabase().update("descargas", v, "id=" + c.id, null) > 0) { estados.put(c.id, estado); cambio(); }
    }
    /** Corrige los datos de canciones que ya están, sin cambiar su estado. */
    synchronized void corregir(List<Cancion> l) {
        if (l.isEmpty()) return;
        SQLiteDatabase d = getWritableDatabase(); d.beginTransaction();
        try {
            for (Cancion c : l) { ContentValues v = new ContentValues(); v.put("datos", c.json().toString()); v.put("artista", c.albumArtista); v.put("album", c.album); d.update("descargas", v, "id=" + c.id, null); }
            d.setTransactionSuccessful();
        } finally { d.endTransaction(); }
        cambio();
    }
    /** Las del computador que están en este celular. */
    synchronized List<Cancion> presentes() { List<Cancion> l = new ArrayList<>(); for (Descarga d : todas()) if (d.estado == LISTA && d.c.id > 0) l.add(d.c); return l; }
    synchronized void quitar(long id) { getWritableDatabase().delete("descargas", "id=" + id, null); estados.remove(id); cambio(); }
    synchronized void quitarPendientes() { getWritableDatabase().delete("descargas", "estado IN(" + PENDIENTE + "," + FALLIDA + ")", null); java.util.Iterator<Integer> i = estados.values().iterator(); while (i.hasNext()) { int e = i.next(); if (e == PENDIENTE || e == FALLIDA) i.remove(); } }
    synchronized void reintentar() { getWritableDatabase().execSQL("UPDATE descargas SET estado=" + PENDIENTE + ",error=NULL WHERE estado=" + FALLIDA); for (Map.Entry<Long, Integer> e : estados.entrySet()) if (e.getValue() == FALLIDA) e.setValue(PENDIENTE); }
    synchronized void vaciar() { getWritableDatabase().delete("descargas", null, null); estados.clear(); cambio(); }

    private static Descarga leer(Cursor q) {
        Descarga d = new Descarga();
        try { d.c = Cancion.de(new JSONObject(q.getString(0))); } catch (JSONException e) { return null; }
        d.estado = q.getInt(1); d.error = q.getString(2);
        return d;
    }
    synchronized Descarga siguiente() {
        try (Cursor q = getReadableDatabase().rawQuery("SELECT datos,estado,error FROM descargas WHERE estado=" + PENDIENTE + " ORDER BY orden LIMIT 1", null)) { return q.moveToNext() ? leer(q) : null; }
    }
    synchronized Cancion descargada(long id) {
        if (estado(id) != LISTA) return null;
        try (Cursor q = getReadableDatabase().rawQuery("SELECT datos,estado,error FROM descargas WHERE id=" + id, null)) { Descarga d = q.moveToNext() ? leer(q) : null; return d == null || d.c.uri.isEmpty() ? null : d.c; }
    }
    /** La canción con ese número, esté como esté. */
    synchronized Cancion guardada(long id) {
        if (estado(id) < 0) return null;
        try (Cursor q = getReadableDatabase().rawQuery("SELECT datos,estado,error FROM descargas WHERE id=" + id, null)) { Descarga d = q.moveToNext() ? leer(q) : null; return d == null ? null : d.c; }
    }
    /** El celular se unió a otra biblioteca: los números de antes ya no significan lo mismo. Las descargas se conservan con números propios (negativos). */
    synchronized Map<Long, Long> desligar() {
        Map<Long, Long> r = new HashMap<>();
        SQLiteDatabase d = getWritableDatabase();
        long libre = -1;
        for (long k : estados.keySet()) libre = Math.min(libre, k - 1);
        d.beginTransaction();
        try {
            d.delete("descargas", "id>0 AND estado<>" + LISTA, null);
            for (Descarga x : todas()) if (x.c.id > 0) {
                if (x.c.externa) { d.delete("descargas", "id=" + x.c.id, null); continue; } // se vuelve a reconocer con la biblioteca nueva
                long viejo = x.c.id; x.c.id = libre--;
                ContentValues v = new ContentValues(); v.put("id", x.c.id); v.put("datos", x.c.json().toString());
                d.update("descargas", v, "id=" + viejo, null); r.put(viejo, x.c.id);
            }
            d.setTransactionSuccessful();
        } finally { d.endTransaction(); }
        estados.clear(); cambio();
        try (Cursor q = d.rawQuery("SELECT id,estado FROM descargas", null)) { while (q.moveToNext()) estados.put(q.getLong(0), q.getInt(1)); }
        return r;
    }
    synchronized List<Descarga> todas() {
        List<Descarga> l = new ArrayList<>();
        try (Cursor q = getReadableDatabase().rawQuery("SELECT datos,estado,error FROM descargas ORDER BY CASE estado WHEN 1 THEN 0 WHEN 0 THEN 1 WHEN 3 THEN 2 ELSE 3 END, CASE WHEN estado=2 THEN artista END COLLATE NOCASE, CASE WHEN estado=2 THEN album END COLLATE NOCASE, orden", null)) {
            while (q.moveToNext()) { Descarga d = leer(q); if (d != null) l.add(d); }
        }
        return l;
    }
}
