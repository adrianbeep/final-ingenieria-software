#include "utils/RutasDeDatos.h"

#include "exceptions/ExcepcionesSistema.h"

#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
// `GetModuleFileNameW` y `MAX_PATH` viven aqui. En Windows el PATH de la
// API es el UNICODE de verdad (la version `A` usa la pagina de codigos del
// sistema y rompe con las rutas que tienen acentos).
  #include <windows.h>
#elif defined(__linux__)
// `readlink` y `ssize_t`: la ruta del propio ejecutable esta en
// `/proc/self/exe`.
  #include <unistd.h>
#endif

namespace rutas {
namespace {

// ¿Esta la carpeta `data/` adentro de esta carpeta?
bool tieneLaCarpetaDeDatos(const std::filesystem::path& carpeta) {
    std::error_code error;
    return std::filesystem::is_directory(carpeta / "data", error);
}

// Las carpetas donde se puede estar la `data/`, en el orden en que se miran.
//
//   1. el directorio de trabajo: es el flujo de desarrollo y el del CI;
//   2. la carpeta del ejecutable y las de arriba: es el flujo instalado (los
//      datos van al lado del ejecutable) y el de "corro el ejecutable desde
//      una subcarpeta del repo" (el ejecutable esta en `bin/` o en
//      `build/bin/` y los datos en la raiz).
//
// El recorrido hacia arriba esta ACOTADO (tres niveles): los tres layouts
// conocidos estan dentro de ese limite (instalado: 0 niveles, `bin/`: 1,
// `build/bin/`: 2), y acotarlo evita que la busqueda termine encontrado un
// `data/` de otro programa, en un directorio ancestro cualquiera.
constexpr int NIVELES_HACIA_ARRIBA = 3;

std::vector<std::filesystem::path> candidatas(const std::filesystem::path& directorioDeTrabajo,
                                               const std::filesystem::path& carpetaDelEjecutable) {
    std::vector<std::filesystem::path> lista;
    lista.push_back(directorioDeTrabajo);
    if (!carpetaDelEjecutable.empty()) {
        std::filesystem::path actual = carpetaDelEjecutable;
        for (int nivel = 0; nivel <= NIVELES_HACIA_ARRIBA && !actual.empty(); ++nivel) {
            lista.push_back(actual);
            const std::filesystem::path padre = actual.parent_path();
            if (padre == actual) {
                // Se llego a la raiz del sistema de archivos.
                break;
            }
            actual = padre;
        }
    }
    return lista;
}

// El mensaje del error: dice DONDE se busco, no que un temporal no se pudo
// abrir. Ademas nombra la carpeta que falta, con el nombre literal del disco.
std::string mensajeDeAusencia(const std::vector<std::filesystem::path>& candidatas) {
    std::string mensaje = "no se encontro la carpeta 'data' (se busco en";
    for (const std::filesystem::path& carpeta : candidatas) {
        mensaje += " '" + carpeta.string() + "'";
    }
    mensaje += ")";
    return mensaje;
}

} // namespace

std::filesystem::path carpetaDelEjecutable() {
#if defined(_WIN32)
    std::wstring buffer(MAX_PATH, L'\0');
    const DWORD largo =
        GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (largo > 0 && largo < buffer.size()) {
        buffer.resize(largo);
        return std::filesystem::path(buffer).parent_path();
    }
#elif defined(__linux__)
    std::vector<char> buffer(4096);
    const ssize_t largo = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
    if (largo > 0) {
        buffer[static_cast<std::size_t>(largo)] = '\0';
        return std::filesystem::path(std::string(buffer.data())).parent_path();
    }
#endif
    // La plataforma no dijo nada: la busqueda sigue con el directorio de
    // trabajo, que es el caso del desarrollo.
    return std::filesystem::path();
}

std::filesystem::path carpetaDeDatos(const std::filesystem::path& directorioDeTrabajo,
                                     const std::filesystem::path& carpetaDelEjecutable) {
    const std::vector<std::filesystem::path> candidatas = rutas::candidatas(directorioDeTrabajo,
                                                                           carpetaDelEjecutable);
    for (const std::filesystem::path& carpeta : candidatas) {
        if (tieneLaCarpetaDeDatos(carpeta)) {
            return carpeta;
        }
    }
    throw ExcepcionSistema(mensajeDeAusencia(candidatas));
}

std::filesystem::path carpetaDeDatos() {
    return carpetaDeDatos(std::filesystem::current_path(), rutas::carpetaDelEjecutable());
}

std::filesystem::path archivoDeDatos(const std::string& nombre) {
    return carpetaDeDatos() / "data" / nombre;
}

} // namespace rutas
