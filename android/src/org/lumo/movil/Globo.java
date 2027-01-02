// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.util.TypedValue;
import android.view.View;
import android.widget.TextView;

/** El globo de aviso del programa de escritorio. */
class Globo extends TextView {
    private final Paint p = new Paint(); private final float d = getResources().getDisplayMetrics().density;
    private final Runnable fin = new Runnable() { @Override public void run() { if (Vidrio.quieto) setVisibility(View.GONE); else animate().alpha(0).setDuration(300).withEndAction(new Runnable() { @Override public void run() { setVisibility(View.GONE); } }).start(); } };
    Globo(Context c) {
        super(c); setVisibility(GONE); setTextColor(0xff202020); setTextSize(TypedValue.COMPLEX_UNIT_SP, 14); setPadding(Math.round(44 * d), Math.round(11 * d), Math.round(14 * d), Math.round(11 * d)); setMinHeight(Math.round(42 * d)); setMaxLines(5); setEllipsize(android.text.TextUtils.TruncateAt.END); setGravity(android.view.Gravity.CENTER_VERTICAL);
        setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { animate().cancel(); setVisibility(GONE); } });
        setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
    }
    void mostrar(String t) {
        removeCallbacks(fin); animate().cancel(); setText(t);
        boolean nuevo = getVisibility() != VISIBLE; setVisibility(VISIBLE); bringToFront();
        if (Vidrio.quieto) setAlpha(1); else { if (nuevo) setAlpha(0); animate().alpha(1).setDuration(220).withEndAction(null).start(); }
        postDelayed(fin, t.length() > 40 ? 5500 : 3200);
    }
    @Override protected void onDraw(Canvas k) {
        float w = getWidth(), h = getHeight(), cy = h / 2;
        p.reset(); p.setAntiAlias(true); p.setColor(0xff404040); k.drawRoundRect(0, 0, w, h, 10 * d, 10 * d, p);
        p.setShader(new LinearGradient(0, 0, 0, h, 0xfffffff4, 0xffdcebff, Shader.TileMode.CLAMP)); k.drawRoundRect(d, d, w - d, h - d, 9 * d, 9 * d, p);
        Vidrio.esfera(k, 24 * d, cy, 11 * d, 0xff2f7fd6, 0, p);
        p.reset(); p.setAntiAlias(true); p.setColor(0xffffffff); p.setTypeface(Typeface.DEFAULT_BOLD); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(13 * d); k.drawText("i", 24 * d, cy + 4.6f * d, p);
        super.onDraw(k);
    }
}
