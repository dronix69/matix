# Matix

![Matix](screenshot.png)

Genera una paleta de colores de marca con roles listos para usar a partir de un
logo o una imagen, y la exporta a un PDF con cada color y su código HEX.

## Funciones

- **Extraer colores**: abre un logo o imagen (PNG, JPG, WebP, SVG, BMP, GIF) y
  detecta sus colores dominantes con cuantización en OKLab (el peso de cada
  color se muestra en porcentaje).
- **Paleta con roles automáticos**: la app decide primario, hover, texto sobre
  primario, secundario, acento, fondo, superficie, borde, texto, texto
  secundario y colores semánticos (éxito, advertencia, error, información).
- **Modo claro y oscuro**: cada rol se recalcula manteniendo contraste WCAG
  (texto ≥ 7:1, texto secundario y semánticos ≥ 4.5:1, marca ≥ 3:1).
- **Ajuste manual**: selecciona un rol y haz clic en un color detectado o elige
  un color personalizado; los roles derivados se recalculan. Puedes
  restablecer un rol o toda la paleta a automático.
- **Exportar PDF**: un PDF A4 con la paleta clara, la paleta oscura y los
  colores detectados; cada tarjeta muestra rol, HEX y RGB, y marca los roles
  ajustados manualmente.
- **Copiar CSS**: copia la paleta clara y oscura como variables CSS
  (`--matix-*`) listas para pegar en una hoja de estilos o en el campo
  *Raw SCSS* de un tema Moodle.
- **Integración opcional con Omarchy**: sigue su color de acento, redondeo y
  idioma; en un Arch Linux normal funciona con los valores por defecto y el
  idioma del sistema (`LANG`).

## Atajos de teclado

| Atajo | Acción |
| --- | --- |
| `Ctrl+O` | Abrir imagen |
| `Ctrl+E` | Exportar PDF |
| `T` | Alternar tema claro/oscuro |
| `?` | Mostrar/ocultar ayuda |
| `Q` / `Esc` | Salir |

También puedes arrastrar una imagen sobre la ventana o abrirla con
`matix /ruta/al/logo.png` (o desde el gestor de archivos con "Abrir con").

## Compilar y probar

Requisitos: `qt6-base`, `qt6-declarative`, `qt6-svg`, `gcc`, `make`
(el paquete `qt6-imageformats` añade WebP).

```sh
# Compilar el binario
./bin/build

# Ejecutar pruebas sin pantalla
./bin/test

# Construir el paquete Arch sin instalarlo (queda en pkgbuild/)
./bin/package

# Construir e instalar el paquete Arch (pide sudo)
./bin/install
```

El `PKGBUILD` instala `/usr/bin/matix`, el lanzador `.desktop` y el icono SVG;
el paquete resultante se puede instalar en cualquier Arch Linux con
`sudo pacman -U pkgbuild/matix-*.pkg.tar.zst`.

## Licencia

MIT © 2026 dronix. Partes adaptadas de Omarchy (MIT, David Heinemeier Hansson).
