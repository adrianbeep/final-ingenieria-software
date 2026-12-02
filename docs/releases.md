# Publicar una release

Como se publica una release de **TurnosMedicos**, paso a paso.

La release es un **.zip portable** por sistema operativo: el ejecutable y la
`data/` juntos. El generador es CPack (`.github/workflows/release.yml`).

---

## EL ORDEN IMPORTA: primero el merge, DESPUES el tag

**Este es el paso que mas se olvida, y el que mas duele cuando se olvida.**

El tag **NO** puede apuntar al commit de la rama del PR: ese commit se
squashea al mergear y **cambia de SHA**. Un tag sobre el commit viejo queda
apuntando a un commit que no existe en `main`, y la release queda colgando de
un commit que nadie puede encontrar en el historial.

El orden correcto es:

```
1. Editar VERSION con la nueva version, y commitearlo
2. Abrir el PR y mergearlo (squash)
3. Actualizar main:  git checkout main && git pull
4. Taggear SOBRE MAIN: git tag v1.1.0 && git push origin v1.0.0
5. El workflow se dispara solo y publica la release
```

### Como se comprueba que quedo bien

```bash
# El tag tiene que apuntar al MISMO commit que la punta de main:
git rev-list -n 1 v1.1.0
git rev-parse origin/main
# Las dos lineas tienen que ser IGUALES.
```

Si no son iguales, el tag quedo mal: se borra y se vuelve a hacer el paso 4.

```bash
git tag -d v1.1.0
git push origin --delete v1.1.0
gh release delete v1.1.0 --yes
```

---

## Los pasos, en detalle

### 1. La version

La version sale del archivo [`VERSION`](../VERSION), que es la fuente unica de
la verdad: el `CMakeLists.txt` y el `Makefile` de fallback leen el MISMO
archivo. Para una version nueva, se edita ese archivo:

```
1.1.0
```

Y el `README.md`, que dice "Las 56 decisiones" y otros numeros, se actualiza
si el cambio lo toca.

### 2. El PR

El cambio de `VERSION` va en un PR normal, con su issue (el repo exige que
todo PR referencie un issue con la label `status:approved`).

El CI tiene que pasar: los tests van **antes** de empaquetar, asi que un
commit que no los pasa nunca llega a un `.zip`.

### 3. El merge

```bash
gh pr merge <N> --squash --delete-branch
```

Despues:

```bash
git checkout main
git pull --ff-only origin main
```

### 4. El tag

```bash
git tag v1.1.0
git push origin v1.1.0
```

El workflow `.github/workflows/release.yml` se dispara con el push del tag.

---

## Que hace el workflow

1. **Verifica que el tag coincida con `VERSION`.** Si el tag dice `v1.1.0` y el
   archivo dice `1.0.0`, para con un error: publicar una release `v1.1.0` con
   un paquete adentro que se llama `1.0.0` es confuso, y el que descarga no
   sabe cual de los dos numeros es el bueno.
2. Compila en Linux y en Windows, y corre los tests.
3. Arma los dos `.zip` con CPack y los sube como artefactos del run.
4. Crea la release y adjunta los `.zip`.

Los `.zip` quedan tambien como artefactos del run: se pueden bajar desde la
pestana **Actions** sin esperar a que exista la release.

Los nombres salen del archivo `VERSION` mas el sistema operativo:

```
TurnosMedicos-1.1.0-Linux.zip
TurnosMedicos-1.1.0-Windows.zip
```

---

## ARMAR EL PAQUETE EN LOCAL (sin publicar nada)

Con CMake (el camino principal):

```bash
cmake -S . -B build -G Ninja && cmake --build build
ctest --test-dir build
cpack --config build/CPackConfig.cmake   # deja el .zip en la raiz del repo
```

Con el Makefile de fallback (sin CMake):

```bash
make
make test
make dist          # deja el .zip en dist/
```

Los dos producen el mismo nombre de archivo.

### La prueba que de verdad importa

No alcanza con que el `.zip` se arme: hay que **descomprimirlo y correrlo desde
otro directorio de trabajo**, que es lo que hace el usuario.

```bash
# En Windows
$tmp = "$env:TEMP\prueba-instalacion"
Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
Expand-Archive TurnosMedicos-1.1.0-Windows.zip -DestinationPath $tmp
# Se corre desde OTRA carpeta: la app tiene que encontrar sus datos sola.
Push-Location $env:TEMP
& "$tmp\TurnosMedicos-1.1.0-Windows\TurnosMedicos.exe"
Pop-Location
```

Si arranca y muestra el menu, la `data/` se encontro sola (es la decision 55:
primero el directorio de trabajo, despues la carpeta del ejecutable y hasta
tres niveles mas arriba).

---

## Si algo falla

### El workflow falla en el job de Windows

El shell por defecto de `windows-latest` es **PowerShell**, donde la sintaxis
de bash no existe. Todo step que use sintaxis de bash tiene que declarar
`shell: bash`, y lo que instale paquetes con `apt` tiene que estar protegido
por la condicion del runner (en Windows esas herramientas ya estan).

### `gh release create` falla con "not a git repository"

El job de la release necesita `actions/checkout`: el comando busca el remote
y la etiqueta en el `.git`.

### El paquete sale sin version

En el `Makefile`, `:=` expande en el momento de la asignacion: si `VERSION` se
define **despues** de la variable que la usa, el `.zip` sale sin version. El
orden de las variables importa.
