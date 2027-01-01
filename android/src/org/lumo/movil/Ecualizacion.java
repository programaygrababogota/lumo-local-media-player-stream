// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

/** Los mismos diez controles, preajustes y curva del ecualizador de escritorio. No depende de Android. */
public class Ecualizacion {
    public static final int BANDAS = 10;
    public static final float[] FRECUENCIAS = {31.25f, 62.5f, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
    public static final String[] NOMBRES = {"Plano", "Rock", "Pop", "Electrónica", "Salsa y tropical", "Jazz", "Clásica", "Metal", "Hip hop", "Más graves", "Más agudos", "Voz clara", "Volumen bajo"};
    /** Diez bandas y, al final, el nivel general. */
    public static final float[][] PREAJUSTES = {
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {5, 4, 2.5f, -1, -2, -0.5f, 1.5f, 3, 4, 4.5f, -4}, {-1, 1, 2.5f, 3.5f, 2.5f, 0.5f, -0.5f, 0.5f, 1.5f, 2, -3},
        {6, 5, 2, 0, -2, 1, 0.5f, 2, 4, 5, -5}, {3, 3.5f, 1, 0, -0.5f, 1, 2, 3, 3.5f, 3, -3}, {3, 2.5f, 1, 1.5f, -1, -1, 0, 1.5f, 2.5f, 3, -3},
        {3, 2, 1, 0, 0, 0, -0.5f, 1, 2, 2.5f, -3}, {5, 4, 0, -2, -3, -1, 2, 4, 5, 4.5f, -5}, {6, 5, 2, 2.5f, -1, -1, 1, 0, 1.5f, 3, -5},
        {7, 6, 4, 2, 0, 0, 0, 0, 0, 0, -5}, {0, 0, 0, 0, 0, 1, 3, 5, 6, 7, -5}, {-4, -3, -1, 1, 3, 4, 4, 2.5f, 0.5f, -1, -3}, {6, 4.5f, 2, 0, -1, 0, 0, 1.5f, 4, 5, -4}};

    public boolean activo;
    public float general;
    public final float[] bandas = new float[BANDAS];

    public void usar(int preajuste) { System.arraycopy(PREAJUSTES[preajuste], 0, bandas, 0, BANDAS); general = PREAJUSTES[preajuste][BANDAS]; activo = true; }
    /** El preajuste que coincide, o -1 si es una mezcla propia. */
    public int preajuste() {
        for (int i = 0; i < PREAJUSTES.length; i++) {
            boolean igual = PREAJUSTES[i][BANDAS] == general;
            for (int b = 0; b < BANDAS && igual; b++) igual = PREAJUSTES[i][b] == bandas[b];
            if (igual) return i;
        }
        return -1;
    }
    public String guardar() { StringBuilder s = new StringBuilder(activo ? "1" : "0").append(';').append(general); for (float b : bandas) s.append(';').append(b); return s.toString(); }
    public void cargar(String s) {
        String[] p = s.split(";");
        if (p.length != BANDAS + 2) return;
        try {
            float[] v = new float[BANDAS + 1];
            for (int i = 0; i <= BANDAS; i++) { float x = Float.parseFloat(p[i + 1]); v[i] = x >= -12 && x <= 12 ? x : 0; }
            activo = p[0].equals("1"); general = v[0]; System.arraycopy(v, 1, bandas, 0, BANDAS);
        } catch (NumberFormatException e) { /* se queda plano */ }
    }

    /** Ganancia en decibelios a una frecuencia, sin el nivel general: suma de los diez filtros de campana. */
    public double respuesta(double f) {
        double r = 0;
        for (int b = 0; b < BANDAS; b++) r += campana(48000, FRECUENCIAS[b], 1.41, bandas[b], f);
        return r;
    }
    private static double campana(double fs, double centro, double q, double db, double f) {
        if (Math.abs(db) < 0.01) return 0;
        double a = Math.pow(10, db / 40), w = 2 * Math.PI * centro / fs, al = Math.sin(w) / (2 * q), co = Math.cos(w), a0 = 1 + al / a;
        double b0 = (1 + al * a) / a0, b1 = -2 * co / a0, b2 = (1 - al * a) / a0, a1 = b1, a2 = (1 - al / a) / a0, o = 2 * Math.PI * f / fs;
        double nr = b0 + b1 * Math.cos(o) + b2 * Math.cos(2 * o), ni = -b1 * Math.sin(o) - b2 * Math.sin(2 * o), dr = 1 + a1 * Math.cos(o) + a2 * Math.cos(2 * o), di = -a1 * Math.sin(o) - a2 * Math.sin(2 * o);
        return 10 * Math.log10(Math.max(1e-12, (nr * nr + ni * ni) / (dr * dr + di * di)));
    }

    /** Franjas finas para el procesador de Android, que trabaja con cortes y no con campanas. */
    public static final int FRANJAS = 32;
    public static double corte(int i) { return 20 * Math.pow(1000, (i + 1) / (double) FRANJAS); }
    public static double centro(int i) { return 20 * Math.pow(1000, (i + 0.5) / FRANJAS); }
}
