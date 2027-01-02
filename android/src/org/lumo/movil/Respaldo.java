// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.ContentUris;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.provider.MediaStore;
import android.provider.Settings;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * Android borra los datos de una aplicación al desinstalarla. Por eso lo elegido, lo descargado y el registro de cambios también se guardan en el computador,
 * y se recuperan al emparejar de nuevo el mismo celular. Todo fuera del hilo principal.
 */
class Respaldo {
    private static final String[] INTERRUPTORES = {"conectarCable", "conectarSolo", "sincronizarAlConectar", "borrarConPc"}, NUMEROS = {"calidad", "ahorro", "piel"};
    private static class Archivo { long numero, tamano, duracion; String ruta, titulo, artista, album; }

    /** Distingue este celular y no cambia al reinstalar. Android da a cada aplicación un número propio, y de ese solo sale un resumen. */
    static String aparato(Aplicacion app) {
        String n = Settings.Secure.getString(app.getContentResolver(), Settings.Secure.ANDROID_ID);
        if (n == null || n.isEmpty()) return null;
        try { StringBuilder s = new StringBuilder(); for (byte b : java.security.MessageDigest.getInstance("SHA-256").digest(("lumo " + n).getBytes("UTF-8"))) s.append(String.format(java.util.Locale.ROOT, "%02x", b)); return s.toString(); }
        catch (java.security.NoSuchAlgorithmException | java.io.UnsupportedEncodingException e) { throw new IllegalStateException(e); }
    }
    private static Map<Long, Archivo> archivos(Aplicacion app) {
        Map<Long, Archivo> r = new HashMap<>();
        try (Cursor c = app.getContentResolver().query(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, new String[]{MediaStore.Audio.Media._ID, MediaStore.Audio.Media.RELATIVE_PATH, MediaStore.Audio.Media.DISPLAY_NAME, MediaStore.Audio.Media.SIZE, MediaStore.Audio.Media.TITLE, MediaStore.Audio.Media.ARTIST, MediaStore.Audio.Media.ALBUM, MediaStore.Audio.Media.DURATION}, null, null, null)) {
            while (c != null && c.moveToNext()) { Archivo a = new Archivo(); a.numero = c.getLong(0); a.ruta = t(c, 1) + t(c, 2); a.tamano = c.getLong(3); a.titulo = t(c, 4); a.artista = t(c, 5); a.album = t(c, 6); a.duracion = c.getLong(7); r.put(a.numero, a); }
        }
        return r;
    }
    private static String t(Cursor c, int i) { String s = c.getString(i); return s == null ? "" : s; }

    /** Lo que se guarda en el computador. */
    static JSONObject armar(Aplicacion app, String biblioteca) throws JSONException {
        JSONArray l = new JSONArray(); Map<Long, Archivo> hay = archivos(app);
        for (Cancion c : app.base.presentes()) {
            if (c.uri.isEmpty()) continue;
            Archivo a = hay.get(ContentUris.parseId(Uri.parse(c.uri))); if (a == null) continue;
            l.put(new JSONArray().put(c.id).put(a.ruta).put(a.tamano).put((c.externa ? 1 : 0) + (c.sincronizada ? 2 : 0)));
        }
        JSONObject op = new JSONObject(); SharedPreferences p = app.ajustes;
        for (String k : INTERRUPTORES) if (p.contains(k)) op.put(k, p.getBoolean(k, false));
        for (String k : NUMEROS) if (p.contains(k)) op.put(k, p.getInt(k, 0));
        return new JSONObject().put("version", 1).put("biblioteca", biblioteca).put("seleccion", new JSONArray(app.seleccion.guardar())).put("opciones", op).put("canciones", l).put("registro", app.movimientos.json(40));
    }
    /** Lo elegido, las opciones y el registro. Las canciones van aparte, porque necesitan permiso para ver los archivos. */
    static void recuperar(Aplicacion app, JSONObject o, String biblioteca) {
        JSONArray s = o.optJSONArray("seleccion"); if (s != null) app.seleccion.cargar(s.toString());
        if (!biblioteca.equals(o.optString("biblioteca"))) app.seleccion.quitarListas();
        app.guardarSeleccion(); app.movimientos.recuperar(o.optJSONArray("registro"));
        JSONObject op = o.optJSONObject("opciones"); if (op == null) return;
        SharedPreferences.Editor e = app.ajustes.edit();
        // Lo que ya se cambió a mano en esta instalación tiene prioridad.
        for (String k : INTERRUPTORES) if (op.has(k) && !app.ajustes.contains(k)) e.putBoolean(k, op.optBoolean(k));
        for (String k : NUMEROS) if (op.has(k) && !app.ajustes.contains(k)) e.putInt(k, op.optInt(k));
        e.apply();
    }
    /** Vuelve a unir cada archivo del celular con su canción del computador, por su ruta y su tamaño. */
    static int recuperarCanciones(Aplicacion app, JSONObject o) {
        JSONArray l = o.optJSONArray("canciones"); if (l == null) return 0;
        Map<String, Archivo> hay = new HashMap<>(); for (Archivo a : archivos(app).values()) hay.put(a.ruta, a);
        List<Cancion> r = new ArrayList<>();
        for (int i = 0; i < l.length(); i++) {
            JSONArray x = l.optJSONArray(i); Archivo a = x == null ? null : hay.get(x.optString(1));
            if (a == null || a.tamano != x.optLong(2) || x.optLong(0) <= 0) continue;
            Cancion c = new Cancion(); c.id = x.optLong(0); c.uri = ContentUris.withAppendedId(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, a.numero).toString(); c.tamano = a.tamano; c.duracion = a.duracion;
            c.titulo = a.titulo; c.artista = c.albumArtista = a.artista; c.album = a.album; int p = a.ruta.lastIndexOf('.'); c.extension = p < 0 ? "" : a.ruta.substring(p + 1).toLowerCase(java.util.Locale.ROOT);
            int m = x.optInt(3); c.externa = (m & 1) != 0; c.sincronizada = (m & 2) != 0; r.add(c);
        }
        return app.base.reconocer(r);
    }

    // Mientras falte el permiso de ver la música, la copia espera en este archivo.
    private static File espera(Aplicacion app) { return new File(app.getFilesDir(), "recuperar.json"); }
    static boolean pendiente(Aplicacion app) { return espera(app).exists(); }
    static void aplazar(Aplicacion app, JSONObject o) throws IOException { try (FileOutputStream f = new FileOutputStream(espera(app))) { f.write(o.toString().getBytes("UTF-8")); } }
    static JSONObject aplazado(Aplicacion app) {
        try (InputStream i = new FileInputStream(espera(app))) { return new JSONObject(new String(Cliente.leerTodo(i, 32 * 1024 * 1024), "UTF-8")); } catch (IOException | JSONException e) { Errores.anotar("Copia de la sincronización", e); return new JSONObject(); }
    }
    static void atendido(Aplicacion app) { espera(app).delete(); }
}
