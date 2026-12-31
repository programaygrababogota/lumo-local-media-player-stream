// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.Context;
import android.util.Log;
import java.io.File;
import java.io.FileOutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/** Registro de errores en el celular, incluidos los cierres inesperados. */
public final class Errores {
    private static File archivo, cierre;
    private Errores() {}

    static void iniciar(Context c) {
        archivo = new File(c.getFilesDir(), "registro.txt");
        cierre = new File(c.getFilesDir(), "cierre.txt");
        final Thread.UncaughtExceptionHandler previo = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            @Override public void uncaughtException(Thread t, Throwable e) {
                try { anotar("Cierre inesperado en " + t.getName(), e); escribir(cierre, "1", false); } catch (Throwable x) { /* nada más que hacer */ }
                if (previo != null) previo.uncaughtException(t, e);
            }
        });
    }
    private static void escribir(File f, String s, boolean agregar) {
        try (FileOutputStream o = new FileOutputStream(f, agregar)) { o.write(s.getBytes("UTF-8")); } catch (java.io.IOException e) { Log.e("Lumo", "registro", e); }
    }
    static synchronized void anotar(String contexto, Throwable e) {
        Log.e("Lumo", contexto, e);
        if (archivo == null) return;
        StringWriter s = new StringWriter();
        if (e instanceof ErrorRed) s.append(e.getMessage()); else if (e != null) e.printStackTrace(new PrintWriter(s));
        if (archivo.length() > 256 * 1024) archivo.delete();
        escribir(archivo, new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.ROOT).format(new Date()) + " " + contexto + ": " + s + "\n", true);
    }
    static boolean huboCierre() { return cierre != null && cierre.exists() && cierre.delete(); }
    static String leer() {
        try (java.io.FileInputStream i = new java.io.FileInputStream(archivo)) {
            String t = new String(Cliente.leerTodo(i, 1024 * 1024), "UTF-8");
            return t.length() > 60000 ? t.substring(t.length() - 60000) : t;
        } catch (java.io.IOException e) { return "No hay errores registrados."; }
    }
    /** Mensaje comprensible para mostrar en pantalla. */
    static String explicar(Throwable e) {
        if (e instanceof ErrorRed) return e.getMessage();
        String m = e == null ? null : e.getMessage();
        if (m != null && (m.contains("ENOSPC") || m.contains("No space"))) return "No queda espacio en el celular";
        return e instanceof java.io.IOException ? "Se interrumpió la conexión" : "Ocurrió un error inesperado; el detalle quedó en el registro";
    }
}
