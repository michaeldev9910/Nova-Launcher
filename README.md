# Nova Launcher

Nova es una pantalla de inicio (launcher) para PS Vita con homebrew. Reúne en un solo sitio tus juegos de **PS Vita, PSP y los de RetroArch** (GBA, GBC, SNES…), separados por consola, con fondos, portadas y logos de cada juego.

Nova está basado en [VitaOS](https://github.com/mvizensk/VitaOS) (GPLv3) y mezcla ideas de VitaOS y de MyShell.

> Nova no tiene relación con Sony Interactive Entertainment. PlayStation y PS Vita son marcas de Sony Interactive Entertainment.

---

## Qué tiene

- **«¿Quién juega?» al abrir**: hasta 4 jugadores, cada uno con su nombre y su imagen. La imagen se elige entre las portadas de tus juegos o tus propias fotos. Esta pantalla se puede desactivar.
- **Pestañas por consola**: Favoritos, PS Vita, PSP, una por cada consola de RetroArch, y Apps, todo en la misma barra. Se cambia de pestaña con L/R o tocando.
- **Carrusel de juegos** con el fondo del juego a pantalla completa y su **logo**. Hay dos vistas: Línea y Estante.
- **Ficha del juego (□)**: portada, logo, tiempo jugado, última vez, veces jugado y la descripción de Wikipedia (en español si existe).
- **Arte de SteamGridDB** (fondos, portadas y logos), descargado con tu clave. Si usas MyShell, Nova aprovecha su clave y las imágenes que ya descargó.
- **Vídeos de gameplay** en el fondo cuando te quedas en un juego.
- **Apps**: cuadrícula de tus apps, con la etiqueta «Actualizar» en las que tienen versión nueva.
- **Actualizaciones**: lista de tus apps desactualizadas para actualizarlas una a una o todas a la vez. Desde aquí, △ abre la tienda **PSVitaAlive** para buscar homebrew nuevo.
- **Ajustes**: color de acento (9 colores), imagen de fondo, vista, idioma, texto grande, brillo, volumen y una **tarjeta de batería** con porcentaje, tiempo restante, salud, ciclos y temperatura.
- **Abrir Nova al encender**: después de la pantalla de bloqueo de la Vita aparece Nova directamente, como si fuera el sistema.
- **Se actualiza sola** desde las Releases de este repositorio.
- Reloj de 12 h o 24 h (sigue el ajuste de la Vita). En español, inglés y otros idiomas.

## Requisitos

- Una PS Vita (1000 o 2000) o PS TV con **HENkaku, h-encore o Ensō**.
- **VitaShell** para instalar el VPK.
- En los Ajustes de HENkaku, tener activado **Enable Unsafe Homebrew**.
- Opcional:
  - **Adrenaline**, para los juegos de PSP.
  - **RetroArch**, para los juegos retro.
  - Una cuenta gratis de **SteamGridDB**, para las imágenes.

## Instalación

1. Descarga `Nova.vpk` de la última [Release](https://github.com/michaeldev9910/Nova-Launcher/releases/latest).
2. Cópialo a la Vita, por ejemplo a `ux0:VPK/`, por USB o FTP con VitaShell.
3. En VitaShell, pulsa ✕ sobre `Nova.vpk` y confirma.
4. Abre **Nova** desde la LiveArea.

Nova se instala aparte (título `NOVA00001`) y guarda sus datos en `ux0:data/nova/`, así que no interfiere con VitaOS ni con MyShell.

### Las imágenes de los juegos (SteamGridDB)

1. Crea una cuenta en [steamgriddb.com](https://www.steamgriddb.com) (vale iniciar sesión con Steam).
2. Ve a **Perfil → Preferences → API** y pulsa **Generate API Key**.
3. En Nova, ve a **△ Menú → Ajustes → Clave de SteamGridDB**, pulsa ✕ y escríbela o pégala con el teclado de la Vita.
   Nova la guarda en `ux0:data/nova/user/steamgriddb.key` y empieza a descargar las imágenes.
   Si ya la tienes puesta en MyShell, Nova la usa sola y puedes saltarte este paso.
4. Para volver a buscarlas más tarde: **△ Menú → Descargar carátulas**.

Para los juegos retro, Nova busca por el nombre del archivo, y traduce los nombres en español de los Pokémon originales (Esmeralda → Emerald…).

### Juegos retro (RetroArch)

Nova muestra los juegos que están en las **listas de RetroArch**. Para crearlas, abre RetroArch y ve a **Importar contenido → Escaneo manual**. Elige la carpeta de tus ROMs, el sistema (por ejemplo «Nintendo - Game Boy Advance») y el núcleo (mGBA, Gambatte…). El escaneo manual añade también los hacks.

### Abrir Nova al encender la Vita

En **△ Menú → Ajustes → Abrir Nova al encender la Vita**. Nova añade una línea a `tai/config.txt`, guarda una copia del original y pide reiniciar.

> Si algo fuera mal, **mantén L al encender** y la Vita arranca sin plugins. Desde ese mismo ajuste puedes quitarlo.

### Tus propias imágenes de perfil

Copia imágenes PNG o JPG a `ux0:data/nova/avatars/`. Después, en «¿Quién juega?», pulsa **△** sobre tu jugador y elige la imagen.

## Controles

| Botón | En los juegos |
|---|---|
| ✕ | Jugar |
| □ | Ficha del juego |
| △ | Menú |
| SELECT | Añadir a Favoritos o quitar |
| START | Buscar |
| ↑ ↓ | Saltar por letra |
| L / R | Cambiar de consola (o ir a Apps) |
| PS | Volver a Nova |

En **«¿Quién juega?»**: ✕ elegir jugador, △ cambiar la imagen, START cambiar el nombre, □ quitar jugador.

## Carpetas

| Ruta | Para qué |
|---|---|
| `ux0:data/nova/user/` | Tus ajustes, jugadores, favoritos y clave de SteamGridDB |
| `ux0:data/nova/art/` | Imágenes descargadas (fondos, portadas, logos) |
| `ux0:data/nova/avatars/` | Tus imágenes de perfil |
| `ux0:data/nova/games/` | Las listas de juegos que Nova encuentra |
| `ux0:data/nova/start.log` | Cuánto tardó cada paso del último arranque |

## Compilar

Se compila con [VitaSDK](https://vitasdk.org). La forma más sencilla es la misma que usa GitHub Actions (`.github/workflows/build.yml`): la imagen de Docker `vitasdk/vitasdk`, fijada por su *digest*, más OpenSSL 1.0.2 para Vita compilado aparte.

```sh
# dentro del contenedor de vitasdk (ver build.yml para la imagen exacta)
git clone https://github.com/d3m3vilurr/vita-openssl && cd vita-openssl
git checkout cd52124ffc8e0f0fc8e2bdde93d4c022a0a7fc53
./Configure no-threads --prefix=$VITASDK/arm-vita-eabi/ vita-cross && make && make install_sw
cd ..

# el actualizador y el plugin van dentro del VPK
(mkdir -p updater/build && cd updater/build && cmake .. && make && cp updater.vpk ../../assets/updater.vpk)
(mkdir -p plugin/build && cd plugin/build && cmake .. && make && mkdir -p ../../assets/plugin && cp nova_ps.suprx ../../assets/plugin/)

# Nova
mkdir build && cd build && cmake .. && make
# -> build/Nova.vpk
```

### Publicar una versión nueva

1. Sube la versión en `src/version.h` (`VITAOS_VERSION`, por ejemplo `"0.4.3"`).
2. Haz commit y crea una etiqueta con esa versión: `git tag v0.4.3 && git push --tags`.
3. GitHub Actions compila y publica `Nova.vpk` en una Release. Las Vitas con Nova instalado verán la actualización.

El repositorio de las actualizaciones se configura en `NOVA_REPO`, dentro de `src/version.h`.

## Qué archivos son de Nova

Lo que Nova añade sobre VitaOS está sobre todo en:

- `src/nova.c`: jugadores, «¿Quién juega?», selector de avatar y barra de estado.
- `src/nova_art.c`: SteamGridDB, la caché de MyShell y el índice de imágenes.
- `src/play.c`: pantalla principal, Ficha, Menú, Ajustes y Actualizaciones de Nova (busca `nova_`).
- `plugin/nova_ps.c`: el plugin para abrir Nova al encender.

## Créditos

- **[VitaOS](https://github.com/mvizensk/VitaOS)**, de mvizensk y colaboradores: la base de Nova (GPLv3).
- **[SteamGridDB](https://www.steamgriddb.com)**: fondos, portadas y logos.
- **[libretro-thumbnails](https://github.com/libretro-thumbnails)**: carátulas de juegos retro.
- **Wikipedia**: las descripciones de los juegos.
- Ideas de **MyShell**: el arte de SteamGridDB y la ficha del juego.
- El resto de créditos de VitaOS (fuentes, bibliotecas…) están en [CREDITS.md](CREDITS.md).

## Licencia

**GPLv3**, igual que VitaOS. Ver [LICENSE](LICENSE).
