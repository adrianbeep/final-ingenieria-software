#pragma once

#include <filesystem>
#include <string>

// ---------------------------------------------------------------------------
// DONDE ESTAN LOS DATOS DE LA APLICACION
//
// La aplicacion guarda sus datos en una carpeta `data/` con los tres archivos
// (`pacientes.dat`, `medicos.dat`, `turnos.dat`) y la semilla al lado, en
// `data/ejemplo/`.
//
// La pregunta es de donde sale esa `data/`, y hay TRES formas de tenerla:
//
//   1. En el flujo de DESARROLLO y en el del CI: el repositorio esta clonado
//      y se corre desde su raiz, donde la `data/` esta.
//
//   2. Con la aplicacion INSTALADA: el ejecutable y la `data/` van juntos, y
//      la `data/` esta en la MISMA carpeta que el ejecutable.
//
//   3. Con el ejecutable dentro de `bin/` (que es como lo deja el build) o
//      de `build/bin/` (CMake) y los datos en la raiz del repo: la `data/`
//      esta DOS o TRES niveles mas arriba.
//
// Con la ruta RELATIVA de antes ("data/pacientes.dat") solo funcionaba el
// caso 1: la ruta relativa se resuelve contra el DIRECTORIO DE TRABAJO, no
// contra el ejecutable. Por eso, instalada, la aplicacion no encontraba sus
// datos (y el error que salia, sobre un "archivo temporal", no decia nada).
//
// La regla es una sola: se mira, en este orden, la primera carpeta que tenga
// la `data/` adentro.
// ---------------------------------------------------------------------------
namespace rutas {

// La carpeta donde esta el `data/` de ESTA ejecucion.
//
// Lanza `ExcepcionSistema` si no se encuentra en ninguna carpeta candidata:
// el mensaje dice DONDE se busco, para que el error sea util.
std::filesystem::path carpetaDeDatos();

// La carpeta donde esta el ejecutable.
//
// En Windows sale de `GetModuleFileNameW` y en Linux de `/proc/self/exe`.
// NO sale de `argv[0]`: si el ejecutable se invoca por el PATH
// ("TurnosMedicos"), `argv[0]` es el nombre pelado, sin carpeta.
//
// Si la plataforma no dice nada, se devuelve una ruta vacia: la busqueda
// sigue funcionando con el directorio de trabajo.
std::filesystem::path carpetaDelEjecutable();

// La busqueda, con el directorio de trabajo y la carpeta del ejecutable
// dados. Esta es la que se prueba: la de arriba es esta con los valores
// reales del proceso.
std::filesystem::path carpetaDeDatos(const std::filesystem::path& directorioDeTrabajo,
                                     const std::filesystem::path& carpetaDelEjecutable);

// La ruta de un archivo de datos, dentro de la carpeta de datos.
//
// Es lo que usa `main.cpp`: el que arma la aplicacion dice QUE archivo
// quiere ("pacientes.dat") y no donde esta la carpeta `data/`. El layout del
// disco es de la capa de rutas, no del punto de entrada.
std::filesystem::path archivoDeDatos(const std::string& nombre);

} // namespace rutas
