// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.view.View;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** Pantalla de ajustes: tarjetas con medallones, interruptores de vidrio y las pieles a la vista. */
class Ajustes {
    final LinearLayout vista;
    private final Principal p; private final Aplicacion app; private final Tono t = Tono.t;
    private final LinearLayout todo;
    private TextView equipo, equipoDetalle, sonido, musica, espacio, cambios;
    private Vidrio.Luz luz; private android.widget.Button conectar;

    Ajustes(Principal x) {
        p = x; app = x.app;
        vista = p.caja(true); vista.setBackground(new Vidrio.Cuerpo(p.d, p.px(52))); vista.setClickable(true);
        LinearLayout c = p.caja(false); c.setPadding(p.px(6), p.px(4), p.px(6), p.px(4));
        Vidrio.Boton b = new Vidrio.Boton(p, Vidrio.ATRAS, false, "Volver"); b.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { p.cerrarAjustes(); } });
        TextView tt = p.texto("Ajustes", 19, t.rotulo, true); c.addView(b, p.px(44), p.px(44)); c.addView(tt, new LinearLayout.LayoutParams(0, -2, 1)); vista.addView(c, -1, -2);
        ScrollView s = new ScrollView(p); s.setVerticalScrollBarEnabled(false); todo = p.caja(true); todo.setPadding(p.px(10), p.px(2), p.px(10), p.px(20)); s.addView(todo, -1, -2); vista.addView(s, new LinearLayout.LayoutParams(-1, 0, 1));
        conexion(); sincronia(); sonido(); apariencia(); musica(); acerca();
        refrescar();
    }

    // ------------------------------------------------------------ piezas

    private LinearLayout tarjeta(String titulo) {
        TextView r = p.texto(titulo, 13, t.rotulo, true); r.setPadding(p.px(12), p.px(14), 0, p.px(6)); todo.addView(r, -1, -2);
        LinearLayout l = p.caja(true); l.setBackground(new Vidrio.Hueco(p.d)); l.setPadding(p.px(4), p.px(4), p.px(4), p.px(6)); todo.addView(l, -1, -2); return l;
    }
    private void linea(LinearLayout l) { if (l.getChildCount() == 0 || l.getTag() == null) { l.setTag("filas"); return; } View v = new View(p); v.setBackgroundColor(Tono.alfa(t.tenue, 50)); LinearLayout.LayoutParams m = new LinearLayout.LayoutParams(-1, Math.max(1, p.px(0.7f))); m.setMargins(p.px(58), 0, p.px(12), 0); l.addView(v, m); }
    /** Una fila: medallón, título, explicación y, a la derecha, lo que se le ponga. Devuelve el texto de la explicación. */
    private TextView fila(LinearLayout l, int icono, int color, String titulo, String detalle, View derecha, int ancho, final View.OnClickListener toque) {
        linea(l);
        LinearLayout f = p.caja(false); f.setPadding(p.px(10), p.px(9), p.px(8), p.px(9)); f.setMinimumHeight(p.px(58));
        f.addView(new Vidrio.Medalla(p, icono, color), p.px(36), p.px(36));
        LinearLayout x = p.caja(true); x.setPadding(p.px(12), 0, p.px(8), 0); TextView a = p.texto(titulo, 15, t.texto, true), b = p.texto(detalle, 12.5f, t.tenue, false); x.addView(a); x.addView(b); if (detalle.isEmpty()) b.setVisibility(View.GONE); f.addView(x, new LinearLayout.LayoutParams(0, -2, 1));
        if (derecha != null) f.addView(derecha, p.px(ancho), p.px(40));
        else if (toque != null) { Vidrio.Boton v = new Vidrio.Boton(p, Vidrio.ADELANTE, false, ""); v.setClickable(false); v.setFocusable(false); v.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO); v.setAlpha(0.65f); f.addView(v, p.px(34), p.px(40)); }
        if (toque != null) { f.setClickable(true); f.setFocusable(true); f.setOnClickListener(toque); }
        l.addView(f, -1, -2); return b;
    }
    private void interruptor(LinearLayout l, int icono, int color, String titulo, String detalle, final String clave, boolean normal, final Runnable alCambiar) {
        final Vidrio.Interruptor i = new Vidrio.Interruptor(p, app.ajustes.getBoolean(clave, normal), titulo, new Vidrio.Interruptor.Cambio() { @Override public void a(boolean si) { app.ajustes.edit().putBoolean(clave, si).apply(); if (alCambiar != null) alCambiar.run(); } });
        fila(l, icono, color, titulo, detalle, i, 58, new View.OnClickListener() { @Override public void onClick(View v) { i.alternar(); } });
    }
    private void opciones(LinearLayout l, int icono, int color, String titulo, final String[] detalles, String[] n, int e, final Vidrio.Opciones.Cambio c) {
        final TextView d = fila(l, icono, color, titulo, detalles[e], null, 0, null);
        Vidrio.Opciones o = new Vidrio.Opciones(p, n, e, new Vidrio.Opciones.Cambio() { @Override public void a(int i) { d.setText(detalles[i]); c.a(i); } });
        LinearLayout.LayoutParams m = new LinearLayout.LayoutParams(-1, p.px(40)); m.setMargins(p.px(12), 0, p.px(12), p.px(10)); l.addView(o, m);
    }

    // ------------------------------------------------------------ secciones

    private static final int AZUL = 0xff2f7fd6, VERDE = 0xff2f9e4f, NARANJA = 0xffe07b1f, MORADO = 0xff8a4fd0, GRIS = 0xff66707c, ROJO = 0xffc8402c;

    private void conexion() {
        LinearLayout l = tarjeta("Conexión con el computador");
        LinearLayout f = p.caja(false); f.setBackground(new Vidrio.FondoLed(p.d)); f.setPadding(p.px(10), p.px(8), p.px(8), p.px(9));
        luz = new Vidrio.Luz(p); f.addView(luz, p.px(28), p.px(40));
        LinearLayout x = p.caja(true); x.setPadding(p.px(6), 0, p.px(8), 0); equipo = p.unaLinea(15, t.led, true); equipoDetalle = p.texto("", 12, Tono.alfa(t.led, 190), false); x.addView(equipo); x.addView(equipoDetalle); f.addView(x, new LinearLayout.LayoutParams(0, -2, 1));
        conectar = p.boton("", new View.OnClickListener() { @Override public void onClick(View v) { p.alternarEnlace(); } }); f.addView(conectar, -2, p.px(38));
        LinearLayout.LayoutParams m = new LinearLayout.LayoutParams(-1, -2); m.setMargins(p.px(6), p.px(6), p.px(6), p.px(4)); l.addView(f, m);
        interruptor(l, Vidrio.CABLE, AZUL, "Conectar al enchufarlo", "Por el cable, sin buscar en la red", "conectarCable", true, null);
        interruptor(l, Vidrio.RED, AZUL, "Conectar al abrir Lumo", "Apagado: siempre empieza sin conexión", "conectarSolo", false, null);
        fila(l, Vidrio.MANO, GRIS, "Cómo conectar por cable", "", null, 0, new View.OnClickListener() { @Override public void onClick(View v) { p.ayudaCable(); } });
        fila(l, Vidrio.EQUIPO, GRIS, app.cliente.emparejado() ? "Emparejar otro computador" : "Emparejar un computador", "", null, 0, new View.OnClickListener() { @Override public void onClick(View v) { p.emparejar(); } });
    }
    private void sincronia() {
        LinearLayout l = tarjeta("Sincronización");
        fila(l, Vidrio.SINCRONIZAR, VERDE, "Elegir qué sincronizar", "Artistas, álbumes y listas que siempre estarán aquí", null, 0, new View.OnClickListener() { @Override public void onClick(View v) { if (!app.enlace.enLinea()) { p.aviso("Conéctate a tu computador para elegir"); return; } p.cerrarAjustes(); p.elegir(true); } });
        interruptor(l, Vidrio.BAJAR, VERDE, "Sincronizar al conectar", "Baja solo lo nuevo de lo que elegiste", "sincronizarAlConectar", true, new Runnable() { @Override public void run() { app.sincronizarSeleccion(false); } });
        interruptor(l, Vidrio.BASURA, NARANJA, "Borrar también aquí", "Lo que borres en el computador sale del celular", "borrarConPc", true, new Runnable() { @Override public void run() { app.sincronizar(true); } });
        cambios = fila(l, Vidrio.TEXTO, GRIS, "Registro de cambios", " ", null, 0, new View.OnClickListener() { @Override public void onClick(View v) { p.verHistorial(); } });
    }
    private void sonido() {
        LinearLayout l = tarjeta("Sonido");
        sonido = fila(l, Vidrio.ECUALIZADOR, MORADO, "Ecualizador y envolvente", " ", null, 0, new View.OnClickListener() { @Override public void onClick(View v) { p.abrirMesa(); } });
        opciones(l, Vidrio.VOLUMEN, MORADO, "Calidad desde el computador", new String[]{"Original en casa o por cable, y liviana afuera", "Siempre el archivo original", "Siempre comprimida: gasta menos datos"}, new String[]{"Automática", "Original", "Liviana"}, app.calidad(), new Vidrio.Opciones.Cambio() { @Override public void a(int i) { app.ajustes.edit().putInt("calidad", i).apply(); if (Reproductor.yo != null) Reproductor.yo.prepararSiguiente(); } });
    }
    private void apariencia() {
        LinearLayout l = tarjeta("Apariencia");
        HorizontalScrollView h = new HorizontalScrollView(p); h.setHorizontalScrollBarEnabled(false); LinearLayout q = p.caja(false); q.setPadding(p.px(6), p.px(6), p.px(6), p.px(2)); h.addView(q);
        for (int i = 0; i < Tono.TODOS.length; i++) { final int k = i; Vidrio.Muestra m = new Vidrio.Muestra(p, Tono.TODOS[i], Tono.TODOS[i] == t); m.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { if (Tono.TODOS[k] != Tono.t) p.usarPiel(k); } }); q.addView(m, p.px(104), p.px(104)); }
        l.addView(h, -1, -2);
        opciones(l, Vidrio.BATERIA, VERDE, "Ahorro de batería", new String[]{"Las animaciones están siempre encendidas", "Apaga las animaciones cuando el celular ahorre batería", "Sin animaciones"}, new String[]{"Nunca", "Automático", "Siempre"}, app.modoAhorro(), new Vidrio.Opciones.Cambio() { @Override public void a(int i) { app.ajustes.edit().putInt("ahorro", i).apply(); p.aplicarAhorro(); } });
    }
    private void musica() {
        LinearLayout l = tarjeta("Música de este celular");
        musica = fila(l, Vidrio.CARPETA, NARANJA, "Buscar música otra vez", " ", null, 0, new View.OnClickListener() { @Override public void onClick(View v) { p.pedirLocales(); } });
        espacio = fila(l, Vidrio.BASURA, ROJO, "Borrar las descargas", " ", null, 0, new View.OnClickListener() { @Override public void onClick(View v) { p.borrarTodo(); } });
    }
    private void acerca() {
        LinearLayout l = tarjeta("Acerca de");
        String v = ""; try { v = p.getPackageManager().getPackageInfo(p.getPackageName(), 0).versionName; } catch (android.content.pm.PackageManager.NameNotFoundException | RuntimeException e) { /* sin ese dato */ }
        fila(l, Vidrio.NOTA, AZUL, "Lumo Móvil " + v, "Programa libre, con licencia de código abierto", null, 0, null);
        fila(l, Vidrio.TEXTO, GRIS, "Registro de errores", "Se queda en este celular", null, 0, new View.OnClickListener() { @Override public void onClick(View w) { p.verRegistro(); } });
    }

    /** Lo que cambia mientras la pantalla está abierta. */
    void refrescar() {
        int e = app.enlace.estado(); boolean hay = app.cliente.emparejado();
        luz.poner(e);
        equipo.setText(!hay ? "Sin computador" : app.cliente.nombre());
        equipoDetalle.setText(e == Enlace.CONECTADO ? "Conectado " + app.enlace.via() : e == Enlace.BUSCANDO ? "Buscando…" : hay ? "Modo sin conexión" : "Empareja uno para traer tu música");
        conectar.setText(e == Enlace.CONECTADO ? "Desconectar" : e == Enlace.BUSCANDO ? "Cancelar" : hay ? "Conectar" : "Emparejar"); conectar.setBackground(new Vidrio.Pildora(e == Enlace.SIN ? t.acento : Tono.mezcla(t.medio, t.bajo, 0.5f), p.d)); conectar.setPadding(p.px(14), 0, p.px(14), 0);
        Ecualizacion q = app.sonido.eq; int n = q.preajuste(); sonido.setText(!q.activo ? "Ecualizador apagado" : n < 0 ? "Personalizado" : Ecualizacion.NOMBRES[n]);
        Movimientos.Movimiento u = app.movimientos.ultimo(); cambios.setText(u == null ? "Lo que se borre o cambie queda anotado aquí" : u.titulo + " · " + Historial.dia(u.fecha));
        musica.setText(Locales.permitido(p) ? "Por si copiaste algo y todavía no aparece" : "Falta el permiso: solo se ve lo que baja Lumo");
        app.ejecutar(new Aplicacion.Tarea<String>() {
            @Override public String hacer() { int c = 0; for (Base.Descarga x : app.base.todas()) if (x.estado == Base.LISTA && !x.c.externa) c++; return c == 0 ? "No hay descargas" : Fonoteca.cuantas(c) + " · " + Principal.tamano(app.base.peso()) + ". Quedan " + Principal.tamano(Aplicacion.libre()) + " libres"; }
            @Override public void listo(String s) { espacio.setText(s); }
            @Override public void fallo(Throwable x) { espacio.setText(""); }
        });
    }
}
