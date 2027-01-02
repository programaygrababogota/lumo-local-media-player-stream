// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.text.TextUtils;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/** El registro de cambios: una fila corta por cada cosa que pasó, y los nombres solo al tocarla. */
class Historial {
    final LinearLayout vista;
    private final Principal p; private final Tono t = Tono.t; private final LinearLayout todo;
    private static final int VERDE = 0xff2f9e4f, AZUL = 0xff2f7fd6, NARANJA = 0xffe07b1f, ROJO = 0xffc8402c, MORADO = 0xff8a4fd0, VISIBLES = 60;

    Historial(Principal x) {
        p = x; vista = p.caja(true); vista.setBackground(new Vidrio.Cuerpo(p.d, p.px(52))); vista.setClickable(true);
        LinearLayout c = p.caja(false); c.setPadding(p.px(6), p.px(4), p.px(6), p.px(4));
        Vidrio.Boton b = new Vidrio.Boton(p, Vidrio.ATRAS, false, "Volver"), v = new Vidrio.Boton(p, Vidrio.BASURA, false, "Vaciar el registro");
        b.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View w) { p.cerrarHistorial(); } });
        v.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View w) { vaciar(); } });
        c.addView(b, p.px(44), p.px(44)); c.addView(p.texto("Registro de cambios", 19, t.rotulo, true), new LinearLayout.LayoutParams(0, -2, 1)); c.addView(v, p.px(44), p.px(44)); vista.addView(c, -1, -2);
        ScrollView s = new ScrollView(p); s.setVerticalScrollBarEnabled(false); todo = p.caja(true); todo.setPadding(p.px(10), p.px(2), p.px(10), p.px(20)); s.addView(todo, -1, -2); vista.addView(s, new LinearLayout.LayoutParams(-1, 0, 1));
        llenar();
    }
    static String dia(long f) {
        SimpleDateFormat d = new SimpleDateFormat("yyyyMMdd", Locale.ROOT); String a = d.format(new Date(f)); long h = System.currentTimeMillis();
        return a.equals(d.format(new Date(h))) ? "hoy" : a.equals(d.format(new Date(h - 86400000L))) ? "ayer" : new SimpleDateFormat("d 'de' MMMM", new Locale("es")).format(new Date(f));
    }
    private void llenar() {
        todo.removeAllViews(); List<Movimientos.Movimiento> l = p.app.movimientos.todos();
        if (l.isEmpty()) { TextView n = p.texto("Aquí queda anotado lo que se borre, se conserve o cambie en la sincronización, con los nombres de las canciones.", 14, t.tenue, false); n.setPadding(p.px(14), p.px(20), p.px(14), 0); todo.addView(n, -1, -2); return; }
        String antes = ""; LinearLayout tarjeta = null;
        for (Movimientos.Movimiento m : l) {
            String d = dia(m.fecha);
            if (!d.equals(antes)) { antes = d; TextView r = p.texto(d.substring(0, 1).toUpperCase(Locale.ROOT) + d.substring(1), 13, t.rotulo, true); r.setPadding(p.px(12), p.px(14), 0, p.px(6)); todo.addView(r, -1, -2); tarjeta = p.caja(true); tarjeta.setBackground(new Vidrio.Hueco(p.d)); tarjeta.setPadding(p.px(4), p.px(4), p.px(4), p.px(6)); todo.addView(tarjeta, -1, -2); }
            else { View r = new View(p); r.setBackgroundColor(Tono.alfa(t.tenue, 50)); LinearLayout.LayoutParams x = new LinearLayout.LayoutParams(-1, Math.max(1, p.px(0.7f))); x.setMargins(p.px(58), 0, p.px(12), 0); tarjeta.addView(r, x); }
            tarjeta.addView(fila(m), -1, -2);
        }
    }
    private View fila(final Movimientos.Movimiento m) {
        int ic = m.tipo == Movimientos.BORRADAS ? Vidrio.BASURA : m.tipo == Movimientos.CONSERVADAS ? Vidrio.NOTA : m.tipo == Movimientos.FALLIDAS ? Vidrio.ERROR : m.tipo == Movimientos.RECUPERADA ? Vidrio.BAJAR : Vidrio.SINCRONIZAR;
        int co = m.tipo == Movimientos.BORRADAS ? NARANJA : m.tipo == Movimientos.CONSERVADAS ? VERDE : m.tipo == Movimientos.FALLIDAS ? ROJO : m.tipo == Movimientos.RECUPERADA ? MORADO : AZUL;
        final LinearLayout g = p.caja(true), f = p.caja(false); f.setPadding(p.px(10), p.px(9), p.px(8), p.px(9)); f.setMinimumHeight(p.px(58)); f.addView(new Vidrio.Medalla(p, ic, co), p.px(36), p.px(36));
        LinearLayout x = p.caja(true); x.setPadding(p.px(12), 0, p.px(8), 0);
        x.addView(p.texto(m.titulo, 15, t.texto, true)); x.addView(p.texto(new SimpleDateFormat("h:mm a", new Locale("es")).format(new Date(m.fecha)) + " · " + m.detalle, 12.5f, t.tenue, false)); f.addView(x, new LinearLayout.LayoutParams(0, -2, 1)); g.addView(f, -1, -2);
        if (m.nombres.isEmpty()) return g;
        final Vidrio.Boton v = new Vidrio.Boton(p, Vidrio.ADELANTE, false, ""); v.setClickable(false); v.setFocusable(false); v.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO); v.setAlpha(0.65f); f.addView(v, p.px(34), p.px(40));
        final TextView[] n = new TextView[1];
        f.setClickable(true); f.setFocusable(true); f.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View w) {
            if (n[0] == null) {
                int k = Math.min(VISIBLES, m.nombres.size()); String s = TextUtils.join("\n", m.nombres.subList(0, k)); if (m.total > k) s += "\n… y " + (m.total - k) + " más";
                n[0] = p.texto(s, 13, t.tenue, false); n[0].setPadding(p.px(58), 0, p.px(14), p.px(12)); n[0].setVisibility(View.GONE); g.addView(n[0], -1, -2);
            }
            boolean abre = n[0].getVisibility() != View.VISIBLE; n[0].setVisibility(abre ? View.VISIBLE : View.GONE); v.setRotation(abre ? 90 : 0);
        } });
        return g;
    }
    private void vaciar() {
        if (p.app.movimientos.ultimo() == null) return;
        new AlertDialog.Builder(p).setTitle("Vaciar el registro").setMessage("Solo se borran las anotaciones. La música no se toca.").setPositiveButton("Vaciar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { p.app.movimientos.vaciar(); p.app.respaldar(); llenar(); } }).setNegativeButton("Cancelar", null).show();
    }
}
