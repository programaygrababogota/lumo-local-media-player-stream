// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.ContentUris;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.MediaStore;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Toda la música del celular: la que bajó Lumo y, con permiso, la que ya estaba. Es lo que se ve en modo sin conexión. */
class Coleccion {
    /** Las canciones que no están en la base de Lumo llevan este número, menos el que les da Android. */
    static final long AJENA = -(1L << 40);
    static boolean ajena(long id) { return id <= AJENA; }
    static Uri direccion(long id) { return ContentUris.withAppendedId(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, AJENA - id); }

    private final Aplicacion app; private final File archivo;
    private Fonoteca f; private long vista = -1;
    private volatile long medios; // cambia cuando Android avisa que hay música nueva o que falta alguna
    Coleccion(Aplicacion a) { app = a; archivo = new File(a.getFilesDir(), "listas.json"); }
    volatile int total = -1;
    void cambioMedios() { medios++; }

    /** Fuera del hilo principal. */
    synchronized Fonoteca leer() {
        long v = app.base.version() * 1000003 + medios * 2 + (Locales.permitido(app) ? 1 : 0);
        if (f != null && v == vista) return f;
        Set<String> hay = new HashSet<>(), conocidas = new HashSet<>(); List<Cancion> l = new ArrayList<>(), otras = new ArrayList<>();
        boolean completo = false;
        try { medios(hay, otras); completo = true; } catch (RuntimeException e) { Errores.anotar("Música del celular", e); }
        for (Base.Descarga d : app.base.todas()) if (d.estado == Base.LISTA && !d.c.uri.isEmpty()) {
            String n = Uri.parse(d.c.uri).getLastPathSegment(); conocidas.add(n);
            if (!completo || hay.contains(n)) l.add(d.c); // si la borraron por fuera, no se muestra
        }
        for (Cancion c : otras) if (!conocidas.contains(String.valueOf(AJENA - c.id))) l.add(c);
        f = new Fonoteca(l); vista = v; total = l.size();
        return f;
    }
    private void medios(Set<String> hay, List<Cancion> l) {
        boolean nuevo = Build.VERSION.SDK_INT >= 30;
        List<String> q = new ArrayList<>(java.util.Arrays.asList(MediaStore.Audio.Media._ID, MediaStore.Audio.Media.TITLE, MediaStore.Audio.Media.ARTIST, MediaStore.Audio.Media.ALBUM, MediaStore.Audio.Media.DURATION, MediaStore.Audio.Media.SIZE, MediaStore.Audio.Media.TRACK, MediaStore.Audio.Media.MIME_TYPE, MediaStore.Audio.Media.IS_MUSIC, MediaStore.Audio.Media.DISPLAY_NAME));
        if (nuevo) { q.add("album_artist"); q.add("bitrate"); }
        try (Cursor c = app.getContentResolver().query(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, q.toArray(new String[0]), null, null, null)) {
            if (c == null) throw new IllegalStateException("Android no entregó la lista de música");
            while (c.moveToNext()) {
                long n = c.getLong(0); hay.add(String.valueOf(n));
                if (c.getInt(8) == 0) continue; // tonos, notas de voz y similares
                Cancion x = new Cancion();
                x.id = AJENA - n; x.uri = direccion(x.id).toString(); x.externa = true;
                x.titulo = texto(c, 1); x.artista = texto(c, 2); x.album = texto(c, 3); x.duracion = c.getLong(4); x.tamano = c.getLong(5);
                int t = c.getInt(6); x.numero = t % 1000; x.disco = t / 1000;
                String nom = texto(c, 9); int p = nom.lastIndexOf('.'); x.extension = p < 0 ? "" : nom.substring(p + 1).toLowerCase(java.util.Locale.ROOT);
                if (x.titulo.isEmpty()) x.titulo = p > 0 ? nom.substring(0, p) : nom;
                x.formato = formato(texto(c, 7), x.extension);
                if (nuevo) { x.albumArtista = texto(c, 10); x.tasa = c.getLong(11); }
                l.add(x);
            }
        }
    }
    private static String formato(String mime, String ext) { return ext.equals("m4a") || ext.equals("mp4") ? "aac" : ext.equals("ogg") || ext.equals("oga") ? "vorbis" : ext.equals("wav") ? "pcm" : !ext.isEmpty() ? ext : mime.startsWith("audio/") ? mime.substring(6) : ""; }
    private static String texto(Cursor c, int i) { String s = c.getString(i); return s == null || s.equals("<unknown>") ? "" : s; }

    // ------------------------------------------------------------ listas traídas del computador

    private JSONArray listas;
    synchronized List<Fonoteca.Grupo> listas(String buscar) {
        List<Fonoteca.Grupo> r = new ArrayList<>(); Fonoteca t = leer(); String q = Fonoteca.plano(buscar);
        JSONArray a = guardadas();
        for (int i = 0; i < a.length(); i++) {
            JSONObject o = a.optJSONObject(i); if (o == null || !Fonoteca.plano(o.optString("nombre")).contains(q)) continue;
            List<Cancion> c = t.conNumeros(numeros(o)); if (c.isEmpty()) continue;
            Fonoteca.Grupo g = new Fonoteca.Grupo(); g.id = o.optLong("id"); g.nombre = o.optString("nombre"); g.cantidad = c.size(); g.ejemplo = c.get(0).id;
            int n = numeros(o).size(); g.detalle = n == c.size() ? Fonoteca.cuantas(n) : c.size() + " de " + n + " canciones en este celular"; r.add(g);
        }
        return r;
    }
    synchronized List<Cancion> deLista(long id) { JSONArray a = guardadas(); for (int i = 0; i < a.length(); i++) if (a.optJSONObject(i) != null && a.optJSONObject(i).optLong("id") == id) return leer().conNumeros(numeros(a.optJSONObject(i))); return new ArrayList<>(); }
    private static List<Long> numeros(JSONObject o) { List<Long> r = new ArrayList<>(); JSONArray c = o.optJSONArray("canciones"); for (int i = 0; c != null && i < c.length(); i++) r.add(c.optLong(i)); return r; }
    private JSONArray guardadas() {
        if (listas != null) return listas;
        listas = new JSONArray();
        if (archivo.exists()) try (InputStream i = new FileInputStream(archivo)) { listas = new JSONArray(new String(Cliente.leerTodo(i, 32 * 1024 * 1024), "UTF-8")); } catch (IOException | JSONException e) { Errores.anotar("Listas guardadas", e); }
        return listas;
    }
    /** Reemplaza las listas guardadas por las que se acaban de sincronizar. */
    synchronized void guardarListas(Map<Seleccion.Elegido, List<Cancion>> pc) {
        JSONArray a = new JSONArray();
        try {
            for (Map.Entry<Seleccion.Elegido, List<Cancion>> e : pc.entrySet()) if (e.getKey().tipo.equals(Seleccion.LISTA)) { JSONArray c = new JSONArray(); for (Cancion x : e.getValue()) c.put(x.id); a.put(new JSONObject().put("id", e.getKey().id).put("nombre", e.getKey().nombre).put("canciones", c)); }
            escribir(a);
        } catch (IOException | JSONException e) { Errores.anotar("Guardar listas", e); }
    }
    synchronized void olvidarListas() { try { escribir(new JSONArray()); } catch (IOException e) { Errores.anotar("Guardar listas", e); } }
    private void escribir(JSONArray a) throws IOException {
        File t = new File(archivo.getPath() + ".nueva");
        try (FileOutputStream o = new FileOutputStream(t)) { o.write(a.toString().getBytes("UTF-8")); }
        if (!t.renameTo(archivo)) throw new IOException("no se pudo guardar");
        listas = a;
    }
}
