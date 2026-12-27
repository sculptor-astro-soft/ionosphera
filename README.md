# Ionosphera

<img src="docs/banner.png" alt="Ionosphera: la pantalla con la que arranca" width="600">

*Radio propagation, space weather and tools for your station*

**Ionosphera** reúne utilidades para el radioaficionado y el radioescucha, para el escritorio (GNU/Linux y BSD). El
nombre es el de la capa de la atmósfera que devuelve las ondas cortas a la Tierra.

Está hecho en C con GTK2 y Cairo: es liviano y anda en computadoras viejas. Es de Sculptor Astro Soft, pero no forma
parte de la suite de astronomía.

![Los 40 metros, para una estación en Uruguay](docs/captura.png)

El servicio de clima espacial y propagación está en otro repositorio, [propagation-model](https://github.com/sculptor-astro-soft/propagation-model).
Todavía no hay ningún pronóstico publicado.

## Qué hace (versión 0.1, en desarrollo)

### Mi estación

El lugar (coordenadas o localizador Maidenhead), el país, y si sos radioescucha o radioaficionado, con indicativo y
categoría opcionales. Se pueden tener varias. **Todo queda en tu computadora.**

### Planes de banda

Una regla de frecuencias, de 100 kHz a 100 GHz, con tres planes uno debajo del otro. Nunca se mezclan:

| Carril | Qué dice | Qué trae el programa |
|---|---|---|
| **Radiodifusión** | dónde transmiten las emisoras, según la UIT | las regiones 1, 2 y 3 |
| **Recomendado** | cómo sugiere la IARU repartir cada banda; es voluntario | la Región 2, hasta 33 cm |
| **Permitido en tu país** | la norma nacional: bandas, modos y potencia por categoría | Uruguay |

- Al pasar por una frecuencia, dice qué es en cada plan y cuánto puede transmitir tu categoría.
- La lista de la izquierda lleva a cada banda, y marca las que tu categoría solo puede oír.
- Si no hay plan de tu país, lo dice y no lo completa con otro. Podés cargar uno.

**Es orientativo: antes de transmitir, consultá la norma de tu país.**

### Contactos

Cada contacto o escucha es una ficha en la lista de la izquierda: indicativo o emisora, fecha y hora en UTC, frecuencia,
modo, reportes, nombre, lugar, localizador, QSL y notas.

- Con el localizador da la distancia y el rumbo desde tu estación, por el camino corto y por el largo.
- Al escribir un indicativo avisa si ya lo tenés en otra ficha.
- El registro es un archivo ADIF, el formato que usan los programas de radio. Se importa sin repetir y se exporta desde el
  menú **Archivo**. Los campos que Ionosphera no usa se conservan.

### Mapa DX

![El mundo desde una estación en Uruguay](docs/mapa-dx.png)

El mundo en proyección acimutal, con tu estación en el centro: el ángulo es el rumbo de la antena y el largo, la distancia.

- Con un clic, un localizador, coordenadas o un indicativo de tus contactos da el rumbo y la distancia por el camino corto y
  por el largo, y a qué hora sale y se pone el Sol en las dos puntas.
- Muestra el día, la noche y la línea gris (el Sol hasta 6° bajo el horizonte) en este momento.
- Marca tus contactos y escuchas que tienen localizador.
- La rueda acerca, y se puede guardar como imagen.

### Onda corta

![Qué hay en onda corta, por señal estimada](docs/onda-corta.png)

Qué emisoras están al aire ahora, a otra hora o en todo el día, según los horarios de la temporada.

- Se busca por emisora, lugar, idioma, banda o señal estimada, o por lo que marca tu radio, con 5 kHz para cada lado.
- Dice el idioma, el horario, desde dónde transmite y hacia dónde, y la distancia y el rumbo desde tu estación. Si el HFCC lo
  publica, también la potencia y el acimut de la antena.
- El mapa muestra los transmisores de la lista: un clic elige el más cercano. Al recorrer la lista con las flechas o pasar el
  puntero por encima, el transmisor se resalta.
- «Buscar su web» busca la emisora por su nombre en DuckDuckGo, porque los horarios no traen su dirección; «El horario» abre EiBi o
  el HFCC.
- Las que marcás con el tilde, o con la barra espaciadora, van a «Mis estaciones». «Anotar la escucha» marca la elegida y la
  abre ahí.

**La señal estimada** dice cuántos dB tendría sobre el ruido en tu lugar, y sirve para ordenar la lista por lo que
probablemente se oiga. Se calcula en tu computadora con la Recomendación UIT-R P.533 y el ruido de la P.372:

- Las **barras** siguen los tres grados de la Recomendación
  [UIT-R F.339](https://www.itu.int/rec/R-REC-F.339/en) para voz en AM con desvanecimiento: una, apenas utilizable; dos,
  aceptable; tres, buena. Está pensada para servicios fijos y móviles, no para radiodifusión: acá es una guía.
- Es la **mediana del mes** para esa hora: no sabe cómo está hoy la ionosfera.
- No cuenta lo que gana la antena de la emisora. La ficha dice cuántos grados se aparta de tu dirección.
- Si no se conoce la potencia no se estima, y queda en blanco.
- Con emisoras todavía no se validó. Con señales de WSPR de un transmisor cerca de Buenos Aires, durante unas semanas,
  ordenó bien las horas con y sin contacto (0,91 de 1). Está en
  [propagation-model](https://github.com/sculptor-astro-soft/propagation-model/blob/main/docs/VALIDACION.md).

**Es lo que dice el horario:** no asegura que transmita, ni que se oiga desde tu lugar. Las dudosas o irregulares llevan un «?».
Los nombres de idiomas y países están en inglés, como los escribe EiBi.

Cada computadora baja los horarios directo de EiBi y del HFCC, y el pronóstico de manchas solares de NOAA, solo al apretar
«Actualizar». Quedan guardados y sirven sin
conexión.

### Mis estaciones

![Tres emisoras marcadas, de bandas distintas](docs/mis-estaciones.png)

Las emisoras que marcaste en «Onda corta», juntas aunque sean de bandas distintas, para seguirlas y anotar cómo se oyeron.

- Las ubica en un mapa del mundo visto desde tu estación, que muestra **hacia dónde apuntar la antena**. Al pasar el puntero por
  la lista se resalta cada una.
- Al lado van **las otras emisiones de esa emisora**, en otras frecuencias y horas, con las que están al aire en negrita. El tilde
  las suma a la lista, y con doble clic se abren en «Onda corta».
- Dice cuáles están al aire ahora, con su transmisor, distancia, rumbo y señal estimada.
- Se anota si la oíste o no, la hora, el reporte SINPO y una nota. La hora se pone sola, y se puede corregir. Se guarda solo.
- El SINPO sigue la escala de la Recomendación [UIT-R SM.1135](https://www.itu.int/rec/R-REC-SM.1135/en). Lo que no se evalúa
  queda con una X.
- Con cada anotación queda la señal que se estimaba para esa hora. **Anotar también las que no se oyeron** sirve para saber si
  la estimación acierta.
- **Cada día es una tarjeta** en la barra izquierda, con lo marcado y lo anotado. Si la noche pasa de las 12, sigue en la misma.
- Las marcas duran mientras el programa está abierto: al abrirlo de nuevo empezás de cero, y la tarjeta queda.

### Clima espacial

![El Sol y sus rayos X, el 27 de diciembre de 2026](docs/solar.png)

Tres pestañas, con los datos del Space Weather Prediction Center de NOAA y las fotos de la sonda SDO, de la NASA:

- **Solar:** rayos X, apagones de radio (R), tormentas de radiación (S), número de manchas, flujo de 10,7 cm, las regiones
  activas con la probabilidad de fulguraciones de cada una, y el pronóstico de tres días. Con **una foto del Sol de hoy**: un
  clic pasa de las manchas a la corona.
- El gráfico de esa pestaña muestra, a elección: rayos X de 24 horas o de 7 días con sus fulguraciones, protones y electrones
  de 7 días, las manchas y el flujo del último mes, el ciclo solar actual con lo que pronostica NOAA, el flujo mes a mes, y las
  manchas desde 1749.
- **Geomagnética:** tormentas (G), índice Kp medido y pronosticado, viento solar, campo magnético (Bz, Bt) y la probabilidad de
  tormenta de los tres días que siguen.
- **Ionosfera:** un mapa de la absorción que causan los rayos X en la capa D, calculada acá con la fórmula de D-RAP, y lo
  que pierde cada banda en tu estación. No incluye la absorción normal del día ni la de las tormentas de radiación.
- **Mapas de MUF, aurora y absorción con los protones**, en la misma pestaña: la MUF de ahora y la pronosticada a 48 horas, de
  a 3 horas, con el valor sobre tu estación y el de cualquier punto al pasar el mouse. El pronóstico es experimental: todavía
  se está midiendo cuánto acierta. Los calcula [propagation-model](https://github.com/sculptor-astro-soft/propagation-model),
  que **todavía no está publicado**: por ahora sirven para quien lo corre en su PC, con el botón «Servicio…».

![La MUF pronosticada para el 27 de diciembre de 2026 a las 18 UTC](docs/muf.png)

**El programa no se conecta por su cuenta:** baja los datos cuando apretás «Actualizar», o cada 10 minutos si lo marcás.
No manda tu ubicación ni tu indicativo; NOAA y la NASA ven tu dirección IP, como cualquier página. Los
gráficos largos se bajan solo si los elegís. Lo último que bajó queda
guardado, y cada dato dice de cuándo es.

### Antenas

![Una Yagi de 5 elementos para 144 MHz](docs/antenas.png)

- **Medidas para cortar** según la frecuencia y el diámetro del conductor: dipolo, V invertida, vertical de ¼ de onda con
  radiales, cuadro, delta y Yagi de 3 y 5 elementos, con la resistencia y la ROE en 50 Ω.
- **Cuentas:** ¼ y ½ onda de cable, ROE a partir de la potencia directa y la reflejada, y PIRE.

Las medidas salen de tablas calculadas con NEC-2 en el vacío (`tools/nec/tablas.py`). Las Yagi son diseños propios, solo
calculados: nadie los construyó todavía. El suelo y lo que haya cerca corren la resonancia, así que conviene cortar un poco más
largo y ajustar midiendo.

### Noticias

Un lector de feeds RSS y Atom: título, fuente, fecha y el resumen que manda cada sitio. El artículo se abre en el navegador.

- Trae La Galena del Sur, URE, The SWLing Post, ARRL y Amateur Radio Newsline; y, apagadas, AmateurRadio.com y DX-World.
- Se marcan las que interesan, y se agrega cualquier otra con su dirección.
- Cada computadora las baja directo de cada sitio, solo al apretar «Actualizar». No baja fotos ni audio.

### Eventos

![Los próximos concursos y fechas de la radio](docs/eventos.png)

Los concursos, el JOTA, el fin de semana de los faros y otras fechas de los próximos doce meses, en la hora de tu PC y en UTC.

- Se ven en una lista o en un **tablero**, con una columna por mes. Un clic muestra los detalles.
- La fecha se calcula con la regla de cada organizador, como «último fin de semana completo de octubre». No se conecta.
- Los botones «Ver las reglas», en los concursos, y «Visitar la web», en lo demás, abren la página del organizador. Conviene mirarla antes de participar, por si cambió.
- Con un «?» van las que el organizador no define del todo.
- Están los que publican su regla y se pudo leer en su página. No están los que fijan la fecha año a año.

### Meteoros

![Las α-Centáuridas, el día de su máximo](docs/meteoros.png)

Un meteoro deja un rastro ionizado que refleja por un instante una señal de VHF. Si sintonizás un transmisor que normalmente no
se oye, porque está bajo tu horizonte, cada meteoro lo deja oír: así se cuentan también de día y con nubes.

- **45 lluvias** del calendario 2027 de la IMO, con las diurnas, que solo se siguen por radio. Dice cuáles están activas, cuándo
  es el máximo y hasta qué altura llega el radiante desde tu lugar.
- Un **tablero** con los próximos doce meses: cada lluvia es una barra del primer al último día de actividad que da la IMO, con un
  triángulo en el máximo. En violeta, las nocturnas; en ocre, las de día. Cuando una termina, otra usa su renglón.
- Para un transmisor, muestra **a qué horas conviene escuchar y hacia dónde apuntar la antena**, que casi nunca es derecho al
  transmisor. Trae tres: el radar de meteoros de Santa Maria (Brasil), sin comprobar que se oiga, y dos que usan los
  observadores de Europa, GRAVES (Francia) y BRAMS (Bélgica). También se agregan a mano.
- **«Buscar FM…»** propone emisoras de FM entre 500 y 1800 km, en frecuencias que ninguna conocida ocupa cerca, y las ordena por los
  reflejos esperados de la lluvia elegida. Por ahora hay listas de **Brasil y Uruguay**; se irán sumando otros países.

  ![Buscar emisoras de FM](docs/buscar-fm.png)

- **Contador:** la barra espaciadora anota un eco corto y la L uno largo. Cada día, en UTC, es una tarjeta en la barra izquierda, y
  lo contado por hora aparece sobre los reflejos esperados.

Los reflejos esperados son un cálculo de geometría y potencia, con la Recomendación
[UIT-R P.843-1](https://www.itu.int/rec/R-REC-P.843/en) para rastros subdensos. **Sirven para comparar horas** de una misma
lluvia: no dicen cuántos se van a oír, no cuentan los meteoros esporádicos ni la antena, y todavía no se compararon con un conteo.

## Instalar

| Sistema | Cómo |
|---|---|
| **GNU/Linux**: Slackware, Debian, Ubuntu, Fedora… | [compilando](#gnulinux) |
| **BSD**: FreeBSD (y GhostBSD), NetBSD | [compilando con `gmake`](#bsd) |
| **Windows** | todavía no hay instalador |

Ionosphera no viene con el instalador de la suite Sculptor Observatorium: se instala aparte.

### Compilar desde el código

```sh
make            # el programa y la herramienta de terminal
make test       # las pruebas del núcleo (no necesitan GTK ni conexión)
make install    # en /usr/local; PREFIX=/usr para /usr, DESTDIR para armar paquetes
```

Hace falta GTK 2.24 (con Cairo y Pango), zlib, gettext (`msgfmt`) y un compilador de C99. `curl` (o `wget`) se usa solo
para bajar los datos de clima espacial y las noticias; sin él, el resto del programa anda igual.

**Si falta algo**, `make` lo avisa antes de compilar y dice qué paquete instalar. Para comprobarlo a mano:

```sh
pkg-config --modversion gtk+-2.0      # tiene que decir 2.24.x
msgfmt --version                      # viene con gettext
```

Otras formas de compilar:

- `make nucleo` compila solo `ionosphera-bandas`, sin GTK.
- `make asan` repite las pruebas con AddressSanitizer y UBSan.

#### GNU/Linux

**Slackware 15.0** (también de 32 bits): en una instalación completa está todo.

```sh
git clone https://github.com/sculptor-astro-soft/ionosphera.git
cd ionosphera
make
make test
su -c "make install"       # o ./ionosphera sin instalar
```

**Debian y Ubuntu:**

```sh
sudo apt install build-essential pkg-config libgtk2.0-dev zlib1g-dev gettext git curl
git clone https://github.com/sculptor-astro-soft/ionosphera.git
cd ionosphera
make
make test
sudo make install          # o ./ionosphera sin instalar
```

**Fedora:** `sudo dnf install gcc make pkgconf-pkg-config gtk2-devel zlib-devel gettext git curl`, y los mismos pasos.

Sin instalar, el programa sale en español: las traducciones al inglés, francés y portugués se ven después de
`make install`.

#### BSD

Todavía no se probó en ningún BSD. Los pasos son los mismos que en las otras aplicaciones de Sculptor Astro Soft.

**FreeBSD** (y GhostBSD), con GNU make. `curl` hace falta para el clima espacial y las noticias: FreeBSD no trae `curl` ni
`wget`.

```sh
pkg install gtk2 pkgconf gettext-tools gmake git curl
git clone https://github.com/sculptor-astro-soft/ionosphera.git
cd ionosphera
gmake
gmake test
gmake install              # en /usr/local (como root, o con sudo o doas)
```

**NetBSD**, con los paquetes de pkgsrc (`pkgin`) y GNU make. GTK y gettext quedan en `/usr/pkg`, y el Makefile los busca
ahí solo:

```sh
pkgin install gtk2+ pkg-config gettext-tools gmake git curl
git clone https://github.com/sculptor-astro-soft/ionosphera.git
cd ionosphera
gmake
gmake test
gmake install              # en /usr/local, como root (su, sudo o doas)
```

**OpenBSD y DragonFly:** lo mismo, con GTK 2 de sus paquetes (en OpenBSD, `pkg_add gtk+2 gettext-tools gmake git curl`) y
`gmake`.

### Actualizar

En la carpeta donde lo clonaste:

```sh
git pull
make
sudo make install
```

Tus estaciones, planes y contactos no se tocan.

### Desinstalar

```sh
./uninstall.sh                               # desde el código fuente
/usr/local/share/ionosphera/uninstall.sh     # sin el código: make install deja una copia
```

Borra **solo Ionosphera**: el programa, sus datos, las traducciones, la entrada del menú, el ícono y la documentación.
Después **pregunta si se borran también tus archivos** (`~/.local/share/ionosphera`, donde está **tu registro de
contactos**, `~/.config/ionosphera` y `~/.cache/ionosphera`); por omisión se conservan. Si hace falta, pide `sudo` (o
`doas`) solo; los archivos que borra son los del usuario que lo llamó.

**Nunca toca lo que comparten todas las aplicaciones de Sculptor Astro Soft** (`~/.config/sculptor-astro-soft`: el idioma y
el perfil del observador).

Busca solo dónde está instalado (si no, en `/usr/local`); para otro lugar, `--prefix`. Sin preguntas: `--purge` borra también
tus archivos y `--keep-data` los conserva; `--dry-run` muestra lo que borraría. `make uninstall` borra solo lo instalado.

## Uso

1. La primera vez pregunta por **tu estación**: el lugar, el país y si sos radioescucha o radioaficionado. Con eso elige
   los planes de banda y centra el Mapa DX. Se cambia con **Estación → Editar mi estación…**
2. Cada tema es una pestaña. Se pasa de una a otra con las teclas 1 a 9, 0, V y M, o desde el menú **Ver**.
3. Para el clima espacial y las noticias hay que apretar **Actualizar**.
4. Un contacto o una escucha se anota con **C**, desde cualquier pestaña, y se guarda con Enter o Ctrl+S.

### Línea de comandos

Sin ventana, y sin GTK (`make nucleo` compila solo esto):

```sh
ionosphera-bandas --pais UY --categoria General 7150
ionosphera-bandas --revisar mi-plan.csv
```

Sin instalar, hay que decirle dónde están los datos: `IONO_DATOS=data ./ionosphera-bandas …`

### Teclas

| Tecla | Qué hace |
|---|---|
| G | ir a una frecuencia: `7150`, `14.2 MHz`, `10.1 GHz` |
| 1 a 9, 0, V, M | las pestañas; V es Eventos y M, Meteoros |
| Espacio | marcar la emisora elegida, en «Onda corta» |
| Espacio, L, Retroceso | mientras se cuentan meteoros: uno corto, uno largo, deshacer |
| C | anotar un contacto o una escucha |
| Ctrl+S | guardar la ficha |
| R | actualizar el clima espacial, o las noticias en su pestaña |
| E, N | editar mi estación, una nueva |
| Ctrl+O | cargar un plan de banda |
| + y −, rueda | acercar y alejar |
| ← →, arrastrar | correr la regla |
| T | de onda larga a onda corta |
| F11, F1 | pantalla completa, la lista de teclas |

## Datos y archivos

| Qué | Dónde |
|---|---|
| Contactos y escuchas (ADIF) | `~/.local/share/ionosphera/contactos.adi`. Conviene incluirlo en tus respaldos |
| Mis estaciones (ADIF) | `~/.local/share/ionosphera/escuchas.adi`. También para los respaldos |
| Meteoros contados (CSV) | `~/.local/share/ionosphera/meteoros.csv`, un renglón por eco. También para los respaldos |
| Transmisores que agregaste | `~/.local/share/ionosphera/transmisores.csv` |
| La copia anterior de cada registro | con el mismo nombre y `.anterior`: como estaba antes de los cambios de la última sesión |
| Estaciones y preferencias | `~/.config/ionosphera/desktop.ini` |
| Planes de banda que cargaste | `~/.config/ionosphera/bandas/` |
| Fuentes de noticias | `~/.config/ionosphera/noticias.ini` |
| Últimas noticias bajadas | `~/.cache/ionosphera/noticias/` (se puede borrar) |
| Últimos datos de NOAA | `~/.cache/ionosphera/noaa/` (se puede borrar) |
| Horarios de onda corta | `~/.cache/ionosphera/emisoras/` (se puede borrar) |
| Datos del programa | `data/` junto al código, o `$PREFIX/share/ionosphera` |

Lee, sin cambiarlos, los lugares del perfil común (`~/.config/sculptor-astro-soft/profile.json`), para no volver a
escribirlos. El idioma se elige una vez para todas las aplicaciones de Sculptor Astro Soft y se guarda en
`~/.config/sculptor-astro-soft/`.

### Hacer un plan de banda

Es un CSV que se corrige con cualquier editor de texto. Lo más fácil es **Archivo → Guardar una copia del plan de mi
país…**, cambiarle el código y los datos, y cargarlo. El formato está explicado en `core/bandas.h`.

Si algo está mal, el programa dice en qué línea. También avisa de los huecos y de los tramos superpuestos, que no
impiden usarlo.

## Créditos

- **Radiodifusión:** UIT-R, [bandas de radiodifusión](https://www.itu.int/en/ITU-R/terrestrial/broadcast/Pages/Bands.aspx).
- **Recomendado:** IARU Región 2, [plan de banda de septiembre de 2020](https://www.iaru.org/wp-content/uploads/2020/10/IARU-Region-2-Band-plan.pdf).
- **Uruguay:** URSEC, Reglamento del Servicio de Radioaficionados, anexo a la Resolución 322/022.
- **Clima espacial:** NOAA Space Weather Prediction Center, [services.swpc.noaa.gov](https://services.swpc.noaa.gov/)
  (dominio público). Absorción: [documentación de D-RAP](https://www.spaceweather.gov/content/global-d-region-absorption-prediction-documentation).
- **Fotos del Sol:** [SDO](https://sdo.gsfc.nasa.gov/data/rules.php), sin derechos reservados. «Courtesy of NASA/SDO and the AIA,
  EVE, and HMI science teams».
- **Número de manchas por mes, desde 1749:** WDC-SILSO, Observatorio Real de Bélgica, Bruselas
  ([sidc.be/SILSO](https://www.sidc.be/SILSO/)), CC BY-NC 4.0: **solo uso no comercial**. Cada PC lo baja del archivo que publica NOAA;
  el programa no lo trae.
- **Noticias:** cada una es de su autor y de su sitio. Ionosphera muestra el resumen del feed y enlaza al original.
- **Antenas:** calculadas con [nec2c](https://www.qsl.net/5b4az/), de Neoklis Kyriazis (dominio público), que es NEC-2 en C.
  El programa no lo incluye ni lo necesita.
- **Registro:** formato [ADIF](https://adif.org) 3.1.6.
- **Horarios de onda corta:** EiBi, de Eike Bierwirth ([eibispace.de](http://www.eibispace.de/)), que permite usarlos, copiarlos
  y distribuirlos. La potencia y el acimut son del HFCC ([hfcc.org](https://new.hfcc.org/data/)): el programa los baja directo y
  no los redistribuye.
- **Señal estimada:** programa de las Recomendaciones UIT-R P.533-14 y P.372, del
  [Grupo de Estudio 3 de la UIT](https://github.com/ITU-R-Study-Group-3/ITU-R-HF), en `terceros/p533`. Se puede usar para
  implementar la Recomendación «free from any copyright assertions»; no tiene garantía. Los cambios están en
  `tools/p533/traer.py`.
- **Lluvias de meteoros:** [2027 Meteor Shower Calendar](https://www.imo.net/files/data/calendar/cal2027.pdf), de la
  International Meteor Organization, editado por Jürgen Rendtel. Source: International Meteor Organization (IMO) –
  [www.imo.net](https://www.imo.net). [Sus condiciones](https://www.imo.net/about/using-imo-data/) permiten usar los datos con ese
  crédito. Son cálculos nuestros, no de la IMO: la deriva de los radiantes, sacada de su tabla 6, los reflejos y la altura.
- **Reflejos en meteoros:** Recomendación UIT-R P.843-1; la ionización según la altura del radiante, Ceplecha y otros (1998),
  *Space Science Reviews* 84, 327. Radar de Santa Maria: [Earth, Planets and Space 72 (2020)](https://doi.org/10.1186/s40623-020-01149-7).
- **Emisoras de FM de Brasil:** [Plano Básico de Radiodifusão](https://informacoes.anatel.gov.br/paineis/radiodifusao), de Anatel. No
  encontramos su licencia: por eso no se redistribuye, y cada PC lo baja de su sitio cuando el usuario lo pide. El archivo visto en
  diciembre de 2026 es de noviembre de 2024. La potencia se limita a la máxima de cada clase
  ([Ato 8104/2022](https://informacoes.anatel.gov.br/legislacao/atos-de-requisitos-tecnicos-de-gestao-do-espectro/2022/1687-ato-8104)).
- **Emisoras de FM de Uruguay:** URSEC, conjunto «Titularidad de servicios de difusión de contenido audiovisual», del
  [Catálogo de Datos Abiertos](https://catalogodatos.gub.uy), con la Licencia de Datos Abiertos – Uruguay. Lo baja cada PC; el
  programa le agrega la posición aproximada de cada localidad, de [GeoNames](https://www.geonames.org) (CC BY 4.0).
- **GRAVES y BRAMS:** [Wikipedia](https://en.wikipedia.org/wiki/Graves_(system)) y
  [BRAMS](https://brams.aeronomie.be/brams-network/dourbes-beacon).
- **Costas y fronteras:** Natural Earth (dominio público).
- **Países:** nombres de Unicode CLDR (© Unicode, Inc., Unicode License). La región de cada uno sale de las líneas del
  Reglamento de Radiocomunicaciones.
- **Presentación:** fuentes Marcellus SC y EB Garamond (SIL Open Font License, en `data/fonts`).
- **Módulos comunes** de Sculptor Astro Soft: `splash`, `i18n`, `app_icon`, `sculptor_icons`, `profile`, `json` y
  `sas_compat`.

De los planes se tomaron los límites, los modos y las potencias; las notas son nuestras.

## Autor

**MSc. Santiago Roland**, astrónomo, [Sculptor Astro Soft](https://sculptor-astro.net).

Para el desarrollo de esta aplicación se utilizó la asistencia de herramientas de inteligencia artificial.

## Licencia

GNU General Public License, versión 3 o posterior (ver [`LICENSE`](LICENSE)). © 2026 Santiago Roland, Sculptor Astro Soft.
