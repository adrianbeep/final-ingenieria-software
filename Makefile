# ---------------------------------------------------------------------------
# Makefile de FALLBACK: compila con g++ directo, sin CMake.
# Es el camino que va a usar el profesor en una maquina sin CMake.
#
# En Windows con MinGW el comando es `mingw32-make` (no existe `make`).
# ---------------------------------------------------------------------------

CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Woverloaded-virtual

# UNICODE/_UNICODE/NOMINMAX NO son opcionales en Windows: ftxui.hpp tiene dos
# `#error` duros sin ellas. En Linux son inofensivas (FTXUI solo las exige bajo
# _WIN32), asi que el Makefile las define SIEMPRE: el mismo Makefile tiene que
# funcionar en las dos plataformas.
DEFS := -DUNICODE -D_UNICODE -DNOMINMAX

# El include del vendor va como `-isystem`: los headers de terceros no tienen
# que ensuciar el build de nuestro codigo con los flags estrictos del proyecto.
INCLUDES := -Iinclude -isystem third_party/ftxui

# El vendor se compila APARTE, con `-w`. Si se compilara en el mismo comando
# que nuestro codigo, el `-w` taparia NUESTROS warnings y el requisito de
# "cero warnings" quedaria sin verificar.
VENDOR_CXXFLAGS := -std=c++17 -w $(DEFS)
VENDOR_INCLUDES := -Ithird_party/ftxui

# -lpthread es obligatorio en Linux (FTXUI usa std::thread). En MinGW es
# opcional, pero el Makefile tiene que funcionar en las dos plataformas.
LDFLAGS := -lpthread

BUILD_DIR := bin

# El paquete portable: el ejecutable y la `data/` JUNTOS, en un arbol que el
# usuario descomprime donde quiere.
#
# Es la version sin CMake del `cpack` de CMakeLists.txt: el Makefile es el
# camino de fallback para una maquina SIN CMake, asi que tambien tiene que
# poder armar el paquete.
#
# La `data/` va AL LADO del ejecutable porque la decision 55 dice que la
# carpeta de datos se busca primero en la carpeta del ejecutable. Y el arbol
# tiene que quedar en una carpeta con permiso de escritura: la aplicacion
# escribe en los `.dat` de trabajo.
DIST_DIR  := dist
DIST_NAME := TurnosMedicos
DIST_DIR_TREE := $(DIST_DIR)/$(DIST_NAME)

# La version sale del archivo VERSION, que es la fuente UNICA de la verdad: el
# CMakeLists.txt lee el MISMO archivo. Asi el numero del paquete no puede
# quedar desactualizado en uno de los dos caminos de build.
#
# `$(file <VERSION)` es la funcion NATIVA de make para leer un archivo: no
# necesita `cat`, `sed` ni `grep`, que en Windows no existen (el shell de make
# ahi es `cmd`). Y `$(shell ...)` con parentesis adentro rompe el parser de
# make ("unterminated call to function"), asi que esta forma es la que
# funciona en las dos plataformas.
#
# OJO: `VERSION` se define ANTES de `DIST_ZIP_NAME`, porque `:=` expande en
# el momento de la asignacion: si se definiera despues, el `.zip` saldria sin
# version.
VERSION := $(file <VERSION)

# El sistema operativo, con el MISMO nombre que usa CPack
# (`CMAKE_SYSTEM_NAME`): asi los dos caminos de build producen el mismo nombre
# de archivo.
#
# OJO: `SO` se define ANTES de `DIST_ZIP_NAME`, porque `:=` expande en el
# momento de la asignacion.
ifeq ($(OS),Windows_NT)
  SO := Windows
else
  SO := Linux
endif

# El nombre del .zip, SIN el directorio: la recipe hace `cd $(DIST_DIR)` antes
# de comprimir, asi que el comando ve el directorio de trabajo ya cambiado.
DIST_ZIP_NAME := $(DIST_NAME)-$(VERSION)-$(SO).zip
DIST_ZIP := $(DIST_DIR)/$(DIST_ZIP_NAME)

# OJO: `VENDOR_OBJ` se define ACA y no arriba, porque `:=` expande en el
# momento de la asignacion: si se declarara antes de `BUILD_DIR`, el
# prefijo quedaria vacio y el objeto se llamaria `/ftxui.o`.
VENDOR_OBJ := $(BUILD_DIR)/ftxui.o

# Por modulo, con wildcard: agregar un .cpp dentro de un modulo NO obliga a
# tocar este archivo.
CORE_SRCS := $(wildcard src/domain/*.cpp) $(wildcard src/utils/*.cpp) $(wildcard src/exceptions/*.cpp)
# Los globs son PLANOS (no recursivos), asi que `src/ui/Pantallas/` va
# aparte: sin esta linea, las pantallas no se compilarian.
UI_SRCS   := $(wildcard src/ui/*.cpp) $(wildcard src/ui/Pantallas/*.cpp)
ENTITIES_SRCS := $(wildcard src/entities/*.cpp)
REPOSITORIES_SRCS := $(wildcard src/repositories/*.cpp)
SERVICES_SRCS := $(wildcard src/services/*.cpp)
MAIN_SRCS := $(wildcard src/*.cpp)
TEST_SRCS := $(wildcard tests/*.cpp)

ALL_SRCS := $(CORE_SRCS) $(UI_SRCS) $(ENTITIES_SRCS) $(REPOSITORIES_SRCS) $(SERVICES_SRCS) $(MAIN_SRCS)

# Los HEADERS son prerrequisitos de los dos ejecutables.
#
# Sin esto, cambiar un `.h` NO recompilaba nada. Este Makefile compila TODOS
# los `.cpp` en un SOLO comando (no hay un objeto por archivo), asi que el
# unico disparador del rebuild era la lista de `.cpp`. Tocar un header
# dejaba el binario viejo en su lugar y `make test` daba un VERDE FALSO: los
# tests pasaban porque se estaba ejecutando el codigo de ANTES del cambio.
#
# Con los headers como prerrequisitos, cualquier cambio recompila. Como no
# hay compilacion incremental, el costo es el mismo que ya se pagaba.
#
# CMake+Ninja ya rastrea las dependencias de los headers: esto es lo que le
# faltaba al Makefile de fallback (el camino del profesor en una maquina sin
# CMake).
HEADERS := $(wildcard include/*.h) $(wildcard include/*/*.h) $(wildcard include/*/*/*.h)

ifeq ($(OS),Windows_NT)
  EXE := .exe
  # `zip` NO existe en Windows: el .zip se arma con Compress-Archive, que es
  # de PowerShell (viene con Windows). En Linux se usa el `zip` de linea de
  # comandos, que esta en la imagen del CI.
  #
  # OJO: el `cd` de la recipe cambia el directorio de trabajo, asi que las
  # rutas del comando van RELATIVAS a `dist/`: `$(DIST_NAME)` (la carpeta) y
  # el nombre del .zip.
  ZIP := powershell -NoProfile -Command Compress-Archive -Path '$(DIST_NAME)' -DestinationPath '$(DIST_ZIP_NAME)' -Force
else
  EXE :=
  ZIP := zip -r $(DIST_ZIP_NAME) $(DIST_NAME)
endif

TARGET      := $(BUILD_DIR)/TurnosMedicos$(EXE)
TEST_TARGET := $(BUILD_DIR)/tests$(EXE)

# --- Comandos de limpieza, portables entre Linux y Windows ---
# En Windows, `del` NO acepta rutas con barra hacia adelante: las interpreta
# como switches (del /q bin/app.exe -> "formato del parametro incorrecto").
# Por eso las rutas se convierten a barra invertida antes de borrarse.
#
# Lo mismo pasa con `mkdir`: `cmd /c mkdir dist/TurnosMedicos` toma
# `/TurnosMedicos` por un switch y falla con "la sintaxis del comando no es
# correcta". Por eso la ruta del arbol del paquete se convierte ACA, una sola
# vez, y se usa esa en todos los comandos de Windows.
ifeq ($(OS),Windows_NT)
  DIST_TREE := $(subst /,\,$(DIST_DIR_TREE))
  MKDIR    := cmd /c mkdir
  DEL_BINS := cmd /c del /q $(subst /,\,$(TARGET)) $(subst /,\,$(TEST_TARGET)) $(subst /,\,$(VENDOR_OBJ)) 2>nul
  DEL_DIR  := cmd /c rmdir /s /q $(subst /,\,$(BUILD_DIR))
  DEL_DIST := cmd /c rmdir /s /q $(subst /,\,$(DIST_DIR)) 2>nul
  # `cp -r` NO existe en Windows: se usa `xcopy`, que esta en el sistema.
  # `xcopy` copia el CONTENIDO de la carpeta cuando la fuente termina en `/e`.
  COPY_BIN := cmd /c copy /y $(subst /,\,$(TARGET)) $(DIST_TREE)
  COPY_DATA := cmd /c xcopy data $(DIST_TREE)\data /e /i /y /q
  COPY_README := cmd /c copy /y README.md $(DIST_TREE)
else
  DIST_TREE := $(DIST_DIR_TREE)
  MKDIR    := mkdir -p
  DEL_BINS := rm -f $(TARGET) $(TEST_TARGET) $(VENDOR_OBJ)
  DEL_DIR  := rm -rf $(BUILD_DIR)
  DEL_DIST := rm -rf $(DIST_DIR)
  COPY_BIN := cp $(TARGET) $(DIST_DIR_TREE)/
  COPY_DATA := cp -r data $(DIST_DIR_TREE)/data
  COPY_README := cp README.md $(DIST_DIR_TREE)/
endif

.PHONY: all run test clean distclean rebuild dist

all: $(TARGET)

$(BUILD_DIR):
	-$(MKDIR) $(BUILD_DIR)

# El objeto del vendor se compila SOLO, con `-w`: si compartiera comando con
# nuestro codigo, el `-w` taparia nuestros propios warnings.
$(VENDOR_OBJ): third_party/ftxui/ftxui.cpp | $(BUILD_DIR)
	$(CXX) $(VENDOR_CXXFLAGS) $(VENDOR_INCLUDES) -c $< -o $@

# El ejecutable linkea REPOSITORIES_SRCS y SERVICES_SRCS porque el `main` arma
# el CONTEXTO: los tres repositorios (los objetos que implementan el CRUD y la
# baja logica) y el servicio de turnos.
$(TARGET): $(ALL_SRCS) $(HEADERS) $(VENDOR_OBJ) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(DEFS) $(INCLUDES) $(ALL_SRCS) $(VENDOR_OBJ) -o $@ $(LDFLAGS)

run: $(TARGET)
	$(TARGET)

test: $(TEST_TARGET)
	$(TEST_TARGET)

# El binario de tests NO linkea src/main.cpp: habria dos main().
# Linkea UI_SRCS porque los tests de la UI ejercitan la capa `ui` (la paleta,
# el menu, las validaciones de `ui::Consola`, el campo de entrada, la tabla).
# Linkea ENTITIES_SRCS porque los tests de la Fase 2 ejercitan las entidades.
# Linkea REPOSITORIES_SRCS porque los tests de la Fase 5 ejercitan los
# repositorios (el template `RepositorioCRUD` es header-only, pero los tres
# repositorios concretos tienen .cpp).
# Linkea SERVICES_SRCS porque los tests de la Fase 5 ejercitan las reglas de
# negocio del servicio de turnos (que, a diferencia de los demas modulos, si
# tiene .cpp).
# Linkea `$(VENDOR_OBJ)` porque `UI_SRCS` ya usa simbolos de FTXUI (el motor
# y las pantallas), y `$(DEFS)` porque los headers de FTXUI tienen dos
# `#error` duros en Windows sin `UNICODE`/`_UNICODE`/`NOMINMAX`.
$(TEST_TARGET): $(TEST_SRCS) $(CORE_SRCS) $(UI_SRCS) $(ENTITIES_SRCS) $(REPOSITORIES_SRCS) $(SERVICES_SRCS) $(HEADERS) $(VENDOR_OBJ) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(DEFS) $(INCLUDES) $(TEST_SRCS) $(CORE_SRCS) $(UI_SRCS) $(ENTITIES_SRCS) $(REPOSITORIES_SRCS) $(SERVICES_SRCS) $(VENDOR_OBJ) -o $@ $(LDFLAGS)

# El prefijo `-` hace que make NO falle si el archivo no existe: `del` y
# `rmdir` devuelven error cuando el destino no esta, y un `make clean` sobre
# un arbol ya limpio tiene que terminar en 0 igual.
#
# `clean` borra tambien el objeto del vendor (`$(VENDOR_OBJ)`): si no lo
# borrara, un `make clean && make` podria reusar un `.o` viejo y el criterio
# "make clean && make && make run funciona en una maquina limpia" dejaria de
# cumplirse sin que nadie se entere.
clean:
	-$(DEL_BINS)

distclean: clean
	-$(DEL_DIR)

rebuild: distclean all

# ---------------------------------------------------------------------------
# `make dist`: el paquete PORTABLE, sin CMake.
#
# Es el equivalente del `cpack` de CMakeLists.txt para una maquina que NO
# tiene CMake. Arma el mismo arbol: el ejecutable y la `data/` juntos.
#
# El orden importa: primero se borra el `dist/` viejo (si no, la `data/` de la
# version anterior se queda mezclada con la nueva), después se copia el
# ejecutable, la `data/` y el README, y al final se comprime.
# ---------------------------------------------------------------------------
dist: $(TARGET)
	-$(DEL_DIST)
	$(MKDIR) $(DIST_TREE)
	$(COPY_BIN)
	$(COPY_DATA)
	$(COPY_README)
	cd $(DIST_DIR) && $(ZIP)
	@echo "Paquete portable: $(DIST_ZIP)"
