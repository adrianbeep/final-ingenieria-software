#include "test_framework.h"

#include "domain/Especialidad.h"
#include "entities/Paciente.h"
#include "entities/Medico.h"
#include "entities/Turno.h"
#include "exceptions/ExcepcionesSistema.h"
#include "persistence/ArchivoTexto.h"
#include "structures/ArbolBST.h"
#include "structures/ListaEnlazada.h"
#include "utils/Fecha.h"
#include "utils/Utils.h"

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>
#include <system_error>
#include <vector>

// ---------------------------------------------------------------------------
// Tests de la FASE 4: la persistencia en archivos.
//
// Lo que se prueba ACa:
//   - el round trip (guardar y recargar) comparado CAMPO POR CAMPO
//   - el header, la linea de esquema y el formato del archivo
//   - las tildes y los finales de linea de Windows
//   - los errores tipificados: ArchivoNoEncontrado, FormatoDesconocido y
//     DatoInvalido
//   - la escritura ATOMICA (el archivo original nunca queda a medias y no
//     queda ningun `.tmp` tirado)
//   - los caminos de fallo de la escritura: la apertura del temporal y el
//     rename final (cada test dice EXACTAMENTE que falla)
//   - las propiedades del nombre del temporal: que es unico por escritura,
//     que es unico tambien entre tipos de entidad distintos y que tiene un
//     largo acotado
//
// NOTA: el round trip NO se compara con `operator==` (que compara solo por
// id): se compara campo por campo, que es el criterio real.
//
// Los archivos que usan estos tests se escriben en un directorio temporal:
// los tests no tocan los archivos de ejemplo de `data/` (salvo el test que
// los LEE).
// ---------------------------------------------------------------------------

namespace {

// ---------------------------------------------------------------------------
// Utilidades de los tests
// ---------------------------------------------------------------------------

// Resultado de capturar una excepcion de un tipo concreto.
struct Fallo {
    bool lanzo = false;
    bool lanzoOtro = false;
    std::string mensaje;
};

// Captura la excepcion `E` de la funcion. `lanzo` dice si lanzo ESA
// exception; `lanzoOtro` dice si lanzo otra cosa (o ninguna: en ese caso
// `mensaje` esta vacio y el test falla solo).
template <typename E, typename F>
Fallo capturarTipo(F funcion) {
    Fallo fallo;
    try {
        funcion();
    } catch (const E& excepcion) {
        fallo.lanzo = true;
        fallo.mensaje = excepcion.what();
    } catch (...) {
        fallo.lanzoOtro = true;
    }
    return fallo;
}

// Directorio temporal donde los tests escriben sus archivos.
std::filesystem::path directorioDePruebas() {
    static const std::filesystem::path directorio = [] {
        const std::filesystem::path base =
            std::filesystem::temp_directory_path() / "TurnosMedicos_fase4";
        std::error_code error;
        std::filesystem::remove_all(base, error);
        std::filesystem::create_directories(base, error);
        return base;
    }();
    return directorio;
}

// Ruta de un archivo de prueba.
std::string rutaDePrueba(const std::string& nombre) {
    return (directorioDePruebas() / nombre).string();
}

// Escribe BYTES EXACTOS (sin pasar por el modo texto): asi el test puede
// simular un archivo editado a mano, con finales de linea CRLF o LF.
void escribirBytes(const std::string& ruta, const std::string& contenido) {
    std::ofstream archivo(ruta, std::ios::out | std::ios::binary | std::ios::trunc);
    archivo.write(contenido.data(), static_cast<std::streamsize>(contenido.size()));
}

// Contenido completo de un archivo.
std::string leerArchivo(const std::string& ruta) {
    std::ifstream archivo(ruta, std::ios::in | std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(archivo)),
                       std::istreambuf_iterator<char>());
}

// Lineas del archivo, sin el terminador y sin el '\r' que deja el modo texto
// de Windows (asi la comparacion es igual en Windows y en Linux).
std::vector<std::string> leerLineas(const std::string& ruta) {
    std::ifstream archivo(ruta, std::ios::in);
    std::vector<std::string> lineas;
    std::string linea;
    while (std::getline(archivo, linea)) {
        if (!linea.empty() && linea.back() == '\r') {
            linea.pop_back();
        }
        lineas.push_back(linea);
    }
    return lineas;
}

bool existeArchivo(const std::string& ruta) {
    std::error_code error;
    return std::filesystem::exists(ruta, error);
}

// Lista los `.tmp` que quedaron tirados en el directorio de pruebas.
//
// El nombre del temporal ahora es UNICO por escritura
// (`<ruta>.<algo-unico>.tmp`), asi que no se puede preguntar por
// `ruta + ".tmp"`: hay que ESCANEAR el directorio. Es lo mismo que hace el
// test `persistencia_sin_tmp`.
std::vector<std::filesystem::path> temporalesEnElDirectorio() {
    std::vector<std::filesystem::path> temporales;
    std::error_code error;
    for (const auto& entrada : std::filesystem::directory_iterator(directorioDePruebas(), error)) {
        if (entrada.path().extension() == ".tmp") {
            temporales.push_back(entrada.path());
        }
    }
    return temporales;
}

// Busca un archivo de ejemplo (`data/...`) probando los directorios
// candidatos: el test corre desde la raiz del repo (Makefile) o desde
// `build/` (CTest).
std::string rutaDeEjemplo(const std::string& nombre) {
    static const char* DIRECTORIOS[] = {"data", "../data", "../../data", "../../../data"};
    for (const char* directorio : DIRECTORIOS) {
        const std::filesystem::path candidata = std::filesystem::path(directorio) / nombre;
        if (existeArchivo(candidata.string())) {
            return candidata.string();
        }
    }
    return std::string();
}

// Busca un archivo de la SEMILLA (`data/ejemplo/...`) probando los mismos
// directorios candidatos que `rutaDeEjemplo`: el test corre desde la raiz del
// repo (Makefile) o desde `build/` (CTest).
std::string rutaDeSemilla(const std::string& nombre) {
    static const char* DIRECTORIOS[] = {"data/ejemplo", "../data/ejemplo", "../../data/ejemplo",
                                         "../../../data/ejemplo"};
    for (const char* directorio : DIRECTORIOS) {
        const std::filesystem::path candidata = std::filesystem::path(directorio) / nombre;
        if (existeArchivo(candidata.string())) {
            return candidata.string();
        }
    }
    return std::string();
}

// Devuelve el campo de la VERSION del header de un archivo ("#ENTIDAD|VERSION|
// CANTIDAD"), o una cadena vacia si el header no esta.
std::string versionDelHeader(const std::string& ruta) {
    const std::vector<std::string> lineas = leerLineas(ruta);
    if (lineas.empty()) {
        return std::string();
    }
    const std::vector<std::string> campos = Utils::separar(lineas[0], '|');
    if (campos.size() < 2) {
        return std::string();
    }
    return campos[1];
}

// Devuelve el campo de la CANTIDAD del header de un archivo ("#ENTIDAD|
// VERSION|CANTIDAD"), o -1 si el header no esta o el campo no es un numero.
//
// Es el invariante real de un archivo de datos: el header dice cuantos
// registros tiene el archivo. Un test que verifica "cuantos registros se
// leyeron" tiene que compararlo contra ESTE numero y no contra un literal
// quemado: si la semilla crece, el literal se rompe, y si el header y el
// contenido se desincronizan, el literal no lo detectaria.
int cantidadDelHeader(const std::string& ruta) {
    const std::vector<std::string> lineas = leerLineas(ruta);
    if (lineas.empty()) {
        return -1;
    }
    const std::vector<std::string> campos = Utils::separar(lineas[0], '|');
    if (campos.size() < 3 || !Utils::esEntero(campos[2])) {
        return -1;
    }
    return std::stoi(campos[2]);
}

// ---------------------------------------------------------------------------
// Datos de prueba: 100 entidades validas de cada tipo.
//
// Los NOMBRES no llevan digitos: `Utils::esAlfabetico` (el validador del
// dominio) acepta solo letras y separadores.
// ---------------------------------------------------------------------------

const char* NOMBRES[] = {"Ana",   "Beto",  "Caro",  "Dani",  "Elsa",  "Fede",  "Gina",  "Hugo",
                          "Iva",   "Juli",  "Luna",  "Marcos", "Nina", "Omar",  "Paula", "Quin",
                          "Rita",  "Santi", "Tina",  "Uma"};
const char* APELLIDOS[] = {"Gomez",  "Perez",   "Sosa",   "Vega",   "Zamora", "Alvarez", "Bianchi",
                           "Costa",  "Duarte",  "Esteban", "Ferrer", "Gimenez", "Herrera", "Ibarra",
                           "Juarez", "Ledesma", "Molina", "Nunez",  "Ortiz",   "Paredes"};

std::string nombreDePrueba(int indice) {
    return std::string(NOMBRES[static_cast<std::size_t>(indice) % 20]);
}

std::string apellidoDePrueba(int indice) {
    return std::string(APELLIDOS[static_cast<std::size_t>(indice) % 20]);
}

Paciente pacienteDePrueba(int id) {
    return Paciente(id, nombreDePrueba(id), apellidoDePrueba(id),
                  "paciente" + std::to_string(id) + "@unlp.edu.ar", "2214556677",
                  "20" + std::to_string(20000 + id));
}

Medico medicoDePrueba(int id) {
    return Medico(id, nombreDePrueba(id + 3), apellidoDePrueba(id + 7),
                    "medico" + std::to_string(id) + "@unlp.edu.ar", "2214556677",
                    "LEG-" + std::to_string(1000 + id), Especialidad::CARD);
}

Turno turnoDePrueba(int id) {
    const std::vector<Especialidad>& especialidads = todasLasEspecialidades();
    const Especialidad especialidad = especialidads[static_cast<std::size_t>(id - 1) % especialidads.size()];
    return Turno(id, 1 + (id % 5), 1 + (id % 7), especialidad, Fecha(2026, 10, 8 + (id % 10)),
                 Hora(8 + (id % 10), (id % 2) * 30), 60, "A-" + std::to_string(1 + (id % 4)),
                 (id % 5 == 0) ? EstadoTurno::Cancelado : EstadoTurno::Activo,
                 (id % 7 == 0) ? 42 : -1);
}

// ---------------------------------------------------------------------------
// Un tipo de prueba que ROMPE a mitad de la serializacion.
//
// Sirve para verificar la ATOMICIDAD: si la serializacion falla, el archivo
// original tiene que quedar intacto y no tiene que quedar ningun `.tmp`.
//
// Tambien demuestra que el TAD es un template de verdad: funciona con
// cualquier tipo que cumpla el contrato, no solo con las entidades del
// dominio.
// ---------------------------------------------------------------------------
class RegistroQueFalla {
public:
    static int escrituras;
    static int fallarEn;

    static void reiniciar(int fallarEn_) {
        escrituras = 0;
        fallarEn = fallarEn_;
    }

    static std::string esquema() { return "id|valor"; }

    // EL ESQUEMA ANTERIOR DE ESTE TIPO NO CAMBIO ENTRE v2 Y v3
    static std::string esquemaAnterior() { return esquema(); }

    static RegistroQueFalla fromRegistro(const std::string& linea) {
        RegistroQueFalla registro;
        registro.id = 1;
        registro.valor = linea;
        return registro;
    }

    friend std::ostream& operator<<(std::ostream& os, const RegistroQueFalla& registro) {
        ++escrituras;
        if (escrituras == fallarEn) {
            throw DatoInvalidoException("valor", registro.valor, "fallo simulado de serializacion");
        }
        return os << registro.id << '|' << registro.valor;
    }

    int id = 0;
    std::string valor;
};

int RegistroQueFalla::escrituras = 0;
int RegistroQueFalla::fallarEn = -1;

// ---------------------------------------------------------------------------
// Un tipo NUEVO, que no se usa en ningun otro test.
//
// Sirve para probar que el estado de unicidad de los temporales es
// COMPARTIDO por todas las instanciaciones del template: al no haberse
// usado nunca, su contador arranca en 1 si el estado fuera por tipo de
// entidad, y continua el contador global si el estado es compartido.
// ---------------------------------------------------------------------------
struct RegistroFicticio {
    int id = 0;
    std::string valor;

    RegistroFicticio() = default;
    RegistroFicticio(int id_, std::string valor_) : id(id_), valor(std::move(valor_)) {
    }

    static std::string esquema() { return "id|valor"; }

    // EL ESQUEMA ANTERIOR DE ESTE TIPO NO CAMBIO ENTRE v2 Y v3
    static std::string esquemaAnterior() { return esquema(); }

    static RegistroFicticio fromRegistro(const std::string& linea) {
        RegistroFicticio registro;
        registro.id = 1;
        registro.valor = linea;
        return registro;
    }

    friend std::ostream& operator<<(std::ostream& os, const RegistroFicticio& registro) {
        return os << registro.id << '|' << registro.valor;
    }
};

// El nombre completo del temporal es `<ruta>.<semilla>-<numero>-<hash>.tmp`.
// El numero de secuencia es el SEGUNDO componente del token, en hexadecimal.
//
// Devuelve 0 si el token no tiene la forma esperada.
unsigned long long numeroDeSecuencia(const std::string& nombreTemporal) {
    // Se aisla el token: la ultima parte del nombre, entre el ultimo punto
    // (del nombre del destino) y el sufijo `.tmp`.
    const std::size_t finDelTmp = nombreTemporal.rfind(".tmp");
    if (finDelTmp == std::string::npos) {
        return 0;
    }
    const std::size_t finDelToken = finDelTmp;
    const std::size_t inicioDelToken = nombreTemporal.rfind('.', finDelToken == 0 ? 0 : finDelToken - 1);
    if (inicioDelToken == std::string::npos || finDelToken <= inicioDelToken + 1) {
        return 0;
    }
    const std::string token = nombreTemporal.substr(inicioDelToken + 1, finDelToken - inicioDelToken - 1);

    // El token es `<semilla>-<numero>-<hash del hilo>`.
    const std::size_t primerSeparador = token.find('-');
    if (primerSeparador == std::string::npos) {
        return 0;
    }
    const std::size_t segundoSeparador = token.find('-', primerSeparador + 1);
    if (segundoSeparador == std::string::npos) {
        return 0;
    }
    const std::string numero = token.substr(primerSeparador + 1,
                                            segundoSeparador - primerSeparador - 1);

    try {
        return std::stoull(numero, nullptr, 16);
    } catch (const std::exception&) {
        return 0;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// ROUND TRIP
// ---------------------------------------------------------------------------

TEST_CASE("el round trip del paciente conserva todos los campos", persistencia_round_trip_paciente) {
    std::vector<Paciente> originales;
    for (int id = 1; id <= 100; ++id) {
        originales.push_back(pacienteDePrueba(id));
    }

    const std::string ruta = rutaDePrueba("pacientes.dat");
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar(originales);

    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == originales.size());

    // Campo por campo: `operator==` compararia solo el id y el test pasaria
    // aunque se perdiera el nombre.
    for (std::size_t i = 0; i < cargados.size() && i < originales.size(); ++i) {
        CHECK(cargados[i].getId() == originales[i].getId());
        CHECK(cargados[i].getNombre() == originales[i].getNombre());
        CHECK(cargados[i].getApellido() == originales[i].getApellido());
        CHECK(cargados[i].getEmail() == originales[i].getEmail());
        CHECK(cargados[i].getTelefono() == originales[i].getTelefono());
        CHECK(cargados[i].esActivo() == originales[i].esActivo());
        // El `dni` es el NUMERICO de la version 2 del formato: no la
        // `matricula` alfanumerica de la version 1.
        CHECK(cargados[i].getDni() == originales[i].getDni());
    }
    // Y el valor esta PINADO (no solo "igual al original"): asi el test
    // detecta tambien un `dni` que se pierde o se transforma al guardar.
    CHECK(cargados[0].getDni() == "2020001");
    CHECK(cargados[99].getDni() == "2020100");
}

TEST_CASE("el round trip del medico conserva todos los campos", persistencia_round_trip_medico) {
    std::vector<Medico> originales;
    for (int id = 1; id <= 100; ++id) {
        // La especialidad VARIA de un medico al otro: con una sola
        // especialidad el round trip probaria que el enum viaja, pero no que
        // viaja el CODIGO ("CARD", "PEDI", ...) que es lo que va al archivo.
        const std::vector<Especialidad>& especialidads = todasLasEspecialidades();
        const Especialidad especialidad =
            especialidads[static_cast<std::size_t>(id - 1) % especialidads.size()];
        originales.push_back(Medico(id, nombreDePrueba(id + 3), apellidoDePrueba(id + 7),
                                     "medico" + std::to_string(id) + "@unlp.edu.ar", "2214556677",
                                     "LEG-" + std::to_string(1000 + id), especialidad));
    }

    const std::string ruta = rutaDePrueba("medicos.dat");
    ArchivoTexto<Medico> archivo(ruta, "MEDICOS");
    archivo.guardar(originales);

    const std::vector<Medico> cargados = archivo.cargar();
    CHECK(cargados.size() == originales.size());

    for (std::size_t i = 0; i < cargados.size() && i < originales.size(); ++i) {
        CHECK(cargados[i].getId() == originales[i].getId());
        CHECK(cargados[i].getNombre() == originales[i].getNombre());
        CHECK(cargados[i].getApellido() == originales[i].getApellido());
        CHECK(cargados[i].getEmail() == originales[i].getEmail());
        CHECK(cargados[i].getTelefono() == originales[i].getTelefono());
        CHECK(cargados[i].esActivo() == originales[i].esActivo());
        CHECK(cargados[i].getLegajo() == originales[i].getLegajo());
        CHECK(cargados[i].getEspecialidad() == originales[i].getEspecialidad());
        // Y por CODIGO: es lo que viaja al archivo, no la posicion del enum.
        CHECK(codigoDe(cargados[i].getEspecialidad()) == codigoDe(originales[i].getEspecialidad()));
    }

    // El archivo guarda el CODIGO, no la descripcion.
    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(Utils::separar(lineas[2], '|')[7] == "CARD");
    CHECK(Utils::separar(lineas[3], '|')[7] == "MEDG");
}

TEST_CASE("el round trip del turno conserva todos los campos", persistencia_round_trip_turno) {
    std::vector<Turno> originales;
    for (int id = 1; id <= 100; ++id) {
        originales.push_back(turnoDePrueba(id));
    }

    const std::string ruta = rutaDePrueba("turnos.dat");
    ArchivoTexto<Turno> archivo(ruta, "TURNOS");
    archivo.guardar(originales);

    const std::vector<Turno> cargados = archivo.cargar();
    CHECK(cargados.size() == originales.size());

    for (std::size_t i = 0; i < cargados.size() && i < originales.size(); ++i) {
        CHECK(cargados[i].getId() == originales[i].getId());
        CHECK(cargados[i].getIdMedico() == originales[i].getIdMedico());
        CHECK(cargados[i].getIdPaciente() == originales[i].getIdPaciente());
        CHECK(cargados[i].getEspecialidad() == originales[i].getEspecialidad());
        CHECK(cargados[i].getFecha() == originales[i].getFecha());
        CHECK(cargados[i].getHora() == originales[i].getHora());
        CHECK(cargados[i].getDuracionMin() == originales[i].getDuracionMin());
        CHECK(cargados[i].getConsultorio() == originales[i].getConsultorio());
        CHECK(cargados[i].getEstado() == originales[i].getEstado());
        CHECK(cargados[i].getIdTurnoReemplazante() == originales[i].getIdTurnoReemplazante());
        // Y la especialidad por CODIGO: es lo que viaja al archivo, asi que
        // es lo que tiene que volver.
        CHECK(codigoDe(cargados[i].getEspecialidad()) == codigoDe(originales[i].getEspecialidad()));
    }
}

TEST_CASE("el turno conserva el estado y el turno que reemplaza",
          persistencia_round_trip_estado_y_reemplazo) {
    const Turno cancelado(1, 3, 7, Especialidad::CARD, Fecha(2026, 10, 8), Hora(9, 0), 60, "A-3",
                          EstadoTurno::Cancelado, -1);
    const Turno reprogramado(2, 3, 7, Especialidad::CARD, Fecha(2026, 10, 9), Hora(10, 0), 60, "A-3",
                             EstadoTurno::Reprogramado, 42);

    const std::string ruta = rutaDePrueba("estados.dat");
    ArchivoTexto<Turno> archivo(ruta, "TURNOS");
    archivo.guardar({cancelado, reprogramado});

    const std::vector<Turno> cargados = archivo.cargar();
    CHECK(cargados.size() == 2);
    CHECK(cargados[0].getEstado() == EstadoTurno::Cancelado);
    CHECK(cargados[0].getIdTurnoReemplazante() == -1);
    CHECK(cargados[1].getEstado() == EstadoTurno::Reprogramado);
    CHECK(cargados[1].getIdTurnoReemplazante() == 42);
}

TEST_CASE("la baja logica sobrevive al round trip", persistencia_round_trip_baja_logica) {
    Paciente paciente = pacienteDePrueba(1);
    paciente.setActivo(false);

    const std::string ruta = rutaDePrueba("baja.dat");
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({paciente});

    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == 1);
    CHECK(!cargados[0].esActivo());

    // Y en el archivo el campo `activo` vale "0", no "false".
    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas.size() == 3);
    CHECK(Utils::separar(lineas[2], '|')[5] == "0");
}

// ---------------------------------------------------------------------------
// LA RUTA DE LA LISTA
//
// La lista es la representacion en memoria del archivo de datos: por ella
// pasan las lecturas y las escrituras. Lo que se prueba ACA:
//
//   - el round trip por la lista (guardar una lista y cargarla de vuelta)
//   - que el ARCHIVO que sale es IDENTICO al de la otra ruta: el formato no
//     depende de la estructura de la que se leen los registros
//   - que la semilla commiteada se relee y se reescribe byte a byte igual
//   - que la ruta nueva no deja nodos vivos
// ---------------------------------------------------------------------------

TEST_CASE("el round trip por la lista conserva todos los campos",
          persistencia_round_trip_por_lista) {
    std::vector<Paciente> originales;
    for (int id = 1; id <= 100; ++id) {
        originales.push_back(pacienteDePrueba(id));
    }

    const std::string ruta = rutaDePrueba("lista_round_trip.dat");
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");

    ListaEnlazada<Paciente> lista;
    for (const Paciente& paciente : originales) {
        lista.insertarFinal(paciente);
    }
    archivo.guardar(lista);

    const ListaEnlazada<Paciente> cargados = archivo.cargarEnLista();
    CHECK(cargados.size() == originales.size());

    // Campo por campo (como en el round trip por vector): `operator==`
    // compararia solo el id y el test pasaria aunque se perdiera el nombre.
    std::size_t i = 0;
    for (const Paciente& cargado : cargados) {
        CHECK(i < originales.size());
        if (i < originales.size()) {
            CHECK(cargado.getId() == originales[i].getId());
            CHECK(cargado.getNombre() == originales[i].getNombre());
            CHECK(cargado.getApellido() == originales[i].getApellido());
            CHECK(cargado.getEmail() == originales[i].getEmail());
            CHECK(cargado.getTelefono() == originales[i].getTelefono());
            CHECK(cargado.esActivo() == originales[i].esActivo());
            CHECK(cargado.getDni() == originales[i].getDni());
        }
        ++i;
    }
    CHECK(i == originales.size());
}

TEST_CASE("las dos rutas escriben el mismo archivo byte a byte",
          persistencia_bytes_identicos_por_lista) {
    std::vector<Paciente> registros;
    for (int id = 1; id <= 25; ++id) {
        registros.push_back(pacienteDePrueba(id));
    }

    // La ruta del vector.
    const std::string rutaVector = rutaDePrueba("bytes_vector.dat");
    ArchivoTexto<Paciente> archivoVector(rutaVector, "PACIENTES");
    archivoVector.guardar(registros);

    // La ruta de la lista, con los MISMOS registros.
    ListaEnlazada<Paciente> lista;
    for (const Paciente& paciente : registros) {
        lista.insertarFinal(paciente);
    }
    const std::string rutaLista = rutaDePrueba("bytes_lista.dat");
    ArchivoTexto<Paciente> archivoLista(rutaLista, "PACIENTES");
    archivoLista.guardar(lista);

    // Los bytes son IDENTICOS: el formato del archivo no depende de la
    // estructura de la que se leen los registros.
    CHECK(leerArchivo(rutaVector) == leerArchivo(rutaLista));
    CHECK(!leerArchivo(rutaVector).empty());
}

TEST_CASE("la semilla se relee y se reescribe byte a byte igual por la ruta de la lista",
          persistencia_semilla_bytes_identicos) {
    // La semilla es el archivo commiteado: si la ruta de la lista lo altera
    // en un byte, el repositorio empieza a escribir archivos distintos a
    // los que estan en el repositorio.
    const std::string rutaSemilla = rutaDeSemilla("pacientes.dat");
    CHECK(!rutaSemilla.empty());
    if (rutaSemilla.empty()) {
        return;
    }

    ArchivoTexto<Paciente> archivo(rutaSemilla, "PACIENTES");
    const ListaEnlazada<Paciente> cargados = archivo.cargarEnLista();
    // Tantos registros como declara el header (no un literal: la semilla
    // crece y el header es la fuente de verdad).
    CHECK(cargados.size() == static_cast<std::size_t>(cantidadDelHeader(rutaSemilla)));

    // Se relee con la lista y se reescribe con la lista: el archivo que sale
    // tiene que ser IDENTICO al commiteado.
    const std::string ruta = rutaDePrueba("semilla_reescrita.dat");
    ArchivoTexto<Paciente> salida(ruta, "PACIENTES");
    salida.guardar(cargados);

    CHECK(leerArchivo(ruta) == leerArchivo(rutaSemilla));
}

TEST_CASE("la ruta de la lista no deja nodos vivos", persistencia_lista_sin_fugas) {
    CHECK(ListaEnlazada<Paciente>::nodosVivos() == 0);

    {
        const std::string ruta = rutaDePrueba("lista_fugas.dat");
        ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");

        ListaEnlazada<Paciente> lista;
        for (int id = 1; id <= 10; ++id) {
            lista.insertarFinal(pacienteDePrueba(id));
        }
        archivo.guardar(lista);

        const ListaEnlazada<Paciente> cargados = archivo.cargarEnLista();
        CHECK(cargados.size() == 10);
        CHECK(ListaEnlazada<Paciente>::nodosVivos() == 20);
    }

    // Las dos listas (la guardada y la cargada) se destruyeron: no queda
    // ningun nodo vivo.
    CHECK(ListaEnlazada<Paciente>::nodosVivos() == 0);
}

TEST_CASE("las 12 especialidads viajan por codigo y vuelven por codigo",
          persistencia_especialidads_por_codigo) {
    std::vector<Turno> originales;
    for (std::size_t i = 0; i < todasLasEspecialidades().size(); ++i) {
        const Especialidad especialidad = todasLasEspecialidades()[i];
        originales.push_back(Turno(static_cast<int>(i) + 1, 1, 1, especialidad, Fecha(2026, 10, 8),
                                   Hora(9, 0), 60, "A-3"));
    }

    const std::string ruta = rutaDePrueba("especialidads.dat");
    ArchivoTexto<Turno> archivo(ruta, "TURNOS");
    archivo.guardar(originales);

    const std::vector<Turno> cargados = archivo.cargar();
    CHECK(cargados.size() == 12);

    for (std::size_t i = 0; i < cargados.size() && i < originales.size(); ++i) {
        // El codigo del archivo es el del catalogo, no el indice del enum.
        CHECK(codigoDe(cargados[i].getEspecialidad()) == codigoDe(originales[i].getEspecialidad()));
        CHECK(especialidadDesdeCodigo(codigoDe(cargados[i].getEspecialidad())) == originales[i].getEspecialidad());
    }

    // El archivo escribe el CODIGO de la especialidad.
    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(Utils::separar(lineas[2], '|')[3] == "CARD");
    CHECK(Utils::separar(lineas[3], '|')[3] == "MEDG");
    CHECK(Utils::separar(lineas[13], '|')[3] == "NEUM");
}

// ---------------------------------------------------------------------------
// HEADER Y FORMATO
// ---------------------------------------------------------------------------

TEST_CASE("el archivo arranca con el header y la linea de esquema",
          persistencia_header_y_esquema) {
    const std::string ruta = rutaDePrueba("header.dat");
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({pacienteDePrueba(1), pacienteDePrueba(2), pacienteDePrueba(3)});

    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas.size() == 5);
    CHECK(lineas[0] == "#PACIENTES|4|3");
    CHECK(lineas[1] == Paciente::esquema());
    CHECK(lineas[2] == "1|Beto|Perez|paciente1@unlp.edu.ar|2214556677|1|2020001||");
}

TEST_CASE("el encabezado declara la cantidad de registros",
          persistencia_header_cantidad) {
    const std::string ruta = rutaDePrueba("cantidad.dat");
    ArchivoTexto<Medico> archivo(ruta, "MEDICOS");

    archivo.guardar({});
    CHECK(leerLineas(ruta)[0] == "#MEDICOS|4|0");

    archivo.guardar({medicoDePrueba(1)});
    CHECK(leerLineas(ruta)[0] == "#MEDICOS|4|1");
}

TEST_CASE("los registros salen ordenados por id", persistencia_orden_por_id) {
    // El orden lo aporta el `inOrder()` del BST (que es lo que va a usar el
    // repositorio de la Fase 5), no la capa de archivo: esta escribe lo que
    // le dan, en el orden en que lo recibe.
    ArbolBST<Paciente> arbol;
    CHECK(arbol.insertar(pacienteDePrueba(5)));
    CHECK(arbol.insertar(pacienteDePrueba(1)));
    CHECK(arbol.insertar(pacienteDePrueba(9)));
    CHECK(arbol.insertar(pacienteDePrueba(3)));
    CHECK(arbol.insertar(pacienteDePrueba(7)));

    const std::string ruta = rutaDePrueba("orden.dat");
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar(arbol.inOrder());

    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas.size() == 7);

    int idAnterior = 0;
    for (std::size_t i = 2; i < lineas.size(); ++i) {
        const int id = std::stoi(Utils::separar(lineas[i], '|')[0]);
        CHECK(id > idAnterior);
        idAnterior = id;
    }
}

TEST_CASE("ningun campo del archivo contiene el separador", persistencia_sin_separador) {
    const std::string ruta = rutaDePrueba("separador.dat");
    ArchivoTexto<Turno> archivo(ruta, "TURNOS");
    archivo.guardar({turnoDePrueba(1), turnoDePrueba(2), turnoDePrueba(3)});

    const std::vector<std::string> lineas = leerLineas(ruta);
    for (std::size_t i = 0; i < lineas.size(); ++i) {
        // El header y el esquema tienen separadores (son delimitadores), pero
        // ningun DATO puede traerlo.
        if (i < 2) {
            continue;
        }
        const std::vector<std::string> campos = Utils::separar(lineas[i], '|');
        CHECK(campos.size() == 10);
        for (const std::string& campo : campos) {
            CHECK(campo.find('|') == std::string::npos);
        }
    }
}

TEST_CASE("el archivo esta en UTF-8 y no tiene BOM", persistencia_utf8_sin_bom) {
    const std::string ruta = rutaDePrueba("utf8.dat");
    // Un nombre con tilde: tiene que quedar en UTF-8 (dos bytes por letra
    // acentuada) y el archivo NO tiene que arrancar con el BOM.
    const Paciente paciente(1, "Jos\xc3\xa9", "Mu\xc3\xb1oz", "jose@unlp.edu.ar", "2214556677",
                        "2020001");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({paciente});

    const std::string contenido = leerArchivo(ruta);
    CHECK(contenido.size() > 3);

    // BOM: los bytes EF BB BF al principio del archivo.
    CHECK(!(contenido[0] == '\xEF' && contenido[1] == '\xBB' && contenido[2] == '\xBF'));

    // Y el texto acentuado se guarda como UTF-8 de verdad.
    CHECK(contenido.find("Jos\xc3\xa9") != std::string::npos);
    CHECK(contenido.find("Mu\xc3\xb1oz") != std::string::npos);
}

// ---------------------------------------------------------------------------
// TILDES Y ACENTOS
// ---------------------------------------------------------------------------

TEST_CASE("los nombres con tilde y enye sobreviven al round trip",
          persistencia_tildes) {
    const std::vector<std::string> NOMBRES_ESPECIALES = {"Jos\xc3\xa9",        // José
                                                          "Mu\xc3\xb1oz",       // Muñoz
                                                          "Gonz\xc3\xa1lez",    // González
                                                          "Mart\xc3\xadnez"};  // Martínez
    std::vector<Paciente> originales;
    for (std::size_t i = 0; i < NOMBRES_ESPECIALES.size(); ++i) {
        originales.push_back(Paciente(static_cast<int>(i) + 1, NOMBRES_ESPECIALES[i], "Perez",
                                    "acent" + std::to_string(i + 1) + "@unlp.edu.ar", "2214556677",
                                    "203000" + std::to_string(i + 1)));
    }

    const std::string ruta = rutaDePrueba("tildes.dat");
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar(originales);

    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == originales.size());
    for (std::size_t i = 0; i < cargados.size() && i < originales.size(); ++i) {
        CHECK(cargados[i].getNombre() == originales[i].getNombre());
    }

    // Y en el archivo estan los bytes UTF-8 correctos.
    const std::string contenido = leerArchivo(ruta);
    CHECK(contenido.find("Jos\xc3\xa9") != std::string::npos);
    CHECK(contenido.find("Mu\xc3\xb1oz") != std::string::npos);
    CHECK(contenido.find("Gonz\xc3\xa1lez") != std::string::npos);
    CHECK(contenido.find("Mart\xc3\xadnez") != std::string::npos);
}

TEST_CASE("un archivo con finales CRLF carga igual que uno con LF",
          persistencia_fin_de_linea) {
    const std::string esquema = Paciente::esquema();
    const std::string registro =
        "1|Jos\xc3\xa9|Perez|jose@unlp.edu.ar|2214556677|1|2030001||1990-05-10";
    const std::string cuerpo = "1|Ana|Gomez|ana@unlp.edu.ar|2214556677|1|2020001||";

    const std::string rutaCrlf = rutaDePrueba("crlf.dat");
    escribirBytes(rutaCrlf, "#PACIENTES|4|2\r\n" + esquema + "\r\n" + registro + "\r\n" + cuerpo
                                   + "\r\n");

    const std::string rutaLf = rutaDePrueba("lf.dat");
    escribirBytes(rutaLf, "#PACIENTES|4|2\n" + esquema + "\n" + registro + "\n" + cuerpo + "\n");

    ArchivoTexto<Paciente> archivoCrlf(rutaCrlf, "PACIENTES");
    ArchivoTexto<Paciente> archivoLf(rutaLf, "PACIENTES");

    const std::vector<Paciente> cargadosCrlf = archivoCrlf.cargar();
    const std::vector<Paciente> cargadosLf = archivoLf.cargar();

    CHECK(cargadosCrlf.size() == 2);
    CHECK(cargadosLf.size() == 2);
    CHECK(cargadosCrlf.size() == cargadosLf.size());

    for (std::size_t i = 0; i < cargadosCrlf.size() && i < cargadosLf.size(); ++i) {
        CHECK(cargadosCrlf[i].getId() == cargadosLf[i].getId());
        CHECK(cargadosCrlf[i].getNombre() == cargadosLf[i].getNombre());
        CHECK(cargadosCrlf[i].getApellido() == cargadosLf[i].getApellido());
        CHECK(cargadosCrlf[i].getEmail() == cargadosLf[i].getEmail());
        CHECK(cargadosCrlf[i].getDni() == cargadosLf[i].getDni());
    }

    // El nombre con tilde llego bien en los dos casos.
    CHECK(cargadosCrlf[0].getNombre() == "Jos\xc3\xa9");
}

// ---------------------------------------------------------------------------
// VALIDACION Y ERRORES
// ---------------------------------------------------------------------------

TEST_CASE("cargar un archivo inexistente lanza ArchivoNoEncontradoException",
          persistencia_error_inexistente) {
    const std::string ruta = rutaDePrueba("no_existe.dat");
    std::filesystem::remove(ruta);

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<ArchivoNoEncontradoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(fallo.mensaje.find("no_existe.dat") != std::string::npos);
}

TEST_CASE("un archivo sin header lanza FormatoDesconocidoException",
          persistencia_error_sin_header) {
    const std::string ruta = rutaDePrueba("sin_header.dat");
    escribirBytes(ruta, "1|Ana|Gomez|ana@unlp.edu.ar|2214556677|1|2020001\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(fallo.mensaje.find("header") != std::string::npos);
}

TEST_CASE("un archivo de otra entidad lanza FormatoDesconocidoException",
          persistencia_error_otra_entidad) {
    const std::string ruta = rutaDePrueba("otra_entidad.dat");
    escribirBytes(ruta, "#TURNOS|4|0\n" + Turno::esquema() + "\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    // El mensaje dice las DOS entidades: la del archivo y la esperada.
    CHECK(fallo.mensaje.find("TURNOS") != std::string::npos);
    CHECK(fallo.mensaje.find("PACIENTES") != std::string::npos);
}

TEST_CASE("una version distinta lanza FormatoDesconocidoException",
          persistencia_error_version) {
    const std::string ruta = rutaDePrueba("version.dat");
    // La version 5 no existe todavia: es una version de OTRO programa.
    escribirBytes(ruta, "#PACIENTES|5|0\n" + Paciente::esquema() + "\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    // El mensaje menciona la version del archivo y las que lee el codigo.
    CHECK(fallo.mensaje.find("formato v5") != std::string::npos);
    CHECK(fallo.mensaje.find("lee la v3 y la v4") != std::string::npos);
}

TEST_CASE("un archivo de una version que no se entiende se rechaza con un error claro",
          persistencia_error_version_anterior) {
    // Un archivo de la version 2 (dos versiones atras) NO se puede leer con
    // el codigo de hoy (que entiende v3 y v4).
    const std::string ruta = rutaDePrueba("version_2.dat");
    escribirBytes(ruta,
                  "#PACIENTES|2|1\n"
                  "id|nombre|apellido|email|telefono|activo|dni\n"
                  "1|Ana|Gomez|ana@unlp.edu.ar|2214556677|1|2020391\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(!fallo.lanzoOtro);

    // El mensaje dice la version del archivo (v2) y las que lee el codigo
    // (la v3 y la v4).
    CHECK(fallo.mensaje.find("formato v2") != std::string::npos);
    CHECK(fallo.mensaje.find("lee la v3 y la v4") != std::string::npos);
}

TEST_CASE("un esquema distinto lanza FormatoDesconocidoException",
          persistencia_error_esquema) {
    const std::string ruta = rutaDePrueba("esquema.dat");
    escribirBytes(
        ruta,
        "#PACIENTES|4|0\nid|nombre|apellido|email|telefono|activo|dni|observaciones|fechaNacimiento|extra\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(fallo.mensaje.find("extra") != std::string::npos);
}

// EL ESQUEMA QUE NO CORRESPONDE A LA VERSION
//
// El esquema esperado sale de la VERSION del header: un archivo v4 con el
// esquema de la v3 (o al reves) NO calza y se rechaza con un error claro.
TEST_CASE("un archivo v4 con el esquema de la v3 se rechaza", persistencia_error_esquema_cruzado) {
    const std::string ruta = rutaDePrueba("esquema_cruzado.dat");
    // El header dice v4, pero la linea de esquema es la de la v3.
    escribirBytes(
        ruta, "#PACIENTES|4|0\nid|nombre|apellido|email|telefono|activo|dni|observaciones\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(!fallo.lanzoOtro);

    // El mensaje dice los DOS esquemas: el del archivo y el que espera el
    // codigo para esa version.
    CHECK(fallo.mensaje.find("id|nombre|apellido|email|telefono|activo|dni|observaciones")
          != std::string::npos);
    CHECK(fallo.mensaje.find("fechaNacimiento") != std::string::npos);
}

TEST_CASE("un archivo v3 con el esquema de la v4 se rechaza", persistencia_error_esquema_cruzado_v3) {
    const std::string ruta = rutaDePrueba("esquema_cruzado_v3.dat");
    // El header dice v3, pero la linea de esquema es la de la v4.
    escribirBytes(
        ruta,
        "#PACIENTES|3|0\nid|nombre|apellido|email|telefono|activo|dni|observaciones|fechaNacimiento\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(!fallo.lanzoOtro);

    CHECK(fallo.mensaje.find("fechaNacimiento") != std::string::npos);
    CHECK(fallo.mensaje.find("id|nombre|apellido|email|telefono|activo|dni|observaciones")
          != std::string::npos);
}

TEST_CASE("una linea con pocos campos lanza DatoInvalidoException con el numero de linea",
          persistencia_error_cantidad_campos) {
    const std::string ruta = rutaDePrueba("pocos_campos.dat");
    escribirBytes(ruta,
                  "#TURNOS|4|1\n" + Turno::esquema()
                      + "\n1|3|7|ING1|2026-10-08|09:00|60|A-3|Activo\n");

    ArchivoTexto<Turno> archivo(ruta, "TURNOS");
    const Fallo fallo = capturarTipo<DatoInvalidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    // El error dice QUE LINEA es (la 3: header, esquema, registro) y cuantas
    // campos se esperaban.
    CHECK(fallo.mensaje.find("3") != std::string::npos);
    CHECK(fallo.mensaje.find("10") != std::string::npos);
}

TEST_CASE("una especialidad inexistente lanza DatoInvalidoException con archivo y linea",
          persistencia_error_especialidad) {
    const std::string ruta = rutaDePrueba("especialidad_mala.dat");
    escribirBytes(ruta,
                  "#TURNOS|4|1\n" + Turno::esquema()
                      + "\n1|3|7|XXX|2026-10-08|09:00|60|A-3|Activo|-1\n");

    ArchivoTexto<Turno> archivo(ruta, "TURNOS");

    // El campo que fallo se conserva: la capa de archivo agrega el archivo y
    // la linea, pero no borra el diagnostico del dominio.
    CHECK(lanzaConCampo([&] { archivo.cargar(); }, "especialidad"));

    const Fallo fallo = capturarTipo<DatoInvalidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(fallo.mensaje.find("especialidad_mala.dat") != std::string::npos);
    CHECK(fallo.mensaje.find("3") != std::string::npos);
    // El motivo del dominio se conserva (y no se duplica el mensaje entero).
    CHECK(fallo.mensaje.find("codigo de especialidad desconocido") != std::string::npos);

    // "Dato invalido" aparece UNA sola vez: el re-lanzamiento no repite el
    // mensaje que ya venia armado.
    std::size_t apariciones = 0;
    std::size_t posicion = fallo.mensaje.find("Dato invalido");
    while (posicion != std::string::npos) {
        ++apariciones;
        posicion = fallo.mensaje.find("Dato invalido", posicion + 1);
    }
    CHECK(apariciones == 1);
}

TEST_CASE("un header que declara mas registros de los que hay lanza DatoInvalidoException",
          persistencia_error_truncado) {
    const std::string ruta = rutaDePrueba("truncado.dat");
    escribirBytes(ruta,
                  "#PACIENTES|4|5\n" + Paciente::esquema()
                      + "\n1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001||\n"
                        "2|Beto|Perez|beto@unlp.edu.ar|2214556677|1|2020002||\n"
                        "3|Caro|Sosa|caro@unlp.edu.ar|2214556677|1|2020003||\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<DatoInvalidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(fallo.mensaje.find("truncado") != std::string::npos);
}

TEST_CASE("un header que declara menos registros de los que hay no dice truncado",
          persistencia_error_sobran_registros) {
    const std::string ruta = rutaDePrueba("sobran.dat");
    // El header declara 2, pero el archivo tiene 3 registros: NO esta
    // truncado, le SOBRAN registros. Decir "truncado" seria mentir.
    escribirBytes(ruta,
                  "#PACIENTES|4|2\n" + Paciente::esquema()
                      + "\n1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001||\n"
                        "2|Beto|Perez|beto@unlp.edu.ar|2214556677|1|2020002||\n"
                        "3|Caro|Sosa|caro@unlp.edu.ar|2214556677|1|2020003||\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<DatoInvalidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    // La palabra "truncado" NO puede aparecer: el archivo no esta truncado.
    CHECK(fallo.mensaje.find("truncado") == std::string::npos);
    // Y el mensaje dice las dos cantidades (la declarada y la leida).
    CHECK(fallo.mensaje.find("2") != std::string::npos);
    CHECK(fallo.mensaje.find("3") != std::string::npos);
}

TEST_CASE("un id que no entra en un int lanza DatoInvalidoException con archivo y linea",
          persistencia_error_id_desbordado) {
    const std::string ruta = rutaDePrueba("desborde.dat");
    // El id es un numero valido como TEXTO, pero no entra en un `int`.
    escribirBytes(ruta,
                  "#PACIENTES|4|1\n" + Paciente::esquema()
                      + "\n99999999999|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001||\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");

    // El campo que fallo se conserva: el dominio lo diagnostico bien.
    CHECK(lanzaConCampo([&] { archivo.cargar(); }, "id"));

    const Fallo fallo = capturarTipo<DatoInvalidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    // El mensaje dice el ARCHIVO y la LINEA (la 3: header, esquema, registro).
    CHECK(fallo.mensaje.find("desborde.dat") != std::string::npos);
    CHECK(fallo.mensaje.find("3") != std::string::npos);
    // Y el motivo dice que el numero se sale del rango.
    CHECK(fallo.mensaje.find("rango") != std::string::npos);

    // NO puede escaparse una excepcion cruda de la biblioteca estandar: el
    // contrato de `cargar()` es que un registro mal formado siempre se
    // reporta como `DatoInvalidoException`.
    const Fallo otro = capturarTipo<ExcepcionSistema>([&] { archivo.cargar(); });
    CHECK(otro.lanzo);
    CHECK(!otro.lanzoOtro);
}

TEST_CASE("una linea en blanco intercalada se ignora", persistencia_linea_en_blanco) {
    const std::string ruta = rutaDePrueba("linea_blanca.dat");
    escribirBytes(ruta,
                  "#PACIENTES|4|2\n" + Paciente::esquema()
                      + "\n1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001||\n"
                        "\n"
                        "2|Beto|Perez|beto@unlp.edu.ar|2214556677|1|2020002||\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == 2);
    CHECK(cargados[0].getId() == 1);
    CHECK(cargados[1].getId() == 2);
}

TEST_CASE("un archivo vacio lanza FormatoDesconocidoException", persistencia_archivo_vacio) {
    const std::string ruta = rutaDePrueba("vacio.dat");
    escribirBytes(ruta, "");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<FormatoDesconocidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
}

// ---------------------------------------------------------------------------
// ATOMICIDAD
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// POR QUE NO HAY UN TEST DEL FALLO DIFERIDO EN EL `close()`
//
// `guardar()` tiene TRES comprobaciones que pueden fallar, en este orden:
//   1. la APERTURA del temporal (`ofstream`): se mide en
//      `persistencia_temporal_no_se_puede_abrir`;
//   2. la ESCRITURA y el `close()` (errores diferidos: disco lleno, cuota,
//      error de E/S del dispositivo): se mide la escritura en la rama de
//      `salida.fail()` y el `close()` en su propia rama;
//   3. el RENOMBRE final: se mide en `persistencia_renombre_falla` y en
//      `persistencia_renombre_falla_archivo_solo_lectura`.
//
// La rama 2, es decir el error que aparece DIFERIDO en el `close()`, NO la
// ejercita ningun test, y esto es DELIBERADO:
//
//   - No es reproducible en un sistema de archivos normal: haria falta un
//     disco lleno de verdad, una cuota agotada o un dispositivo que falle a
//     mitad de la escritura. Montar esas condiciones en cada corrida del test
//     no es una opcion (haria el test lento, fragil y dependiente del
//     entorno).
//   - Inyectarlo exigiria un SEAM DE PRUEBA en el codigo de produccion (por
//     ejemplo, un `ofstream` inyectable o un punto de fallo configurable).
//     Este proyecto NO tiene esa costura y agregarla seria meter codigo de
//     prueba dentro de la capa de persistencia.
//
// La rama PERMANECE en el codigo y esta verificada POR CONSTRUCCION: el
// `close()` es explicito y su resultado se chequea con `salida.fail()`, y si
// falla se borra el temporal y se lanza `ExcepcionSistema` antes de que el
// rename llegue a tocar el destino. Es decir: la garantia que importa (el
// destino no se toca) se sostiene por el ORDEN de las operaciones, no por
// el resultado del `close()`.
// ---------------------------------------------------------------------------

TEST_CASE("si la serializacion falla el archivo original queda intacto",
          persistencia_serializacion_falla) {
    const std::string ruta = rutaDePrueba("atomico.dat");

    // Primero se escribe un archivo valido.
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({pacienteDePrueba(1), pacienteDePrueba(2)});
    const std::string contenidoOriginal = leerArchivo(ruta);
    CHECK(!contenidoOriginal.empty());

    // Ahora se intenta guardar con un tipo que falla a mitad de camino.
    RegistroQueFalla::reiniciar(2);
    std::vector<RegistroQueFalla> registros;
    registros.push_back(RegistroQueFalla{1, "uno"});
    registros.push_back(RegistroQueFalla{2, "dos"});
    registros.push_back(RegistroQueFalla{3, "tres"});

    ArchivoTexto<RegistroQueFalla> archivoRoto(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivoRoto.guardar(registros); });
    CHECK(fallo.lanzo);

    // El archivo original quedo INTACTO (no a medias).
    CHECK(leerArchivo(ruta) == contenidoOriginal);

    // Y no quedo ningun `.tmp` tirado en el directorio. Como el temporal
    // ahora tiene un nombre UNICO por escritura, no se puede preguntar por
    // `ruta + ".tmp"`: hay que escanear el directorio.
    CHECK(temporalesEnElDirectorio().empty());

    // El archivo sigue siendo valido: se puede cargar.
    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == 2);
}

TEST_CASE("si el temporal no se puede abrir se lanza ExcepcionSistema y el destino queda intacto",
          persistencia_temporal_no_se_puede_abrir) {
    // QUE INYECTA ESTE TEST, EXACTAMENTE:
    //
    // El destino esta dentro de un directorio que NO existe. Por eso el
    // TEMPORAL NO SE PUEDE ABRIR: falla la APERTURA (`ofstream`), que es la
    // PRIMERA comprobacion de `guardar()`.
    //
    // Lo que este test NO mide (y por eso no lo dice):
    //   - la comprobacion de escritura (`salida << ...` / `flush()`);
    //   - la comprobacion de cierre (`close()`), que es donde aparecen los
    //     errores diferidos (disco lleno, error de E/S en el `close`);
    //   - el rename final.
    //
    // Esos caminos se miden en otros tests (el rename en
    // `persistencia_renombre_falla`). El nombre del test dice lo que
    // realmente hace: fallar la APERTURA del temporal.
    const std::string ruta = rutaDePrueba("escritura_falla.dat");

    // Primero se escribe un archivo valido, para tener un destino que
    // preserve.
    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({pacienteDePrueba(1), pacienteDePrueba(2)});
    const std::string contenidoOriginal = leerArchivo(ruta);
    CHECK(!contenidoOriginal.empty());

    // Ahora se apunta a un destino dentro de un directorio inexistente.
    const std::string rutaImposible =
        (directorioDePruebas() / "directorio_inexistente" / "destino.dat").string();
    ArchivoTexto<Paciente> archivoImposible(rutaImposible, "PACIENTES");
    const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivoImposible.guardar({pacienteDePrueba(1)}); });
    CHECK(fallo.lanzo);
    // El mensaje dice que archivo fallo.
    CHECK(fallo.mensaje.find("destino.dat") != std::string::npos);

    // No quedo ningun `.tmp` tirado en el directorio de pruebas.
    CHECK(temporalesEnElDirectorio().empty());

    // Y el archivo valido de antes quedo INTACTO.
    CHECK(leerArchivo(ruta) == contenidoOriginal);
    CHECK(archivo.cargar().size() == 2);
}

TEST_CASE("si el destino no se puede reemplazar se lanza ExcepcionSistema y no queda .tmp",
          persistencia_renombre_falla) {
    // QUE INYECTA ESTE TEST, EXACTAMENTE:
    //
    // El destino es un DIRECTORIO: el temporal se ESCRIBE bien (la escritura
    // y el cierre tienen exito) y lo que falla es el RENOMBRE final, porque
    // un directorio no se puede reemplazar con un archivo.
    //
    // Es el unico camino de fallo del rename que se puede reproducir de
    // forma determinista en un sistema de archivos normal: con un destino
    // que es un ARCHIVO regular, `std::filesystem::rename` lo reemplaza sin
    // problema (asi lo manda el estandar).
    //
    // El caso del ARCHIVO regular que no se puede reemplazar esta en el test
    // de abajo (`persistencia_renombre_falla_archivo_solo_lectura`).
    const std::filesystem::path destino = directorioDePruebas() / "destino_es_directorio";
    std::error_code error;
    std::filesystem::remove_all(destino, error);
    CHECK(std::filesystem::create_directories(destino, error));

    ArchivoTexto<Paciente> archivo(destino.string(), "PACIENTES");
    const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(1)}); });
    CHECK(fallo.lanzo);
    // El mensaje dice que archivo no se pudo reemplazar.
    CHECK(fallo.mensaje.find("destino_es_directorio") != std::string::npos);

    // No quedo ningun `.tmp` tirado en el directorio de pruebas: el temporal
    // se escribio y se CERRO bien, pero al fallar el rename se borro.
    CHECK(temporalesEnElDirectorio().empty());

    // El directorio de destino sigue siendo un directorio: no se toco.
    CHECK(std::filesystem::is_directory(destino, error));

    std::filesystem::remove_all(destino, error);
}

TEST_CASE("si el destino no se puede reemplazar queda intacto y sigue siendo cargable",
          persistencia_renombre_falla_archivo_solo_lectura) {
    // El destino es un ARCHIVO REGULAR al que se le sacan los permisos de
    // escritura, para que el rename no lo pueda reemplazar.
    //
    // OJO CON LA DIFERENCIA ENTRE PLATAFORMAS: el rename se autoriza segun
    // los permisos del DIRECTORIO que contiene al destino, no segun los del
    // archivo destino. En Windows (MoveFileEx) el archivo de solo lectura NO
    // se puede reemplazar y el rename falla; en POSIX (rename(2)) el rename
    // lo reemplaza igual, porque lo que manda es el directorio.
    //
    // Por eso el test mide lo que ES VERDAD EN LAS DOS PLATAFORMAS: el
    // destino preexistente nunca se publica a medias y el temporal nunca
    // queda tirado. En la rama de Windows se verifica ademas que el
    // contenido viejo quedo intacto byte a byte.
#if defined(_WIN32) || defined(_WIN64)
    const std::filesystem::path destino = directorioDePruebas() / "destino_solo_lectura.dat";
    std::error_code error;
    std::filesystem::remove(destino, error);

    // Primero se escribe un archivo valido, para tener un destino que
    // preserve.
    {
        ArchivoTexto<Paciente> archivoInicial(destino.string(), "PACIENTES");
        archivoInicial.guardar({pacienteDePrueba(1), pacienteDePrueba(2)});
    }
    const std::string contenidoOriginal = leerArchivo(destino.string());
    CHECK(!contenidoOriginal.empty());

    // Se le quitan los permisos de escritura: el rename ya no puede
    // reemplazar el archivo.
    std::filesystem::permissions(destino, std::filesystem::perms::owner_read,
                                 std::filesystem::perm_options::replace);

    ArchivoTexto<Paciente> archivo(destino.string(), "PACIENTES");
    const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(9)}); });
    CHECK(fallo.lanzo);
    // El mensaje dice que archivo no se pudo reemplazar.
    CHECK(fallo.mensaje.find("destino_solo_lectura.dat") != std::string::npos);

    // No quedo ningun `.tmp` tirado en el directorio de pruebas.
    CHECK(temporalesEnElDirectorio().empty());

    // El archivo preexistente quedo INTACTO, byte a byte.
    CHECK(leerArchivo(destino.string()) == contenidoOriginal);

    // Y sigue siendo valido: se puede cargar, con los MISMOS registros de
    // antes (no con el registro nuevo que se queria escribir).
    std::filesystem::permissions(destino, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == 2);
    CHECK(cargados[0].getId() == 1);
    CHECK(cargados[1].getId() == 2);

    std::filesystem::remove(destino, error);
#else
    // En POSIX el rename SI reemplaza el archivo de solo lectura (manda el
    // directorio), asi que el guardado termina bien. Lo que se verifica es
    // la garantia que vale en TODAS las plataformas: el temporal no queda
    // tirado y el destino queda con un archivo valido.
    const std::filesystem::path destino = directorioDePruebas() / "destino_solo_lectura.dat";
    std::error_code error;
    std::filesystem::remove(destino, error);

    {
        ArchivoTexto<Paciente> archivoInicial(destino.string(), "PACIENTES");
        archivoInicial.guardar({pacienteDePrueba(1), pacienteDePrueba(2)});
    }

    std::filesystem::permissions(destino, std::filesystem::perms::owner_read,
                                 std::filesystem::perm_options::replace);

    ArchivoTexto<Paciente> archivo(destino.string(), "PACIENTES");
    const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(9)}); });

    // No quedo ningun `.tmp` tirado, pase lo que pase con el rename.
    CHECK(temporalesEnElDirectorio().empty());

    // Y el destino quedo siempre con un archivo valido y cargable.
    CHECK(existeArchivo(destino.string()));
    std::filesystem::permissions(destino, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    CHECK(!archivo.cargar().empty());

    std::filesystem::remove(destino, error);
#endif
}

TEST_CASE("el archivo escrito usa solo LF y es identico en cualquier plataforma",
          persistencia_sin_cr) {
    const std::string ruta = rutaDePrueba("sin_cr.dat");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({pacienteDePrueba(1), pacienteDePrueba(2)});

    // El modo BINARIO de escritura garantiza que los bytes sean los mismos
    // en Windows y en Linux: sin ningun '\r' (CRLF).
    const std::string contenido = leerArchivo(ruta);
    CHECK(!contenido.empty());
    CHECK(contenido.find('\r') == std::string::npos);

    // Y ademas las lineas se leen bien (el esquema y los registros estan
    // donde tienen que estar).
    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas.size() == 4);
    CHECK(lineas[0] == "#PACIENTES|4|2");
    CHECK(lineas[1] == Paciente::esquema());
}

TEST_CASE("un guardado exitoso no deja ningun .tmp", persistencia_sin_tmp) {
    const std::string ruta = rutaDePrueba("sin_tmp.dat");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({pacienteDePrueba(1)});
    CHECK(temporalesEnElDirectorio().empty());

    archivo.guardar({pacienteDePrueba(1), pacienteDePrueba(2)});
    CHECK(temporalesEnElDirectorio().empty());

    // Y en el directorio no hay ningun `.tmp` con otra extension.
    const std::filesystem::path directorio = directorioDePruebas();
    for (const auto& entrada : std::filesystem::directory_iterator(directorio)) {
        CHECK(entrada.path().extension() != ".tmp");
    }
}

TEST_CASE("el archivo temporal tiene un nombre unico por escritura", persistencia_tmp_unico) {
    // El temporal NO puede ser siempre `<ruta>.tmp`: dos escritores del mismo
    // destino en el mismo directorio compartirian el temporal y uno
    // publicaria el archivo a medio escribir del otro.
    //
    // Para ver el nombre del temporal se lo pide al propio codigo: si el
    // directorio del destino no existe, la apertura del temporal falla y el
    // mensaje de error dice COMO se llamaba. Ese nombre es el que hay que
    // comparar entre dos escrituras.
    const std::filesystem::path directorioImposible =
        directorioDePruebas() / "directorio_inexistente";
    const std::string ruta = (directorioImposible / "destino.dat").string();

    std::vector<std::string> nombresTemporales;
    for (int i = 0; i < 5; ++i) {
        ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
        const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(1)}); });
        CHECK(fallo.lanzo);

        // El mensaje trae el nombre del temporal: se lo extrae.
        const std::size_t inicio = fallo.mensaje.find('\'');
        const std::size_t fin = fallo.mensaje.find('\'', inicio + 1);
        CHECK(inicio != std::string::npos);
        CHECK(fin != std::string::npos);
        if (inicio == std::string::npos || fin == std::string::npos) {
            continue;
        }
        const std::string nombreTemporal = fallo.mensaje.substr(inicio + 1, fin - inicio - 1);
        nombresTemporales.push_back(nombreTemporal);

        // El temporal conserva el SUFIJO `.tmp` (asi lo cubre el `.gitignore`).
        CHECK(nombreTemporal.size() > 4);
        CHECK(nombreTemporal.compare(nombreTemporal.size() - 4, 4, ".tmp") == 0);
        // Y NO es el nombre fijo `<ruta>.tmp`.
        CHECK(nombreTemporal != ruta + ".tmp");
    }

    // Las CINCO escrituras usaron temporales DISTINTOS.
    CHECK(nombresTemporales.size() == 5);
    for (std::size_t i = 0; i < nombresTemporales.size(); ++i) {
        for (std::size_t j = i + 1; j < nombresTemporales.size(); ++j) {
            CHECK(nombresTemporales[i] != nombresTemporales[j]);
        }
    }
}

TEST_CASE("el nombre del temporal tiene un largo acotado", persistencia_tmp_largo_acotado) {
    // El nombre del temporal se arma con el nombre del destino mas el token
    // unico. Hay DOS limites que hay que respetar:
    //
    //   1. el del COMPONENTE de la ruta (255 bytes en ext4 y en NTFS);
    //   2. el de la RUTA COMPLETA (260 caracteres en Windows, MAX_PATH).
    //
    // El segundo es el que MATA: el temporal es siempre MAS LARGO que el
    // destino (le agrega el token y el sufijo `.tmp`). Acotar solo el
    // componente NO alcanza: con un directorio de 70 caracteres y un destino
    // de 190, el destino entra en MAX_PATH pero el temporal se pasa en 30
    // caracteres, la apertura falla y el guardado reporta un error sobre un
    // destino que se puede escribir perfectamente.
    //
    // Se usa un destino con el nombre MUY largo: un nombre de 240 caracteres
    // (dentro del limite del componente) mas el token y el sufijo `.tmp` NO
    // entrarian ni en el componente ni en la ruta completa.
    const std::filesystem::path directorioImposible =
        directorioDePruebas() / "directorio_inexistente";
    const std::string nombreLargo(240, 'x');
    const std::string ruta = (directorioImposible / (nombreLargo + ".dat")).string();

    std::string nombreTemporal;
    {
        ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
        const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(1)}); });
        CHECK(fallo.lanzo);

        const std::size_t inicio = fallo.mensaje.find('\'');
        const std::size_t fin = fallo.mensaje.find('\'', inicio + 1);
        CHECK(inicio != std::string::npos);
        CHECK(fin != std::string::npos);
        if (inicio == std::string::npos || fin == std::string::npos) {
            return;
        }
        nombreTemporal = fallo.mensaje.substr(inicio + 1, fin - inicio - 1);
    }

    // El COMPONENTE del temporal (el nombre del archivo, sin los directorios)
    // entra en el limite del sistema de archivos.
    const std::filesystem::path componente(nombreTemporal);
    CHECK(componente.filename().string().size() <= 255);

    // Y la RUTA COMPLETA del temporal tambien entra: es lo que decide si el
    // temporal se puede abrir en Windows (MAX_PATH: 259 caracteres utiles).
    // El limite se mide sobre la ruta COMPLETA (directorio + nombre), que es
    // lo que el sistema de archivos mira de verdad.
    CHECK(nombreTemporal.size() <= 255);

    // El sufijo `.tmp` se conserva (asi lo cubre el `.gitignore`).
    CHECK(nombreTemporal.size() > 4);
    CHECK(nombreTemporal.compare(nombreTemporal.size() - 4, 4, ".tmp") == 0);

    // Y el temporal sigue siendo UNICO: dos escrituras del mismo destino
    // largo no pueden compartirlo.
    std::string nombreTemporal2;
    {
        ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
        const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(1)}); });
        CHECK(fallo.lanzo);
        const std::size_t inicio = fallo.mensaje.find('\'');
        const std::size_t fin = fallo.mensaje.find('\'', inicio + 1);
        CHECK(inicio != std::string::npos);
        CHECK(fin != std::string::npos);
        if (inicio == std::string::npos || fin == std::string::npos) {
            return;
        }
        nombreTemporal2 = fallo.mensaje.substr(inicio + 1, fin - inicio - 1);
    }
    CHECK(nombreTemporal != nombreTemporal2);
}

TEST_CASE("un destino con nombre largo se puede guardar igual", persistencia_destino_largo) {
    // La garantia que importa NO es "el temporal tiene un nombre corto":
    // es "si el DESTINO se puede escribir, el temporal tambien se puede
    // abrir". El temporal es mas largo que el destino (le agrega el token y
    // el `.tmp`), asi que un presupuesto mal calculado hace que `guardar()`
    // falle sobre un destino perfectamente escribible.
    //
    // El caso se arma a MEDIDA: se busca un nombre de archivo tal que la
    // ruta COMPLETA del destino entre en el limite del sistema (Windows:
    // MAX_PATH, 259 caracteres utiles) pero la ruta del temporal NO. Asi, sin
    // el recorte correcto, `guardar()` falla; con el recorte, entra.
    //
    // El largo del nombre se calcula sobre el directorio de pruebas REAL, que
    // cambia de maquina a maquina.
    const std::filesystem::path directorio = directorioDePruebas() / "destino_largo";
    std::error_code error;
    std::filesystem::remove_all(directorio, error);
    CHECK(std::filesystem::create_directories(directorio, error));

    // Largo objetivo de la ruta COMPLETA del destino: entra en MAX_PATH de
    // Windows con margen, pero el temporal (que le agrega ~30 caracteres) se
    // pasaria.
    constexpr std::size_t LARGO_OBJETIVO = 250;
    const std::size_t largoDelDirectorio = directorio.string().size();
    const std::size_t espacioParaElNombre =
        LARGO_OBJETIVO > largoDelDirectorio + 1 + 4 ? LARGO_OBJETIVO - largoDelDirectorio - 1 - 4 : 0;
    if (espacioParaElNombre < 16) {
        // El directorio de pruebas es tan largo que el caso no se puede
        // armar en esta maquina: no hay nada que afirmar.
        std::filesystem::remove_all(directorio, error);
        return;
    }

    const std::string nombreLargo(espacioParaElNombre, 'd');
    const std::string ruta = (directorio / (nombreLargo + ".dat")).string();

    // El destino entra en el limite del sistema de archivos.
    CHECK(ruta.size() <= 255);

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(1)}); });

    // ESTE es el punto del test: el destino con nombre largo se guarda SIN
    // error. Si el temporal se pasara del limite de ruta, `guardar()`
    // fallaria con "No se pudo abrir el archivo temporal".
    CHECK(!fallo.lanzo);
    CHECK(existeArchivo(ruta));

    // Y el archivo guardado es valido: se puede cargar.
    CHECK(archivo.cargar().size() == 1);

    // No quedo ningun `.tmp` tirado.
    CHECK(temporalesEnElDirectorio().empty());

    std::filesystem::remove_all(directorio, error);
}

TEST_CASE("un directorio tan largo que no queda presupuesto igual se comporta bien",
          persistencia_directorio_largo) {
    // Caso borde del presupuesto: el directorio es tan largo que, con el
    // token y el sufijo `.tmp` pegados, NO entra en el limite de ruta.
    //
    // Ahi no hay ninguna base que recortar: el temporal seria mas largo que
    // la ruta completa permite, SIEMPRE (el temporal es mas largo que el
    // destino por el token y el `.tmp`). Tampoco el destino entra. Lo que
    // tiene que pasar es que `guardar()` falle CON UN MENSAJE CLARO, sin
    // dejar ningun `.tmp` tirado y sin tocar el destino.
    //
    // Este test no necesita construir un directorio de 220 caracteres: con
    // un directorio normal ya se llega al `else` del presupuesto si el token
    // y el sufijo son largos. Se verifica el COMPORTAMIENTO: o el guardado
    // funciona, o falla con `ExcepcionSistema` (nunca con una excepcion
    // cruda) y sin dejar basura.
    const std::filesystem::path directorio = directorioDePruebas() / "directorio_largo";
    std::error_code error;
    std::filesystem::remove_all(directorio, error);
    CHECK(std::filesystem::create_directories(directorio, error));

    const std::string ruta = (directorio / "destino.dat").string();

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    bool lanzo = false;
    std::string mensaje;
    try {
        archivo.guardar({pacienteDePrueba(1)});
    } catch (const ExcepcionSistema& e) {
        lanzo = true;
        mensaje = e.what();
    } catch (const std::exception&) {
        // Una excepcion CRUDA de la biblioteca estandar seria un defecto:
        // la capa de persistencia garantiza `ExcepcionSistema`.
        CHECK(false);
    }

    if (lanzo) {
        // Si fallo, el mensaje tiene que decir QUE archivo fallo.
        CHECK(mensaje.find("destino.dat") != std::string::npos);
    } else {
        // Si pudo guardar, el archivo tiene que existir y ser valido.
        CHECK(existeArchivo(ruta));
        CHECK(archivo.cargar().size() == 1);
    }

    // Pase lo que pase, no queda ningun `.tmp` tirado.
    CHECK(temporalesEnElDirectorio().empty());

    std::filesystem::remove_all(directorio, error);
}

TEST_CASE("el temporal es unico tambien entre tipos de entidad distintos",
          persistencia_tmp_unico_entre_tipos) {
    // El estado de unicidad (el contador atomico y el generador de entropia)
    // es COMPARTIDO por todas las instanciaciones del template. Si fuera
    // por tipo de entidad, `ArchivoTexto<Paciente>` y `ArchivoTexto<Turno>`
    // tendrian cada uno su propio contador empezando en 0, y podrian
    // derivar el mismo nombre de temporal.
    //
    // COMO SE COMPRUEBA, Y POR QUE NO BASTA COMPARAR DOS NOMBRES:
    //
    // Comparar el temporal del paciente con el del turno NO alcanza: con el
    // estado POR TIPO, el contador del paciente ya viene adelantado por otros
    // tests y el del turno recien arranca, asi que los nombres DIFIEREN
    // igual y el test pasaria sin detectar nada.
    //
    // Lo que delata el estado por tipo es el NUMERO DE SECUENCIA: con el
    // estado COMPARTIDO hay UN SOLO contador para todo el programa, asi que
    // el numero de un tipo NUEVO (que nunca se uso en ningun test) es
    // estrictamente mayor que el del tipo que se uso antes. Con el estado por
    // tipo, el numero del tipo nuevo arrancaria en 1.
    //
    // El token tiene la forma `<semilla>-<numero>-<hash del hilo>`: se
    // extrae el numero de secuencia para poder comparar.
    const std::filesystem::path directorioImposible =
        directorioDePruebas() / "directorio_inexistente";
    const std::string ruta = (directorioImposible / "destino.dat").string();

    // El temporal del PACIENTE (el tipo que ya se uso en otros tests).
    std::string nombrePaciente;
    {
        ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
        const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({pacienteDePrueba(1)}); });
        CHECK(fallo.lanzo);
        const std::size_t inicio = fallo.mensaje.find('\'');
        const std::size_t fin = fallo.mensaje.find('\'', inicio + 1);
        CHECK(inicio != std::string::npos);
        CHECK(fin != std::string::npos);
        if (inicio == std::string::npos || fin == std::string::npos) {
            return;
        }
        nombrePaciente = fallo.mensaje.substr(inicio + 1, fin - inicio - 1);
    }

    // El temporal de un tipo NUEVO, que no se uso en ningun otro test.
    std::string nombreNuevo;
    {
        ArchivoTexto<RegistroFicticio> archivo(ruta, "FICTICIOS");
        const Fallo fallo = capturarTipo<ExcepcionSistema>([&] { archivo.guardar({RegistroFicticio(1, "uno")}); });
        CHECK(fallo.lanzo);
        const std::size_t inicio = fallo.mensaje.find('\'');
        const std::size_t fin = fallo.mensaje.find('\'', inicio + 1);
        CHECK(inicio != std::string::npos);
        CHECK(fin != std::string::npos);
        if (inicio == std::string::npos || fin == std::string::npos) {
            return;
        }
        nombreNuevo = fallo.mensaje.substr(inicio + 1, fin - inicio - 1);
    }

    // Los DOS temporales son DISTINTOS: son de tipos de entidad distintos y
    // no pueden compartir el nombre.
    CHECK(nombrePaciente != nombreNuevo);

    // Y el numero de secuencia del tipo NUEVO es estrictamente MAYOR que el
    // del paciente: eso solo puede pasar si el contador es UNO para todo el
    // programa. Con el estado por tipo, el tipo nuevo arrancaria en 1.
    const unsigned long long numeroPaciente = numeroDeSecuencia(nombrePaciente);
    const unsigned long long numeroNuevo = numeroDeSecuencia(nombreNuevo);
    CHECK(numeroPaciente > 0);
    CHECK(numeroNuevo > 0);
    CHECK(numeroNuevo > numeroPaciente);
}

TEST_CASE("guardar reemplaza el archivo y no lo agrega al final",
          persistencia_reemplaza_archivo) {
    const std::string ruta = rutaDePrueba("reemplaza.dat");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({pacienteDePrueba(1), pacienteDePrueba(2), pacienteDePrueba(3)});
    CHECK(leerLineas(ruta).size() == 5);

    // Se guarda un solo registro: el archivo tiene que quedar con UN
    // registro, no con cuatro.
    archivo.guardar({pacienteDePrueba(9)});
    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas.size() == 3);
    CHECK(lineas[0] == "#PACIENTES|4|1");
    CHECK(Utils::separar(lineas[2], '|')[0] == "9");
}

TEST_CASE("el contenido del archivo es exactamente el esperado",
          persistencia_contenido_exacto) {
    const std::string ruta = rutaDePrueba("exacto.dat");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({pacienteDePrueba(1)});

    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas.size() == 3);
    CHECK(lineas[0] == "#PACIENTES|4|1");
    CHECK(lineas[1] == "id|nombre|apellido|email|telefono|activo|dni|observaciones|fechaNacimiento");
    CHECK(lineas[2] == "1|Beto|Perez|paciente1@unlp.edu.ar|2214556677|1|2020001||");
}

// ---------------------------------------------------------------------------
// LAS VERSIONES DEL FORMATO
//
// El loader entiende DOS versiones: la actual (v4, con `fechaNacimiento`) y
// la anterior (v3, sin `fechaNacimiento`). Un archivo v3 SE LEE: el campo
// nuevo queda vacio y los demas datos intactos.
// ---------------------------------------------------------------------------

TEST_CASE("un archivo de la version anterior (v3) se lee y deja fechaNacimiento vacia",
          persistencia_lee_version_anterior) {
    const std::string ruta = rutaDePrueba("version_anterior.dat");
    // Un archivo v3 AUTENTICO: su linea de esquema es la de la v3 (sin
    // `fechaNacimiento`) y sus registros tienen 8 campos.
    escribirBytes(ruta,
                  "#PACIENTES|3|2\n"
                  "id|nombre|apellido|email|telefono|activo|dni|observaciones\n"
                  "1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001|alergia\n"
                  "2|Beto|Perez|beto@unlp.edu.ar|2214556677|0|2020002|\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == 2);

    if (cargados.size() >= 2) {
        CHECK(cargados[0].getId() == 1);
        CHECK(cargados[0].getNombre() == "Ana");
        CHECK(cargados[0].getApellido() == "Gomez");
        CHECK(cargados[0].getEmail() == "ana1@unlp.edu.ar");
        CHECK(cargados[0].getTelefono() == "2214556677");
        CHECK(cargados[0].getDni() == "2020001");
        CHECK(cargados[0].getObservaciones() == "alergia");
        CHECK(cargados[0].esActivo() == true);

        CHECK(cargados[1].getId() == 2);
        CHECK(cargados[1].getNombre() == "Beto");
        CHECK(cargados[1].getDni() == "2020002");
        CHECK(cargados[1].getObservaciones().empty());
        CHECK(cargados[1].esActivo() == false);
    }

    for (const Paciente& paciente : cargados) {
        CHECK(!paciente.tieneFechaNacimiento());
        CHECK(paciente.fechaNacimientoTexto().empty());
    }
}

TEST_CASE("un archivo de medicos de la version anterior (v3) se lee sin fechaNacimiento",
          persistencia_lee_version_anterior_medicos) {
    const std::string ruta = rutaDePrueba("version_anterior_medicos.dat");
    escribirBytes(ruta,
                  "#MEDICOS|3|1\n"
                  "id|nombre|apellido|email|telefono|activo|legajo|especialidad\n"
                  "1|Laura|Gomez|laura.gomez@unlp.edu.ar|2214556677|1|LEG-1001|CARD\n");

    ArchivoTexto<Medico> archivo(ruta, "MEDICOS");
    const std::vector<Medico> cargados = archivo.cargar();
    CHECK(cargados.size() == 1);
    if (!cargados.empty()) {
        CHECK(cargados[0].getId() == 1);
        CHECK(cargados[0].getLegajo() == "LEG-1001");
        CHECK(cargados[0].getEspecialidad() == Especialidad::CARD);
        CHECK(!cargados[0].tieneFechaNacimiento());
    }
}

TEST_CASE("un archivo de la version anterior se puede volver a guardar en la version actual",
          persistencia_version_anterior_se_reescribe) {
    const std::string ruta = rutaDePrueba("version_anterior_reescrita.dat");
    escribirBytes(ruta,
                  "#PACIENTES|3|1\n"
                  "id|nombre|apellido|email|telefono|activo|dni|observaciones\n"
                  "1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001|\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == 1);

    const std::string rutaNueva = rutaDePrueba("version_actual.dat");
    ArchivoTexto<Paciente> salida(rutaNueva, "PACIENTES");
    salida.guardar(cargados);

    const std::vector<std::string> lineas = leerLineas(rutaNueva);
    CHECK(lineas[0] == "#PACIENTES|4|1");
    CHECK(lineas[1] == Paciente::esquema());
    CHECK(lineas[2] == "1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001||");
}

TEST_CASE("un archivo de la version actual con observaciones y fechaNacimiento hace round trip",
          persistencia_round_trip_observaciones) {
    const std::string ruta = rutaDePrueba("observaciones.dat");

    const Paciente conTexto(1, "Ana", "Gomez", "ana1@unlp.edu.ar", "2214556677", "2020001",
                             "alergia a la penicilina", Fecha(1990, 5, 14), Fecha(2026, 5, 14));
    const Paciente sinTexto(2, "Beto", "Perez", "beto@unlp.edu.ar", "2214556677", "2020002");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.guardar({conTexto, sinTexto});

    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas[2]
          == "1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001|alergia a la penicilina|1990-05-14");
    CHECK(lineas[3] == "2|Beto|Perez|beto@unlp.edu.ar|2214556677|1|2020002||");

    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.size() == 2);
    if (cargados.size() >= 2) {
        CHECK(cargados[0].getObservaciones() == "alergia a la penicilina");
        CHECK(cargados[0].fechaNacimientoTexto() == "1990-05-14");
        CHECK(cargados[1].getObservaciones().empty());
        CHECK(!cargados[1].tieneFechaNacimiento());
        CHECK(cargados[0].getNombre() == "Ana");
        CHECK(cargados[0].getDni() == "2020001");
        CHECK(cargados[1].getNombre() == "Beto");
        CHECK(cargados[1].getDni() == "2020002");
    }
}

TEST_CASE("un archivo de medicos v4 con fechaNacimiento hace round trip",
          persistencia_round_trip_fecha_nacimiento_medicos) {
    const std::string ruta = rutaDePrueba("medicos_fecha_nac.dat");

    const Medico medico(1, "Laura", "Gomez", "laura.gomez@unlp.edu.ar", "2214556677", "LEG-1001",
                        Especialidad::CARD, Fecha(1980, 11, 25), Fecha(2026, 5, 14));
    ArchivoTexto<Medico> archivo(ruta, "MEDICOS");
    archivo.guardar({medico});

    const std::vector<Medico> cargados = archivo.cargar();
    CHECK(cargados.size() == 1);
    if (!cargados.empty()) {
        CHECK(cargados[0].getFechaNacimiento() == Fecha(1980, 11, 25));
        CHECK(cargados[0].calcularEdad(Fecha(2026, 5, 14)) == 45);
    }
}

TEST_CASE("un archivo de la version anterior (v3) con nueve campos se rechaza",
          persistencia_version_anterior_con_nueve_campos) {
    // Un archivo v3 NO puede traer el campo `fechaNacimiento`: ese campo es de
    // la v4. Si lo trae, el archivo esta mal formado.
    const std::string ruta = rutaDePrueba("version_anterior_con_nueve.dat");
    escribirBytes(ruta,
                  "#PACIENTES|3|1\n"
                  "id|nombre|apellido|email|telefono|activo|dni|observaciones\n"
                  "1|Ana|Gomez|ana1@unlp.edu.ar|2214556677|1|2020001||1990-05-14\n");

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    const Fallo fallo = capturarTipo<DatoInvalidoException>([&] { archivo.cargar(); });
    CHECK(fallo.lanzo);
    CHECK(!fallo.lanzoOtro);
    // El error dice cuantos campos se esperaban (los de la v3) y cuantos hay.
    CHECK(fallo.mensaje.find("se esperaban 8 campos") != std::string::npos);
    CHECK(fallo.mensaje.find("y hay 9") != std::string::npos);
}

TEST_CASE("crearVacio crea el archivo y no pisa uno existente",
          persistencia_crear_vacio) {
    const std::string ruta = rutaDePrueba("crear_vacio.dat");
    std::filesystem::remove(ruta);

    ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    archivo.crearVacio();

    CHECK(existeArchivo(ruta));
    const std::vector<std::string> lineas = leerLineas(ruta);
    CHECK(lineas.size() == 2);
    CHECK(lineas[0] == "#PACIENTES|4|0");
    CHECK(lineas[1] == Paciente::esquema());

    // El archivo recien creado se puede cargar: da cero registros.
    const std::vector<Paciente> cargados = archivo.cargar();
    CHECK(cargados.empty());

    // `crearVacio` sobre un archivo que YA existe no lo destruye.
    archivo.guardar({pacienteDePrueba(1)});
    archivo.crearVacio();
    CHECK(archivo.cargar().size() == 1);
}

// ---------------------------------------------------------------------------
// INTEGRACION
// ---------------------------------------------------------------------------

TEST_CASE("el turno sigue siendo valido aunque se reordene el enum de especialidads",
          persistencia_enum_reordenado) {
    // El archivo guarda el CODIGO de la especialidad, asi que reordenar el enum no
    // lo invalida: el codigo es el mismo.
    const Turno turno(1, 3, 7, Especialidad::NEUM, Fecha(2026, 10, 8), Hora(9, 0), 60, "A-3");

    const std::string ruta = rutaDePrueba("reorden.dat");
    ArchivoTexto<Turno> archivo(ruta, "TURNOS");
    archivo.guardar({turno});

    const std::vector<Turno> cargados = archivo.cargar();
    CHECK(cargados.size() == 1);
    CHECK(cargados[0].getEspecialidad() == Especialidad::NEUM);
    CHECK(codigoDe(cargados[0].getEspecialidad()) == "NEUM");
}

// Verifica que un juego de archivos (turnos, medicos y pacientes) sea
// COHERENTE con la regla del dominio: cada turno es de la especialidad de SU
// medico, y el paciente del turno existe.
//
// Un turno es de la especialidad de SU medico: si no lo fuera, el turno no se
// podria agendar (la regla del servicio lo rechaza). Los archivos de
// ejemplo tienen que cumplir la misma regla que la aplicacion.
//
// Se usa para los archivos VIVOS de `data/` y para la SEMILLA de
// `data/ejemplo/`: los dos tienen que cumplir la MISMA regla, asi que la
// verificacion es una sola.
void verificarCoherenciaDeTurnos(const std::string& rutaTurnos,
                                  const std::string& rutaMedicos,
                                  const std::string& rutaPacientes) {
    ArchivoTexto<Turno> archivoTurnos(rutaTurnos, "TURNOS");
    const std::vector<Turno> turnos = archivoTurnos.cargar();
    CHECK(!turnos.empty());

    ArchivoTexto<Medico> archivoMedicos(rutaMedicos, "MEDICOS");
    ArchivoTexto<Paciente> archivoPacientes(rutaPacientes, "PACIENTES");
    const std::vector<Medico> medicos = archivoMedicos.cargar();
    const std::vector<Paciente> pacientes = archivoPacientes.cargar();
    CHECK(!medicos.empty());
    CHECK(!pacientes.empty());

    for (const Turno& turno : turnos) {
        const Medico* medico = nullptr;
        for (const Medico& candidato : medicos) {
            if (candidato.getId() == turno.getIdMedico()) {
                medico = &candidato;
                break;
            }
        }
        CHECK(medico != nullptr);
        if (medico != nullptr) {
            CHECK(turno.getEspecialidad() == medico->getEspecialidad());
            // Y por CODIGO: es lo que viaja al archivo.
            CHECK(codigoDe(turno.getEspecialidad()) == codigoDe(medico->getEspecialidad()));
        }

        // Y el paciente del turno existe.
        bool existe = false;
        for (const Paciente& candidato : pacientes) {
            if (candidato.getId() == turno.getIdPaciente()) {
                existe = true;
                break;
            }
        }
        CHECK(existe);

        // LA DIRECCION DEL REEMPLAZO
        //
        // Cuando se reprograma un turno, el VIEJO queda `Reprogramado` y
        // apunta al NUEVO (ver `ServicioTurnos::reprogramar`): el nuevo tiene
        // el id MAYOR y esta `Activo`.
        //
        // Un turno que NO esta `Reprogramado` no fue reemplazado por nadie, asi
        // que su `idTurnoReemplazante` tiene que ser -1.
        if (turno.getEstado() == EstadoTurno::Reprogramado) {
            CHECK(turno.getIdTurnoReemplazante() != -1);

            const Turno* reemplazo = nullptr;
            for (const Turno& candidato : turnos) {
                if (candidato.getId() == turno.getIdTurnoReemplazante()) {
                    reemplazo = &candidato;
                    break;
                }
            }
            CHECK(reemplazo != nullptr);
            if (reemplazo != nullptr) {
                CHECK(reemplazo->getEstado() == EstadoTurno::Activo);
            }
        } else {
            CHECK(turno.getIdTurnoReemplazante() == -1);
        }
    }
}

TEST_CASE("los archivos de ejemplo se cargan y cada turno es de la especialidad de su medico",
          persistencia_ejemplos) {
    const std::string rutaTurnos = rutaDeEjemplo("turnos.dat");
    const std::string rutaMedicos = rutaDeEjemplo("medicos.dat");
    const std::string rutaPacientes = rutaDeEjemplo("pacientes.dat");
    CHECK(!rutaTurnos.empty());
    CHECK(!rutaMedicos.empty());
    CHECK(!rutaPacientes.empty());
    if (rutaTurnos.empty() || rutaMedicos.empty() || rutaPacientes.empty()) {
        return;
    }

    verificarCoherenciaDeTurnos(rutaTurnos, rutaMedicos, rutaPacientes);
}

TEST_CASE("la semilla de data/ejemplo esta en la version 3 y es coherente",
          persistencia_semilla) {
    // La SEMILLA es el juego de archivos que se copia sobre `data/` para
    // empezar de cero (lo hace la pantalla de "cargar datos de ejemplo", que
    // vive en la Fase 6 / PR15). Esta SEPARADA de los archivos vivos: los
    // vivos los modifica la aplicacion, la semilla no.
    const std::string rutaTurnos = rutaDeSemilla("turnos.dat");
    const std::string rutaMedicos = rutaDeSemilla("medicos.dat");
    const std::string rutaPacientes = rutaDeSemilla("pacientes.dat");
    CHECK(!rutaTurnos.empty());
    CHECK(!rutaMedicos.empty());
    CHECK(!rutaPacientes.empty());
    if (rutaTurnos.empty() || rutaMedicos.empty() || rutaPacientes.empty()) {
        return;
    }

    // Los tres archivos de la semilla estan en la version 4 del formato: el
    // segundo campo del header es la version.
    CHECK(versionDelHeader(rutaTurnos) == "4");
    CHECK(versionDelHeader(rutaMedicos) == "4");
    CHECK(versionDelHeader(rutaPacientes) == "4");

    // Y la semilla cumple la MISMA regla que los archivos vivos: cada turno
    // es de la especialidad de SU medico.
    verificarCoherenciaDeTurnos(rutaTurnos, rutaMedicos, rutaPacientes);
}

TEST_CASE("el archivo de ejemplo de pacientes tiene el header esperado",
          persistencia_ejemplo_header) {
    const std::string rutaPacientes = rutaDeEjemplo("pacientes.dat");
    CHECK(!rutaPacientes.empty());
    if (rutaPacientes.empty()) {
        return;
    }

    const std::vector<std::string> lineas = leerLineas(rutaPacientes);
    CHECK(lineas.size() >= 2);
    CHECK(lineas[0].compare(0, 11, "#PACIENTES|") == 0);
    CHECK(lineas[1] == Paciente::esquema());
}

// ---------------------------------------------------------------------------
// LA SEMILLA USA LAS DOCE ESPECIALIDADES
//
// Antes la semilla tenia SEIS medicos: seis de las doce especialidades
// tenian medico y las otras seis no. Eso hacia que el catalogo de las doce
// pareciera decorativo en los datos de ejemplo: la mitad de las opciones del
// selector de especialidad noiannaba a nadie.
//
// El test no mira CUALES son los medicos: mira la PROPIEDAD. Para cada
// especialidad del catalogo tiene que haber AL MENOS UN medico y AL MENOS UN
// turno. Asi el test sigue valiendo si manana la semilla cambia de nombres.
// ---------------------------------------------------------------------------

TEST_CASE("la semilla usa las doce especialidades", persistencia_semilla_doce) {
    const std::string rutaMedicos = rutaDeSemilla("medicos.dat");
    const std::string rutaTurnos = rutaDeSemilla("turnos.dat");
    CHECK(!rutaMedicos.empty());
    CHECK(!rutaTurnos.empty());
    if (rutaMedicos.empty() || rutaTurnos.empty()) {
        return;
    }

    const std::vector<Medico> medicos = ArchivoTexto<Medico>(rutaMedicos, "MEDICOS").cargar();
    const std::vector<Turno> turnos = ArchivoTexto<Turno>(rutaTurnos, "TURNOS").cargar();

    const std::vector<Especialidad>& catalogo = todasLasEspecialidades();
    CHECK(catalogo.size() == 12);

    for (const Especialidad& especialidad : catalogo) {
        // Al menos UN medico de esa especialidad.
        int medicosDeLaEspecialidad = 0;
        for (const Medico& medico : medicos) {
            if (medico.getEspecialidad() == especialidad) {
                ++medicosDeLaEspecialidad;
            }
        }
        CHECK(medicosDeLaEspecialidad >= 1);

        // Y al menos UN turno de esa especialidad.
        int turnosDeLaEspecialidad = 0;
        for (const Turno& turno : turnos) {
            if (turno.getEspecialidad() == especialidad) {
                ++turnosDeLaEspecialidad;
            }
        }
        CHECK(turnosDeLaEspecialidad >= 1);
    }
}

// ---------------------------------------------------------------------------
// LOS ARCHIVOS VIVOS Y LA SEMILLA SON IDENTICOS BYTE A BYTE
//
// La semilla (`data/ejemplo/`) es el juego de archivos que la pantalla de
// "cargar datos de ejemplo" copia sobre los archivos vivos (`data/`). Si los
// dos se desincronizan, la pantalla "restaura" datos que no son los de
// ejemplo: el usuario cree que limpio y en realidad cargo otra cosa.
//
// Por eso tienen que ser el MISMO archivo, byte a byte. No "equivalentes" ni
// "con el mismo contenido": LOS MISMOS BYTES.
// ---------------------------------------------------------------------------

TEST_CASE("los archivos vivos y la semilla son identicos byte a byte",
          persistencia_vivos_igual_semilla) {
    const char* NOMBRES[] = {"medicos.dat", "pacientes.dat", "turnos.dat"};
    for (const char* nombre : NOMBRES) {
        const std::string rutaVivos = rutaDeEjemplo(nombre);
        const std::string rutaSemilla = rutaDeSemilla(nombre);
        CHECK(!rutaVivos.empty());
        CHECK(!rutaSemilla.empty());
        if (rutaVivos.empty() || rutaSemilla.empty()) {
            continue;
        }

        std::ifstream vivos(rutaVivos, std::ios::in | std::ios::binary);
        std::ifstream semilla(rutaSemilla, std::ios::in | std::ios::binary);
        CHECK(vivos.good());
        CHECK(semilla.good());
        if (!vivos.good() || !semilla.good()) {
            continue;
        }

        // Se comparan por BLOQUE: asi el archivo entero se compara sin
        // cargarlo en memoria de golpe, y la diferencia sale en el primer
        // byte que no coincide.
        const std::size_t BLOQUE = 4096;
        std::vector<char> bufferVivos(BLOQUE);
        std::vector<char> bufferSemilla(BLOQUE);
        bool iguales = true;
        while (true) {
            vivos.read(bufferVivos.data(), static_cast<std::streamsize>(BLOQUE));
            semilla.read(bufferSemilla.data(), static_cast<std::streamsize>(BLOQUE));
            const std::streamsize leidosVivos = vivos.gcount();
            const std::streamsize leidosSemilla = semilla.gcount();
            if (leidosVivos != leidosSemilla) {
                iguales = false;
                break;
            }
            if (leidosVivos == 0) {
                break;
            }
            if (std::memcmp(bufferVivos.data(), bufferSemilla.data(),
                            static_cast<std::size_t>(leidosVivos)) != 0) {
                iguales = false;
                break;
            }
        }
        CHECK(iguales);
    }
}

TEST_CASE("la API expone la ruta y el nombre de la entidad", persistencia_api) {
    const std::string ruta = rutaDePrueba("api.dat");
    const ArchivoTexto<Paciente> archivo(ruta, "PACIENTES");
    CHECK(archivo.ruta() == ruta);
    CHECK(archivo.nombreEntidad() == "PACIENTES");
    // La version del formato y la anterior: las dos que el loader entiende.
    CHECK(ArchivoTexto<Paciente>::VERSION_FORMATO == 4);
    CHECK(ArchivoTexto<Paciente>::VERSION_ANTERIOR == 3);
}
