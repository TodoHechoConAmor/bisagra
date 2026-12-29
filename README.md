# Bisagra

Programa para Mac con Apple Silicon (macOS 14 o posterior) que traduce a código nativo un juego de dos pantallas que ya tengas y lo ejecuta, sin emular el procesador.

**No incluye ningún juego, ni partes de ninguno, y aquí no se dice dónde conseguirlos.** Funciona con un solo archivo `.nds`: el fangame en español Boundless Black 2 (el programa comprueba que es la versión exacta). La traducción se hace en tu Mac, a partir de tu archivo, y no sale de él. No la compartas.

Proyecto de aficionados, gratuito. No tiene relación con Nintendo, Creatures, GAME FREAK ni The Pokémon Company, ni su aprobación. Las marcas son de sus dueños.

## Instalar

1. Descarga el `.dmg` de [la última versión](../../releases/latest) y arrastra Bisagra a Aplicaciones.
2. Ábrela. macOS la bloqueará la primera vez, porque no lleva firma de Apple: ve a Ajustes del Sistema > Privacidad y seguridad y pulsa «Abrir igualmente».
3. Elige tu archivo `.nds`. Se guarda una copia; no hay que volver a elegirlo.
4. Espera a que se prepare. Solo pasa la primera vez y tarda unos minutos. Necesita 1,2 GB libres mientras tanto.

## Actualizar

Bisagra avisa cuando hay una versión nueva, y se instala desde Ajustes > Actualizaciones. Guarda antes dentro del juego. La partida, los ajustes y tu archivo no se tocan. Solo se aceptan versiones firmadas con la clave de este proyecto.

## Controles

Se cambian en Ajustes (⌘,). Flechas: moverse. X / Z / S / A: botones A / B / X / Y. Q / W: L / R. Intro / Retroceso: START / SELECT. Ratón: pantalla táctil. Tab: avance rápido. P: pausa. F: pantalla completa. F12: captura. M: silenciar. También valen los mandos USB y Bluetooth.

## Intercambiar por internet

Menú Partida > Intercambiar, o la recepcionista central del Club Wi-Fi. Una persona crea un código y se lo pasa a la otra. Los mensajes van cifrados con ese código y pasan por el servicio público [ntfy.sh](https://ntfy.sh). El wifi original del juego no funciona.

## Compilar

Hacen falta las herramientas de Apple, Rust, cmake y ninja. No hace falta ningún juego.

    ./compilar.sh && ./empaquetar.sh

## Licencia

[GPL-3.0](LICENSE). Usa código de otros proyectos: [TERCEROS.md](TERCEROS.md).
