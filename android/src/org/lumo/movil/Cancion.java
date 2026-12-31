// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import org.json.JSONException;
import org.json.JSONObject;

public class Cancion {
    public long id, duracion, tamano;
    public String titulo = "", artista = "", albumArtista = "", album = "", extension = "", uri = "";
    public int numero, disco;
    public boolean convertida;

    public static Cancion de(JSONObject o) {
        Cancion c = new Cancion();
        c.id = o.optLong("id");
        c.titulo = o.optString("titulo", "Sin título");
        c.artista = o.optString("artista");
        c.albumArtista = o.optString("albumArtista", c.artista);
        c.album = o.optString("album");
        c.numero = o.optInt("numero");
        c.disco = o.optInt("disco");
        c.duracion = o.optLong("duracion");
        c.tamano = o.optLong("tamano");
        c.extension = o.optString("extension", "mp3");
        c.convertida = o.optBoolean("convertida");
        c.uri = o.optString("uri");
        return c;
    }

    public JSONObject json() {
        try {
            return new JSONObject().put("id", id).put("titulo", titulo).put("artista", artista).put("albumArtista", albumArtista).put("album", album).put("numero", numero).put("disco", disco)
                .put("duracion", duracion).put("tamano", tamano).put("extension", extension).put("convertida", convertida).put("uri", uri);
        } catch (JSONException e) { throw new IllegalStateException(e); }
    }

    public static String tiempo(long ms) {
        long s = Math.max(0, ms) / 1000;
        return s >= 3600 ? String.format(java.util.Locale.ROOT, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60) : String.format(java.util.Locale.ROOT, "%d:%02d", s / 60, s % 60);
    }

    /** Nombre válido en cualquier sistema de archivos del celular. */
    public static String limpiar(String s) {
        StringBuilder b = new StringBuilder();
        for (char c : s.trim().toCharArray()) b.append(c < 32 || "\\/:*?\"<>|".indexOf(c) >= 0 ? '_' : c);
        String r = b.length() > 80 ? b.substring(0, 80) : b.toString();
        if (r.length() > 0 && Character.isHighSurrogate(r.charAt(r.length() - 1))) r = r.substring(0, r.length() - 1);
        r = r.trim();
        while (r.startsWith(".")) r = r.substring(1);
        while (r.endsWith(".") || r.endsWith(" ")) r = r.substring(0, r.length() - 1);
        return r.isEmpty() ? "Sin nombre" : r;
    }

    public String nombreArchivo() {
        String n = numero > 0 ? String.format(java.util.Locale.ROOT, "%02d ", numero) : "";
        if (disco > 1) n = disco + "-" + n;
        return limpiar(n + titulo) + "." + extension;
    }

    /** Tipo que reconoce la galería de audio del celular según la extensión. */
    public String tipo() {
        switch (extension) {
            case "flac": return "audio/flac";
            case "ogg": case "oga": case "opus": return "audio/ogg";
            case "m4a": return "audio/mp4";
            case "aac": return "audio/aac";
            case "wav": return "audio/x-wav";
            default: return "audio/mpeg";
        }
    }
}
