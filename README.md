# Ionosphera

<img src="docs/banner.png" alt="Ionosphera: la pantalla con la que arranca" width="600">

*Space weather and radio propagation forecasts: tropospheric ducting, HF absorption, Kp, CME arrivals, aurora and
alerts. Python, validated against measurements. Data from NOAA, ECMWF, DWD, NASA and GFZ.*

**Ionosphera** son dos cosas para el radioaficionado y el radioescucha:

- **un programa de escritorio** (C y GTK 2). Por ahora existe su núcleo de planes de banda, que se usa en la terminal;
- **un servicio** de clima espacial y propagación, en Python: [`servicio/`](servicio/README.md).

**Estado: recién empieza.** Todavía no hay ventana ni ningún pronóstico publicado.

## Qué hace (versión 0.1, en desarrollo)

### Planes de banda

Dice qué es una frecuencia según tres fuentes, siempre separadas:

| Capa | Qué dice | Archivos |
|---|---|---|
| Radiodifusión | dónde transmiten las emisoras, según la UIT | `uit-r1`, `uit-r2`, `uit-r3` |
| Recomendado | cómo sugiere la IARU repartir cada banda; es voluntario | `iaru-r2`, hasta 33 cm |
| Permitido | la norma del país: bandas, modos, potencia por categoría | `uy` |

Si no hay plan de un país, lo dice y no lo completa con otro. **Es orientativo: antes de transmitir, consultá la norma
de tu país.**

```sh
make && make test
IONO_DATOS=data ./ionosphera-bandas --pais UY --categoria General 7150
```

Hace falta un compilador de C y `make` (en los BSD, `gmake`). No usa la red.

### Cargar un plan propio

Es un CSV en `~/.config/ionosphera/bandas/`, con el código del país como nombre (`ar.csv`). Gana sobre el que trae el
programa. Conviene partir de una copia de `data/bandas/uy.csv`; el formato está explicado en `core/bandas.h`.

```sh
./ionosphera-bandas --revisar ar.csv
```

Si algo está mal, dice en qué línea. También avisa de los huecos y de los tramos superpuestos, que no son errores.

## Créditos

- **UIT-R**, [bandas de radiodifusión](https://www.itu.int/en/ITU-R/terrestrial/broadcast/Pages/Bands.aspx).
- **IARU Región 2**, [plan de banda de septiembre de 2020](https://www.iaru.org/wp-content/uploads/2020/10/IARU-Region-2-Band-plan.pdf).
- **URSEC**, Reglamento del Servicio de Radioaficionados, anexo a la Resolución 322/022.

De cada una se tomaron los límites, los modos y las potencias; las notas son nuestras.

## Autor

**MSc. Santiago Roland**, astrónomo, [Sculptor Astro Soft](https://sculptor-astro.net).

Para el desarrollo de esta aplicación se utilizó la asistencia de herramientas de inteligencia artificial.

## Licencia

GPL v3 o posterior (`LICENSE`). © 2026 Santiago Roland, Sculptor Astro Soft. Los datos tienen las licencias de sus
autores, que están en el README del servicio.
