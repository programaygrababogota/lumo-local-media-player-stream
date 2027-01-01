// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

/** Las mismas pieles del programa de escritorio: colores, material y silueta. */
final class Tono {
    final String nombre; final int alto, medio, bajo, borde, filo, panel, panelAlto, texto, tenue, rotulo, acento, acento2, led, ledFondo;
    final boolean metal; final int silueta; // 0 curva, 1 cápsula, 2 angular
    /** Realce legible sobre los paneles y el cuerpo. */
    final int marca;
    private Tono(String n, boolean metal, int silueta, int... c) { nombre = n; this.metal = metal; this.silueta = silueta; alto = c[0]; medio = c[1]; bajo = c[2]; borde = c[3]; filo = c[4]; panel = c[5]; panelAlto = c[6]; texto = c[7]; tenue = c[8]; rotulo = c[9]; acento = c[10]; acento2 = c[11]; led = c[12]; ledFondo = c[13]; marca = claro() ? mezcla(acento, 0xff000000, 0.2f) : acento2; }
    static final Tono[] TODOS = {
        new Tono("Océano", false, 0, 0xff5f93e0, 0xff2a56b0, 0xff122a63, 0xff081433, 0xffcfe4ff, 0xff0c1a3a, 0xff152a58, 0xffe6f0ff, 0xff8fb0e2, 0xffffffff, 0xff3d8bff, 0xff8fe0ff, 0xff7df5ff, 0xff04101f),
        new Tono("Plata", true, 1, 0xfff4f6f9, 0xffc3c9d2, 0xff8b929e, 0xff454b55, 0xffffffff, 0xfff7f9fb, 0xffe4e9f0, 0xff1f2630, 0xff5b6472, 0xff262d38, 0xff2f7fd6, 0xff7cc4ff, 0xffb8f04a, 0xff1c2416),
        new Tono("Obsidiana", true, 2, 0xff565b62, 0xff24272c, 0xff0a0b0d, 0xff000000, 0xff9aa3ad, 0xff0b0d0f, 0xff171a1e, 0xffe3e8ea, 0xff87929a, 0xffeef2f3, 0xff4fb52b, 0xffb6ff6a, 0xff86ff3d, 0xff050a03),
        new Tono("Mandarina", false, 1, 0xffffc163, 0xfff07a14, 0xff9a3a05, 0xff4a1a02, 0xfffff0d2, 0xff2b1408, 0xff4a230d, 0xfffff1df, 0xffe3a877, 0xffffffff, 0xffff8a1f, 0xffffe08a, 0xffffcf4a, 0xff1f0d02),
        new Tono("Uva", false, 0, 0xffb79be8, 0xff6a3fb0, 0xff2c1458, 0xff14082b, 0xffeee2ff, 0xff170c2c, 0xff2a174c, 0xfff1e8ff, 0xffad95d6, 0xffffffff, 0xff9a5bff, 0xffff9ff3, 0xffff8ef2, 0xff12051f)};
    static Tono t = TODOS[0];
    boolean claro() { return (panel >> 8 & 255) > 128; }
    static int mezcla(int a, int b, float f) {
        int r = 0;
        for (int i = 0; i < 32; i += 8) { int x = a >>> i & 255, y = b >>> i & 255; r |= Math.round(x + (y - x) * f) << i; }
        return r;
    }
    static int alfa(int c, int a) { return c & 0xffffff | a << 24; }
}
