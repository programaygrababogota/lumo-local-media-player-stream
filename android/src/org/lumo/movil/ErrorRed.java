// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

/** Error con un mensaje listo para mostrar. codigo es 0 cuando no hubo respuesta del computador. */
public class ErrorRed extends java.io.IOException {
    public final int codigo;
    public ErrorRed(String mensaje, int codigo) { super(mensaje); this.codigo = codigo; }
}
