// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.util.Random;

/** Las visualizaciones deben resistir cualquier tamaño, sonido o cambio de tipo, y apagarse en silencio. */
public class PruebaVisual {
    public static void main(String[] a) {
        Random z = new Random(5); MotorVisual m = new MotorVisual(); m.setPiel(0xff3d8bff, 0xff8fe0ff); m.avanzar(0.016);
        int[][] tam = {{1, 1}, {1080, 2340}, {2340, 1080}, {990, 1130}, {3000, 20}, {20, 3000}, {0, 50}, {720, 720}};
        byte[] w = new byte[MotorVisual.N];
        for (int i = 0; i < 12000; i++) {
            if (i % 97 == 0) { int[] t = tam[z.nextInt(tam.length)]; m.setTamano(t[0], t[1]); }
            if (i % 61 == 0) m.setTipo(z.nextInt(MotorVisual.CUANTOS));
            z.nextBytes(w); if (i % 5 == 0) for (int k = 0; k < w.length; k++) w[k] = (byte) (k / 40 % 2 == 0 ? 255 : 0);
            m.analizar(i % 11 == 0 ? null : w, new int[]{8000, 44100, 48000, 192000}[z.nextInt(4)], z.nextInt(40) == 0 ? 0.1 : 0.016);
            m.avanzar(0.016);
            for (float x : m.barra) if (!(x >= 0 && x <= 1)) throw new AssertionError("barra fuera de rango: " + x);
            for (float x : m.pico) if (!(x >= 0 && x <= 1.01)) throw new AssertionError("pico fuera de rango: " + x);
        }
        // Tono puro: la barra más alta debe corresponder a su frecuencia.
        MotorVisual t = new MotorVisual();
        for (int q = 0; q < 60; q++) { for (int k = 0; k < w.length; k++) w[k] = (byte) (128 + 100 * Math.sin(2 * Math.PI * 1000 * k / 48000)); t.analizar(w, 48000, 0.016); }
        int mayor = 0; for (int k = 1; k < MotorVisual.NB; k++) if (t.barra[k] > t.barra[mayor]) mayor = k;
        double f0 = 40 * Math.pow(400, (double) mayor / MotorVisual.NB), f1 = 40 * Math.pow(400, (mayor + 1.0) / MotorVisual.NB);
        if (f1 < 900 || f0 > 1100) throw new AssertionError("un tono de 1000 hercios aparece en " + f0);
        for (int q = 0; q < 400; q++) t.analizar(null, 48000, 0.016);
        for (float x : t.barra) if (x > 0) throw new AssertionError("no se apaga en silencio");
        System.out.println("Visualizaciones: 12000 cuadros al azar, afinación y apagado correctos");
    }
}
