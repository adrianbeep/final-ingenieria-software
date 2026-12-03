#include "ui/Pantallas/Reportes.h"

#include "domain/Especialidad.h"
#include "exceptions/ExcepcionesSistema.h"
#include "ui/CriteriosDePersonas.h"
#include "ui/CrudPersonas.h"
#include "ui/NombresDePersonas.h"
#include "ui/Pantallas/Medicos.h"
#include "ui/Pantallas/Pacientes.h"
#include "ui/Semana.h"
#include "utils/Fecha.h"
#include "utils/Utils.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// La pantalla de REPORTES.
//
// Lo que esta en el header es el POR QUE; lo que esta aca es el COMO.
//
// EL FLUJO DE UN REPORTE
//
//   menu -> (campo | selector) -> tabla con el total
//
// La mayoria de los reportes piden UN DATO (una fecha, un id) y uno elige
// una ESPECIALIDAD de una lista. En los dos casos el camino es el mismo: se
// responde la pregunta y se ve el resultado.
//
// LA PANTALLA NO REIMPLEMENTA NINGUNA REGLA
//
// Las consultas son del SERVICIO (que devuelve los turnos de cualquier
// estado) y los nombres salen del REPOSITORIO. La pantalla solo arma la
// tabla, cuenta las filas y avisa el resultado.
//
// ---------------------------------------------------------------------------
namespace ui {
namespace Pantallas {
namespace {

// ---------------------------------------------------------------------------
// LAS COLUMNAS DE LOS REPORTES DE TURNOS
//
// SON LAS DE LA LISTA, MENOS LA DIMENSION POR LA QUE SE FILTRA
//
// La pantalla de turnos enfoca su lista en seis columnas: `id`, `fecha`,
// `hora`, `paciente`, `medico` y `estado`. Un reporte es la MISMA lista con
// UNA dimension menos: la que el reporte filtra.
//
// Un reporte "por paciente" no repite el nombre del paciente en cada fila:
// es el dato que el usuario acaba de elegir, y repetirlo en veinte filas
// empuja la tabla y no agrega nada. Lo mismo con el medico y con la fecha.
//
// POR QUE NO SE USA LA LISTA DE LA PANTALLA DE TURNOS
//
// La de turnos vive en un namespace anonimo de su .cpp: no se puede leer
// desde aca. Y no haria falta: las columnas de un reporte NO son las de la
// lista (le falta una), asi que estan escritas aqui de nuevo. Lo que SI se
// comparte es la resolucion de los NOMBRES (`ui::nombreDelPaciente` y
// `ui::nombreDelMedico`), que viven en un header propio para que no haya dos
// reglas que se puedan desincronizar.
// ---------------------------------------------------------------------------

// LAS COLUMNAS DEL REPORTE POR FECHA
//
// La fecha es la dimension que se filtra: no se repite en cada fila.
const std::vector<std::string>& cabecerasPorFecha() {
    static const std::vector<std::string> cabeceras = {"id", "hora", "paciente", "medico",
                                                        "estado"};
    return cabeceras;
}

// LAS COLUMNAS DEL REPORTE POR PACIENTE
//
// El paciente es la dimension que se filtra.
const std::vector<std::string>& cabecerasPorPaciente() {
    static const std::vector<std::string> cabeceras = {"id", "fecha", "hora", "medico", "estado"};
    return cabeceras;
}

// LAS COLUMNAS DEL REPORTE POR MEDICO
//
// El medico es la dimension que se filtra.
const std::vector<std::string>& cabecerasPorMedico() {
    static const std::vector<std::string> cabeceras = {"id", "fecha", "hora", "paciente", "estado"};
    return cabeceras;
}

// LAS COLUMNAS DEL REPORTE POR ESPECIALIDAD
//
// La especialidad NO es una de las seis columnas de la lista (es la del
// medico, por la regla 2b), asi que este reporte las tiene a las seis.
const std::vector<std::string>& cabecerasPorEspecialidad() {
    static const std::vector<std::string> cabeceras = {"id",      "fecha", "hora",
                                                        "paciente", "medico", "estado"};
    return cabeceras;
}

// LAS COLUMNAS DEL REPORTE DE OCUPACION
//
// No son las de un turno: son las de un DIA de la agenda. La ultima es el
// porcentaje, asi que lleva el signo adelante ("% ocupacion").
const std::vector<std::string>& cabecerasDeOcupacion() {
    static const std::vector<std::string> cabeceras = {"fecha", "dia", "turnos",
                                                        "horas ocupadas", "% ocupacion"};
    return cabeceras;
}

// ---------------------------------------------------------------------------
// LA FILA DE UN TURNO EN CADA REPORTE
//
// Las celdas van en el MISMO orden que las cabeceras del reporte: si no, la
// tabla queda desalineada.
//
// EL NOMBRE COMPLETO
//
// La celda del paciente (o del medico) dice el nombre y el apellido: es lo
// que el usuario reconoce. El turno guarda solo el id, asi que el nombre lo
// resuelve el repositorio (ver `ui/NombresDePersonas.h`).
// ---------------------------------------------------------------------------
std::vector<std::string> filaPorFecha(const Turno& turno, RepositorioPacientes& pacientes,
                                      RepositorioMedicos& medicos) {
    return {std::to_string(turno.getId()),
            turno.getHora().aTexto(),
            nombreDelPaciente(turno.getIdPaciente(), pacientes),
            nombreDelMedico(turno.getIdMedico(), medicos),
            estadoATexto(turno.getEstado())};
}

std::vector<std::string> filaPorPaciente(const Turno& turno, RepositorioMedicos& medicos) {
    return {std::to_string(turno.getId()),
            turno.getFecha().aTextoArgentino(),
            turno.getHora().aTexto(),
            nombreDelMedico(turno.getIdMedico(), medicos),
            estadoATexto(turno.getEstado())};
}

std::vector<std::string> filaPorMedico(const Turno& turno, RepositorioPacientes& pacientes) {
    return {std::to_string(turno.getId()),
            turno.getFecha().aTextoArgentino(),
            turno.getHora().aTexto(),
            nombreDelPaciente(turno.getIdPaciente(), pacientes),
            estadoATexto(turno.getEstado())};
}

std::vector<std::string> filaPorEspecialidad(const Turno& turno,
                                              RepositorioPacientes& pacientes,
                                              RepositorioMedicos& medicos) {
    return {std::to_string(turno.getId()),
            turno.getFecha().aTextoArgentino(),
            turno.getHora().aTexto(),
            nombreDelPaciente(turno.getIdPaciente(), pacientes),
            nombreDelMedico(turno.getIdMedico(), medicos),
            estadoATexto(turno.getEstado())};
}

// ---------------------------------------------------------------------------
// LOS VALIDADORES DE LOS CAMPOS
//
// LA REGLA ES LA DEL DOMINIO, NO LA DE LA PANTALLA
//
// El campo del formulario decide la FORMA del dato (que la fecha se vea como
// DD/MM/AAAA). El RANGO (que la fecha exista en el calendario) NO lo decide el
// campo: lo decide el dominio, y el error sale como MENSAJE (`ERR <mensaje>`),
// que es el canal de los errores de la aplicacion.
//
// EL ID NO SE ESCRIBE: SE BUSCA
//
// Los dos reportes de personas eligen a la persona con un buscador (ver
// `abrirBuscadorDePacientes`): asi que no hay ningun validador de id aca.
// ---------------------------------------------------------------------------

// La fecha tiene que tener FORMA DD/MM/AAAA.
//
// Que la fecha EXISTA en el calendario no lo decide el campo: lo decide
// `Fecha::desdeTextoArgentino`, que es del dominio.
Campo::Validador validadorDeFecha() {
    return [](const std::string& texto) -> std::string {
        if (!Utils::esFormatoFechaArgentino(Utils::trim(texto))) {
            return "se esperaba DD/MM/AAAA";
        }
        return "";
    };
}

// ---------------------------------------------------------------------------
// LA OCUPACION DE UN DIA
//
// QUE SE MIDE
//
// La ocupacion es el tiempo que la agenda del dia tiene RESERVADO: los
// minutos que los turnos activos ocupan.
//
// LAS TRES DECISIONES DEL METRICO
//
// 1. ES LA UNION DE LOS INTERVALOS, NO LA SUMA DE LAS DURACIONES
//
//    Dos medicos que atienden a la vez ocupan el calendario UNA vez, no
//    dos: la agenda es el conjunto de los intervalos reservados, y un
//    intervalo contado dos veces es un intervalo libre contado como
//    ocupado. Por eso los intervalos se MERGEAN antes de medir.
//
// 2. SOLO OCUPAN LOS TURNOS ACTIVOS
//
//    Un turno cancelado o reprogramado NO tiene hora reservada: libero el
//    horario. Por eso la ocupacion se mide sobre los turnos `Activo`. (Los
//    cuatro reportes de listado muestran TODOS los estados: un reporte
//    tiene que poder mostrar la historia de la agenda. Esta es una
//    MEDIDA de la agenda, no un listado.)
//
// 3. EL PORCENTAJE ES SOBRE LA VENTANA DE ATENCION
//
//    El denominador es el horario de atencion del dominio (de las 08:00 a
//    las 22:00): 14 horas, 840 minutos. Un dia sin nada reservado es 0%.
// ---------------------------------------------------------------------------

// Un intervalo reservado: de tal minuto al tal minuto (desde la medianoche).
struct Intervalo {
    int inicio;
    int fin;
};

// Lo que la agenda de un dia tiene reservado.
struct Ocupacion {
    int turnos = 0;
    int minutos = 0;
};

// Los minutos de la VENTANA DE ATENCION (08:00 a 22:00).
int minutosDeLaVentana() {
    return (Hora::HORA_FIN - Hora::HORA_INICIO) * Hora::MINUTOS_POR_HORA;
}

// LA OCUPACION DE UN DIA
//
// Son los turnos que reservan la agenda y los minutos que la union de sus
// intervalos ocupa.
Ocupacion ocupacionDe(const std::vector<Turno>& turnos) {
    Ocupacion resultado;

    std::vector<Intervalo> intervalos;
    intervalos.reserve(turnos.size());

    for (const Turno& turno : turnos) {
        // SOLO OCUPAN LOS TURNOS ACTIVOS
        if (turno.getEstado() != EstadoTurno::Activo) {
            continue;
        }
        ++resultado.turnos;
        const int inicio = turno.getHora().minutosDesdeMedianoche();
        intervalos.push_back(Intervalo{inicio, inicio + turno.getDuracionMin()});
    }

    // LA UNION DE LOS INTERVALOS
    //
    // Se ordenan por arranque y se van Fusionando: dos intervalos que se
    // tocan (o que se pisan) son uno solo.
    std::sort(intervalos.begin(), intervalos.end(),
              [](const Intervalo& uno, const Intervalo& otro) {
                  if (uno.inicio != otro.inicio) {
                      return uno.inicio < otro.inicio;
                  }
                  return uno.fin < otro.fin;
              });

    int inicioActual = -1;
    int finActual = -1;
    for (const Intervalo& intervalo : intervalos) {
        if (inicioActual < 0) {
            inicioActual = intervalo.inicio;
            finActual = intervalo.fin;
            continue;
        }
        if (intervalo.inicio <= finActual) {
            // SE PISAN (o se tocan): el intervalo sigue siendo uno solo.
            if (intervalo.fin > finActual) {
                finActual = intervalo.fin;
            }
            continue;
        }
        // hay un hueco: el intervalo anterior ya termino.
        resultado.minutos += finActual - inicioActual;
        inicioActual = intervalo.inicio;
        finActual = intervalo.fin;
    }
    if (inicioActual >= 0) {
        resultado.minutos += finActual - inicioActual;
    }

    return resultado;
}

// LAS HORAS OCUPADAS, CON UN DECIMAL
//
// Se hace con ENTEROS: el numero de decimas de hora es `minutos * 10 / 60`,
// redondeado al mas cercano. (Un turno de 45 minutos ocupa "0.8" horas.)
std::string horasOcupadas(int minutos) {
    const int decimas = (minutos * 10 + 30) / 60;
    return std::to_string(decimas / 10) + "." + std::to_string(decimas % 10);
}

// EL PORCENTAJE DE OCUPACION, CON UN DECIMAL
//
// `ventana` es la cantidad de minutos que se toman como el cien por ciento:
// la ventana de atencion de un dia (840) o la de la semana (5880).
std::string porcentajeDe(int minutos, int ventana) {
    if (ventana <= 0) {
        return "0.0%";
    }
    const int decimas = (minutos * 1000 + ventana / 2) / ventana;
    return std::to_string(decimas / 10) + "." + std::to_string(decimas % 10) + "%";
}

} // namespace

// ---------------------------------------------------------------------------
// Construccion
// ---------------------------------------------------------------------------

PantallaReportes::PantallaReportes(Aplicacion& aplicacion,
                                   RepositorioPacientes& pacientes,
                                   RepositorioMedicos& medicos,
                                   ServicioTurnos& servicioTurnos)
    : _aplicacion(aplicacion),
      _pacientes(pacientes),
      _medicos(medicos),
      _servicioTurnos(servicioTurnos),
      _titulo("REPORTES"),
      _menu("Reportes") {
    // EL MENU DEL MODULO
    //
    // El atajo es el numero que se escribe (decision D28) y el '0' es
    // "Volver" en todos los niveles.
    _menu.agregar('1', "Turnos por fecha", [this]() { iniciarTurnosPorFecha(); });
    _menu.agregar('2', "Turnos por paciente", [this]() { iniciarTurnosPorPaciente(); });
    _menu.agregar('3', "Turnos por medico", [this]() { iniciarTurnosPorMedico(); });
    _menu.agregar('4', "Turnos por especialidad", [this]() { abrirSelector(); });
    _menu.agregar('5', "Ocupacion por semana", [this]() { iniciarOcupacion(); });
    _menu.agregar('6', "Pacientes y medicos dados de baja", [this]() { mostrarBajas(); });
    _menu.agregar('0', "Volver", [this]() { volverAtras(); });
}

std::string PantallaReportes::titulo() const {
    return _titulo;
}

// ---------------------------------------------------------------------------
// La navegacion
// ---------------------------------------------------------------------------

void PantallaReportes::irA(Vista vista) {
    _vista = vista;
    _scroll.reiniciar();
}

void PantallaReportes::volverAtras() {
    // EL "VOLVER" SUBE UN NIVEL
    //
    //   - desde el menu de la pantalla, se sale de la pantalla (el menu
    //     principal esta en la pila de la aplicacion);
    //   - desde cualquier otra vista, se vuelve al menu del modulo.
    //
    // El selector NO es un nivel aparte: es un PASO de la pregunta del
    // reporte, asi que el `Escape` lo deja en el menu (no hay formulario
    // al que volver: la especialidad es la unica pregunta).
    switch (_vista) {
        case Vista::Menu:
            _aplicacion.volver();
            return;
        default:
            _aplicacion.contexto().limpiarMensaje();
            irA(Vista::Menu);
            return;
    }
}

bool PantallaReportes::esTeclaVolver(const Evento& evento) const {
    return evento.tipo == TipoTecla::Caracter && evento.caracter == "0";
}

bool PantallaReportes::esTeclaEscape(const Evento& evento) const {
    return evento.tipo == TipoTecla::Escape;
}

// EL '0' ES "VOLVER" SOLO SI EL CAMPO ESTA VACIO
//
// En campos de fecha (`DD/MM/AAAA`) el '0' es un dato valido al inicio
// (`05/03/2027`): para volver se usa `Escape`.
bool PantallaReportes::esTeclaVolverConCampoVacio(const Evento& evento,
                                                   const Campo& campo) const {
    const std::string& et = campo.etiqueta();
    if (et.find("fecha") != std::string::npos || et.find("Fecha") != std::string::npos) {
        return false;
    }
    return esTeclaVolver(evento) && campo.texto().empty();
}

// ---------------------------------------------------------------------------
// Los manejadores de cada vista
// ---------------------------------------------------------------------------

bool PantallaReportes::manejar(const Evento& evento) {
    switch (_vista) {
        case Vista::Menu:
            return manejarMenu(evento);
        case Vista::Campo:
            return manejarCampo(evento);
        case Vista::Busqueda:
            return manejarBusqueda(evento);
        case Vista::Selector:
            return manejarSelector(evento);
        case Vista::Resultado:
            return manejarLectura(evento);
        case Vista::Ocupacion:
            return manejarLectura(evento);
        case Vista::Bajas:
            return manejarLectura(evento);
    }
    return false;
}

bool PantallaReportes::manejarMenu(const Evento& evento) {
    if (esTeclaVolver(evento)) {
        volverAtras();
        return true;
    }
    // EL `Escape` NO SE CONSUME EN EL MENU
    //
    // El menu de la pantalla es el NIVEL MAS ALTO de esta pantalla: desde
    // ahi el `Escape` tiene que sacar la pantalla ENTERA de la pila, y eso
    // lo hace la aplicacion.
    return _menu.aplicarEvento(evento);
}

bool PantallaReportes::manejarCampo(const Evento& evento) {
    if (!_campo) {
        return false;
    }

    if (evento.tipo == TipoTecla::Enter) {
        // El campo valida y, si el valor sirve, se confirma la vista.
        _campo->aplicarEvento(evento);
        if (!_campo->confirmado()) {
            // El campo ya mostro el error debajo: no se sigue adelante.
            return true;
        }
        confirmarCampo();
        return true;
    }

    // EL `Escape` SUBE UN NIVEL
    //
    // El `Escape` es una tecla de navegacion, no un dato: se atiende aunque
    // el campo tenga texto escrito.
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }

    // EL '0' ES "VOLVER" SOLO SI EL CAMPO ESTA VACIO
    if (esTeclaVolverConCampoVacio(evento, *_campo)) {
        volverAtras();
        return true;
    }

    return _campo->aplicarEvento(evento);
}

bool PantallaReportes::manejarBusqueda(const Evento& evento) {
    if (!_buscador) {
        return false;
    }

    // EL `Escape` VUELVE AL MENU
    //
    // El buscador NO lo consume (el `Escape` es una tecla de navegacion, no
    // un dato): lo atiende la pantalla, que sube un nivel.
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }

    // EL '0' ES "VOLVER" SOLO SI EL TEXTO ESTA VACIO
    //
    // Con algo escrito el '0' es un dato (un dni puede empezar con un cero) y
    // se lo queda el campo. Y solo cuando el foco esta en el TEXTO: en la
    // lista el '0' es el numero de una opcion.
    if (_buscador->focoEnElTexto() && esTeclaVolver(evento) && _buscador->filtro().empty()) {
        volverAtras();
        return true;
    }

    // La rueda del raton desplaza la lista de coincidencias.
    if (evento.boton == BotonMouse::RuedaArriba || evento.boton == BotonMouse::RuedaAbajo) {
        _buscador->definirFilasVisibles(filasVisiblesParaLista(
            Terminal::alto(), 4, lineasInferiores(!_buscador->error().empty()),
            _buscador->cantidadDeLineas()));
        return _buscador->aplicarEvento(evento);
    }

    // EL RATON MUEVE EL RESALTADO, NO CONFIRMA
    //
    // Un clic elige la fila, pero la confirmacion es el Enter: un clic
    // accidental no cambia el reporte que se esta viendo.
    if (evento.esMouse()) {
        if (!evento.esClic()) {
            return false;
        }
        const int indice = _buscador->coincidenciaEnFila(evento.y, _buscador->filaInicial());
        if (indice < 0) {
            // El clic cae fuera de las coincidencias: no se consume.
            return false;
        }
        _buscador->seleccionar(indice);
        return true;
    }

    _buscador->definirFilasVisibles(filasVisiblesParaLista(
        Terminal::alto(), 4, lineasInferiores(!_buscador->error().empty()),
        _buscador->cantidadDeLineas()));

    if (!_buscador->aplicarEvento(evento)) {
        return false;
    }

    // EL ENTER ELIGE LA COINCIDENCIA
    //
    // Con un numero escrito que no existe, el buscador deja el error y el
    // numero en la pantalla: el usuario lo corrige. Sin error, la persona
    // elegida es la que estaba resaltada.
    if (_buscador->elegido()) {
        confirmarPersona();
    }
    return true;
}

bool PantallaReportes::manejarSelector(const Evento& evento) {
    if (!_selector) {
        return false;
    }

    // EL `Escape` VUELVE AL MENU
    //
    // El selector es un paso DE LA PREGUNTA del reporte, no un nivel del
    // menu: el `Escape` lo deja en el menu del modulo.
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }

    // La rueda del raton desplaza la lista visible.
    if (evento.boton == BotonMouse::RuedaArriba || evento.boton == BotonMouse::RuedaAbajo) {
        _selector->definirFilasVisibles(filasVisiblesParaLista(
            Terminal::alto(), 4, lineasInferiores(!_selector->error().empty()),
            _selector->cantidad()));
        return _selector->aplicarEvento(evento);
    }

    // EL RATON MUEVE EL RESALTADO, NO CONFIRMA
    //
    // Un clic elige la fila, pero la confirmacion es el Enter: un clic
    // accidental no cambia el reporte que se esta viendo.
    if (evento.esMouse()) {
        if (!evento.esClic()) {
            return false;
        }
        const int indice = _selector->opcionEnFila(evento.y, _selector->filaInicial());
        if (indice < 0) {
            // El clic cae fuera de las opciones: no se consume.
            return false;
        }
        _selector->seleccionar(indice);
        return true;
    }

    _selector->definirFilasVisibles(filasVisiblesParaLista(
        Terminal::alto(), 4, lineasInferiores(!_selector->error().empty()),
        _selector->cantidad()));

    // EL '0' NO ES "VOLVER" ACA
    //
    // En el selector el '0' es un DIGITO: es el numero de una opcion, y
    // como el catalogo tiene doce opciones (y no diez), el '0' no puede ser
    // un atajo de vuelta. Si no existe, el selector muestra el error.
    if (!_selector->aplicarEvento(evento)) {
        return false;
    }

    // EL ENTER CONFIRMA LA ELECCION
    if (evento.tipo == TipoTecla::Enter && _selector->error().empty()) {
        confirmarSeleccion();
    }
    return true;
}

bool PantallaReportes::manejarLectura(const Evento& evento) {
    if (esTeclaVolver(evento)) {
        volverAtras();
        return true;
    }
    // EL `Escape` VUELVE AL MENU DE LA PANTALLA
    //
    // La vista del resultado no tiene ningun campo: el `Escape` sube un
    // nivel, al menu.
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }
    actualizarScrollLectura();
    return _scroll.manejarEvento(evento);
}

// ---------------------------------------------------------------------------
// El arranque de cada reporte
// ---------------------------------------------------------------------------

void PantallaReportes::iniciarTurnosPorFecha() {
    _aplicacion.contexto().limpiarMensaje();
    _reporte = Reporte::TurnosPorFecha;
    _campo = std::make_unique<Campo>("Fecha", "", validadorDeFecha());
    irA(Vista::Campo);
}

void PantallaReportes::iniciarTurnosPorPaciente() {
    _aplicacion.contexto().limpiarMensaje();
    _reporte = Reporte::TurnosPorPaciente;
    abrirBuscadorDePacientes();
}

void PantallaReportes::iniciarTurnosPorMedico() {
    _aplicacion.contexto().limpiarMensaje();
    _reporte = Reporte::TurnosPorMedico;
    abrirBuscadorDeMedicos();
}

// ---------------------------------------------------------------------------
// EL BUSCADOR DE LA PERSONA DEL REPORTE
//
// EL PACIENTE Y EL MEDICO SE BUSCAN, NO SE ESCRIBEN
//
// Los ids que pedian los dos reportes son claves de un archivo: el usuario no
// las tiene en la cabeza. Se escribe un dato que CONOCE (el nombre, el
// apellido, el dni, el legajo) y se elige una de las coincidencias.
//
// LOS MISMOS CRITERIOS QUE LAS PANTALLAS DE PACIENTES Y DE MEDICOS
//
// Los criterios son los compartidos (ver `ui::CriteriosDePersonas.h`), asi
// que buscar un paciente se comporta igual en las cuatro pantallas que lo
// buscan.
// ---------------------------------------------------------------------------

void PantallaReportes::abrirBuscadorDePacientes() {
    _buscador = std::make_unique<Buscador>(
        "Buscar paciente",
        pistaDelBuscadorDePacientes(),
        [this](const std::string& texto) {
            return coincidenciasDelBuscadorDePacientes(_pacientes, texto);
        });
    irA(Vista::Busqueda);
}

void PantallaReportes::abrirBuscadorDeMedicos() {
    _buscador = std::make_unique<Buscador>(
        "Buscar medico",
        pistaDelBuscadorDeMedicos(),
        [this](const std::string& texto) {
            return coincidenciasDelBuscadorDeMedicos(_medicos, texto);
        });
    irA(Vista::Busqueda);
}

void PantallaReportes::confirmarPersona() {
    // EL ID VIENE DEL BUSCADOR
    //
    // El buscador solo ofrece entidades que EXISTEN (las busca en el
    // repositorio), asi que el chequeo de abajo no deberia disparar nunca.
    // Se deja igual: es la red de contencion contra un dato raro.
    const int id = _buscador ? _buscador->idElegido() : -1;
    if (id < 0) {
        irA(Vista::Menu);
        return;
    }

    _filas.clear();
    switch (_reporte) {
        case Reporte::TurnosPorPaciente:
            for (const Turno& turno : _servicioTurnos.turnosDePaciente(id)) {
                _filas.push_back(filaPorPaciente(turno, _medicos));
            }
            _cabeceras = cabecerasPorPaciente();
            _mensajeVacio = "No hay turnos para ese paciente. 0: volver al menu.";
            break;

        case Reporte::TurnosPorMedico:
            for (const Turno& turno : _servicioTurnos.turnosDeMedico(id)) {
                _filas.push_back(filaPorMedico(turno, _pacientes));
            }
            _cabeceras = cabecerasPorMedico();
            _mensajeVacio = "No hay turnos para ese medico. 0: volver al menu.";
            break;

        case Reporte::TurnosPorFecha:
        case Reporte::TurnosPorEspecialidad:
        case Reporte::OcupacionPorSemana:
        default:
            // No deberia llegar aca: los otros reportes no eligen a una
            // persona con el buscador.
            irA(Vista::Menu);
            return;
    }

    avisarExito(std::to_string(_filas.size()) + " turno(s).");
    irA(Vista::Resultado);
}

void PantallaReportes::iniciarOcupacion() {
    _aplicacion.contexto().limpiarMensaje();
    // LA SEMANA SE PIDE CON UNA FECHA
    //
    // La fecha que se escribe es un dia cualquiera de la semana: el reporte
    // arma la semana de LUNES a DOMINGO que lo contiene.
    _reporte = Reporte::OcupacionPorSemana;
    _campo = std::make_unique<Campo>("Fecha", "", validadorDeFecha());
    irA(Vista::Campo);
}

void PantallaReportes::mostrarBajas() {
    // EL REPORTE NO PIDE NADA
    //
    // No hay dato que escribir: los dados de baja son los que ya estan, y
    // el repositorio los sabe (`listarInactivos`).

    // LAS COLUMNAS SON LAS DE LAS PANTALLAS DE ENTIDADES
    //
    // El reporte usa la MISMA configuracion que las pantallas de pacientes y
    // de medicos (`configDePacientes` y `configDeMedicos`): asi el reporte
    // se ve exactamente como las pantallas de las que viene, y no hay dos
    // listas de columnas que se puedan desincronizar.
    const CrudPersonas<Paciente>::Config configPacientes =
        configDePacientes(_pacientes, _servicioTurnos);
    _tablaPacientes.filas.clear();
    for (const Paciente& paciente : _pacientes.listarInactivos()) {
        _tablaPacientes.filas.push_back(configPacientes.fila(paciente));
    }
    _tablaPacientes.cabeceras = configPacientes.cabeceras;

    const CrudPersonas<Medico>::Config configMedicos =
        configDeMedicos(_medicos, _servicioTurnos);
    _tablaMedicos.filas.clear();
    for (const Medico& medico : _medicos.listarInactivos()) {
        _tablaMedicos.filas.push_back(configMedicos.fila(medico));
    }
    _tablaMedicos.cabeceras = configMedicos.cabeceras;

    // EL MENSAJE DICE LOS DOS TOTALES
    //
    // Los dos counts tienen que verse: un reporte que solo dijera cuantos
    // pacientes hay dejaria a medias la informacion.
    avisarExito(std::to_string(_tablaPacientes.filas.size()) + " paciente(s) inactivos. "
                 + std::to_string(_tablaMedicos.filas.size()) + " medico(s) inactivos.");
    irA(Vista::Bajas);
}

void PantallaReportes::abrirSelector() {
    _aplicacion.contexto().limpiarMensaje();
    // LA ESPECIALIDAD SE ELIGE DE LAS DOCE DEL CATALOGO
    //
    // Es el mismo criterio que usa la pantalla de turnos: la especialidad no
    // se escribe, se elige (decision 1).
    std::vector<std::string> opciones;
    for (const Especialidad& especialidad : todasLasEspecialidades()) {
        opciones.push_back(descripcionDe(especialidad));
    }

    _selector = std::make_unique<Selector>("especialidad", std::move(opciones));
    _reporte = Reporte::TurnosPorEspecialidad;
    irA(Vista::Selector);
}

// ---------------------------------------------------------------------------
// La confirmacion
// ---------------------------------------------------------------------------

void PantallaReportes::confirmarCampo() {
    _filas.clear();

    switch (_reporte) {
        case Reporte::TurnosPorFecha: {
            // LA FECHA TIENE QUE EXISTIR EN EL CALENDARIO
            //
            // El campo solo valido la FORMA ("DD/MM/AAAA"): que la fecha
            // exista es otra pregunta, y la responde el DOMINIO. Su mensaje
            // sale con el formato de error de la aplicacion (`ERR ...`) y el
            // usuario vuelve a escribir la fecha.
            Fecha fecha;
            try {
                fecha = Fecha::desdeTextoArgentino(_campo->valor());
            } catch (const DatoInvalidoException& error) {
                avisar(error.what());
                return;
            }
            for (const Turno& turno : _servicioTurnos.turnosDeFecha(fecha)) {
                _filas.push_back(filaPorFecha(turno, _pacientes, _medicos));
            }
            _cabeceras = cabecerasPorFecha();
            _mensajeVacio = "No hay turnos para esa fecha. 0: volver al menu.";
            break;
        }

        case Reporte::TurnosPorPaciente:
        case Reporte::TurnosPorMedico:
            // No deberia llegar aca: el paciente y el medico se ELIGEN con el
            // buscador (ver `confirmarPersona`), no se escriben.
            irA(Vista::Menu);
            return;

        case Reporte::TurnosPorEspecialidad:
            // No deberia llegar aca: la especialidad no se escribe, se elige.
            irA(Vista::Menu);
            return;

        case Reporte::OcupacionPorSemana: {
            // LA FECHA TIENE QUE EXISTIR EN EL CALENDARIO
            //
            // El campo solo valido la FORMA ("DD/MM/AAAA"): que la fecha
            // exista es otra pregunta, y la responde el DOMINIO.
            Fecha fecha;
            try {
                fecha = Fecha::desdeTextoArgentino(_campo->valor());
            } catch (const DatoInvalidoException& error) {
                avisar(error.what());
                return;
            }
            armarOcupacion(fecha);
            avisarExito(mensajeDeOcupacion());
            irA(Vista::Ocupacion);
            return;
        }
    }

    avisarExito(std::to_string(_filas.size()) + " turno(s).");
    irA(Vista::Resultado);
}

// ---------------------------------------------------------------------------
// La ocupacion de la semana
// ---------------------------------------------------------------------------

void PantallaReportes::armarOcupacion(const Fecha& fecha) {
    // LA SEMANA ES LA DEL LUNES AL DOMINGO QUE CONTIENE A LA FECHA
    //
    // La fecha escrita es un dia cualquiera de la semana: el reporte arma la
    // semana entera que lo contiene (ver `ui/Semana.h`).
    const std::vector<Fecha> dias = diasDeLaSemana(fecha);

    const int ventanaDelDia = minutosDeLaVentana();
    const int ventanaDeLaSemana = ventanaDelDia * 7;

    _filas.clear();
    int totalTurnos = 0;
    int totalMinutos = 0;

    for (const Fecha& dia : dias) {
        const Ocupacion ocupacion = ocupacionDe(_servicioTurnos.turnosDeFecha(dia));
        totalTurnos += ocupacion.turnos;
        totalMinutos += ocupacion.minutos;

        _filas.push_back({dia.aTextoArgentino(),
                          Fecha::nombreDiaSemana(dia.diaSemana()),
                          std::to_string(ocupacion.turnos),
                          horasOcupadas(ocupacion.minutos),
                          porcentajeDe(ocupacion.minutos, ventanaDelDia)});
    }

    // LA FILA DEL TOTAL DE LA SEMANA
    //
    // Es la suma de los siete dias: los turnos, los minutos y el porcentaje
    // sobre la ventana de la semana entera (siete ventanas de atencion).
    _filas.push_back({"TOTAL",
                      "",
                      std::to_string(totalTurnos),
                      horasOcupadas(totalMinutos),
                      porcentajeDe(totalMinutos, ventanaDeLaSemana)});

    _cabeceras = cabecerasDeOcupacion();
    _mensajeVacio = "No hay turnos en esa semana. 0: volver al menu.";
}

std::string PantallaReportes::mensajeDeOcupacion() const {
    // EL MENSAJE DICE QUE SEMANA SE REPORTO
    //
    // La ultima fila de la tabla es el total de los siete dias: el mensaje
    // lo resume y dice de que semana es, para que el usuario sepa que el
    // reporte hablo de la semana que queria.
    if (_filas.empty()) {
        return "0 turno(s).";
    }
    const std::vector<std::string>& total = _filas.back();
    if (total.size() < 5) {
        return "0 turno(s).";
    }
    return "Semana del " + _filas.front().front() + ": " + total[2] + " turno(s), " + total[3]
        + " horas ocupadas (" + total[4] + ").";
}

void PantallaReportes::confirmarSeleccion() {
    if (!_selector) {
        irA(Vista::Menu);
        return;
    }
    const int indice = _selector->seleccion();
    if (indice < 0 || indice >= _selector->cantidad()) {
        // No deberia pasar: es un error de programacion de la pantalla.
        irA(Vista::Menu);
        return;
    }

    const Especialidad especialidad = todasLasEspecialidades()[static_cast<std::size_t>(indice)];

    _filas.clear();
    for (const Turno& turno : _servicioTurnos.turnosDeEspecialidad(especialidad)) {
        _filas.push_back(filaPorEspecialidad(turno, _pacientes, _medicos));
    }
    _cabeceras = cabecerasPorEspecialidad();
    _mensajeVacio = "No hay turnos para esa especialidad. 0: volver al menu.";

    avisarExito(std::to_string(_filas.size()) + " turno(s).");
    irA(Vista::Resultado);
}

// ---------------------------------------------------------------------------
// Los mensajes
// ---------------------------------------------------------------------------

void PantallaReportes::avisar(const std::string& texto) {
    // El mensaje vive en el CONTEXTO: es lo que la pantalla anterior va a
    // mostrar cuando el usuario vuelva.
    _aplicacion.contexto().mostrarMensaje(Mensaje::error(texto));
}

void PantallaReportes::avisarExito(const std::string& texto) {
    _aplicacion.contexto().mostrarMensaje(Mensaje::exito(texto));
}

const Mensaje& PantallaReportes::mensajeActual() const {
    return _aplicacion.contexto().mensaje();
}

// ---------------------------------------------------------------------------
// El dibujo
// ---------------------------------------------------------------------------

ftxui::Element PantallaReportes::encabezado() const {
    ftxui::Element elemento = ftxui::text(_aplicacion.titulo() + " - " + _titulo);
    if (const auto color = _tema.colorDe(Rol::Titulo)) {
        elemento = elemento | ftxui::color(aFtxui(*color)) | ftxui::bold;
    }
    return elemento;
}

ftxui::Element PantallaReportes::lineaOpcion(int indice) const {
    // EL DIGITO CON EL COLOR DE REALCE
    //
    // Es la tecla que hay que apretar: la linea la dibuja el helper
    // compartido (ver `ui/Dibujo.h`), asi que es la misma en toda la
    // aplicacion.
    return lineaDeOpcion(_tema, std::string(1, _menu.atajoDe(indice)),
                          _menu.etiquetas()[static_cast<std::size_t>(indice)],
                          indice == _menu.seleccion());
}

ftxui::Element PantallaReportes::lineaNumeroSelector() const {
    // EL NUMERO QUE SE ESTA ESCRIBIENDO
    //
    // Va a la vista porque es lo que el usuario esta TECLEANDO: si no se
    // mostrara, escribir "12" seria indistinguible de no escribir nada.
    //
    // EL ROTULO VA CON EL COLOR DE ETIQUETA DE CAMPO
    //
    // Es el nombre del campo, como en el formulario: el numero que se esta
    // escribiendo es el valor, y el valor va con el color por defecto.
    ftxui::Elements partes;
    ftxui::Element rotulo = ftxui::text("  Numero:");
    if (const auto color = _tema.colorDe(Rol::EtiquetaDeCampo)) {
        rotulo = rotulo | ftxui::color(aFtxui(*color));
    }
    partes.push_back(rotulo);
    partes.push_back(ftxui::text(" " + _selector->numeroDigitado() + "|"));
    return ftxui::hbox(std::move(partes));
}

ftxui::Element PantallaReportes::lineaCampo(const Campo& campo) const {
    // LA ETIQUETA Y EL VALOR CON ROLES DISTINTOS
    //
    // Se lee de un vistazo que parte de la linea es el rotulo y que parte es
    // el dato (ver `ui/Dibujo.h`).
    ftxui::Element elemento = lineaDeCampo(_tema, campo.etiqueta(), campo.textoEnPantalla());
    return elemento | ftxui::inverted;
}

ftxui::Element PantallaReportes::lineaError(const std::string& texto) const {
    ftxui::Element elemento = ftxui::text("      " + texto);
    if (const auto color = _tema.colorDe(Rol::Error)) {
        elemento = elemento | ftxui::color(aFtxui(*color));
    }
    return elemento;
}

ftxui::Element PantallaReportes::lineaMensaje() const {
    const Mensaje& mensaje = mensajeActual();
    ftxui::Element elemento = ftxui::text("  " + mensaje.texto());

    Rol rol = Rol::Secundario;
    if (mensaje.esExito()) {
        rol = Rol::Exito;
    } else if (mensaje.esError()) {
        rol = Rol::Error;
    }
    if (const auto color = _tema.colorDe(rol)) {
        elemento = elemento | ftxui::color(aFtxui(*color));
    }
    return elemento;
}

ftxui::Element PantallaReportes::lineaResultado(int lineasArriba) {
    // EL ESTADO VACIO TIENE SALIDA
    //
    // Un mensaje que dice "no hay nada" y no dice como volver deja al
    // usuario atrapado: el mensaje dice las dos cosas.
    if (_filas.empty()) {
        return ftxui::text("  " + _mensajeVacio);
    }
    // LAS FILAS CON SUS ROLES
    //
    // El id va con el rol secundario y la celda del estado con el color de su
    // estado.
    return tablaDeConScroll(filasDeTabla(_cabeceras, _filas), _cabeceras, lineasArriba);
}

ftxui::Element PantallaReportes::lineaBajas(int lineasArriba) {
    // LAS DOS TABLAS, UNA DEBAJO DE LA OTRA
    //
    // Los pacientes dados de baja y los medicos dados de baja. Cada una con
    // su titulo, para que se sepa cual es cual.
    ftxui::Elements lineas;

    auto agregarTabla = [&lineas](const std::vector<Tabla::Fila>& filas,
                                  const std::vector<std::string>& cabeceras) {
        Tabla tabla(cabeceras);
        for (const Tabla::Fila& fila : filas) {
            tabla.agregarFila(fila);
        }
        for (ftxui::Element& linea : tabla.lineas()) {
            lineas.push_back(std::move(linea));
        }
    };

    lineas.push_back(ftxui::text("  Pacientes dados de baja:"));
    if (_tablaPacientes.filas.empty()) {
        // EL ESTADO VACIO TIENE SALIDA
        //
        // Un mensaje que dice "no hay nada" y no dice como volver deja al
        // usuario atrapado: el mensaje dice las dos cosas.
        lineas.push_back(ftxui::text("    No hay pacientes inactivos. 0: volver al menu."));
    } else {
        // LAS FILAS DADAS DE BAJA VAN ATENUADAS
        //
        // Son las personas que no se pueden usar: se ven, pero no compiten
        // con las que estan vivas.
        std::vector<Tabla::Fila> filas;
        for (const std::vector<std::string>& fila : _tablaPacientes.filas) {
            filas.push_back(filaDeTabla(_tablaPacientes.cabeceras, fila, true));
        }
        agregarTabla(filas, _tablaPacientes.cabeceras);
    }

    lineas.push_back(ftxui::text("  Medicos dados de baja:"));
    if (_tablaMedicos.filas.empty()) {
        lineas.push_back(ftxui::text("    No hay medicos inactivos. 0: volver al menu."));
    } else {
        std::vector<Tabla::Fila> filas;
        for (const std::vector<std::string>& fila : _tablaMedicos.filas) {
            filas.push_back(filaDeTabla(_tablaMedicos.cabeceras, fila, true));
        }
        agregarTabla(filas, _tablaMedicos.cabeceras);
    }

    return renderizarLineasConScroll(_tema, std::move(lineas), _scroll, Terminal::alto(),
                                     lineasArriba, lineasInferiores(false));
}

ftxui::Element PantallaReportes::lineaOcupacion(int lineasArriba) {
    // LA TABLA DE LA OCUPACION SIEMPRE TIENE FILAS
    //
    // Son los siete dias de la semana mas el total: no hay un estado
    // vacio que mostrar (una semana sin turnos es una semana con siete
    // dias en cero).
    //
    // LA FILA DEL TOTAL VA CON EL COLOR DE REALCE
    //
    // La ultima fila es el total de los siete dias: es lo que la pantalla
    // TRATA (la pregunta del reporte es "cuanto ocupa la semana"), asi que
    // tiene que saltar a la vista.
    std::vector<Tabla::Fila> filas = filasDeTabla(_cabeceras, _filas);
    if (!filas.empty()) {
        filas.back().roles.assign(filas.back().celdas.size(), Rol::Realce);
    }
    return tablaDeConScroll(filas, _cabeceras, lineasArriba);
}

ftxui::Element PantallaReportes::tablaDe(const std::vector<Tabla::Fila>& filas,
                                          const std::vector<std::string>& cabeceras) const {
    Tabla tabla(cabeceras);
    for (const Tabla::Fila& fila : filas) {
        tabla.agregarFila(fila);
    }
    return tabla.renderizar();
}

ftxui::Element PantallaReportes::tablaDeConScroll(const std::vector<Tabla::Fila>& filas,
                                                   const std::vector<std::string>& cabeceras,
                                                   int lineasArriba) {
    Tabla tabla(cabeceras);
    for (const Tabla::Fila& fila : filas) {
        tabla.agregarFila(fila);
    }
    const int visibles = filasVisiblesParaLista(Terminal::alto(),
                                                lineasArriba + Tabla::LINEAS_MARCO,
                                                lineasInferiores(false), tabla.filas());
    _scroll.actualizar(tabla.filas(), visibles);
    return tabla.renderizarVentana(_scroll.desplazamiento, _scroll.filasVisibles);
}

int PantallaReportes::lineasInferiores(bool conError) const {
    return (conError ? 1 : 0) + (!mensajeActual().esVacio() ? 1 : 0) + 1;
}

void PantallaReportes::actualizarScrollLectura() {
    const int lineasArriba = 2; // encabezado + separador
    const int abajo = lineasInferiores(false);
    if (_vista == Vista::Resultado || _vista == Vista::Ocupacion) {
        const int total = static_cast<int>(_filas.size());
        const int visibles = filasVisiblesParaLista(
            Terminal::alto(), lineasArriba + Tabla::LINEAS_MARCO, abajo, total);
        _scroll.actualizar(total, visibles);
    } else if (_vista == Vista::Bajas) {
        const int nPac = static_cast<int>(_tablaPacientes.filas.size());
        const int nMed = static_cast<int>(_tablaMedicos.filas.size());
        const int total = (1 + (nPac == 0 ? 1 : Tabla::LINEAS_MARCO + nPac))
                        + (1 + (nMed == 0 ? 1 : Tabla::LINEAS_MARCO + nMed));
        const int visibles = filasVisiblesParaLista(Terminal::alto(), lineasArriba, abajo, total);
        _scroll.actualizar(total, visibles);
    }
}

ftxui::Element PantallaReportes::renderizar() {
    ftxui::Elements lineas;

    lineas.push_back(encabezado());
    lineas.push_back(ftxui::separator());

    switch (_vista) {
        case Vista::Menu:
            // La opcion `i` del menu queda en la fila `filaInicial + i`: el
            // hit-testing del raton lo necesita.
            _menu.definirFilaInicial(static_cast<int>(lineas.size()));
            for (int i = 0; i < _menu.cantidad(); ++i) {
                lineas.push_back(lineaOpcion(i));
            }
            lineas.push_back(ftxui::separator());
            break;
        case Vista::Campo:
            lineas.push_back(lineaCampo(*_campo));
            // EL ERROR VA DEBAJO DEL CAMPO
            //
            // El error describe el ultimo intento y el texto NO se borra: el
            // usuario tiene que corregir lo que escribio, no volver a
            // escribirlo.
            if (!_campo->error().empty()) {
                lineas.push_back(lineaError(_campo->error()));
            }
            break;
        case Vista::Busqueda: {
            if (!_buscador) {
                break;
            }
            lineas.push_back(ftxui::text("  " + _buscador->titulo()));
            // EL CAMPO DEL BUSCADOR
            //
            // Se invierte cuando el foco esta en el TEXTO: es la misma
            // convencion de los demas campos (el foco se ve invertido).
            ftxui::Element campo = ftxui::text("  " + _buscador->lineaDelCampo());
            if (_buscador->focoEnElTexto()) {
                campo = campo | ftxui::inverted;
            }
            lineas.push_back(campo);
            // La coincidencia `i` queda en la fila `filaInicial + i`: el
            // hit-testing del raton lo necesita.
            _buscador->definirFilaInicial(static_cast<int>(lineas.size()));
            _buscador->definirFilasVisibles(filasVisiblesParaLista(
                Terminal::alto(), static_cast<int>(lineas.size()),
                lineasInferiores(!_buscador->error().empty()), _buscador->cantidadDeLineas()));
            // EL DIBUJO DE LA LISTA ES EL COMPARTIDO
            //
            // Es el mismo que usa la pantalla de turnos y el del motor CRUD
            // (ver `ui/RenderDeSelector.h`): asi el resaltado de la opcion
            // elegida es el mismo en toda la aplicacion.
            for (ftxui::Element& elemento : lineasDeBuscador(_tema, *_buscador)) {
                lineas.push_back(elemento);
            }
            if (!_buscador->error().empty()) {
                lineas.push_back(lineaError(_buscador->error()));
            }
            break;
        }
        case Vista::Selector: {
            if (!_selector) {
                break;
            }
            lineas.push_back(ftxui::text("  " + _selector->titulo()));
            lineas.push_back(lineaNumeroSelector());
            // La opcion `i` del selector queda en la fila `filaInicial + i`:
            // el hit-testing del raton lo necesita.
            _selector->definirFilaInicial(static_cast<int>(lineas.size()));
            _selector->definirFilasVisibles(filasVisiblesParaLista(
                Terminal::alto(), static_cast<int>(lineas.size()),
                lineasInferiores(!_selector->error().empty()), _selector->cantidad()));
            // EL DIBUJO DE LA LISTA ES EL COMPARTIDO
            //
            // Es el mismo que usa la pantalla de turnos y la del motor CRUD
            // (ver `ui/RenderDeSelector.h`): asi el resaltado de la opcion
            // elegida es el mismo en toda la aplicacion.
            for (ftxui::Element& elemento : lineasDeSelector(_tema, *_selector)) {
                lineas.push_back(elemento);
            }
            if (!_selector->error().empty()) {
                lineas.push_back(lineaError(_selector->error()));
            }
            break;
        }
        case Vista::Resultado:
            lineas.push_back(lineaResultado(static_cast<int>(lineas.size())));
            break;
        case Vista::Ocupacion:
            lineas.push_back(lineaOcupacion(static_cast<int>(lineas.size())));
            break;
        case Vista::Bajas:
            lineas.push_back(lineaBajas(static_cast<int>(lineas.size())));
            break;
    }

    if (!mensajeActual().esVacio()) {
        lineas.push_back(lineaMensaje());
    }
    lineas.push_back(lineaDeAyuda(_tema, ayuda()));

    return ftxui::vbox(std::move(lineas));
}

std::string PantallaReportes::ayuda() const {
    // LA AYUDA DICE COMO VOLVER
    //
    // Un mensaje que no dice como se vuelve deja al usuario atrapado. En las
    // vistas con un campo de texto el '0' solo vuelve si el campo esta
    // vacio, asi que la ayuda lo dice: el '0' puede ser un dato.
    switch (_vista) {
        case Vista::Menu:
            return "Flechas: mover   Enter: elegir   0: volver   Esc: volver";
        case Vista::Campo:
            return "Enter: confirmar   0: volver (campo vacio)   Esc: volver";
        case Vista::Busqueda:
            // LA AYUDA DE UN BUSCADOR DICE LOS DOS PASOS
            //
            // El buscador tiene dos focos: se escribe el texto (Enter busca)
            // y se elige de la lista (flechas o numero). El '0' vuelve SOLO
            // con el texto vacio, como en cualquier otro campo de texto (con
            // algo escrito el '0' es un dato).
            return "Enter: buscar   Flechas: elegir   Retroceso: corregir   "
                   "0: volver   Esc: volver";
        case Vista::Selector:
            return "Flechas: mover   Numero: elegir   Enter: confirmar   Esc: volver";
        case Vista::Resultado:
        case Vista::Ocupacion:
        case Vista::Bajas:
            return "Flechas: desplazarse   0: volver   Esc: volver";
    }
    return "";
}

// ---------------------------------------------------------------------------
// El texto plano (lo que se ve sin terminal)
// ---------------------------------------------------------------------------

const std::string& PantallaReportes::nombreDeVista(Vista vista) {
    // Los nombres son ESTATICOS: son los mismos para todas las pantallas y
    // la referencia que se devuelve tiene que vivir mas que la llamada.
    static const std::string menu = "Menu";
    static const std::string campo = "Campo";
    static const std::string busqueda = "Busqueda";
    static const std::string selector = "Selector";
    static const std::string resultado = "Resultado";
    static const std::string ocupacion = "Ocupacion";
    static const std::string bajas = "Bajas";

    switch (vista) {
        case Vista::Menu:
            return menu;
        case Vista::Campo:
            return campo;
        case Vista::Busqueda:
            return busqueda;
        case Vista::Selector:
            return selector;
        case Vista::Resultado:
            return resultado;
        case Vista::Ocupacion:
            return ocupacion;
        case Vista::Bajas:
            return bajas;
    }
    return menu;
}

const std::string& PantallaReportes::vista() const {
    return nombreDeVista(_vista);
}

std::string PantallaReportes::textoDeLaVista() const {
    std::string salida;

    switch (_vista) {
        case Vista::Menu: {
            for (int i = 0; i < _menu.cantidad(); ++i) {
                salida += "  " + std::string(1, _menu.atajoDe(i)) + ". "
                    + _menu.etiquetas()[static_cast<std::size_t>(i)] + "\n";
            }
            return salida;
        }
        case Vista::Campo: {
            if (!_campo) {
                return salida;
            }
            salida += "  " + _campo->etiqueta() + ": " + _campo->textoEnPantalla() + "\n";
            if (!_campo->error().empty()) {
                salida += "      " + _campo->error() + "\n";
            }
            return salida;
        }
        case Vista::Busqueda: {
            if (_buscador) {
                // La vista en texto plano tiene el MISMO orden que la
                // dibujada: el titulo, el campo y las lineas de las
                // coincidencias.
                salida += _buscador->textoPlano();
            }
            return salida;
        }
        case Vista::Selector: {
            if (_selector) {
                // La vista en texto plano tiene el MISMO orden que la
                // dibujada: el titulo, el numero que se esta escribiendo y
                // las opciones.
                salida += "  " + _selector->titulo() + "\n";
                salida += "  Numero: " + _selector->numeroDigitado() + "\n";
                for (int i = 0; i < _selector->cantidad(); ++i) {
                    salida += _selector->lineaDe(i, i == _selector->seleccion()) + "\n";
                }
                if (!_selector->error().empty()) {
                    salida += "      " + _selector->error() + "\n";
                }
            }
            return salida;
        }
        case Vista::Resultado: {
            for (const std::vector<std::string>& fila : _filas) {
                for (std::size_t i = 0; i < fila.size(); ++i) {
                    if (i > 0) {
                        salida += " | ";
                    }
                    salida += fila[i];
                }
                salida += "\n";
            }
            if (_filas.empty()) {
                salida += "  " + _mensajeVacio + "\n";
            }
            return salida;
        }
        case Vista::Ocupacion: {
            for (const std::vector<std::string>& fila : _filas) {
                for (std::size_t i = 0; i < fila.size(); ++i) {
                    if (i > 0) {
                        salida += " | ";
                    }
                    salida += fila[i];
                }
                salida += "\n";
            }
            return salida;
        }
        case Vista::Bajas: {
            salida += "  Pacientes dados de baja:\n";
            if (_tablaPacientes.filas.empty()) {
                salida += "    No hay pacientes inactivos. 0: volver al menu.\n";
            } else {
                for (const std::vector<std::string>& fila : _tablaPacientes.filas) {
                    for (std::size_t i = 0; i < fila.size(); ++i) {
                        if (i > 0) {
                            salida += " | ";
                        }
                        salida += fila[i];
                    }
                    salida += "\n";
                }
            }
            salida += "  Medicos dados de baja:\n";
            if (_tablaMedicos.filas.empty()) {
                salida += "    No hay medicos inactivos. 0: volver al menu.\n";
            } else {
                for (const std::vector<std::string>& fila : _tablaMedicos.filas) {
                    for (std::size_t i = 0; i < fila.size(); ++i) {
                        if (i > 0) {
                            salida += " | ";
                        }
                        salida += fila[i];
                    }
                    salida += "\n";
                }
            }
            return salida;
        }
    }
    return salida;
}

std::string PantallaReportes::vistaTextoPlano() const {
    // SOLO LA VISTA
    //
    // Es lo que se ve ahora, sin el encabezado ni la ayuda: es lo que
    // necesita el test para comprobar que la vista muestra lo que tiene que
    // mostrar.
    return textoDeLaVista();
}

std::string PantallaReportes::textoPlano() const {
    std::string salida = _aplicacion.titulo() + " - " + _titulo + "\n";
    salida += textoDeLaVista();
    if (!mensajeActual().esVacio()) {
        salida += mensajeActual().texto() + "\n";
    }
    salida += ayuda();
    return salida;
}

// ---------------------------------------------------------------------------
// La fabrica
// ---------------------------------------------------------------------------

std::unique_ptr<Pantalla> crearPantallaReportes(Aplicacion& aplicacion,
                                                 RepositorioPacientes& pacientes,
                                                 RepositorioMedicos& medicos,
                                                 ServicioTurnos& servicioTurnos) {
    return std::make_unique<PantallaReportes>(aplicacion, pacientes, medicos, servicioTurnos);
}

} // namespace Pantallas
} // namespace ui
