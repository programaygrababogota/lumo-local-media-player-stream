# Paquete local de Lumo para CachyOS y Arch Linux.
pkgname=lumo-reproductor
pkgver=1.5.0
pkgrel=1
pkgdesc="Reproductor de música con estética de los 2000, ecualizador, sonido 7.1 y envío al celular"
arch=('x86_64')
license=('GPL-3.0-or-later' 'MIT')
depends=('qt6-base' 'ffmpeg' 'libpulse' 'sqlite' 'taglib' 'hicolor-icon-theme')
optdepends=('android-tools: conectar Lumo Móvil por cable con depuración por USB' 'kio-extras: copiar música al celular por cable en Plasma' 'pipewire-pulse: servidor de sonido recomendado' 'qt6-wayland: ventana nativa en Wayland' 'tailscale: usar el celular fuera de la casa')
makedepends=('cmake' 'pkgconf')
conflicts=('cromo-reproductor')
options=('!debug')
build() {
  cmake -S "$startdir" -B "$srcdir/compilacion" -DCMAKE_BUILD_TYPE=None -DCMAKE_INSTALL_PREFIX=/usr
  cmake --build "$srcdir/compilacion" -j"$(nproc)"
}
package() {
  DESTDIR="$pkgdir" cmake --install "$srcdir/compilacion"
}
