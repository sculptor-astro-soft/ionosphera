#!/bin/sh
# probar.sh — prueba Ionosphera en esta computadora, con los datos reales, y arma un informe.
# Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
#
#   sh tools/probar.sh                 todo, y al final abre la ventana
#   sh tools/probar.sh --sin-ventana
#
# Trabaja solo dentro de esta carpeta, en prueba/: no instala nada y no pide permisos de administrador. Baja datos públicos
# de NOAA, la NASA, el GFZ, wspr.live y los feeds de noticias. El informe no lleva tu estación, tus contactos ni tu nombre de usuario.
cd "$(dirname "$0")/.." || exit 1
VENTANA=1
[ "$1" = --sin-ventana ] && VENTANA=0
MK=make
command -v gmake >/dev/null 2>&1 && MK=gmake
D=prueba
rm -rf "$D"
mkdir -p "$D/noaa" "$D/feeds" || exit 1
I=$D/informe.txt
AGENTE="Ionosphera/prueba (+https://github.com/sculptor-astro-soft/ionosphera)"

# Escribe en la pantalla y en el informe, con ~ en lugar de la carpeta personal.
di() { sed "s|$HOME|~|g" | tee -a "$I"; }
titulo() { printf '\n== %s ==\n' "$1" | di; }
bajar() {                       # url destino
    if command -v curl >/dev/null 2>&1; then
        curl -sSfL -A "$AGENTE" --connect-timeout 15 --max-time 90 -o "$2" -w '%{http_code}, %{size_download} bytes, %{time_total} s\n' "$1" 2>&1
    else
        wget -nv -U "$AGENTE" -T 60 -t 1 -O "$2" "$1" 2>&1 | tail -1
    fi
}

titulo "Sistema"
{
    uname -srm
    for f in /etc/slackware-version /etc/debian_version; do [ -f "$f" ] && echo "$f: $(cat "$f")"; done
    [ -f /etc/os-release ] && grep '^PRETTY_NAME' /etc/os-release
    date -u '+%Y-%m-%d %H:%M UTC'
    [ -r /proc/meminfo ] && grep -E '^Mem(Total|Available)' /proc/meminfo
    [ -r /proc/cpuinfo ] && { grep -m1 '^model name' /proc/cpuinfo; grep -qw sse2 /proc/cpuinfo && echo "SSE2: sí" || echo "SSE2: no"; }
    ${CC:-cc} --version 2>&1 | head -1
    $MK --version 2>&1 | head -1
    echo "GTK $(pkg-config --modversion gtk+-2.0 2>&1 | head -1), Cairo $(pkg-config --modversion cairo 2>&1 | head -1), Pango $(pkg-config --modversion pango 2>&1 | head -1)"
    python3 --version 2>&1
    (curl --version 2>/dev/null || wget --version 2>/dev/null || echo "faltan curl y wget") | head -1
    echo "LANG=$LANG LC_ALL=$LC_ALL"
    echo "commit $(git log -1 --format='%h %ad' --date=short 2>/dev/null)"
} 2>&1 | di

titulo "Compilar"
$MK clean >/dev/null 2>&1
$MK > "$D/compilar.txt" 2>&1
r=$?
{ echo "salida $r, avisos del compilador: $(grep -c 'warning:' "$D/compilar.txt")"; [ $r = 0 ] || tail -25 "$D/compilar.txt"; } | di
[ $r = 0 ] && grep 'warning:' "$D/compilar.txt" | head -10 | di

titulo "Pruebas del núcleo"
$MK test 2>&1 | tail -5 | di
titulo "Pruebas con AddressSanitizer (si el compilador lo trae)"
$MK asan 2>&1 | tail -3 | di

${CC:-cc} -std=gnu99 -O2 -D_FILE_OFFSET_BITS=64 -o "$D/probar" tools/probar.c core/clima.c core/noticias.c core/json.c core/sas_compat.c -lm 2>&1 | di

titulo "NOAA, lo que usa el escritorio"
S=https://services.swpc.noaa.gov
for x in escalas=products/noaa-scales.json rayos=json/goes/primary/xrays-1-day.json kp=products/noaa-planetary-k-index-forecast.json \
         velocidad=products/summary/solar-wind-speed.json campo=products/summary/solar-wind-mag-field.json flujo=products/summary/10cm-flux.json; do
    printf '  %-10s %s\n' "${x%%=*}" "$(bajar "$S/${x#*=}" "$D/noaa/${x%%=*}.json")" | di
done
"$D/probar" clima "$D/noaa" 2>&1 | di

titulo "Feeds de noticias"
n=0
for u in https://lagalenadelsur.com/feed/ https://www.ure.es/noticias-generales/feed/ https://swling.com/blog/feed/ https://www.arrl.org/arrl.rss \
         'https://www.arnewsline.org/?format=rss' https://www.amateurradio.com/feed/ https://www.dx-world.net/feed/; do
    n=$((n + 1))
    printf '%s: %s\n' "$u" "$(bajar "$u" "$D/feeds/$n.xml")" | di
    [ -s "$D/feeds/$n.xml" ] && "$D/probar" feed "$D/feeds/$n.xml" 2>&1 | di
done

titulo "Servicio: pruebas y archivador con las fuentes reales"
if command -v python3 >/dev/null 2>&1; then
    (cd servicio && python3 prueba_archivar.py 2>&1 | tail -4) | di
    (cd servicio && IONO_SALIDA="../$D/servicio" python3 archivar.py 2>&1 | tail -40) | di
    titulo "Datos para comparar los modelos (unos minutos)"
    (cd servicio && python3 prueba_validacion.py 2>&1 | tail -3) | di
    (cd servicio && IONO_SALIDA="../$D/servicio" python3 bajar_validacion.py 2>&1) | di
    du -sh "$D/servicio" 2>/dev/null | di
fi

if [ $VENTANA = 1 ] && [ -x ./ionosphera ] && [ -n "$DISPLAY$WAYLAND_DISPLAY" ]; then
    titulo "La ventana"
    cat <<'FIN'
Se abre Ionosphera. Probá, y después cerrala:
  1. Actividad solar (4):  apretá «Actualizar». Mirá también Geomagnética (5) e Ionosfera (6)
  2. Noticias (8):         apretá «Actualizar», elegí una y abrila en el navegador
  3. Mapa DX (3):          la rueda, y un clic en otro continente
  4. Contactos (2):        si querés, anotá uno y borralo
FIN
    touch "$D/marca"
    ./ionosphera > "$D/ventana.txt" 2>&1
    { echo "salida $?, líneas de aviso: $(wc -l < "$D/ventana.txt")"; sort "$D/ventana.txt" | uniq -c | sort -rn | head -20; } | di
    C=${XDG_CACHE_HOME:-$HOME/.cache}/ionosphera
    { echo "bajado desde la ventana: NOAA $(find "$C/noaa" -name '*.json' -newer "$D/marca" 2>/dev/null | wc -l) de 6, noticias $(find "$C/noticias" -name '*.xml' -newer "$D/marca" 2>/dev/null | wc -l)"; } | di
fi

rm -f "$D/probar" "$D/marca"
for f in compilar ventana; do [ -f "$D/$f.txt" ] && sed "s|$HOME|~|g" "$D/$f.txt" > "$D/x" && mv "$D/x" "$D/$f.txt"; done
tar czf informe-ionosphera.tar.gz "$D" && printf '\nListo. El informe está en %s\n' "$(pwd)/informe-ionosphera.tar.gz ($(du -h informe-ionosphera.tar.gz | cut -f1))"
