#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Instala Lumo. En CachyOS y Arch crea un paquete normal, que se quita con: sudo pacman -R lumo-reproductor
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
falla() { echo; echo "✘ No se pudo instalar (línea $1). Copia el texto de arriba para revisarlo."; exit 1; }
trap 'falla $LINENO' ERR
if [ "$(id -u)" = 0 ]; then echo "Ejecútalo como tu usuario normal, sin sudo: pedirá la contraseña cuando haga falta."; exit 1; fi
if command -v pacman >/dev/null; then
  sudo pacman -S --needed --noconfirm base-devel cmake pkgconf qt6-base ffmpeg libpulse sqlite taglib
  T="$(mktemp -d)"
  BUILDDIR="$T/compilar" PKGDEST="$T/paquete" makepkg -sf --noconfirm
  if pacman -Q cromo-reproductor >/dev/null 2>&1; then
    # Nombre anterior del programa: se retira el paquete y se conservan la biblioteca y los ajustes.
    pkill -x cromo || true
    sleep 2
    sudo pacman -R --noconfirm cromo-reproductor
  fi
  sudo pacman -U --noconfirm "$T"/paquete/lumo-reproductor-*.pkg.tar*
  rm -rf "$T"
else
  # Ubuntu 25.04 cambió el nombre de un paquete.
  TAG=libtagc0-dev; if apt-cache show libtag-c-dev >/dev/null 2>&1; then TAG="libtag-dev libtag-c-dev"; fi
  for p in cmake pkg-config c++; do command -v $p >/dev/null || { echo "Falta «$p». En Ubuntu: sudo apt install build-essential cmake pkg-config qt6-base-dev libqt6sql6-sqlite libavformat-dev libavcodec-dev libswresample-dev libpulse-dev $TAG ffmpeg"; exit 1; }; done
  cmake -S . -B compilacion -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
  cmake --build compilacion -j"$(nproc)"
  cmake --install compilacion
fi
echo; echo "✔ Listo. Ábrelo desde el menú de aplicaciones o con: lumo"; echo; echo "Revisión del sistema:"
trap - ERR
PATH="$HOME/.local/bin:$PATH" lumo --diagnostico || true
