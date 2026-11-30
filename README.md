# fex

Explorador de archivos simple para terminal, escrito en C con
[termbox2](https://github.com/termbox/termbox2).

# Instalación

Podés compilar manualmente, o usar un [binario precompilado](https://github.com/mateocollar/fex/releases)

## Plataforma

Windows 11, compilado con **MSYS2 (MINGW64)**. El ejecutable es nativo de
Windows: no depende de `msys-2.0.dll` ni de ninguna capa POSIX.

## Requisitos

- [MSYS2](https://www.msys2.org/)
- Toolchain de GCC para tu entorno:

```bash
pacman -S mingw-w64-x86_64-gcc
```

- `termbox2_win.h` en el mismo directorio que `fex.c`.

## Compilar

Desde una terminal MSYS2 **MINGW64** (no la de MSYS):

```bash
gcc fex.c -o fex.exe
```

## Ejecutar

```bash
./fex.exe            # directorio actual
./fex.exe C:\Users   # ruta específica
```

## Controles

| Tecla | Acción |
|---|---|
| ↑ / ↓ | Mover cursor |
| Enter / → | Entrar a la carpeta |
| ← | Subir al directorio padre |
| Esc / Ctrl+C | Salir |

## Notas técnicas

- Las rutas se normalizan a `\` al iniciar.
- `opendir`, `readdir`, `stat` y `getcwd` los provee mingw-w64
  (cabeceras POSIX sobre la API de Windows).
- Algunos archivos del sistema (por ejemplo `pagefile.sys`) no permiten
  `stat()` y se omiten de la lista.
