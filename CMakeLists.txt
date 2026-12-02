cmake_minimum_required(VERSION 3.16)

# La version sale del archivo VERSION, que es la fuente UNICA de la verdad:
# el CMakeLists.txt y el Makefile de fallback leen el MISMO archivo, asi que
# el numero del paquete no puede quedar desactualizado en uno de los dos.
#
# OJO: el archivo VERSION tiene que ser UNA linea con el numero y nada mas
# (el Makefile lo lee con `$(file <VERSION)`). Para cambiar la version de una
# release se edita ese archivo, y el procedimiento completo esta en
# `docs/releases.md`.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION)
string(STRIP "${APP_VERSION}" APP_VERSION)

project(TurnosMedicos VERSION ${APP_VERSION} LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Estandar: C++17 estricto. EXTENSIONS OFF a proposito (-std=c++17, no gnu++17).
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Tipo de build" FORCE)
endif()

# Los binarios caen en build/bin y build/lib (por eso el .gitignore ignora build/)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# ---------------------------------------------------------------------------
# Warnings: "compila sin warnings" es un REQUISITO de la consigna, no una
# promesa. Estos flags lo convierten en una propiedad del build.
#   -Wnon-virtual-dtor    -> avisa si una base con metodos virtuales no tiene
#                             destructor virtual (el error que exige el issue #3)
#   -Woverloaded-virtual  -> cubre el friend operator<< + fromRegistro
#   -Wshadow              -> variables que se pisan entre si
# ---------------------------------------------------------------------------
add_library(warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(warnings INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wnon-virtual-dtor
    -Woverloaded-virtual
  )
endif()

# ---------------------------------------------------------------------------
# FTXUI: la libreria de TUI, vendorizada en third_party/ftxui.
#
# El codigo de terceros se compila como un target PROPIO, con `-w`:
#   -w         -> los warnings del codigo de terceros NO son nuestros. El
#                 requisito "compila limpio sin warnings" es del codigo del
#                 proyecto, y sigue intacto para el nuestro.
#   SYSTEM     -> el include del vendor se pasa como `-isystem`, asi que los
#                 headers de terceros no ensucian el build de nuestros .cpp
#                 con los flags estrictos del proyecto.
#
# UNICODE/_UNICODE/NOMINMAX son obligatorias en Windows: ftxui.hpp tiene dos
# `#error` duros sin ellas. En Linux son inofensivas (FTXUI solo las exige bajo
# _WIN32), asi que aca se limitan a WIN32.
# ---------------------------------------------------------------------------
find_package(Threads REQUIRED)

add_library(ftxui STATIC third_party/ftxui/ftxui.cpp)
target_include_directories(ftxui SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ftxui")
target_compile_options(ftxui PRIVATE -w)
if(WIN32)
  target_compile_definitions(ftxui PUBLIC UNICODE _UNICODE NOMINMAX)
endif()
target_link_libraries(ftxui PUBLIC Threads::Threads)

# ---------------------------------------------------------------------------
# Modulos.
# file(GLOB ... CONFIGURE_DEPENDS) para que agregar una clase NUEVA dentro de
# un modulo NO obligue a tocar este archivo.
#
# Topologia COMPLETA (cada fase agrega su target aca):
#   core        STATIC    src/domain + src/utils + src/exceptions   [Fase 1]
#   ui          STATIC    src/ui                                     [Fase 0/1/6]
#   medicos     STATIC    src/entities/Medico.cpp                    [Fase 2]
#   pacientes   STATIC    src/entities/Paciente.cpp                  [Fase 2]
#   turnos      STATIC    src/entities/Turno.cpp                     [Fase 2]
#   structures  INTERFACE  templates header-only (ArbolBST, ListaEnlazada) [Fase 3]
#   persistencia INTERFACE  ArchivoTexto<T> es template              [Fase 4]
#   repositorios INTERFACE  IRepositorio<T>, IRepositorioBajaLogica<T> y
#                           RepositorioCRUD<T> son templates           [Fase 5]
#   servicios   STATIC    src/services/ServicioTurnos.cpp            [Fase 5]
# ---------------------------------------------------------------------------

# --- core: dominio + utilidades + excepciones ---
# Es un target STATIC, no INTERFACE: por eso puede usar PUBLIC para propagar
# las opciones de `warnings` (un target INTERFACE solo puede ser DESTINO de
# target_link_libraries, nunca origen).
file(GLOB CORE_SRCS CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/src/domain/*.cpp"
     "${CMAKE_CURRENT_SOURCE_DIR}/src/utils/*.cpp"
     "${CMAKE_CURRENT_SOURCE_DIR}/src/exceptions/*.cpp")
add_library(core STATIC ${CORE_SRCS})
target_include_directories(core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(core PUBLIC warnings)

# --- ui: consola, menu, tema ---
# Los globs son PLANOS (no recursivos), asi que `src/ui/Pantallas/` va
# aparte: sin esta linea, las pantallas no se compilarian.
file(GLOB UI_SRCS CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp"
     "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/Pantallas/*.cpp")
add_library(ui STATIC ${UI_SRCS})
target_include_directories(ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
# `ui` NECESITA FTXUI: el motor (`Terminal`, `Aplicacion`) y las pantallas
# usan `ftxui::Element`. El link es PUBLIC para que los tests, que linkean
# `ui`, reciban FTXUI (y `Threads::Threads`) transitivamente.
#
# `ui` tambien necesita los REPOSITORIOS (las interfaces que usan el
# contexto y el motor CRUD) y los SERVICIOS (el motor CRUD arma la ficha con
# los turnos del servicio de turnos). No hay ciclo: los servicios no
# dependen de la interfaz.
#
# Y necesita los repositorios CONCRETOS: el contexto los expone y las
# pantallas los consultan para aplicar las reglas de busqueda (que viven en
# el repositorio y no en la pantalla). `repositorios_concretos` no depende de
# `ui`, asi que tampoco hay ciclo.
target_link_libraries(ui PUBLIC core warnings ftxui Threads::Threads repositorios repositorios_concretos servicios)

# --- Entidades: medico, paciente y turno ---
# Son tres targets y no uno solo porque son modulos independientes: cada uno
# depende de `core` (donde estan `Especialidad`, `Fecha`, `Hora`, `Utils` y las
# excepciones) y ninguno depende de los otros dos.
#
# `Persona` NO tiene target propio: es header-only (ver include/entities/
# Persona.h), asi que su codigo entra en cada uno de los tres.
add_library(medicos STATIC src/entities/Medico.cpp)
target_include_directories(medicos PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(medicos PUBLIC core warnings)

add_library(pacientes STATIC src/entities/Paciente.cpp)
target_include_directories(pacientes PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(pacientes PUBLIC core warnings)

add_library(turnos STATIC src/entities/Turno.cpp)
target_include_directories(turnos PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(turnos PUBLIC core warnings)

# --- structures: templates header-only (ArbolBST, ListaEnlazada) ---
# Es un target INTERFACE porque los dos TAD son TEMPLATES: un template no se
# puede compilar sin conocer `T`, asi que viven en headers y no hay .cpp que
# compilar.
#
# OJO: un target INTERFACE solo puede ser DESTINO de target_link_libraries,
# nunca origen. Por eso aca no hay `target_link_libraries(structures ...)`.
add_library(structures INTERFACE)
target_include_directories(structures INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")

# --- persistencia: ArchivoTexto<T>, template header-only ---
# Mismo caso que `structures`: `ArchivoTexto<T>` es un TEMPLATE, asi que vive
# entero en include/persistence/ArchivoTexto.h y no hay .cpp que compilar.
#
# A diferencia de `structures`, este SI propaga dependencias: usa
# `Utils::separar` y `DatoInvalidoException`, que estan en `core`, y la
# `ListaEnlazada<T>` (la representacion en memoria del archivo de datos),
# que esta en `structures`. Se declara con la palabra clave INTERFACE, que es
# la unica valida para un target INTERFACE: lo que se lista aca lo reciben
# TODOS los que enlacen con `persistencia` (incluidos sus directorios de
# include y la libreria `core`).
add_library(persistencia INTERFACE)
target_include_directories(persistencia INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(persistencia INTERFACE core structures)

# --- repositorios: las interfaces y el template CRUD ---
# `IRepositorio<T>`, `IRepositorioBajaLogica<T>` y `RepositorioCRUD<T>` son
# TEMPLATES: sin conocer `T` no se pueden compilar, asi que viven enteros en
# include/repositories/ y no hay .cpp que compilar. Es el mismo caso que
# `structures` y `persistencia`, asi que el target es INTERFACE.
#
# Este target es SOLO la parte header-only. Los tres repositorios concretos
# (pacientes, medicos y turnos) SI tienen .cpp, asi que van en un target
# STATIC aparte, `repositorios_concretos`, que es el que enlazan los tests y
# el ejecutable.
#
# A diferencia de `structures`, este SI propaga dependencias: el template
# CRUD usa `ArbolBST` (structures) y `ArchivoTexto` (persistencia), y las
# excepciones del dominio (core).
add_library(repositorios INTERFACE)
target_include_directories(repositorios INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(repositorios INTERFACE core structures persistencia warnings)

# --- repositorios concretos: pacientes, medicos y turnos ---
# Es un target STATIC, no INTERFACE, porque los tres repositorios tienen
# metodos que NO son de template (`bajaLogica`, `reactivar`): hay codigo que
# compilar y que empaquetar en una libreria.
#
# Los tres son modulos del mismo tipo (un repositorio por entidad), asi que
# van juntos en UNA sola libreria: comparten la implementacion de la baja
# logica (`BajaLogicaCompartida`), que es la misma para pacientes y medicos.
file(GLOB REPOSITORIOS_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/repositories/*.cpp")
add_library(repositorios_concretos STATIC ${REPOSITORIOS_SRCS})
target_include_directories(repositorios_concretos PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(repositorios_concretos PUBLIC core structures persistencia repositorios warnings)

# --- servicios: las reglas de negocio ---
# A diferencia de los modulos anteriores, este target es STATIC y NO
# INTERFACE: `ServicioTurnos` no es un template, asi que hay codigo que
# compilar y que empaquetar en una libreria.
#
# Enlaza con `core` (de ahi vienen `Fecha`, `Hora`, `Utils` y las
# excepciones), con `repositorios` (las interfaces `IRepositorio<T>`, que es
# contra lo que el servicio escribe) y con las tres entidades, porque el
# servicio construye turnos y consulta pacientes y medicos.
file(GLOB SERVICES_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/services/*.cpp")
add_library(servicios STATIC ${SERVICES_SRCS})
target_include_directories(servicios PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(servicios PUBLIC core pacientes medicos turnos repositorios warnings)

# --- Ejecutable principal. Sin logica de negocio (requisito 9 de la consigna). ---
# Enlaza `repositorios_concretos` porque el `main` arma los tres
# repositorios (son la composicion de la aplicacion) y `ui` porque las
# pantallas y el motor viven ahi.
add_executable(TurnosMedicos src/main.cpp)
target_include_directories(TurnosMedicos PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(TurnosMedicos PRIVATE ui warnings ftxui Threads::Threads repositorios_concretos)

# ---------------------------------------------------------------------------
# Tests. El objetivo existe desde la Fase 0 para que la Fase 1 solo AGREGUE
# archivos de test, sin tocar el build.
# ---------------------------------------------------------------------------
enable_testing()
file(GLOB TEST_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
add_executable(tests ${TEST_SRCS})
target_include_directories(tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(tests PRIVATE core ui medicos pacientes turnos structures persistencia repositorios repositorios_concretos servicios warnings)
add_test(NAME tests COMMAND tests)

# ---------------------------------------------------------------------------
# INSTALACION: el ejecutable y la data/ JUNTOS, en un arbol portable.
#
# El ejecutable va en la RAIZ del arbol instalado y la `data/` en una carpeta
# `data/` AL LADO de el. No es arbitrario: la decision 55 dice que la carpeta
# de datos se busca primero en la carpeta del ejecutable, asi que esta es la
# disposicion que la aplicacion encuentra sola.
#
# OJO: la `data/` que se instala es la de trabajo (los tres `.dat` y la
# semilla en `data/ejemplo/`). La aplicacion ESCRIBE en los `.dat` de trabajo,
# asi que el arbol instalado tiene que estar en una carpeta con permiso de
# escritura: por eso el paquete es PORTABLE (el usuario lo descomprime donde
# quiere) y no un instalador del sistema.
#
# El arbol instalado es:
#
#   TurnosMedicos/
#     TurnosMedicos(.exe)   <- el ejecutable
#     data/                  <- los datos y la semilla
#     README.md
# ---------------------------------------------------------------------------
install(TARGETS TurnosMedicos RUNTIME DESTINATION .)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data/" DESTINATION data)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/README.md" DESTINATION .)

# ---------------------------------------------------------------------------
# CPACK: el generador que arma el .zip que se descarga.
#
# ZIP y no DEB/NSIS/WiX a proposito:
#
#   - ZIP funciona IGUAL en Windows y en Linux, desde la misma maquina: el
#     mismo `cpack` genera los dos paquetes. Los otros generadores son
#     especificos de una plataforma.
#   - Es PORTABLE: el .zip se descomprime donde el usuario quiera y la
#     aplicacion encuentra sus datos (decision 55). Un instalador del sistema
#     (MSI, .deb) pondria el ejecutable en una carpeta del sistema, que en
#     Windows es de SOLO LECTURA, y la aplicacion no podria guardar los datos.
#
# El nombre del paquete lleva la version: `TurnosMedicos-1.0.0-<SO>.zip`.
# ---------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "TurnosMedicos")
set(CPACK_PACKAGE_VENDOR "TurnosMedicos")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Sistema de turnos medicos")
set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CMAKE_SYSTEM_NAME}")
set(CPACK_GENERATOR "ZIP")
# La carpeta que queda DENTRO del zip se llama como el paquete: al
# descomprimir, el usuario ve `TurnosMedicos/` y no una carpeta generica.
set(CPACK_PACKAGE_DIRECTORY_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY TRUE)
set(CPACK_VERBATIM_VARIABLES TRUE)
include(CPack)
