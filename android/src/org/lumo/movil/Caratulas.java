// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.util.LruCache;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/** Carátulas con memoria y disco limitados. */
class Caratulas {
    interface Entrega { void lista(long id, Bitmap b); }
    private final File carpeta;
    private final LruCache<Long, Bitmap> memoria = new LruCache<Long, Bitmap>(24 * 1024 * 1024) { @Override protected int sizeOf(Long k, Bitmap b) { return b.getByteCount(); } };
    private final Map<Long, Long> sinImagen = new HashMap<>();
    private final Map<Long, List<Entrega>> pedidas = new HashMap<>();

    Caratulas(Context c) {
        carpeta = new File(c.getCacheDir(), "caratulas"); carpeta.mkdirs();
        File[] f = carpeta.listFiles();
        if (f != null && f.length > 1500) {
            Arrays.sort(f, new Comparator<File>() { @Override public int compare(File a, File b) { return Long.compare(a.lastModified(), b.lastModified()); } });
            for (int i = 0; i < f.length - 1000; i++) f[i].delete();
        }
    }
    /** Las imágenes de las descargas que se conservan cambian de número; las demás se olvidan. */
    void mudar(Map<Long, Long> n) {
        File[] l = carpeta.listFiles();
        if (l != null) for (File f : l) {
            Long a = null;
            try { a = n.get(Long.parseLong(f.getName().replaceFirst("\\..*$", ""))); } catch (NumberFormatException e) { /* archivo ajeno */ }
            if (a != null) f.renameTo(new File(carpeta, a + ".jpg")); else if (!f.getName().startsWith("-")) f.delete();
        }
        memoria.evictAll();
    }
    /** Al conectarse se vuelven a pedir las que no estaban. */
    void reintentar() { sinImagen.clear(); }
    Bitmap ya(long id) { return memoria.get(id); }
    /** Solo desde el hilo principal. */
    void pedir(final long id, Entrega e) {
        Bitmap b = memoria.get(id);
        if (b != null) { e.lista(id, b); return; }
        Long t = sinImagen.get(id);
        if (id == 0 || t != null && System.currentTimeMillis() - t < 60000) { e.lista(id, null); return; }
        List<Entrega> l = pedidas.get(id);
        if (l != null) { l.add(e); return; }
        l = new ArrayList<>(); l.add(e); pedidas.put(id, l);
        Aplicacion.yo.ejecutar(new Aplicacion.Tarea<Bitmap>() {
            @Override public Bitmap hacer() { return cargar(id); }
            @Override public void listo(Bitmap r) { if (r == null) sinImagen.put(id, System.currentTimeMillis()); else memoria.put(id, r); entregar(r); }
            @Override public void fallo(Throwable x) { sinImagen.put(id, System.currentTimeMillis()); entregar(null); }
            void entregar(Bitmap r) { List<Entrega> q = pedidas.remove(id); if (q != null) for (Entrega x : q) x.lista(id, r); }
        });
    }
    /** La imagen que trae el propio archivo, si está en el celular. */
    private Bitmap propia(long id) {
        Cancion c = Coleccion.ajena(id) ? null : Aplicacion.yo.base.descargada(id);
        if (c == null && !Coleccion.ajena(id)) return null;
        try { return Aplicacion.yo.getContentResolver().loadThumbnail(c == null ? Coleccion.direccion(id) : android.net.Uri.parse(c.uri), new android.util.Size(512, 512), null); } catch (IOException | RuntimeException e) { return null; }
    }
    private Bitmap cargar(long id) {
        File f = new File(carpeta, id + ".jpg");
        if (f.exists()) { Bitmap b = BitmapFactory.decodeFile(f.getPath()); if (b != null) { f.setLastModified(System.currentTimeMillis()); return b; } f.delete(); }
        if (id < 0 || !Aplicacion.yo.cliente.permitido()) return propia(id); // solo existe aquí, o no hay conexión
        HttpURLConnection c = null;
        try {
            Cliente cl = Aplicacion.yo.cliente;
            c = cl.abrir(cl.urlCaratula(id), 0);
            byte[] d; try (InputStream i = c.getInputStream()) { d = Cliente.leerTodo(i, 4 * 1024 * 1024); }
            Bitmap b = BitmapFactory.decodeByteArray(d, 0, d.length);
            if (b != null) { File p = new File(carpeta, id + "." + Thread.currentThread().getId()); try (FileOutputStream o = new FileOutputStream(p)) { o.write(d); } p.renameTo(f); }
            return b;
        } catch (IOException e) { return propia(id); } // sin carátula o sin conexión
        finally { if (c != null) c.disconnect(); }
    }
}
