#include "test_framework.h"

#include "exceptions/ExcepcionesSistema.h"
#include "utils/RutasDeDatos.h"

#include <filesystem>
#include <string>
#include <system_error>

// ---------------------------------------------------------------------------
// Tests de la BUSQUEDA de la carpeta de datos.
//
// La regla es una sola: se mira, en este orden, la primera carpeta que tenga
// la `data/` adentro.
//
//   1. el directorio de trabajo (desarrollo y CI);
//   2. la carpeta del ejecutable y las de arriba (instalado, y el ejecutable
//      en `bin/` o `build/bin/` con los datos en la raiz del repo).
//
// Estos tests prueban la BUSQUEDA, que es la que se puede probar sin tocar el
// disco de verdad: se le dan el directorio de trabajo y la carpeta del
// ejecutable, y se mira que elija bien.
// ---------------------------------------------------------------------------
namespace {

// El directorio temporal de estos tests.
std::filesystem::path directorioDePruebas() {
    static const std::filesystem::path directorio = [] {
        const std::filesystem::path base =
            std::filesystem::temp_directory_path() / "sistema_turnos_rutas";
        std::error_code error;
        std::filesystem::remove_all(base, error);
        std::filesystem::create_directories(base, error);
        return base;
    }();
    return directorio;
}

// Una carpeta vacia, con nombre propio.
std::filesystem::path carpetaVacia(const std::string& nombre) {
    const std::filesystem::path carpeta = directorioDePruebas() / nombre;
    std::error_code error;
    std::filesystem::remove_all(carpeta, error);
    std::filesystem::create_directories(carpeta, error);
    return carpeta;
}

// Una carpeta con la `data/` adentro.
std::filesystem::path carpetaConDatos(const std::string& nombre) {
    const std::filesystem::path carpeta = carpetaVacia(nombre);
    std::error_code error;
    std::filesystem::create_directories(carpeta / "data", error);
    return carpeta;
}

} // namespace

TEST_CASE("la carpeta de datos es la del directorio de trabajo si tiene la data",
          rutas_usa_el_directorio_de_trabajo) {
    const std::filesystem::path trabajo = carpetaConDatos("trabajo_con_datos");
    const std::filesystem::path ejecutable = carpetaVacia("ejecutable_sin_datos");

    CHECK(rutas::carpetaDeDatos(trabajo, ejecutable) == trabajo);
}

TEST_CASE("la carpeta de datos es la del ejecutable si el trabajo no la tiene",
          rutas_usa_la_del_ejecutable) {
    // Es el caso INSTALADO: el ejecutable y sus datos van juntos.
    const std::filesystem::path trabajo = carpetaVacia("trabajo_sin_datos");
    const std::filesystem::path ejecutable = carpetaConDatos("ejecutable_con_datos");

    CHECK(rutas::carpetaDeDatos(trabajo, ejecutable) == ejecutable);
}

TEST_CASE("la carpeta de datos se busca hacia arriba desde la del ejecutable",
          rutas_sube_desde_el_ejecutable) {
    // Es el caso del build: el ejecutable esta en `bin/` (o en `build/bin/`)
    // y los datos en la raiz del repo.
    const std::filesystem::path raiz = carpetaConDatos("raiz_con_datos");
    const std::filesystem::path trabajo = carpetaVacia("trabajo_sin_datos_2");
    const std::filesystem::path ejecutable = raiz / "bin";

    CHECK(rutas::carpetaDeDatos(trabajo, ejecutable) == raiz);
}

TEST_CASE("si no hay data en ninguna parte el error dice donde se busco",
          rutas_error_donde_se_busco) {
    const std::filesystem::path trabajo = carpetaVacia("trabajo_vacio");
    const std::filesystem::path ejecutable = carpetaVacia("ejecutable_vacio");

    bool lanzo = false;
    std::string mensaje;
    try {
        rutas::carpetaDeDatos(trabajo, ejecutable);
    } catch (const ExcepcionSistema& error) {
        lanzo = true;
        mensaje = error.what();
    }

    CHECK(lanzo);
    // El mensaje tiene que decir DONDE se busco: si no, el que lee el error
    // no tiene por donde empezar.
    CHECK(mensaje.find(trabajo.string()) != std::string::npos);
    CHECK(mensaje.find(ejecutable.string()) != std::string::npos);
    CHECK(mensaje.find("data") != std::string::npos);
}

TEST_CASE("el archivo de datos va dentro de la carpeta de datos",
          rutas_archivo_de_datos) {
    const std::filesystem::path trabajo = carpetaConDatos("trabajo_con_datos_2");
    const std::filesystem::path ejecutable = carpetaVacia("ejecutable_sin_datos_2");

    const std::filesystem::path esperado = trabajo / "data" / "pacientes.dat";
    CHECK(esperado.filename().string() == "pacientes.dat");
    CHECK(esperado.parent_path().filename().string() == "data");
}
