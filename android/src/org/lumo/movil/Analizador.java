// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.media.audiofx.Visualizer;

/** Lee la onda de la música que suena en Lumo. No usa el micrófono ni guarda nada. */
class Analizador implements Visual.Fuente {
    private Visualizer v; private int sesion = -1, frecuencia = 44100, tamano; private byte[] b; private long proximo; private int fallos;
    /** Devuelve falso si el celular no permite el análisis. */
    boolean abrir(int s) { fallos = 0; return intentar(s); }
    private boolean intentar(int s) {
        if (v != null && s == sesion) return true;
        cerrar();
        if (s <= 0) return false;
        try {
            v = new Visualizer(s);
            v.setEnabled(false);
            int[] r = Visualizer.getCaptureSizeRange(); tamano = Math.max(r[0], Math.min(r[1], MotorVisual.N));
            v.setCaptureSize(tamano); v.setScalingMode(Visualizer.SCALING_MODE_NORMALIZED);
            b = new byte[tamano]; frecuencia = v.getSamplingRate() / 1000;
            if (v.setEnabled(true) != Visualizer.SUCCESS) throw new IllegalStateException("no se activó");
            sesion = s;
            return true;
        } catch (RuntimeException e) { Errores.anotar("Análisis de la música para las animaciones", e); cerrar(); if (++fallos == 3) Aplicacion.yo.avisar(2, "Este celular no permitió leer la música para las animaciones; el detalle quedó en el registro"); return false; }
    }
    void cerrar() { if (v != null) try { v.setEnabled(false); v.release(); } catch (RuntimeException e) { Errores.anotar("Cierre del análisis", e); } v = null; sesion = -1; }
    @Override public int frecuencia() { return frecuencia; }
    @Override public boolean leer(byte[] onda) {
        if (v == null) { // el sistema lo cerró: se reintenta cada dos segundos
            long t = System.currentTimeMillis(); int s = Reproductor.sesionSonido;
            if (t < proximo || fallos >= 3) return false;
            proximo = t + 2000;
            if (!intentar(s)) return false;
        }
        try {
            if (v.getWaveForm(b) != Visualizer.SUCCESS) return false;
            for (int i = 0; i < onda.length; i++) onda[i] = b[i * tamano / onda.length];
            return true;
        } catch (RuntimeException e) { Errores.anotar("Lectura del análisis", e); cerrar(); return false; }
    }
}
