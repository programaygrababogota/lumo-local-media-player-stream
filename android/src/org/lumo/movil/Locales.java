// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.Manifest;
import android.content.ContentUris;
import android.content.Context;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.MediaStore;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Música que ya estaba en el celular (copiada por cable, por ejemplo): se reconoce y se da por descargada. */
class Locales {
    static final String PERMISO = Build.VERSION.SDK_INT >= 33 ? "android.permission.READ_MEDIA_AUDIO" : Manifest.permission.READ_EXTERNAL_STORAGE;
    static boolean permitido(Context c) { return c.checkSelfPermission(PERMISO) == PackageManager.PERMISSION_GRANTED; }
    static class Resultado { int nuevas, total, ausentes; boolean versionVieja, sinCambios; final List<Cancion> huerfanas = new ArrayList<>(); }
    /** La carpeta donde guarda Lumo. Solo ahí se ofrece borrar algo que no se reconoce por número. */
    static final String CARPETA = "Music/Lumo/";
    static String clave(String titulo, String artista) { return Fonoteca.plano(titulo) + "\n" + Fonoteca.plano(artista); }
    private static final int TANDA = 4000;
    private static final Set<String> LEIBLES = new HashSet<>(java.util.Arrays.asList("mp3", "flac", "m4a", "mp4", "aac", "ogg", "oga", "opus", "wav", "mka", "webm", "3gp", "amr"));

    /** Fuera del hilo principal. «todo»: revisa aunque nada haya cambiado desde la última vez. */
    /** «tumbas»: lo que se borró alguna vez en el computador. Lo de la carpeta de Lumo que coincida, y que el computador ya no tenga, va a «huerfanas». */
    static Resultado buscar(Aplicacion app, boolean todo, Set<String> tumbas) throws Exception {
        Resultado r = new Resultado();
        List<JSONObject> l = new ArrayList<>(); List<Uri> u = new ArrayList<>(); Set<String> hay = new HashSet<>(); Set<Uri> deLumo = new HashSet<>();
        Uri base = MediaStore.Audio.Media.EXTERNAL_CONTENT_URI;
        String[] q = {MediaStore.Audio.Media._ID, MediaStore.Audio.Media.TITLE, MediaStore.Audio.Media.ARTIST, MediaStore.Audio.Media.ALBUM, MediaStore.Audio.Media.DISPLAY_NAME, MediaStore.Audio.Media.SIZE, MediaStore.Audio.Media.DURATION, MediaStore.Audio.Media.TRACK, MediaStore.Audio.Media.DATE_MODIFIED, MediaStore.Audio.Media.RELATIVE_PATH};
        long fecha = 0, suma = 0;
        try (Cursor c = app.getContentResolver().query(base, q, MediaStore.Audio.Media.IS_MUSIC + "<>0", null, null)) {
            if (c == null) return r;
            while (c.moveToNext()) {
                Uri x = ContentUris.withAppendedId(base, c.getLong(0)); hay.add(String.valueOf(c.getLong(0)));
                fecha = Math.max(fecha, c.getLong(8)); suma += c.getLong(0);
                // Lo que Android no sabe reproducir no cuenta: es mejor bajar la copia convertida.
                String nom = texto(c, 4).toLowerCase(java.util.Locale.ROOT); if (!LEIBLES.contains(nom.substring(nom.lastIndexOf('.') + 1))) continue;
                try { l.add(new JSONObject().put("titulo", texto(c, 1)).put("artista", texto(c, 2)).put("album", texto(c, 3)).put("archivo", texto(c, 4)).put("tamano", c.getLong(5)).put("duracion", c.getLong(6)).put("numero", c.getInt(7) % 1000)); u.add(x); if (texto(c, 9).startsWith(CARPETA)) deLumo.add(x); }
                catch (JSONException e) { Errores.anotar("Música del celular", e); }
            }
        }
        // Lo que copiaste por cable y después quitaste del celular deja de figurar como descargado.
        Set<String> conocidas = new HashSet<>();
        for (Base.Descarga d : app.base.todas()) if (d.estado == Base.LISTA && !d.c.uri.isEmpty()) {
            String n = Uri.parse(d.c.uri).getLastPathSegment();
            if (d.c.externa && !hay.contains(n)) { app.base.quitar(d.c.id); r.ausentes++; } else conocidas.add(n);
        }
        r.total = 0;
        JSONObject e = app.cliente.consultar("/api/estado");
        String huella = hay.size() + "|" + fecha + "|" + suma + "|" + conocidas.size() + "|" + e.optLong("canciones") + "|" + e.optString("biblioteca");
        if (!todo && tumbas == null && huella.equals(app.ajustes.getString("huellaLocal", ""))) { r.sinCambios = true; return r; }
        List<JSONObject> faltan = new ArrayList<>(); List<Uri> cuales = new ArrayList<>();
        for (int i = 0; i < l.size(); i++) if (!conocidas.contains(u.get(i).getLastPathSegment())) { faltan.add(l.get(i)); cuales.add(u.get(i)); }
        for (int d = 0; d < faltan.size(); d += TANDA) {
            int h = Math.min(faltan.size(), d + TANDA);
            JSONObject o = app.cliente.coincidencias(new JSONArray(faltan.subList(d, h)));
            if (o == null) { r.versionVieja = true; return r; }
            JSONArray a = o.optJSONArray("encontradas");
            List<Cancion> nuevas = new ArrayList<>(); Set<Integer> halladas = new HashSet<>();
            for (int i = 0; a != null && i < a.length(); i++) {
                JSONObject x = a.optJSONObject(i); int k = x.optInt("archivo", -1);
                if (k < 0 || k >= h - d || x.optJSONObject("cancion") == null) continue;
                Cancion c = Cancion.de(x.optJSONObject("cancion")); c.uri = cuales.get(d + k).toString(); c.externa = true; nuevas.add(c); halladas.add(k);
            }
            r.nuevas += app.base.reconocer(nuevas);
            if (tumbas != null) for (int k = 0; k < h - d; k++) {
                JSONObject x = faltan.get(d + k); Uri v = cuales.get(d + k);
                if (halladas.contains(k) || !deLumo.contains(v) || !tumbas.contains(clave(x.optString("titulo"), x.optString("artista")))) continue;
                Cancion c = new Cancion(); c.id = Coleccion.AJENA - ContentUris.parseId(v); c.uri = v.toString(); c.externa = true; c.titulo = x.optString("titulo"); c.artista = x.optString("artista"); c.album = x.optString("album"); c.tamano = x.optLong("tamano"); r.huerfanas.add(c);
            }
        }
        for (Base.Descarga d : app.base.todas()) if (d.estado == Base.LISTA && d.c.externa) r.total++;
        app.ajustes.edit().putString("huellaLocal", hay.size() + "|" + fecha + "|" + suma + "|" + (conocidas.size() + r.nuevas) + "|" + e.optLong("canciones") + "|" + e.optString("biblioteca")).apply();
        return r;
    }
    private static String texto(Cursor c, int i) { String s = c.getString(i); return s == null ? "" : s; }
}
