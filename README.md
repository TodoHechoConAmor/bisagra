<p align="center"><img src="docs/img/icono.png" width="128" alt="Icono de Bisagra: una consola de dos pantallas abierta"></p>
<h1 align="center">Bisagra</h1>
<p align="center">Juega en tu Mac, en tu PC, en tu móvil Android o en tu iPad a un juego de dos pantallas que ya tengas.</p>
<p align="center"><b>Descargar la 1.3.0:</b>
<a href="https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0.dmg">Mac</a> ·
<a href="https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0-instalador.exe">Windows</a> ·
<a href="https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0.apk">Android</a> ·
<a href="https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0.ipa">iPad</a></p>
<p align="center"><b>Cómo se instala:</b>
<a href="#instalar-en-mac">en Mac</a> ·
<a href="#instalar-en-windows">en Windows</a> ·
<a href="#instalar-en-android">en Android</a> ·
<a href="#instalar-en-ipad">en iPad</a></p>

En Mac, Windows y Android, Bisagra traduce el juego al código de tu procesador y lo ejecuta directamente, sin emular el procesador. El iPad no permite hacer eso, así que ahí el juego se interpreta: es más lento, pero no hay que esperar a que se prepare.

> [!IMPORTANT]
> **No incluye ningún juego, ni partes de ninguno, y aquí no se dice dónde conseguirlos.** Funciona con un solo archivo `.nds`: el fangame en español Boundless Black 2, en su versión exacta. Ni ese archivo ni su traducción salen de tu equipo. No los compartas.

## Qué necesitas

Tu propio archivo `.nds` del juego, unos 2 GB libres y uno de estos equipos:

| | Sistema | Equipo | Cómo se instala |
| --- | --- | --- | --- |
| **Mac** | macOS 14 o posterior | Apple Silicon (M1 o posterior), no Intel | [Instalar en Mac](#instalar-en-mac) |
| **Windows** | Windows 10 (1903) o posterior, de 64 bits | Gráfica con OpenGL 4.1 y sus controladores al día | [Instalar en Windows](#instalar-en-windows) |
| **Android** | Android 10 o posterior | Procesador ARM de 64 bits (casi todos); mejor con 4 GB de memoria o más | [Instalar en Android](#instalar-en-android) |
| **iPad** | iPadOS 17 o posterior | Cuanto más reciente, mejor. Para instalarla hace falta además un Mac o un PC | [Instalar en iPad](#instalar-en-ipad) |

> [!NOTE]
> Las versiones de Windows, Android e iPad son nuevas: la primera solo se ha probado con Wine, la segunda en emuladores de Android y la tercera en el simulador de iPad de Apple, nunca en un iPad de verdad. Si algo falla en tu equipo, [cuéntalo aquí](https://github.com/TodoHechoConAmor/bisagra/issues).

## Instalar en Mac

### 1. Descarga y arrastra

Descarga [Bisagra-1.3.0.dmg](https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0.dmg). Ábrelo y arrastra **Bisagra** a **Aplicaciones**.

<img src="docs/img/1-instalar.png" width="490" alt="Ventana del instalador, con Bisagra y la carpeta Aplicaciones">

### 2. Ábrela por primera vez

macOS la bloqueará, porque no lleva la firma de pago de Apple. Pulsa **Aceptar**, no «Trasladar a la Papelera».

<img src="docs/img/2-bloqueo.png" width="360" alt="Aviso de macOS: No se ha abierto Bisagra">

### 3. Autorízala

Abre **Ajustes del Sistema > Privacidad y seguridad**, baja hasta **Seguridad** y pulsa **Abrir igualmente**. Solo hay que hacerlo una vez.

<img src="docs/img/3-autorizar.png" width="558" alt="Ajustes del Sistema, apartado Seguridad, con el botón Abrir igualmente">

Si no ves el botón, intenta abrir Bisagra otra vez y vuelve a mirar.

### 4. Elige tu juego

Pulsa **Elegir archivo…** y busca tu `.nds`. Bisagra guarda una copia, así que no tendrás que volver a elegirlo.

<img src="docs/img/4-elegir.png" width="360" alt="Ventana que pide elegir el archivo .nds">

### 5. Espera a que se prepare

Solo pasa la primera vez y suele tardar unos minutos. Si pulsas **Salir y seguir luego**, la próxima vez continúa por donde iba. Al terminar, el juego se abre solo.

<img src="docs/img/5-preparar.png" width="480" alt="Ventana Preparando el juego, con una barra de progreso">

## Instalar en Windows

1. **Descarga** [Bisagra-1.3.0-instalador.exe](https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0-instalador.exe) y ábrelo.
2. Windows mostrará «Windows protegió su PC», porque el instalador no lleva una firma de pago. Pulsa **Más información** y después **Ejecutar de todas formas**. Solo pasa al instalar.
3. Pulsa **Instalar** y luego **Abrir**. No pide permisos de administrador: se instala solo para ti.
4. Pulsa **Elegir archivo…** y busca tu `.nds`. Bisagra guarda una copia.
5. **Espera a que se prepare.** Solo pasa la primera vez y suele tardar unos minutos. Si pulsas **Salir y seguir luego**, la próxima vez continúa por donde iba.

Después la tienes en el menú Inicio. Si prefieres no instalar nada, [Bisagra-1.3.0-windows.zip](https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0-windows.zip) contiene lo mismo: descomprímelo entero y abre `Bisagra.exe`.

## Instalar en Android

### 1. Descarga la aplicación

Abre esta página en el móvil y descarga [Bisagra-1.3.0.apk](https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0.apk). Si el navegador avisa de que el archivo puede ser peligroso, elige descargarlo de todas formas: lo dice de cualquier `.apk`.

### 2. Permite la instalación

Abre el archivo descargado. Como no viene de Google Play, Android te pide permiso para instalar aplicaciones desde el navegador: actívalo, vuelve atrás y pulsa **Instalar**. Si Play Protect avisa de que no la conoce, elige instalarla de todas formas.

### 3. Elige tu juego

Abre **Bisagra**, pulsa **Elegir archivo…** y busca tu `.nds` (o el `.zip` que lo lleve). Bisagra guarda una copia, y después puedes borrar la tuya de Descargas.

### 4. Espera a que se prepare

Solo pasa la primera vez. Tarda más que en un ordenador, según el móvil: mejor con el cargador puesto. Puedes usar otras aplicaciones o apagar la pantalla mientras. Si pulsas **Salir y seguir luego**, la próxima vez continúa por donde iba. Al terminar, el juego se abre solo.

<img src="docs/img/android.png" width="640" alt="En un móvil: elegir el archivo, la preparación y el intercambio">

### Cómo se juega en el móvil

- Los mandos salen en la pantalla, y la pantalla inferior del juego se toca con el dedo.
- El botón **☰** (o el gesto de «atrás») abre el menú: partida, ajustes, intercambio y actualizaciones.
- Con el móvil tumbado cambia la colocación de las dos pantallas.
- Al conectar un mando, los botones de la pantalla se esconden.

## Instalar en iPad

La aplicación no está en la App Store, así que se instala desde un ordenador y se firma con tu cuenta de Apple. Con una cuenta gratuita, **la firma caduca a los 7 días** y hay que renovarla; con una de desarrollador de pago dura un año.

### 1. Prepara el ordenador

Instala [Sideloadly](https://sideloadly.io/) en tu Mac o PC y descarga [Bisagra-1.3.0.ipa](https://github.com/TodoHechoConAmor/bisagra/releases/download/v1.3.0/Bisagra-1.3.0.ipa). En Windows, Sideloadly necesita además iTunes e iCloud descargados de la web de Apple, no de Microsoft Store.

Sideloadly es de otras personas y te pedirá tu cuenta de Apple para firmar. Si no quieres usar la tuya de siempre, crea otra gratuita solo para esto.

### 2. Instala la aplicación

Conecta el iPad por cable, desbloquéalo y toca **Confiar**. En Sideloadly, arrastra el `.ipa` a la ventana, escribe tu cuenta de Apple y pulsa **Start**.

### 3. Autorízala en el iPad

1. En **Ajustes > General > VPN y gestión de dispositivos**, toca tu cuenta y confía en ella.
2. En **Ajustes > Privacidad y seguridad > Modo de desarrollador**, actívalo. El iPad se reinicia.

### 4. Elige tu juego

Abre **Bisagra**, pulsa **Elegir archivo…** y busca tu `.nds` en el iPad, en iCloud Drive o en un disco USB. Bisagra guarda una copia y el juego se abre, sin más esperas.

<img src="docs/img/ipad.png" width="640" alt="En un iPad: elegir el archivo, los ajustes y el intercambio">

### Cuando caduque la firma

La aplicación deja de abrirse, pero sigue instalada. **No la borres:** instala otra vez el `.ipa` encima, con la misma cuenta de Apple. Sideloadly puede renovarla solo si dejas el ordenador encendido y el iPad a su alcance. Por si acaso, saca de vez en cuando una copia con **☰ > Exportar partida…**

Se juega como en el móvil: mandos en la pantalla, menú en el botón **☰** y los botones se esconden al conectar un mando.

## Controles

Se cambian en los ajustes:

- **Mac:** **Bisagra > Ajustes…** (⌘,)
- **Windows:** **Juego > Ajustes…** (Ctrl+,)
- **Android e iPad:** **☰ > Ajustes**, donde también cambias el tamaño y la opacidad de los botones de la pantalla

En el ordenador, el ratón hace de lápiz en la pantalla táctil. En todos valen los mandos USB y Bluetooth.

<img src="docs/img/controles.png" width="640" alt="Ajustes de los controles, con la tecla y el botón del mando de cada acción">

En **Pantalla** eliges cómo se colocan las dos pantallas y la resolución del 3D.

<img src="docs/img/pantalla.png" width="480" alt="Ajustes de pantalla">

## Actualizar

Bisagra avisa cuando hay una versión nueva. **Guarda antes dentro del juego** y pulsa **Actualizar**: se descarga, se instala y se vuelve a abrir (en Android, lo confirmas y lo abres tú). Tu partida, tus ajustes y tu archivo no se tocan. También puedes hacerlo desde **Ajustes > Actualizaciones** (en Android, **☰ > Actualizaciones**).

En iPad solo avisa: descarga el `.ipa` nuevo e instálalo encima del anterior desde el ordenador, con la misma cuenta de Apple.

<img src="docs/img/actualizar.png" width="360" alt="Aviso de que hay una versión nueva">

Solo se aceptan versiones firmadas con la clave de este proyecto.

## Modo aleatorio

Al empezar una partida nueva, tu madre te pregunta si quieres una aventura aleatoria, justo después de elegir la dificultad. Si dices que sí, cambian los Pokémon salvajes, los equipos de los entrenadores y los tres iniciales, con niveles y fuerza parecidos a los originales. El reparto es distinto en cada partida, va guardado con ella y no toca tu archivo del juego. Los legendarios, regalos y combates especiales de la historia se quedan como estaban.

Digas lo que digas, te regala el Carameloraro ∞, que no se gasta y sube niveles hasta el límite que marquen tus medallas.

## Intercambiar por internet

Funciona entre casas distintas, y entre Mac, PC, Android e iPad. Deja en las cajas del PC el Pokémon que quieras cambiar, guarda dentro del juego y abre **Partida > Intercambiar Pokémon…** (en Android e iPad, **☰ > Intercambiar Pokémon**), o habla con la recepcionista central del Club Wi-Fi. Una persona crea un código y se lo pasa a la otra, que lo escribe y pulsa **Unirse**. En iPad, la aplicación se cierra al terminar: vuelve a abrirla tú.

<img src="docs/img/intercambiar.png" width="640" alt="Ventana para crear un código de intercambio o unirse con uno">

Los mensajes van cifrados con ese código y pasan por el servicio público [ntfy.sh](https://ntfy.sh). El wifi original del juego no funciona y no hay combates por internet.

## Si algo falla

| Qué pasa | Qué hacer |
| --- | --- |
| «Ese archivo no sirve» | No es la versión exacta del juego, o el archivo está dañado. |
| No deja actualizar | En Mac, mueve Bisagra a Aplicaciones y ábrela desde allí. En Windows, usa el instalador. |
| El antivirus de Windows se queja | Comprueba que la descargaste de esta página. Bisagra compila código en tu PC, y eso puede parecerle raro. |
| «Al móvil le falta memoria» | Cierra las demás aplicaciones y ábrela otra vez: sigue por donde iba. |
| «No llega a OpenGL 4.1» | Instala el controlador de tu tarjeta gráfica desde la web de Intel, AMD o NVIDIA. |
| «Aún no hay partida» al intercambiar | Guarda primero desde el menú del juego. |
| Has perdido o estropeado la partida | Prueba con **Partida > Restaurar copia de seguridad** (en Android e iPad, **☰ > Copias de seguridad**). |
| En iPad va lento | Cierra las demás aplicaciones y baja la resolución del 3D en **☰ > Ajustes**. Un iPad antiguo puede no llegar. |
| En iPad ya no se abre | Ha caducado la firma: [instálala encima](#cuando-caduque-la-firma), sin borrarla. |
| Se cierra o no arranca | [Abre un aviso](https://github.com/TodoHechoConAmor/bisagra/issues) y pega el contenido de `log.txt`. En Android e iPad no se puede sacar ese archivo: di el modelo, la versión del sistema y qué estabas haciendo. No adjuntes el juego. |

### Dónde está tu partida

- **Mac:** `~/Library/Application Support/Bisagra`
- **Windows:** `%LOCALAPPDATA%\Bisagra`
- **Android e iPad:** dentro de la aplicación. Sácala con **☰ > Exportar partida…**

En el ordenador, esa carpeta se abre con **Partida > Abrir la carpeta de la partida**. Una partida exportada vale en cualquiera de los cuatro.

### Desinstalar

> [!WARNING]
> En Android e iPad, al desinstalar Bisagra **se borra también la partida**. Expórtala antes.

En Mac, lleva Bisagra a la Papelera. En Windows, desinstálala desde **Configuración > Aplicaciones**. En los dos, la partida se queda en su carpeta hasta que la borres tú.

## Compilar

Hacen falta las herramientas de Apple, Rust, cmake y ninja. No hace falta ningún juego.

    ./compilar.sh && ./empaquetar.sh

La versión de Windows se compila también desde un Mac, con el destino `x86_64-pc-windows-gnu` de Rust; el compilador para Windows se descarga solo.

    ./compilar-windows.sh && ./empaquetar-windows.sh

La de Android, con el SDK y el NDK de Android, Java 17 y el destino `aarch64-linux-android` de Rust. Sin una llave propia, la firma con una de pruebas.

    ./compilar-android.sh && ./empaquetar-android.sh

La de iPad necesita Xcode completo, cmake y ninja, sin Rust. Sale sin firmar.

    ./compilar-ipad.sh && ./empaquetar-ipad.sh

Con un Mac también puedes hacerte una copia para ti con el juego ya traducido a código nativo, que va mucho más rápida. Lleva el juego dentro: **no la compartas**. Pon antes tu cuenta de Apple en Xcode, conecta el iPad y activa su modo de desarrollador.

    ./compilar.sh && ./compilar-ipad.sh
    JUEGO=ruta/de/tu/juego.nds ./empaquetar-ipad.sh && ./instalar-ipad.sh

## Licencia y aviso

[GPL-3.0](LICENSE). Usa código de otros proyectos: [TERCEROS.md](TERCEROS.md).

Proyecto de aficionados, gratuito. No tiene relación con Nintendo, Creatures, GAME FREAK ni The Pokémon Company, ni su aprobación. Las marcas son de sus dueños.
