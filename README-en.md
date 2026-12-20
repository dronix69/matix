# Matix

![Matix screenshot](screenshot.png)

Generate a brand color palette with ready-to-use roles from a logo or image,
then export it as a PDF listing every color with its HEX code.

## Features

- **Color extraction**: open a logo or image (PNG, JPG, WebP, SVG, BMP, GIF)
  and detect its dominant colors with OKLab quantization. Each color shows its
  share as a percentage, and tiny anti-aliasing noise is dropped and merged.
- **Automatic role-based palette**: the app decides the primary, hover, text on
  primary, secondary, accent, background, surface, border, text, muted text and
  semantic roles (success, warning, error, info).
- **Light and dark modes**: every role is recalculated to keep WCAG contrast
  (text >= 7:1, muted text and semantics >= 4.5:1, brand colors >= 3:1).
- **Manual adjustment**: select a role, then click a detected color or pick a
  custom one; derived roles are recalculated automatically. You can reset one
  role or the whole palette back to automatic.
- **PDF export**: a two-page A4 PDF with the light palette, the dark palette
  and the detected colors. Every card shows the role name, HEX and RGB values,
  and manually adjusted roles are tagged.
- **Copy CSS**: copies the light and dark palettes as CSS custom properties
  (`--matix-*`) ready to paste into a stylesheet or a Moodle theme's *Raw SCSS*
  field.
- **Optional Omarchy integration**: follows Omarchy's accent color, window
  rounding and language. On a plain Arch Linux install it uses sensible
  defaults and the system language from `LANG` (English and Spanish catalogs
  included).

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+O` | Open image |
| `Ctrl+E` | Export PDF |
| `T` | Toggle light/dark theme |
| `?` | Show/hide help |
| `Q` / `Esc` | Quit |

You can also drag and drop an image onto the window, open it with
`matix /path/to/logo.png`, or use "Open with" from a file manager.

## Build and test

Requirements: `qt6-base`, `qt6-declarative`, `qt6-svg`, `gcc`, `make`
(`qt6-imageformats` adds WebP and other extra formats).

```sh
# Build the binary
./bin/build

# Run headless tests
./bin/test

# Build the Arch package without installing it (output in pkgbuild/)
./bin/package

# Build and install the package on Arch Linux (asks for sudo)
./bin/install
```

The `PKGBUILD` installs `/usr/bin/matix`, the `.desktop` launcher and the SVG
icon. The resulting package can be installed on any Arch Linux system with:

```sh
sudo pacman -U pkgbuild/matix-*.pkg.tar.zst
```

## License

MIT © 2026 dronix. Portions adapted from Omarchy (MIT, David Heinemeier
Hansson).
