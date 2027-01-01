// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.StatFs;
import android.text.Editable;
import android.text.InputType;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.InputMethodManager;
import android.widget.AbsListView;
import android.widget.AdapterView;
import android.widget.BaseAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import org.json.JSONArray;
import org.json.JSONObject;

public class Principal extends Activity implements Aplicacion.Oyente {
    private static final int ARTISTAS = 0, ALBUMES = 1, CANCIONES = 2, LISTAS = 3, DESCARGAS = 4, ARTISTA = 5, ALBUM = 6, LISTA = 7, COLA = 8;
    private static final String[] PESTANAS = {"Artistas", "Álbumes", "Canciones", "Listas", "Descargas"};

    /** Cada pantalla visitada recuerda sus datos para poder volver. */
    private static class Pantalla {
        int tipo; String titulo = "", artista = "", buscar = ""; long id, ejemplo;
        final List<Object> filas = new ArrayList<>(); // Fila o Cancion
        int total = -1, y; boolean cargando; String error;
        Pantalla(int t) { tipo = t; }
    }
    private static class Fila { String nombre, detalle; int cantidad, tipo; long id, ejemplo; }

    private final Aplicacion app = Aplicacion.yo;
    private final ArrayList<Pantalla> pila = new ArrayList<>();
    private LinearLayout raiz, cabecera, pestanas, mini;
    private FrameLayout centro;
    private TextView titulo, vacio, miniTitulo, miniDetalle;
    private EditText buscar;
    private Vidrio.Boton atras, miniPlay, bPlay, bAlea, bRep;
    private Vidrio.Caratula miniCara, cara;
    private Vidrio.Avance avance, miniAvance;
    private Vidrio.Pantalla led;
    private Visual visual, miniVisual;
    private Globo globo;
    private Vidrio.Cuerpo cuerpo, cuerpoCompleto;
    private android.content.BroadcastReceiver energia;
    private final Analizador analizador = new Analizador();
    private FrameLayout marcoVisual;
    private LinearLayout filaArriba, filaVisual, controles;
    private TextView nombreVisual;
    private boolean ampliado;
    private int barras; // apariencia normal de las barras del sistema
    private ListView lista;
    private LinearLayout acciones;
    private View completo, mesa;
    private Vidrio.Boton bMudo;
    private Mesa.Volumen volumen;
    private android.media.AudioManager audio;
    private final ArrayList<Cancion> externas = new ArrayList<>(); // esperan el permiso de Android para borrarse
    private Adaptador adaptador;
    private float d;
    private boolean visible;
    private long caraDe = -1;
    private final Runnable latido = new Runnable() { @Override public void run() { if (!visible) return; tiempo(); app.sincronizar(false); app.principal.postDelayed(this, app.enAhorro() ? 1000 : 500); } };
    private final Runnable busqueda = new Runnable() { @Override public void run() { Pantalla p = ver(); String t = buscar.getText().toString().trim(); if (!t.equals(p.buscar)) { p.buscar = t; recargar(); } } };

    private int px(float v) { return Math.round(v * d); }

    // ------------------------------------------------------------ construcción

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        d = getResources().getDisplayMetrics().density;
        Tono.t = Tono.TODOS[Math.max(0, Math.min(Tono.TODOS.length - 1, app.ajustes.getInt("piel", 0)))];
        audio = getSystemService(android.media.AudioManager.class); setVolumeControlStream(android.media.AudioManager.STREAM_MUSIC);
        if (pila.isEmpty()) pila.add(new Pantalla(app.cliente.emparejado() ? ARTISTAS : DESCARGAS));
        construir();
        if (Errores.huboCierre()) new AlertDialog.Builder(this).setTitle("Lumo se cerró de forma inesperada").setMessage("El detalle quedó guardado en este celular. ¿Quieres verlo?").setPositiveButton("Ver", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { verRegistro(); } }).setNegativeButton("Ahora no", null).show();
        else if (!app.cliente.emparejado()) emparejar();
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED && !app.ajustes.getBoolean("pidio", false)) { app.ajustes.edit().putBoolean("pidio", true).apply(); requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 1); }
    }
    @Override protected void onStart() {
        super.onStart(); visible = true; app.oyente = this;
        energia = new android.content.BroadcastReceiver() { @Override public void onReceive(android.content.Context c, Intent i) { aplicarAhorro(); } };
        registerReceiver(energia, new android.content.IntentFilter(android.os.PowerManager.ACTION_POWER_SAVE_MODE_CHANGED));
        Vidrio.quieto = app.enAhorro();
        app.sincronizar(true); ofrecerReemplazos(); ofrecerLocales();
        cambioReproduccion(); adaptador.notifyDataSetChanged(); app.principal.post(latido); if (completo != null) mostrarVisual(false);
    }
    @Override protected void onStop() { visible = false; if (energia != null) { unregisterReceiver(energia); energia = null; } if (miniVisual != null) miniVisual.setSuena(false); if (app.oyente == this) app.oyente = null; app.principal.removeCallbacks(latido); if (visual != null) visual.setSuena(false); analizador.cerrar(); super.onStop(); }

    private TextView texto(String s, float tam, int color, boolean negrita) {
        TextView t = new TextView(this); t.setText(s); t.setTextSize(TypedValue.COMPLEX_UNIT_SP, tam); t.setTextColor(color); if (negrita) t.setTypeface(Typeface.DEFAULT_BOLD); return t;
    }
    private TextView unaLinea(float tam, int color, boolean negrita) { TextView t = texto("", tam, color, negrita); t.setSingleLine(true); t.setEllipsize(TextUtils.TruncateAt.END); return t; }
    private LinearLayout caja(boolean vertical) { LinearLayout l = new LinearLayout(this); l.setOrientation(vertical ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL); if (!vertical) l.setGravity(Gravity.CENTER_VERTICAL); return l; }
    private Button boton(String s, View.OnClickListener c) {
        Button b = new Button(this); b.setText(s); b.setAllCaps(false); b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13); b.setTextColor(0xffffffff); b.setMinHeight(px(40)); b.setMinimumHeight(px(40)); b.setMinWidth(0); b.setMinimumWidth(0); b.setPadding(px(16), 0, px(16), 0); b.setStateListAnimator(null);
        b.setBackground(new Vidrio.Pildora(Tono.t.acento, d)); b.setOnClickListener(c); return b;
    }

    private void construir() {
        final Tono t = Tono.t;
        boolean claro = t.claro();
        getWindow().setStatusBarColor(t.alto); getWindow().setNavigationBarColor(t.bajo);
        barras = claro ? View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR : 0; getWindow().getDecorView().setSystemUiVisibility(barras); ampliado = false;
        completo = null; mesa = null; volumen = null; bMudo = null; visual = null; caraDe = -1; analizador.cerrar();
        FrameLayout marco = new FrameLayout(this);
        raiz = caja(true); cuerpo = new Vidrio.Cuerpo(d, px(52)); raiz.setBackground(cuerpo);
        raiz.addOnLayoutChangeListener(new View.OnLayoutChangeListener() { @Override public void onLayoutChange(View v, int a, int b, int c, int e, int f, int g, int h, int i) { ubicarCubierta(); } });
        cabecera = caja(false); cabecera.setPadding(px(6), px(4), px(6), px(4));
        atras = new Vidrio.Boton(this, Vidrio.ATRAS, false, "Volver"); atras.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { onBackPressed(); } });
        titulo = unaLinea(19, t.rotulo, true);
        Vidrio.Boton lupa = new Vidrio.Boton(this, Vidrio.BUSCAR, false, "Buscar"), menu = new Vidrio.Boton(this, Vidrio.MENU, false, "Más opciones");
        buscar = new EditText(this); buscar.setHint("Buscar"); buscar.setSingleLine(true); buscar.setTextColor(t.led); buscar.setHintTextColor(Tono.alfa(t.led, 130)); buscar.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15); buscar.setPadding(px(16), px(9), px(16), px(9)); buscar.setBackground(new Vidrio.Fondo(t.ledFondo, t.ledFondo, t.ledFondo, t.borde, px(20), false)); buscar.setVisibility(View.GONE); buscar.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_SEARCH | android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        buscar.addTextChangedListener(new TextWatcher() { @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) { } @Override public void onTextChanged(CharSequence s, int a, int b, int c) { } @Override public void afterTextChanged(Editable e) { app.principal.removeCallbacks(busqueda); if (buscar.getVisibility() == View.VISIBLE) app.principal.postDelayed(busqueda, 350); } });
        lupa.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { alternarBusqueda(); } });
        menu.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { menu(); } });
        cabecera.addView(atras, px(44), px(44)); cabecera.addView(titulo, new LinearLayout.LayoutParams(0, -2, 1)); cabecera.addView(buscar, new LinearLayout.LayoutParams(0, -2, 1)); cabecera.addView(lupa, px(44), px(44)); cabecera.addView(menu, px(44), px(44));
        raiz.addView(cabecera, -1, -2);

        HorizontalScrollView hs = new HorizontalScrollView(this); hs.setHorizontalScrollBarEnabled(false); pestanas = caja(false); pestanas.setPadding(px(8), px(2), px(8), px(6)); hs.addView(pestanas);
        for (int i = 0; i < PESTANAS.length; i++) {
            final int k = i;
            TextView p = texto(PESTANAS[i], 14, t.rotulo, true); p.setPadding(px(15), px(9), px(15), px(9)); p.setGravity(Gravity.CENTER); p.setClickable(true); p.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { pestana(k); } });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2); lp.rightMargin = px(4); pestanas.addView(p, lp);
        }
        raiz.addView(hs, -1, -2);

        LinearLayout panel = caja(true); panel.setBackground(new Vidrio.Hueco(d)); panel.setPadding(px(4), px(t.silueta == 0 ? 5 : 9), px(4), px(4));
        acciones = caja(false); acciones.setPadding(px(10), px(6), px(10), px(8)); panel.addView(acciones, -1, -2);
        centro = new FrameLayout(this);
        lista = new ListView(this); lista.setDivider(null); lista.setCacheColorHint(0); lista.setVerticalScrollBarEnabled(true); lista.setClipToPadding(false); lista.setPadding(0, 0, 0, px(8)); adaptador = new Adaptador(); lista.setAdapter(adaptador);
        lista.setOnItemClickListener(new AdapterView.OnItemClickListener() { @Override public void onItemClick(AdapterView<?> a, View v, int i, long id) { tocar(i); } });
        lista.setOnItemLongClickListener(new AdapterView.OnItemLongClickListener() { @Override public boolean onItemLongClick(AdapterView<?> a, View v, int i, long id) { return opciones(i); } });
        lista.setOnScrollListener(new AbsListView.OnScrollListener() { @Override public void onScrollStateChanged(AbsListView l, int e) { } @Override public void onScroll(AbsListView l, int p, int n, int total) { if (total > 0 && p + n >= total - 20) cargar(); } });
        vacio = texto("", 15, t.tenue, false); vacio.setGravity(Gravity.CENTER); vacio.setPadding(px(32), px(24), px(32), px(24));
        vacio.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { if (ver().error != null) { app.cliente.olvidarConexion(); recargar(); } else if (!app.cliente.emparejado()) emparejar(); } });
        centro.addView(lista, -1, -1); centro.addView(vacio, new FrameLayout.LayoutParams(-1, -1)); panel.addView(centro, new LinearLayout.LayoutParams(-1, 0, 1));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, 0, 1); lp.setMargins(px(6), 0, px(6), px(6)); raiz.addView(panel, lp);

        // Reproductor pequeño, siempre a la vista
        mini = caja(true); mini.setVisibility(View.GONE);
        miniAvance = new Vidrio.Avance(this, new Vidrio.Avance.Salto() { @Override public void a(float f) { saltar(f); } }); mini.addView(miniAvance, -1, px(26));
        LinearLayout f = caja(false); f.setPadding(px(10), 0, px(6), px(6)); miniCara = new Vidrio.Caratula(this, false); f.addView(miniCara, px(48), px(48));
        LinearLayout tx = caja(true); tx.setPadding(px(10), 0, px(6), 0); miniTitulo = unaLinea(15, t.rotulo, true); miniDetalle = unaLinea(12, Tono.alfa(t.rotulo, 190), false); tx.addView(miniTitulo); tx.addView(miniDetalle); f.addView(tx, new LinearLayout.LayoutParams(0, -2, 1));
        miniVisual = new Visual(this); miniVisual.setSencillo(); miniVisual.setTipo(MotorVisual.BARRAS); miniVisual.setFuente(analizador); miniVisual.setVisibility(View.GONE); miniVisual.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO); f.addView(miniVisual, px(58), px(34));
        miniPlay = new Vidrio.Boton(this, Vidrio.PLAY, true, "Reproducir"); miniPlay.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.orden(Principal.this, "alternar"); } }); f.addView(miniPlay, px(62), px(62));
        Vidrio.Boton sig = new Vidrio.Boton(this, Vidrio.SIGUIENTE, false, "Siguiente"); sig.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.orden(Principal.this, "siguiente"); } }); f.addView(sig, px(48), px(48));
        f.setClickable(true); f.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { abrirCompleto(); } });
        mini.addView(f, -1, -2); raiz.addView(mini, -1, -2);
        marco.addView(raiz, -1, -1);
        globo = new Globo(this); FrameLayout.LayoutParams lg = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL); lg.setMargins(px(24), 0, px(24), px(112)); marco.addView(globo, lg);
        setContentView(marco);
        mostrar();
    }

    /** La cubierta de abajo sube en curva alrededor del botón de reproducir, como en el computador. */
    private void ubicarCubierta() {
        if (mini.getVisibility() != View.VISIBLE || mini.getHeight() == 0) cuerpo.cubierta(0, 0, 0, 0, 0, 0);
        else { View f = (View) miniPlay.getParent(); float r = miniPlay.getWidth() * 0.4f; cuerpo.cubierta(mini.getTop() + miniAvance.getBottom() - px(4), f.getLeft() + miniPlay.getLeft() + miniPlay.getWidth() / 2f, mini.getTop() + f.getTop() + miniPlay.getTop() + miniPlay.getHeight() / 2f, r, px(26), px(64)); }
    }
    private void animarEntrada(boolean adelante) {
        if (Vidrio.quieto) return;
        centro.animate().cancel(); centro.setTranslationX(px(adelante ? 48 : -48)); centro.setAlpha(0.2f); centro.animate().translationX(0).alpha(1).setDuration(190).start();
    }

    // ------------------------------------------------------------ navegación

    private Pantalla ver() { return pila.get(pila.size() - 1); }
    private void pestana(int i) { app.principal.removeCallbacks(busqueda); pila.clear(); boolean d = ver1 <= i; ver1 = i; pila.add(new Pantalla(i)); buscar.setText(""); buscar.setVisibility(View.GONE); mostrar(); animarEntrada(d); }
    private int ver1;
    private void entrar(Pantalla p) { ver().y = lista.getFirstVisiblePosition(); esconderTeclado(); pila.add(p); mostrar(); animarEntrada(true); }
    @Override public void onBackPressed() {
        if (mesa != null) { cerrarMesa(); return; }
        if (ampliado) { ampliar(false); return; }
        if (completo != null) { cerrarCompleto(); return; }
        if (buscar.getVisibility() == View.VISIBLE && pila.size() == 1) { alternarBusqueda(); return; }
        if (pila.size() > 1) { pila.remove(pila.size() - 1); mostrar(); animarEntrada(false); return; }
        if (ver().tipo != ARTISTAS && app.cliente.emparejado()) { pestana(ARTISTAS); return; }
        moveTaskToBack(true);
    }
    private void alternarBusqueda() {
        boolean abrir = buscar.getVisibility() != View.VISIBLE;
        if (abrir && (ver().tipo > CANCIONES)) pestana(CANCIONES);
        buscar.setVisibility(abrir ? View.VISIBLE : View.GONE); titulo.setVisibility(abrir ? View.GONE : View.VISIBLE);
        if (abrir) { buscar.requestFocus(); getSystemService(InputMethodManager.class).showSoftInput(buscar, 0); }
        else { esconderTeclado(); buscar.setText(""); if (!ver().buscar.isEmpty()) { ver().buscar = ""; recargar(); } }
    }
    private void esconderTeclado() { getSystemService(InputMethodManager.class).hideSoftInputFromWindow(buscar.getWindowToken(), 0); }

    private void mostrar() {
        final Pantalla p = ver();
        Tono t = Tono.t;
        boolean dentro = p.tipo > DESCARGAS, busca = buscar.getVisibility() == View.VISIBLE && !dentro;
        atras.setVisibility(dentro ? View.VISIBLE : View.GONE);
        titulo.setPadding(dentro ? 0 : px(10), 0, 0, 0); titulo.setText(dentro ? p.titulo : "Lumo Móvil"); titulo.setVisibility(busca ? View.GONE : View.VISIBLE); if (dentro) buscar.setVisibility(View.GONE);
        ((View) pestanas.getParent()).setVisibility(dentro ? View.GONE : View.VISIBLE);
        for (int i = 0; i < pestanas.getChildCount(); i++) { TextView x = (TextView) pestanas.getChildAt(i); boolean a = i == p.tipo; x.setBackground(a ? new Vidrio.Pildora(t.acento, d) : null); x.setPadding(px(15), px(9), px(15), px(9)); x.setTextColor(a ? 0xffffffff : t.rotulo); }
        if (p.tipo == DESCARGAS || p.tipo == COLA) { p.total = -1; p.filas.clear(); }
        adaptador.notifyDataSetChanged();
        lista.setSelection(p.y);
        botones(p);
        if (p.total < 0 && p.error == null) cargar();
        estado(p);
    }
    private void recargar() { Pantalla p = ver(); p.filas.clear(); p.total = -1; p.error = null; p.y = 0; p.cargando = false; adaptador.notifyDataSetChanged(); cargar(); estado(p); }

    private void estado(Pantalla p) {
        if (p != ver()) return;
        String s = null;
        if (p.filas.isEmpty()) {
            if (p.error != null) s = p.error + "\n\nToca para volver a intentarlo";
            else if (p.tipo == DESCARGAS) s = "Aquí quedan las canciones que descargues. Suenan sin conexión.\n\nToca la flecha junto a una canción, un álbum o un artista." + (app.cliente.emparejado() ? "" : "\n\nToca aquí para emparejar tu computador");
            else if (!app.cliente.emparejado()) s = "Toca para emparejar tu computador";
            else if (p.cargando || p.total < 0) s = "Cargando…";
            else s = p.buscar.isEmpty() ? p.tipo == LISTAS ? "No has creado listas en el computador" : "No hay nada aquí todavía" : "Nada coincide con «" + p.buscar + "»";
        }
        vacio.setVisibility(s == null ? View.GONE : View.VISIBLE); if (s != null) vacio.setText(s);
    }

    private void botones(final Pantalla p) {
        acciones.removeAllViews();
        LinearLayout.LayoutParams m = new LinearLayout.LayoutParams(-2, px(40)); m.rightMargin = px(8);
        if (p.tipo == ARTISTA || p.tipo == ALBUM || p.tipo == LISTA) {
            acciones.addView(boton("Reproducir", new View.OnClickListener() { @Override public void onClick(View v) { todas(p, new Con() { @Override public void canciones(List<Cancion> l) { Reproductor.reproducir(Principal.this, l, 0); } }); } }), m);
            acciones.addView(boton(p.tipo == ARTISTA ? "Descargar todo" : p.tipo == ALBUM ? "Descargar el álbum" : "Descargar la lista", new View.OnClickListener() { @Override public void onClick(View v) { todas(p, new Con() { @Override public void canciones(List<Cancion> l) { confirmarDescarga(l); } }); } }), m);
        } else if (p.tipo == DESCARGAS) {
            Base b = app.base;
            if (b.contar(Base.LISTA) > 0) acciones.addView(boton("Reproducir todo", new View.OnClickListener() { @Override public void onClick(View v) { List<Cancion> l = new ArrayList<>(); for (Object o : p.filas) if (o instanceof Cancion && app.base.estado(((Cancion) o).id) == Base.LISTA) l.add((Cancion) o); if (!l.isEmpty()) Reproductor.reproducir(Principal.this, l, 0); } }), m);
            if (b.contar(Base.FALLIDA) > 0 || b.contar(Base.PENDIENTE) > 0 && Descargas.actual == 0) acciones.addView(boton("Continuar", new View.OnClickListener() { @Override public void onClick(View v) { app.base.reintentar(); Descargas.iniciar(Principal.this); } }), m);
            if (b.contar(Base.FALLIDA) + b.contar(Base.PENDIENTE) > 0) acciones.addView(boton("Cancelar pendientes", new View.OnClickListener() { @Override public void onClick(View v) { app.base.quitarPendientes(); cambioDescargas(); } }), m);
        }
        else if (p.tipo == COLA && !Reproductor.cola.isEmpty()) {
            acciones.addView(boton("Vaciar la cola", new View.OnClickListener() { @Override public void onClick(View v) { new AlertDialog.Builder(Principal.this).setTitle("Vaciar la cola").setMessage("La música se detiene. Las canciones no se borran.").setPositiveButton("Vaciar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { Reproductor.vaciar(); app.guardarCola(); onBackPressed(); } }).setNegativeButton("Cancelar", null).show(); } }), m);
            acciones.addView(boton("Descargar la cola", new View.OnClickListener() { @Override public void onClick(View v) { confirmarDescarga(new ArrayList<>(Reproductor.cola)); } }), m);
        }
        acciones.setVisibility(acciones.getChildCount() == 0 ? View.GONE : View.VISIBLE);
    }

    // ------------------------------------------------------------ datos

    private static String filtro(Pantalla p) {
        switch (p.tipo) {
            case ARTISTA: return "artista=" + Cliente.codificar(p.artista);
            case ALBUM: return "album=" + Cliente.codificar(p.titulo) + "&artista=" + Cliente.codificar(p.artista);
            case LISTA: return "lista=" + p.id;
            default: return "buscar=" + Cliente.codificar(p.buscar);
        }
    }
    private void cargar() {
        final Pantalla p = ver();
        if (p.tipo == COLA) { if (p.total >= 0) return; p.filas.clear(); p.filas.addAll(Reproductor.cola); p.total = p.filas.size(); adaptador.notifyDataSetChanged(); estado(p); return; }
        if (p.tipo == DESCARGAS) {
            if (p.total >= 0 || p.cargando) return;
            p.cargando = true;
            app.ejecutar(new Aplicacion.Tarea<List<Base.Descarga>>() {
                @Override public List<Base.Descarga> hacer() { return app.base.todas(); }
                @Override public void listo(List<Base.Descarga> l) { p.cargando = false; p.filas.clear(); for (Base.Descarga x : l) p.filas.add(x.c); p.total = l.size(); if (p == ver()) { adaptador.notifyDataSetChanged(); botones(p); estado(p); } }
                @Override public void fallo(Throwable e) { p.cargando = false; p.error = Errores.explicar(e); estado(p); }
            });
            return;
        }
        if (p.cargando || p.error != null || p.total >= 0 && p.filas.size() >= p.total || !app.cliente.emparejado()) { estado(p); return; }
        p.cargando = true;
        final String q = p.buscar; final int desde = p.filas.size();
        app.ejecutar(new Aplicacion.Tarea<JSONObject>() {
            @Override public JSONObject hacer() throws Exception {
                String base = p.tipo == ARTISTAS ? "/api/artistas?" : p.tipo == ALBUMES ? "/api/albumes?" : p.tipo == LISTAS ? "/api/listas?" : "/api/canciones?";
                return app.cliente.consultar(base + filtro(p) + "&cuantos=200&desde=" + desde);
            }
            @Override public void listo(JSONObject o) {
                if (!q.equals(p.buscar) || desde != p.filas.size()) return; // respuesta de una búsqueda anterior
                p.cargando = false;
                p.total = o.optInt("total");
                JSONArray a = o.optJSONArray(p.tipo == ARTISTAS ? "artistas" : p.tipo == ALBUMES ? "albumes" : p.tipo == LISTAS ? "listas" : "canciones");
                int n = a == null ? 0 : a.length();
                if (n == 0) p.total = p.filas.size();
                for (int i = 0; i < n; i++) {
                    JSONObject x = a.optJSONObject(i);
                    if (p.tipo == ARTISTAS || p.tipo == ALBUMES || p.tipo == LISTAS) { Fila f = new Fila(); f.nombre = x.optString("nombre"); f.detalle = x.optString("detalle"); f.cantidad = x.optInt("cantidad"); f.ejemplo = x.optLong("ejemplo"); f.id = x.optLong("id"); f.tipo = p.tipo; p.filas.add(f); }
                    else p.filas.add(Cancion.de(x));
                }
                if (p == ver()) { adaptador.notifyDataSetChanged(); if (desde == 0 && p.y > 0) lista.setSelection(p.y); }
                estado(p);
            }
            @Override public void fallo(Throwable e) { if (!q.equals(p.buscar)) return; p.cargando = false; if (p.filas.isEmpty()) p.error = Errores.explicar(e); else { p.total = p.filas.size(); aviso(Errores.explicar(e)); } estado(p); if (e instanceof ErrorRed && ((ErrorRed) e).codigo == 401) emparejar(); }
        });
    }

    private interface Con { void canciones(List<Cancion> l); }
    private void todas(final Pantalla p, final Con c) {
        if (p.total >= 0 && p.filas.size() >= p.total) { List<Cancion> l = new ArrayList<>(); for (Object o : p.filas) if (o instanceof Cancion) l.add((Cancion) o); if (!l.isEmpty()) c.canciones(l); return; }
        app.ejecutar(new Aplicacion.Tarea<List<Cancion>>() {
            @Override public List<Cancion> hacer() throws Exception { return app.cliente.canciones(filtro(p)); }
            @Override public void listo(List<Cancion> l) { if (l.isEmpty()) aviso("No hay canciones"); else c.canciones(l); }
            @Override public void fallo(Throwable e) { aviso(Errores.explicar(e)); }
        });
    }
    private Pantalla pantallaDe(Fila f) {
        Pantalla p = new Pantalla(f.tipo == ARTISTAS ? ARTISTA : f.tipo == ALBUMES ? ALBUM : LISTA);
        p.titulo = f.nombre; p.artista = f.tipo == ALBUMES ? f.detalle : f.nombre; p.id = f.id; p.ejemplo = f.ejemplo; return p;
    }

    private void tocar(int i) {
        Pantalla p = ver();
        if (i < 0 || i >= p.filas.size()) return;
        Object o = p.filas.get(i);
        if (o instanceof Fila) { entrar(pantallaDe((Fila) o)); return; }
        if (p.tipo == COLA) { if (Reproductor.yo != null) Reproductor.yo.irA(i); else { Reproductor.indice = i; Reproductor.retomar = 0; Reproductor.orden(this, "sonar"); } return; }
        if (p.tipo == DESCARGAS && app.base.estado(((Cancion) o).id) != Base.LISTA) { aviso("Todavía no se ha descargado"); return; }
        List<Cancion> l = new ArrayList<>(); int k = 0;
        for (int j = 0; j < p.filas.size(); j++) { Cancion c = (Cancion) p.filas.get(j); if (p.tipo == DESCARGAS && app.base.estado(c.id) != Base.LISTA) continue; if (j == i) k = l.size(); l.add(c); }
        Reproductor.reproducir(this, l, k);
    }
    private boolean opciones(final int i) {
        final Pantalla p = ver();
        if (i < 0 || i >= p.filas.size()) return false;
        final Object o = p.filas.get(i);
        final boolean cancion = o instanceof Cancion;
        final List<String> n = new ArrayList<>(); final List<Runnable> r = new ArrayList<>();
        final Con[] que = new Con[1];
        final Runnable con = new Runnable() { @Override public void run() { if (cancion) que[0].canciones(Collections.singletonList((Cancion) o)); else todas(pantallaDe((Fila) o), que[0]); } };
        n.add("Reproducir"); r.add(new Runnable() { @Override public void run() { if (cancion) tocar(i); else { que[0] = new Con() { @Override public void canciones(List<Cancion> l) { Reproductor.reproducir(Principal.this, l, 0); } }; con.run(); } } });
        if (p.tipo != COLA) {
            n.add("Reproducir a continuación"); r.add(new Runnable() { @Override public void run() { que[0] = new Con() { @Override public void canciones(List<Cancion> l) { Reproductor.agregar(l, true); aviso("Sonará a continuación"); } }; con.run(); } });
            n.add("Agregar a la cola"); r.add(new Runnable() { @Override public void run() { que[0] = new Con() { @Override public void canciones(List<Cancion> l) { Reproductor.agregar(l, false); aviso(l.size() == 1 ? "Agregada a la cola" : l.size() + " canciones agregadas a la cola"); } }; con.run(); } });
        } else {
            if (i > 0) { n.add("Subir"); r.add(new Runnable() { @Override public void run() { moverEnCola(i, i - 1); } }); }
            if (i < Reproductor.cola.size() - 1) { n.add("Bajar"); r.add(new Runnable() { @Override public void run() { moverEnCola(i, i + 1); } }); }
            if (i != Reproductor.indice) { n.add("Reproducir a continuación"); r.add(new Runnable() { @Override public void run() { moverEnCola(i, i < Reproductor.indice ? Reproductor.indice : Reproductor.indice + 1); } }); }
            n.add("Quitar de la cola"); r.add(new Runnable() { @Override public void run() { if (i == Reproductor.indice) { aviso("Es la que está sonando"); return; } if (i < Reproductor.cola.size()) { Reproductor.cola.remove(i); if (i < Reproductor.indice) Reproductor.indice--; if (Reproductor.yo != null) Reproductor.yo.prepararSiguiente(); app.guardarCola(); p.total = -1; cargar(); } } }); }
        int e = cancion ? app.base.estado(((Cancion) o).id) : -1;
        if (e == Base.LISTA || p.tipo == DESCARGAS) { n.add("Borrar del celular"); r.add(new Runnable() { @Override public void run() { Cancion g = app.base.guardada(((Cancion) o).id); if (g != null && g.externa) borrarExternas(Collections.singletonList(g)); else Descargas.borrar(Principal.this, (Cancion) o); } }); }
        else { n.add("Descargar"); r.add(new Runnable() { @Override public void run() { que[0] = new Con() { @Override public void canciones(List<Cancion> l) { confirmarDescarga(l); } }; con.run(); } }); }
        new AlertDialog.Builder(this).setTitle(cancion ? ((Cancion) o).titulo : ((Fila) o).nombre).setItems(n.toArray(new String[0]), new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int k) { r.get(k).run(); } }).show();
        return true;
    }

    private void moverEnCola(int de, int a) {
        List<Cancion> q = Reproductor.cola;
        if (de < 0 || a < 0 || de >= q.size() || a >= q.size()) return;
        Cancion suena = Reproductor.actual(); q.add(a, q.remove(de));
        for (int k = 0; k < q.size(); k++) if (q.get(k) == suena) { Reproductor.indice = k; break; }
        if (Reproductor.yo != null) Reproductor.yo.prepararSiguiente();
        app.guardarCola(); ver().total = -1; cargar();
    }

    // ------------------------------------------------------------ música que ya estaba en el celular

    private void ofrecerLocales() {
        if (!app.cliente.emparejado() || app.ajustes.getBoolean("pidioMusica", false) || Locales.permitido(this)) return;
        app.ajustes.edit().putBoolean("pidioMusica", true).apply(); pedirLocales();
    }
    private void pedirLocales() {
        if (!app.cliente.emparejado()) { emparejar(); return; }
        if (Locales.permitido(this)) { app.buscarLocales(true); return; }
        final boolean cerrado = app.ajustes.getBoolean("negoMusica", false) && !shouldShowRequestPermissionRationale(Locales.PERMISO);
        new AlertDialog.Builder(this).setTitle("¿Ya copiaste música a este celular?").setMessage("Lumo puede revisar la música guardada aquí, por ejemplo la que pasaste por cable, y marcar como descargadas las canciones que también están en tu computador. Así no las bajas dos veces y suenan sin conexión." + (cerrado ? "\n\nEl permiso está negado. Actívalo en Permisos, dentro de los ajustes de la aplicación." : "\n\nAndroid te pedirá permiso para leer la música."))
            .setPositiveButton(cerrado ? "Abrir los ajustes" : "Revisar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { if (cerrado) abrirAjustes(); else requestPermissions(new String[]{Locales.PERMISO}, 3); } }).setNegativeButton("Ahora no", null).show();
    }
    private void abrirAjustes() { try { startActivity(new Intent(android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS, android.net.Uri.fromParts("package", getPackageName(), null))); } catch (RuntimeException e) { Errores.anotar("Abrir ajustes", e); } }

    /** Android no deja que una aplicación borre archivos que no creó sin que el dueño lo confirme. */
    @Override public void borrarExternas(List<Cancion> l) {
        for (Cancion c : l) { boolean esta = false; for (Cancion e : externas) esta |= e.id == c.id; if (!esta) externas.add(c); }
        if (externas.isEmpty() || isFinishing()) return;
        final int n = externas.size();
        new AlertDialog.Builder(this).setTitle(n == 1 ? "Borrar «" + externas.get(0).titulo + "»" : "Borrar " + n + " canciones del celular").setMessage((n == 1 ? "Esta canción la copiaste tú al celular" : "Estas canciones las copiaste tú al celular") + ", así que Android te pedirá confirmar. El computador no se toca.").setPositiveButton("Continuar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { pedirBorrado(); } })
            .setNegativeButton("Conservar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { externas.clear(); } }).setCancelable(false).show();
    }
    private void pedirBorrado() {
        if (externas.isEmpty()) return;
        try {
            if (Build.VERSION.SDK_INT >= 30) {
                List<android.net.Uri> u = new ArrayList<>(); for (Cancion c : externas) u.add(android.net.Uri.parse(c.uri));
                startIntentSenderForResult(android.provider.MediaStore.createDeleteRequest(getContentResolver(), u).getIntentSender(), 7, null, 0, 0, 0);
                return;
            }
            // Android 10 lo pregunta archivo por archivo.
            while (!externas.isEmpty()) {
                Cancion c = externas.get(0);
                try { getContentResolver().delete(android.net.Uri.parse(c.uri), null, null); app.base.quitar(c.id); externas.remove(0); }
                catch (android.app.RecoverableSecurityException e) { startIntentSenderForResult(e.getUserAction().getActionIntent().getIntentSender(), 7, null, 0, 0, 0); return; }
            }
        } catch (android.content.IntentSender.SendIntentException | RuntimeException e) { Errores.anotar("Borrar música del celular", e); externas.clear(); aviso("Android no permitió borrar esa música"); }
        app.avisar(1, null);
    }
    @Override protected void onActivityResult(int que, int r, Intent i) {
        super.onActivityResult(que, r, i);
        if (que != 7) return;
        if (r != RESULT_OK) { externas.clear(); aviso("No se borró nada más"); return; }
        if (Build.VERSION.SDK_INT < 30) { pedirBorrado(); return; }
        int n = externas.size(); for (Cancion c : externas) app.base.quitar(c.id); externas.clear();
        aviso(n == 1 ? "Canción borrada del celular" : n + " canciones borradas del celular"); app.avisar(1, null);
    }

    private void confirmarDescarga(final List<Cancion> l) {
        final List<Cancion> faltan = new ArrayList<>(); long peso = 0; int aqui = 0;
        for (Cancion c : l) { int e = app.base.estado(c.id); if (e == Base.LISTA) aqui++; if (e == -1 || e == Base.FALLIDA) { faltan.add(c); peso += c.tamano; } }
        if (faltan.isEmpty()) { aviso(aqui == l.size() ? l.size() == 1 ? "Ya está en este celular" : "Las " + aqui + " canciones ya están en este celular" : "Ya está todo descargado o en espera"); return; }
        long libre = new StatFs(Environment.getExternalStorageDirectory().getPath()).getAvailableBytes();
        if (peso > libre - 200L * 1024 * 1024) { new AlertDialog.Builder(this).setTitle("No hay espacio suficiente").setMessage("Se necesitan cerca de " + tamano(peso) + " y el celular tiene " + tamano(libre) + " libres.").setPositiveButton("Entendido", null).show(); return; }
        final Runnable ya = new Runnable() { @Override public void run() {
            app.ejecutar(new Aplicacion.Tarea<Integer>() {
                @Override public Integer hacer() { return app.base.encolar(faltan); }
                @Override public void listo(Integer n) { aviso(n == 1 ? "Descargando" : "Descargando " + n + " canciones"); Descargas.iniciar(Principal.this); cambioDescargas(); }
                @Override public void fallo(Throwable e) { aviso(Errores.explicar(e)); }
            });
        } };
        if (faltan.size() == 1) ya.run();
        else new AlertDialog.Builder(this).setTitle("Descargar " + faltan.size() + " canciones").setMessage((aqui > 0 ? aqui == 1 ? "Una ya está en el celular y no se baja de nuevo. " : aqui + " ya están en el celular y no se bajan de nuevo. " : "") + "Ocuparán cerca de " + tamano(peso) + " en Music/Lumo." + (app.cliente.remota() ? "\n\nEstás conectado desde fuera de la casa: puede gastar datos móviles." : "")).setPositiveButton("Descargar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { ya.run(); } }).setNegativeButton("Cancelar", null).show();
    }
    private static String tamano(long b) { return b >= 1L << 30 ? String.format(java.util.Locale.getDefault(), "%.1f gigabytes", b / 1073741824.0) : Math.max(1, b >> 20) + " megabytes"; }

    // ------------------------------------------------------------ filas

    private class Adaptador extends BaseAdapter {
        @Override public int getCount() { return ver().filas.size(); }
        @Override public Object getItem(int i) { return ver().filas.get(i); }
        @Override public long getItemId(int i) { return i; }
        @Override public View getView(final int i, View v, ViewGroup g) {
            final Celda c;
            if (v == null || !(v.getTag() instanceof Celda)) c = new Celda(); else c = (Celda) v.getTag();
            final Object o = getItem(i); final Tono t = Tono.t;
            long ejemplo;
            if (o instanceof Cancion) {
                final Cancion x = (Cancion) o; ejemplo = x.id;
                boolean suena = Reproductor.actual() != null && Reproductor.actual().id == x.id;
                int e = app.base.estado(x.id);
                c.a.setText(x.titulo); c.a.setTextColor(suena ? t.marca : t.texto);
                c.b.setText(x.artista + " · " + (ver().tipo == ALBUM ? Cancion.tiempo(x.duracion) : x.album) + (ver().tipo == DESCARGAS && x.externa ? " · copiada por ti" : ""));
                c.m.setVisibility(ver().tipo == COLA ? View.GONE : View.VISIBLE); c.m.poner(e, x.id == Descargas.actual ? Descargas.porcentaje : 0);
                c.m.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View w) { int e = app.base.estado(x.id); if (e == -1 || e == Base.FALLIDA) confirmarDescarga(Collections.singletonList(x)); else opciones(i); } });
            } else {
                final Fila x = (Fila) o; ejemplo = x.ejemplo;
                c.a.setText(x.nombre); c.a.setTextColor(t.texto); int n = x.tipo == ARTISTAS ? app.base.cuantas(x.nombre, "") : x.tipo == ALBUMES ? app.base.cuantas(x.detalle, x.nombre) : 0; boolean todo = n > 0 && n >= x.cantidad;
                c.b.setText(x.detalle + (todo ? " · en este celular" : n > 0 ? " · " + n + " de " + x.cantidad + " en este celular" : ""));
                c.m.setVisibility(View.VISIBLE); c.m.poner(todo ? Base.LISTA : -1, 0);
                c.m.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View w) { todas(pantallaDe(x), new Con() { @Override public void canciones(List<Cancion> l) { confirmarDescarga(l); } }); } });
            }
            final long id = ejemplo; c.de = id; Bitmap b = app.caratulas.ya(id); c.i.poner(b);
            if (b == null) app.caratulas.pedir(id, new Caratulas.Entrega() { @Override public void lista(long k, Bitmap n) { if (c.de == k) c.i.poner(n); } });
            return c.v;
        }
    }
    private class Celda {
        final LinearLayout v = caja(false); final Vidrio.Caratula i = new Vidrio.Caratula(Principal.this, false); final TextView a = unaLinea(15, Tono.t.texto, true), b = unaLinea(12.5f, Tono.t.tenue, false); final Vidrio.Marca m = new Vidrio.Marca(Principal.this); long de;
        Celda() {
            v.setPadding(px(10), px(5), px(2), px(5)); v.setMinimumHeight(px(58)); v.addView(i, px(46), px(46));
            LinearLayout t = caja(true); t.setPadding(px(12), 0, px(4), 0); t.addView(a); t.addView(b); v.addView(t, new LinearLayout.LayoutParams(0, -2, 1));
            m.setFocusable(false); v.addView(m, px(48), px(48)); v.setTag(this);
            v.setDescendantFocusability(ViewGroup.FOCUS_BLOCK_DESCENDANTS); // para que la fila siga recibiendo los toques
        }
    }

    // ------------------------------------------------------------ reproductor a pantalla completa

    private void abrirCompleto() {
        if (Reproductor.actual() == null || completo != null) return;
        final Tono t = Tono.t;
        boolean ancho = getResources().getConfiguration().screenWidthDp > getResources().getConfiguration().screenHeightDp;
        LinearLayout l = caja(true); cuerpoCompleto = new Vidrio.Cuerpo(d, px(52)); l.setBackground(cuerpoCompleto); l.setClickable(true); l.setPadding(px(14), px(6), px(14), px(8));
        LinearLayout c = caja(false); Vidrio.Boton b = new Vidrio.Boton(this, Vidrio.CERRAR, false, "Cerrar"), q = new Vidrio.Boton(this, Vidrio.COLA, false, "Ver la cola");
        b.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { cerrarCompleto(); } });
        q.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { cerrarCompleto(); if (ver().tipo != COLA) { Pantalla p = new Pantalla(COLA); p.titulo = "Cola de reproducción"; p.y = Math.max(0, Reproductor.indice - 2); entrar(p); } } });
        TextView tt = texto("En curso", 16, t.rotulo, true); tt.setGravity(Gravity.CENTER); c.addView(b, px(46), px(46)); c.addView(tt, new LinearLayout.LayoutParams(0, -2, 1)); c.addView(q, px(46), px(46)); l.addView(c, -1, -2);
        LinearLayout cuerpo2 = caja(!ancho), con = caja(true), izq = caja(true); filaArriba = c; controles = con; cara = new Vidrio.Caratula(this, true); caraDe = -1;
        LinearLayout.LayoutParams lc = ancho ? new LinearLayout.LayoutParams(0, -1, 1) : new LinearLayout.LayoutParams(-1, 0, 1); cuerpo2.addView(izq, lc);
        visual = new Visual(this); visual.setFuente(analizador); marcoVisual = new FrameLayout(this); marcoVisual.addView(visual, -1, -1); FrameLayout.LayoutParams lx = new FrameLayout.LayoutParams(-1, -1); marcoVisual.addView(cara, lx); marcoVisual.setClickable(true); marcoVisual.setContentDescription("Visualización. Toca para ampliar; desliza para cambiar");
        LinearLayout.LayoutParams lm = new LinearLayout.LayoutParams(-1, 0, 1); lm.setMargins(px(4), px(8), px(4), px(2)); izq.addView(marcoVisual, lm);
        marcoVisual.setOnTouchListener(new View.OnTouchListener() {
            private float x, y;
            @Override public boolean onTouch(View v, android.view.MotionEvent e) {
                if (e.getActionMasked() == android.view.MotionEvent.ACTION_DOWN) { x = e.getX(); y = e.getY(); }
                else if (e.getActionMasked() == android.view.MotionEvent.ACTION_UP) {
                    float dx = e.getX() - x, dy = e.getY() - y;
                    if (Math.abs(dx) > px(56) && Math.abs(dx) > Math.abs(dy)) cambiarVisual(dx < 0 ? 1 : -1); else if (Math.hypot(dx, dy) < px(14)) { v.performClick(); ampliar(!ampliado); }
                }
                return true;
            }
        });
        filaVisual = caja(false); nombreVisual = texto("", 13, t.rotulo, true); nombreVisual.setGravity(Gravity.CENTER); nombreVisual.setPadding(0, px(10), 0, px(10)); nombreVisual.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { cambiarVisual(0); } });
        Vidrio.Boton va = new Vidrio.Boton(this, Vidrio.ATRAS, false, "Visualización anterior"), vs = new Vidrio.Boton(this, Vidrio.ADELANTE, false, "Visualización siguiente"), vg = new Vidrio.Boton(this, Vidrio.AMPLIAR, false, "Pantalla completa");
        va.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { cambiarVisual(-1); } }); vs.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { cambiarVisual(1); } }); vg.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { ampliar(true); } });
        filaVisual.addView(new View(this), px(42), px(42)); filaVisual.addView(va, px(42), px(42)); filaVisual.addView(nombreVisual, new LinearLayout.LayoutParams(0, -2, 1)); filaVisual.addView(vs, px(42), px(42)); filaVisual.addView(vg, px(42), px(42)); izq.addView(filaVisual, -1, -2);
        led = new Vidrio.Pantalla(this); con.addView(led, -1, px(ancho ? 92 : 104));
        avance = new Vidrio.Avance(this, new Vidrio.Avance.Salto() { @Override public void a(float f) { saltar(f); } }); con.addView(avance, -1, px(ancho ? 40 : 48));
        LinearLayout k = caja(false); k.setGravity(Gravity.CENTER);
        bAlea = new Vidrio.Boton(this, Vidrio.ALEATORIO, false, "Orden aleatorio"); bRep = new Vidrio.Boton(this, Vidrio.REPETIR, false, "Repetir"); bPlay = new Vidrio.Boton(this, Vidrio.PLAY, true, "Reproducir");
        Vidrio.Boton an = new Vidrio.Boton(this, Vidrio.ANTERIOR, true, "Anterior"), si = new Vidrio.Boton(this, Vidrio.SIGUIENTE, true, "Siguiente");
        bAlea.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.setAleatorio(!Reproductor.aleatorio); aviso(Reproductor.aleatorio ? "Orden aleatorio activado" : "Orden aleatorio desactivado"); } });
        bRep.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.repetir = (Reproductor.repetir + 1) % 3; if (Reproductor.yo != null) Reproductor.yo.prepararSiguiente(); aviso(Reproductor.repetir == Reproductor.UNA ? "Repetir una canción" : Reproductor.repetir == Reproductor.TODO ? "Repetir toda la cola" : "Sin repetición"); cambioReproduccion(); } });
        bPlay.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.orden(Principal.this, "alternar"); } });
        an.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.orden(Principal.this, "anterior"); } });
        si.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.orden(Principal.this, "siguiente"); } });
        k.addView(bAlea, px(50), px(50)); k.addView(an, px(68), px(68)); k.addView(bPlay, px(ancho ? 76 : 100), px(ancho ? 76 : 100)); k.addView(si, px(68), px(68)); k.addView(bRep, px(50), px(50)); con.addView(k, -1, -2);
        // Detener, volumen y ecualizador, como en la cubierta del computador
        LinearLayout z = caja(false); z.setPadding(px(4), 0, px(4), 0);
        Vidrio.Boton al = new Vidrio.Boton(this, Vidrio.DETENER, false, "Detener"), ec = new Vidrio.Boton(this, Vidrio.ECUALIZADOR, false, "Sonido y ecualizador"); ec.poner(Vidrio.ECUALIZADOR, app.sonido.eq.activo, null);
        al.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { Reproductor.orden(Principal.this, "detener"); } });
        ec.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { abrirMesa(); } });
        bMudo = new Vidrio.Boton(this, Vidrio.VOLUMEN, false, "Silenciar"); bMudo.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { try { audio.adjustStreamVolume(android.media.AudioManager.STREAM_MUSIC, android.media.AudioManager.ADJUST_TOGGLE_MUTE, 0); } catch (RuntimeException e) { Errores.anotar("Silenciar", e); } verVolumen(); } });
        volumen = new Mesa.Volumen(this, new Mesa.Cambio() { @Override public void a(float f, boolean fin) { try { int m = audio.getStreamMaxVolume(android.media.AudioManager.STREAM_MUSIC), n = Math.round(f * m); if (n != audio.getStreamVolume(android.media.AudioManager.STREAM_MUSIC)) audio.setStreamVolume(android.media.AudioManager.STREAM_MUSIC, n, 0); } catch (RuntimeException e) { Errores.anotar("Volumen", e); } if (fin) verVolumen(); } }, "Volumen");
        z.addView(al, px(46), px(46)); z.addView(bMudo, px(46), px(46)); z.addView(volumen, new LinearLayout.LayoutParams(0, px(46), 1)); z.addView(ec, px(46), px(46)); con.addView(z, -1, -2); verVolumen();
        cuerpo2.addView(con, ancho ? new LinearLayout.LayoutParams(0, -2, 1) : new LinearLayout.LayoutParams(-1, -2)); l.addView(cuerpo2, new LinearLayout.LayoutParams(-1, 0, 1));
        final LinearLayout fondo = l, mandos = k, abajo = con, todo = cuerpo2; final boolean acostado = ancho;
        l.addOnLayoutChangeListener(new View.OnLayoutChangeListener() { @Override public void onLayoutChange(View v, int a, int b, int c, int e, int f, int g, int h, int i) {
            if (ampliado || avance == null || cuerpoCompleto == null) return;
            if (acostado) { cuerpoCompleto.cubierta(0, 0, 0, 0, 0, 0); return; }
            float y = todo.getTop() + abajo.getTop(), x = todo.getLeft() + abajo.getLeft() + mandos.getLeft() + bPlay.getLeft() + bPlay.getWidth() / 2f;
            cuerpoCompleto.cubierta(y + avance.getTop() + avance.getHeight() / 2f + px(13), x, y + mandos.getTop() + bPlay.getTop() + bPlay.getHeight() / 2f, bPlay.getWidth() * 0.4f, px(44), Math.min(fondo.getWidth() * 0.44f, px(150)));
        } });
        completo = l; ((ViewGroup) raiz.getParent()).addView(l, -1, -1); globo.bringToFront();
        if (!Vidrio.quieto) { l.setTranslationY(getResources().getDisplayMetrics().heightPixels); l.animate().translationY(0).setDuration(260).start(); }
        mostrarVisual(false);
        cambioReproduccion();
    }
    private void cerrarCompleto() {
        final View v = completo; if (v == null) return;
        if (ampliado) ampliar(false);
        analizador.cerrar(); visual = null; marcoVisual = null; filaArriba = filaVisual = controles = null; nombreVisual = null;
        completo = null; led = null; avance = null; volumen = null; bMudo = null; cara = null; bPlay = bAlea = bRep = null; cuerpoCompleto = null; cambioReproduccion();
        if (Vidrio.quieto) { ((ViewGroup) v.getParent()).removeView(v); return; }
        v.animate().translationY(v.getHeight()).setDuration(200).withEndAction(new Runnable() { @Override public void run() { ViewGroup g = (ViewGroup) v.getParent(); if (g != null) g.removeView(v); } }).start();
    }
    private void verVolumen() {
        if (volumen == null) return;
        try {
            int n = audio.getStreamVolume(android.media.AudioManager.STREAM_MUSIC), m = Math.max(1, audio.getStreamMaxVolume(android.media.AudioManager.STREAM_MUSIC)); boolean mudo = n == 0 || audio.isStreamMute(android.media.AudioManager.STREAM_MUSIC);
            volumen.poner(mudo ? 0 : (float) n / m); bMudo.poner(mudo ? Vidrio.MUDO : Vidrio.VOLUMEN, mudo, mudo ? "Volver a oír" : "Silenciar");
        } catch (RuntimeException e) { Errores.anotar("Volumen", e); }
    }

    // ------------------------------------------------------------ sonido: ecualizador y envolvente

    private void abrirMesa() {
        if (mesa != null) return;
        final Tono t = Tono.t; final Ecualizacion e = app.sonido.eq; final boolean ancho = getResources().getConfiguration().screenWidthDp > getResources().getConfiguration().screenHeightDp;
        LinearLayout l = caja(true); l.setBackground(new Vidrio.Cuerpo(d, px(52))); l.setClickable(true); l.setPadding(px(14), px(6), px(14), px(12));
        LinearLayout c = caja(false); Vidrio.Boton b = new Vidrio.Boton(this, Vidrio.ATRAS, false, "Volver"); b.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { cerrarMesa(); } });
        TextView tt = texto("Sonido", 16, t.rotulo, true); tt.setGravity(Gravity.CENTER); c.addView(b, px(46), px(46)); c.addView(tt, new LinearLayout.LayoutParams(0, -2, 1)); c.addView(new View(this), px(46), px(46)); l.addView(c, -1, -2);
        final Mesa.Curva curva = new Mesa.Curva(this, e); final Mesa.Banda[] bandas = new Mesa.Banda[Ecualizacion.BANDAS + 1]; final Button[] bs = new Button[2];
        final Runnable ver = new Runnable() { @Override public void run() {
            int p = e.preajuste(); bs[0].setText(e.activo ? "Ecualizador activado" : "Ecualizador apagado"); bs[0].setBackground(new Vidrio.Pildora(e.activo ? t.acento : Tono.mezcla(t.medio, t.bajo, 0.5f), d)); bs[0].setPadding(px(16), 0, px(16), 0);
            bs[1].setText(p < 0 ? "Personalizado" : Ecualizacion.NOMBRES[p]); bandas[0].poner(e.general); for (int i = 0; i < Ecualizacion.BANDAS; i++) bandas[i + 1].poner(e.bandas[i]); curva.invalidate();
        } };
        final Runnable usar = new Runnable() { @Override public void run() { app.sonido.guardar(); if (Reproductor.yo != null) app.sonido.aplicar(Reproductor.sesionSonido); ver.run(); } };
        LinearLayout f = caja(false); f.setPadding(0, px(8), 0, px(8));
        bs[0] = boton("", new View.OnClickListener() { @Override public void onClick(View v) { e.activo = !e.activo; usar.run(); } });
        bs[1] = boton("", new View.OnClickListener() { @Override public void onClick(View v) { new AlertDialog.Builder(Principal.this).setTitle("Preajuste").setSingleChoiceItems(Ecualizacion.NOMBRES, e.preajuste(), new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { e.usar(i); x.dismiss(); usar.run(); } }).setNegativeButton("Cerrar", null).show(); } });
        LinearLayout.LayoutParams m0 = new LinearLayout.LayoutParams(0, px(40), 1), m1 = new LinearLayout.LayoutParams(0, px(40), 1); m1.leftMargin = px(8); f.addView(bs[0], m0); f.addView(bs[1], m1); l.addView(f, -1, -2);
        if (!ancho) l.addView(curva, -1, px(92));
        LinearLayout g = caja(false); String[] cortos = {"Gral.", "31", "62", "125", "250", "500", "1 k", "2 k", "4 k", "8 k", "16 k"};
        for (int i = 0; i <= Ecualizacion.BANDAS; i++) {
            final int k = i;
            bandas[i] = new Mesa.Banda(this, cortos[i], i == 0 ? "Nivel general del ecualizador" : Math.round(Ecualizacion.FRECUENCIAS[i - 1]) + " hercios", new Mesa.Cambio() { @Override public void a(float v, boolean fin) { if (k == 0) e.general = v; else e.bandas[k - 1] = v; e.activo = true; if (fin) usar.run(); else { if (Reproductor.yo != null) app.sonido.aplicar(Reproductor.sesionSonido); ver.run(); } } });
            LinearLayout.LayoutParams lb = new LinearLayout.LayoutParams(0, -1, 1); if (i == 0) lb.rightMargin = px(6); g.addView(bandas[i], lb);
        }
        LinearLayout.LayoutParams lg = new LinearLayout.LayoutParams(-1, 0, 1); lg.topMargin = px(6); l.addView(g, lg);
        if (!ancho) { TextView n = texto("Frecuencias en hercios. Doble toque en una banda: vuelve a cero. Un limitador evita la distorsión.", 11.5f, Tono.alfa(t.rotulo, 190), false); n.setPadding(0, px(2), 0, px(8)); l.addView(n, -1, -2); }
        LinearLayout s = caja(false); final TextView en = texto("", 13, t.rotulo, true); s.addView(en, px(150), -2);
        if (Sonido.hayEnvolvente()) {
            final Runnable ve = new Runnable() { @Override public void run() { en.setText(app.sonido.envolvente == 0 ? "Envolvente: apagado\n(con audífonos)" : "Envolvente: " + app.sonido.envolvente / 10 + " %\n(con audífonos)"); } };
            final Mesa.Volumen w = new Mesa.Volumen(this, new Mesa.Cambio() { @Override public void a(float v, boolean fin) { app.sonido.envolvente = Math.round(v * 20) * 50; if (fin) usar.run(); ve.run(); } }, "Sonido envolvente"); w.poner(app.sonido.envolvente / 1000f); ve.run(); s.addView(w, new LinearLayout.LayoutParams(0, px(44), 1));
        } else { en.setText("Este celular no ofrece sonido envolvente."); en.getLayoutParams().width = -1; }
        l.addView(s, -1, -2);
        ver.run(); mesa = l; ((ViewGroup) raiz.getParent()).addView(l, -1, -1); globo.bringToFront();
        if (!Vidrio.quieto) { l.setTranslationX(getResources().getDisplayMetrics().widthPixels); l.animate().translationX(0).setDuration(220).start(); }
    }
    private void cerrarMesa() {
        final View v = mesa; if (v == null) return;
        mesa = null;
        if (Vidrio.quieto) ((ViewGroup) v.getParent()).removeView(v);
        else v.animate().translationX(v.getWidth()).setDuration(180).withEndAction(new Runnable() { @Override public void run() { ViewGroup g = (ViewGroup) v.getParent(); if (g != null) g.removeView(v); } }).start();
    }

    // ------------------------------------------------------------ visualizaciones

    private boolean puedeAnalizar() { return checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED; }
    private void cambiarVisual(int d) {
        if (app.enAhorro()) { elegirAhorro(); return; }
        int t = app.ajustes.getInt("visual", MotorVisual.BARRAS);
        if (d != 0 && (t == MotorVisual.CARATULA || puedeAnalizar())) { t = (t + d + MotorVisual.CUANTOS) % MotorVisual.CUANTOS; app.ajustes.edit().putInt("visual", t).apply(); }
        mostrarVisual(true);
    }
    private void mostrarVisual(boolean pedir) {
        if (visual == null) return;
        int t = Math.max(0, Math.min(MotorVisual.CUANTOS - 1, app.ajustes.getInt("visual", MotorVisual.BARRAS)));
        boolean caratula = t == MotorVisual.CARATULA, puede = puedeAnalizar(), ahorro = app.enAhorro(), anima = puede && !ahorro;
        nombreVisual.setText(ahorro ? "Animaciones apagadas para ahorrar batería" : !caratula && !puede ? "Activar animaciones" : MotorVisual.NOMBRES[t]);
        visual.setVisibility(anima ? View.VISIBLE : View.GONE); cara.setVisibility(anima && !caratula ? View.GONE : View.VISIBLE);
        int m = anima ? px(16) : 0; ((FrameLayout.LayoutParams) cara.getLayoutParams()).setMargins(m, m, m, 0); cara.requestLayout();
        visual.setTipo(t);
        if (!caratula && !puede && !ahorro && (pedir || !app.ajustes.getBoolean("pidioVisual", false))) pedirPermisoVisual();
        ajustarAnalisis();
    }
    /** La música solo se analiza mientras hay una animación a la vista. */
    private void ajustarAnalisis() {
        boolean puede = visible && !app.enAhorro() && puedeAnalizar(), s = Reproductor.suena() && !Reproductor.cargando();
        miniVisual.setVisibility(!app.enAhorro() && puedeAnalizar() ? View.VISIBLE : View.GONE);
        if (puede && (s || completo != null)) analizador.abrir(Reproductor.sesionSonido); else analizador.cerrar();
        miniVisual.setSuena(puede && s && completo == null);
        if (visual != null) visual.setSuena(puede && s);
    }
    private void aplicarAhorro() {
        Vidrio.quieto = app.enAhorro();
        if (Vidrio.quieto && ampliado) ampliar(false);
        if (completo != null) { mostrarVisual(false); led.invalidate(); }
        cambioReproduccion();
    }
    private void elegirAhorro() {
        final String[] q = {"Desactivado: animaciones siempre", "Automático: cuando el celular active su ahorro de batería", "Siempre: sin animaciones"};
        new AlertDialog.Builder(this).setTitle("Ahorro de batería").setSingleChoiceItems(q, app.modoAhorro(), new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface y, int k) { app.ajustes.edit().putInt("ahorro", k).apply(); y.dismiss(); aplicarAhorro(); } }).setNegativeButton("Cerrar", null).show();
    }
    private void pedirPermisoVisual() {
        final boolean cerrado = app.ajustes.getBoolean("negoVisual", false) && !shouldShowRequestPermissionRationale(Manifest.permission.RECORD_AUDIO);
        app.ajustes.edit().putBoolean("pidioVisual", true).apply();
        new AlertDialog.Builder(this).setTitle("Animaciones que siguen la música").setMessage("Para leer la música que suena, Android exige el permiso del micrófono. Lumo solo analiza lo que él mismo reproduce: no usa el micrófono, no graba y no envía nada." + (cerrado ? "\n\nEl permiso está negado. Actívalo en Permisos, dentro de los ajustes de la aplicación." : ""))
            .setPositiveButton(cerrado ? "Abrir los ajustes" : "Continuar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) {
                if (cerrado) abrirAjustes(); else requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, 2);
            } }).setNegativeButton("Ahora no", null).show();
    }
    @Override public void onRequestPermissionsResult(int que, String[] p, int[] r) {
        super.onRequestPermissionsResult(que, p, r);
        if (que == 3 && r.length > 0) {
            if (r[0] == PackageManager.PERMISSION_GRANTED) app.buscarLocales(true);
            else { app.ajustes.edit().putBoolean("negoMusica", true).apply(); aviso("Sin ese permiso no se puede saber qué música ya tienes"); }
            return;
        }
        if (que != 2 || r.length == 0) return;
        if (r[0] != PackageManager.PERMISSION_GRANTED) { app.ajustes.edit().putBoolean("negoVisual", true).apply(); aviso("Sin ese permiso se muestra la carátula"); }
        mostrarVisual(false); cambioReproduccion();
    }
    /** La visualización ocupa toda la pantalla; un toque o «atrás» la devuelve a su lugar. */
    private void ampliar(boolean a) {
        if (completo == null || a == ampliado) return;
        ampliado = a;
        int v = a ? View.GONE : View.VISIBLE; filaArriba.setVisibility(v); filaVisual.setVisibility(v); controles.setVisibility(v);
        completo.setPadding(a ? 0 : px(14), a ? 0 : px(6), a ? 0 : px(14), a ? 0 : px(8));
        View izq = (View) marcoVisual.getParent();
        ((LinearLayout.LayoutParams) marcoVisual.getLayoutParams()).setMargins(a ? 0 : px(4), a ? 0 : px(8), a ? 0 : px(4), a ? 0 : px(2)); marcoVisual.requestLayout(); izq.requestLayout();
        visual.setCompleta(a); marcoVisual.setKeepScreenOn(a);
        android.view.WindowManager.LayoutParams w = getWindow().getAttributes(); w.layoutInDisplayCutoutMode = a ? android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES : android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_DEFAULT; getWindow().setAttributes(w);
        getWindow().getDecorView().setSystemUiVisibility(a ? View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE : barras);
    }

    @Override public void onConfigurationChanged(android.content.res.Configuration c) { super.onConfigurationChanged(c); d = getResources().getDisplayMetrics().density; boolean abierto = completo != null, grande = ampliado; ver().y = lista.getFirstVisiblePosition(); construir(); cambioReproduccion(); if (abierto) { abrirCompleto(); if (grande) ampliar(true); } }

    private void saltar(float f) { if (Reproductor.yo != null) Reproductor.yo.saltar((long) (f * Reproductor.duracion())); }
    private void tiempo() {
        long p = Reproductor.posicion(), t = Reproductor.duracion(); float f = t > 0 ? (float) p / t : 0;
        miniAvance.poner(f); if (avance != null) avance.poner(f); if (led != null) led.tiempo(p, t);
        verVolumen();
    }

    // ------------------------------------------------------------ avisos de los servicios

    @Override public void cambioReproduccion() {
        final Cancion c = Reproductor.actual();
        boolean s = Reproductor.suena();
        mini.setVisibility(c == null ? View.GONE : View.VISIBLE);
        if (c == null) { ajustarAnalisis(); if (completo != null) cerrarCompleto(); return; }
        miniTitulo.setText(c.titulo); miniDetalle.setText(Reproductor.cargando() ? "Cargando…" : c.artista);
        miniPlay.poner(s ? Vidrio.PAUSA : Vidrio.PLAY, true, s ? "Pausar" : "Reproducir");
        if (completo != null) {
            boolean local = app.base.estado(c.id) == Base.LISTA;
            led.calidad(!local && app.liviana() ? "" : c.calidad());
            led.textos(c.titulo, c.artista + " · " + c.album, Reproductor.cargando() ? "Cargando…" : local ? "En este celular" : app.liviana() ? "Desde el computador, liviana" : "Desde el computador, original");
            led.mover(s); visual.setPista(c.titulo, c.artista + " · " + c.album);
            bPlay.poner(s ? Vidrio.PAUSA : Vidrio.PLAY, true, s ? "Pausar" : "Reproducir"); bAlea.poner(Vidrio.ALEATORIO, Reproductor.aleatorio, null); bRep.poner(Reproductor.repetir == Reproductor.UNA ? Vidrio.REPETIR_UNA : Vidrio.REPETIR, Reproductor.repetir != Reproductor.NADA, null);
        }
        if (caraDe != c.id) {
            caraDe = c.id; miniCara.poner(null); if (cara != null) cara.poner(null);
            app.caratulas.pedir(c.id, new Caratulas.Entrega() { @Override public void lista(long id, Bitmap b) { if (id == caraDe) { miniCara.poner(b); if (cara != null) cara.poner(b); } } });
        }
        ajustarAnalisis();
        if (app.aplazada != 0 && app.aplazada != c.id) { app.aplazada = 0; app.sincronizar(true); }
        tiempo();
        adaptador.notifyDataSetChanged();
    }
    private long ultimaLista;
    @Override public void cambioDescargas() {
        Pantalla p = ver();
        if (p.tipo == DESCARGAS && System.currentTimeMillis() - ultimaLista > 900) { ultimaLista = System.currentTimeMillis(); if (!p.cargando) { p.total = -1; cargar(); } }
        else adaptador.notifyDataSetChanged();
    }
    /** Con un diálogo abierto el globo quedaría detrás. */
    @Override public void aviso(String t) { if (hasWindowFocus()) globo.mostrar(t); else Toast.makeText(this, t, t.length() > 40 ? Toast.LENGTH_LONG : Toast.LENGTH_SHORT).show(); }
    @Override public void cambioCatalogo() {
        for (Pantalla p : pila) if (p.tipo != COLA) { p.filas.clear(); p.total = -1; p.error = null; p.cargando = false; }
        if (ver().tipo != COLA) recargar();
        ofrecerReemplazos();
    }
    /** Si se borró una copia repetida que estaba aquí, se ofrece la que se conservó. */
    private void ofrecerReemplazos() {
        if (app.reemplazos.isEmpty() || isFinishing()) return;
        final List<Cancion> l = new ArrayList<>(app.reemplazos); app.reemplazos.clear();
        new AlertDialog.Builder(this).setTitle("Copias conservadas").setMessage(l.size() == 1 ? "En el computador borraste una copia repetida de «" + l.get(0).titulo + "» que tenías en este celular, y conservaste otra. ¿Descargar la que conservaste?" : "En el computador borraste copias repetidas de " + l.size() + " canciones que tenías en este celular, y conservaste otras. ¿Descargar las que conservaste?")
            .setPositiveButton("Descargar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { confirmarDescarga(l); } }).setNegativeButton("No", null).show();
    }

    // ------------------------------------------------------------ emparejar y opciones

    private void emparejar() {
        final LinearLayout l = caja(true); l.setPadding(px(22), px(10), px(22), 0);
        final TextView e = texto("Buscando computadores en tu red…", 14, 0xffd0d8e4, false); l.addView(e);
        final LinearLayout equipos = caja(true); l.addView(equipos, -1, -2);
        final EditText dir = new EditText(this); dir.setHint("Dirección del computador, por ejemplo 192.168.2.10"); dir.setSingleLine(true); dir.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI); l.addView(dir, -1, -2);
        final EditText cod = new EditText(this); cod.setHint("Código de seis números"); cod.setSingleLine(true); cod.setInputType(InputType.TYPE_CLASS_NUMBER); l.addView(cod, -1, -2);
        ScrollView s = new ScrollView(this); s.addView(l);
        final AlertDialog a = new AlertDialog.Builder(this).setTitle("Emparejar con el computador").setView(s).setPositiveButton("Emparejar", null).setNegativeButton("Ahora no", null).setNeutralButton("Buscar otra vez", null).create();
        final Runnable buscarEquipos = new Runnable() { @Override public void run() {
            e.setText("Buscando computadores en tu red…"); equipos.removeAllViews();
            app.ejecutar(new Aplicacion.Tarea<List<Cliente.Equipo>>() {
                @Override public List<Cliente.Equipo> hacer() { return Cliente.descubrir(3000); }
                @Override public void listo(List<Cliente.Equipo> r) {
                    if (!a.isShowing()) return;
                    e.setText(r.isEmpty() ? "No apareció ninguno. En Lumo abre «Mi celular», activa «Compartir» y escribe aquí la dirección que muestra." : "En Lumo abre «Mi celular», genera un código y escríbelo aquí:");
                    for (final Cliente.Equipo q : r) { Button b = boton(q.nombre + "  ·  " + q.host, new View.OnClickListener() { @Override public void onClick(View v) { dir.setText(q.host + ":" + q.puerto); cod.requestFocus(); } }); LinearLayout.LayoutParams m = new LinearLayout.LayoutParams(-1, px(44)); m.topMargin = px(8); equipos.addView(b, m); }
                    if (r.size() == 1 && dir.length() == 0) dir.setText(r.get(0).host + ":" + r.get(0).puerto);
                }
                @Override public void fallo(Throwable x) { e.setText(Errores.explicar(x)); }
            });
        } };
        a.show(); buscarEquipos.run();
        a.getButton(DialogInterface.BUTTON_NEUTRAL).setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { buscarEquipos.run(); } });
        a.getButton(DialogInterface.BUTTON_POSITIVE).setOnClickListener(new View.OnClickListener() { @Override public void onClick(final View v) {
            String h = dir.getText().toString().trim().replaceFirst("^https?://", "").replaceFirst("/.*$", ""); int p = Cliente.PUERTO;
            int i = h.lastIndexOf(':');
            if (i > 0 && h.indexOf(':') == i) { try { p = Integer.parseInt(h.substring(i + 1)); } catch (NumberFormatException x) { e.setText("El puerto no es válido"); return; } h = h.substring(0, i); }
            final String host = h, codigo = cod.getText().toString().trim(); final int puerto = p;
            if (host.isEmpty()) { e.setText("Falta la dirección del computador"); return; }
            if (codigo.length() != 6) { e.setText("El código tiene seis números"); return; }
            v.setEnabled(false); e.setText("Emparejando…");
            app.ejecutar(new Aplicacion.Tarea<String>() {
                @Override public String hacer() throws Exception { app.cliente.emparejar(host, puerto, codigo, Build.MANUFACTURER + " " + Build.MODEL); return app.cliente.nombre(); }
                @Override public void listo(String n) { app.guardarPerfil(); a.dismiss(); aviso("Emparejado con " + n); pestana(ARTISTAS); app.sincronizar(true); ofrecerLocales(); }
                @Override public void fallo(Throwable x) { v.setEnabled(true); e.setText(Errores.explicar(x)); }
            });
        } });
    }

    private void menu() {
        final String[] q = {"Automática: original en casa, liviana afuera", "Siempre original", "Siempre liviana"};
        final String[] m = {"Sonido y ecualizador", "Buscar la música que ya está en el celular", "Calidad al transmitir", "Piel", "Ahorro de batería", "Borrar también lo que borres en el computador: " + (app.ajustes.getBoolean("borrarConPc", true) ? "sí" : "no"), app.cliente.emparejado() ? "Emparejar otro computador" : "Emparejar un computador", "Borrar todas las descargas", "Ver el registro de errores"};
        new AlertDialog.Builder(this).setTitle(app.cliente.emparejado() ? "Conectado a " + app.cliente.nombre() : "Lumo Móvil").setItems(m, new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) {
            if (i == 0) abrirMesa();
            else if (i == 1) pedirLocales();
            else if (i == 2) new AlertDialog.Builder(Principal.this).setTitle(m[2]).setSingleChoiceItems(q, app.calidad(), new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface y, int k) { app.ajustes.edit().putInt("calidad", k).apply(); y.dismiss(); if (Reproductor.yo != null) Reproductor.yo.prepararSiguiente(); aviso("Se aplicará desde la próxima canción"); } }).show();
            else if (i == 3) elegirPiel();
            else if (i == 4) elegirAhorro();
            else if (i == 5) elegirBorrado();
            else if (i == 6) emparejar();
            else if (i == 7) borrarTodo();
            else verRegistro();
        } }).show();
    }
    private void elegirPiel() {
        HorizontalScrollView h = new HorizontalScrollView(this); h.setHorizontalScrollBarEnabled(false); LinearLayout l = caja(false); l.setPadding(px(16), px(12), px(16), px(4)); h.addView(l);
        final AlertDialog a = new AlertDialog.Builder(this).setTitle("Piel").setView(h).setNegativeButton("Cerrar", null).create();
        for (int i = 0; i < Tono.TODOS.length; i++) {
            final int k = i; Vidrio.Muestra m = new Vidrio.Muestra(this, Tono.TODOS[i], Tono.TODOS[i] == Tono.t);
            m.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { a.dismiss(); Tono.t = Tono.TODOS[k]; app.ajustes.edit().putInt("piel", k).apply(); ver().y = lista.getFirstVisiblePosition(); boolean abierto = completo != null; construir(); cambioReproduccion(); if (abierto) abrirCompleto(); } });
            l.addView(m, px(112), px(112));
        }
        a.show();
    }
    private void elegirBorrado() {
        final boolean si = app.ajustes.getBoolean("borrarConPc", true);
        new AlertDialog.Builder(this).setTitle("Borrados del computador").setMessage("Cuando borras una canción desde Lumo en el computador, su copia también se borra de este celular la próxima vez que se conecte.\n\n" + (si ? "Ahora está activado." : "Ahora está desactivado. Al activarlo se aplicará también lo que hayas borrado mientras tanto."))
            .setPositiveButton(si ? "Desactivar" : "Activar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { app.ajustes.edit().putBoolean("borrarConPc", !si).apply(); if (!si) app.sincronizar(true); } }).setNegativeButton("Cerrar", null).show();
    }
    private void borrarTodo() {
        int propias = 0, ajenas = 0; for (Base.Descarga z : app.base.todas()) if (z.estado == Base.LISTA) { if (z.c.externa) ajenas++; else propias++; }
        final int n = propias;
        if (n == 0) { aviso(ajenas > 0 ? "No hay descargas hechas por Lumo. La música que copiaste tú no se borra desde aquí" : "No hay descargas"); return; }
        new AlertDialog.Builder(this).setTitle("Borrar " + n + " canciones del celular").setMessage("Tus archivos en el computador no se tocan." + (ajenas > 0 ? " Tampoco la música que copiaste tú al celular." : "")).setPositiveButton("Borrar", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) {
            app.ejecutar(new Aplicacion.Tarea<Void>() {
                @Override public Void hacer() { for (Base.Descarga z : app.base.todas()) if (z.estado == Base.LISTA && !z.c.externa) Descargas.borrar(Principal.this, z.c); return null; }
                @Override public void listo(Void r) { aviso("Descargas borradas"); }
                @Override public void fallo(Throwable e) { aviso(Errores.explicar(e)); }
            });
        } }).setNegativeButton("Cancelar", null).show();
    }
    private void verRegistro() {
        final String s = Errores.leer(); TextView t = texto(s, 12, 0xffd0d8e4, false); t.setTextIsSelectable(true); t.setPadding(px(20), px(10), px(20), 0); ScrollView v = new ScrollView(this); v.addView(t);
        new AlertDialog.Builder(this).setTitle("Registro de errores").setView(v).setPositiveButton("Cerrar", null).setNeutralButton("Compartir", new DialogInterface.OnClickListener() { @Override public void onClick(DialogInterface x, int i) { try { startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, s), "Compartir el registro")); } catch (RuntimeException e) { Errores.anotar("Compartir", e); aviso("No se pudo compartir"); } } }).show();
    }
}
