// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.SharedPreferences;
import android.media.audiofx.AudioEffect;
import android.media.audiofx.DynamicsProcessing;
import android.media.audiofx.Equalizer;
import android.media.audiofx.Virtualizer;

/** Ecualizador, limitador y sonido envolvente sobre la música de Lumo. Solo desde el hilo principal. */
class Sonido {
    final Ecualizacion eq = new Ecualizacion();
    int envolvente; // 0 a 1000
    private final SharedPreferences a;
    private DynamicsProcessing proceso; private Equalizer simple; private Virtualizer espacio; private int sesion; private boolean fallo;
    Sonido(SharedPreferences a) { this.a = a; eq.cargar(a.getString("ecualizador", "")); envolvente = Math.max(0, Math.min(1000, a.getInt("envolvente", 0))); }

    static boolean hayEnvolvente() {
        try { for (AudioEffect.Descriptor d : AudioEffect.queryEffects()) if (AudioEffect.EFFECT_TYPE_VIRTUALIZER.equals(d.type)) return true; } catch (RuntimeException e) { Errores.anotar("Efectos de sonido", e); }
        return false;
    }
    void guardar() { a.edit().putString("ecualizador", eq.guardar()).putInt("envolvente", envolvente).apply(); }
    /** El ajuste cambió, o empieza a sonar algo. */
    void aplicar(int s) {
        if (s != sesion) { soltar(); sesion = s; fallo = false; }
        if (s <= 0) return;
        ecualizar(); espaciar();
    }
    private void ecualizar() {
        if (!eq.activo) { soltarEcualizador(); return; }
        if (fallo) { sencillo(); return; }
        try {
            if (proceso == null) {
                DynamicsProcessing.Config c = new DynamicsProcessing.Config.Builder(DynamicsProcessing.VARIANT_FAVOR_FREQUENCY_RESOLUTION, 2, true, Ecualizacion.FRANJAS, false, 0, false, 0, true).build();
                DynamicsProcessing.Eq e = new DynamicsProcessing.Eq(true, true, Ecualizacion.FRANJAS);
                for (int i = 0; i < Ecualizacion.FRANJAS; i++) e.setBand(i, franja(i));
                c.setPreEqAllChannelsTo(e); c.setInputGainAllChannelsTo(eq.general);
                // Igual que en el computador: si una banda sube demasiado, el limitador evita la distorsión.
                c.setLimiterAllChannelsTo(new DynamicsProcessing.Limiter(true, true, 0, 1, 80, 20, -0.5f, 0));
                proceso = new DynamicsProcessing(0, sesion, c);
                proceso.setEnabled(true);
            } else {
                proceso.setInputGainAllChannelsTo(eq.general);
                for (int i = 0; i < Ecualizacion.FRANJAS; i++) proceso.setPreEqBandAllChannelsTo(i, franja(i));
            }
        } catch (RuntimeException e) { Errores.anotar("Ecualizador completo; se usa el básico del celular", e); soltarEcualizador(); fallo = true; sencillo(); }
    }
    private DynamicsProcessing.EqBand franja(int i) { return new DynamicsProcessing.EqBand(true, (float) Ecualizacion.corte(i), (float) Math.max(-24, Math.min(24, eq.respuesta(Ecualizacion.centro(i))))); }
    /** Celulares sin el procesador moderno: el ecualizador de siempre, con las bandas que tenga. */
    private void sencillo() {
        try {
            if (simple == null) { simple = new Equalizer(0, sesion); simple.setEnabled(true); }
            short[] r = simple.getBandLevelRange();
            for (short b = 0; b < simple.getNumberOfBands(); b++) simple.setBandLevel(b, (short) Math.max(r[0], Math.min(r[1], Math.round(100 * (eq.general + eq.respuesta(simple.getCenterFreq(b) / 1000.0))))));
        } catch (RuntimeException e) { Errores.anotar("Ecualizador", e); if (simple != null) { simple.release(); simple = null; } Aplicacion.yo.avisar(2, "Este celular no permitió usar el ecualizador; el detalle quedó en el registro"); eq.activo = false; }
    }
    private void espaciar() {
        if (envolvente == 0) { if (espacio != null) { espacio.release(); espacio = null; } return; }
        try {
            if (espacio == null) { espacio = new Virtualizer(0, sesion); espacio.setEnabled(true); }
            if (espacio.getStrengthSupported()) espacio.setStrength((short) envolvente);
        } catch (RuntimeException e) { Errores.anotar("Sonido envolvente", e); if (espacio != null) { espacio.release(); espacio = null; } envolvente = 0; Aplicacion.yo.avisar(2, "Este celular no permitió el sonido envolvente"); }
    }
    private void soltarEcualizador() { if (proceso != null) { proceso.release(); proceso = null; } if (simple != null) { simple.release(); simple = null; } }
    void soltar() { soltarEcualizador(); if (espacio != null) { espacio.release(); espacio = null; } sesion = 0; }
}
