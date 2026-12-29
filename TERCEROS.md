# Código de otros

| Qué | Licencia | Dónde |
|---|---|---|
| [nds-nx](https://github.com/toxicUnicorn/nds-nx) (el traductor `core`, los cambios de `ndskit/runtime` y las reglas de dibujo de `platform/switch`), modificado | GPL-3.0 | `nds-nx/`, `port/render_gl.cpp` |
| ndskit, © Samuele Voltan, modificado | MIT | `nds-nx/ndskit/` |
| [melonDS](https://github.com/melonDS-emu/melonDS) (el chip wifi), modificado | GPL-3.0 | `port/melon/` |
| [libslirp](https://gitlab.freedesktop.org/slirp/libslirp) | BSD de 3 cláusulas | `port/melon/libslirp/` |
| [SDL 3.4.22](https://github.com/libsdl-org/SDL) | zlib | se descarga al compilar |
| libc++ del NDK de Android | Apache-2.0 con excepción de LLVM | va en la aplicación de Android |
| [Zig 0.17.1](https://ziglang.org), con clang y LLVM | MIT; LLVM: Apache-2.0 con excepción | se descarga al compilar; va en la aplicación |

El conjunto se distribuye con la GPL-3.0 (`LICENSE`). Los textos de las licencias van también dentro de la aplicación, en `Contents/Resources/licencias` (Mac) en `licencias` (Windows) o en **Acerca de Bisagra** (Android).
