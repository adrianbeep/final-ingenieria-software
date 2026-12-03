#include "ui/Pantallas/Turnos.h"

#include "domain/Especialidad.h"
#include "exceptions/ExcepcionesSistema.h"
#include "ui/CargarEjemplo.h"
#include "ui/Contexto.h"
#include "ui/CriteriosDePersonas.h"
#include "ui/CrudPersonas.h"
#include "ui/IdDesdeTexto.h"
#include "ui/NombresDePersonas.h"
#include "utils/Fecha.h"
#include "utils/Utils.h"

#include <cstddef>
#include <functional>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// La pantalla de TURNOS.
//
// Lo que esta en el header es el POR QUE; lo que esta aca es el COMO.
//
// EL FLUJO DE UNA ACCION
//
// Todas las acciones empiezan en el menu y pasan por el BUSCADOR (salvo
// "agendar", que no tiene turno: el turno es nuevo). De ahi salen dos
// caminos:
//
//   - el camino CORTO (cancelar): buscador -> confirmacion -> la accion.
//
//   - el camino LARGO (reprogramar, modificar): buscador -> formulario
//     -> [selector] -> la accion.
//
// "AGENDAR" TIENE CUATRO PASOS
//
// El turno es de un PACIENTE, de una ESPECIALIDAD y de un MEDICO, y los tres
// se ELIGEN (no se escriben): primero se elige el paciente, despues la
// especialidad, despues el medico y por ultimo se llena el formulario (la
// fecha, la hora, la duracion y el consultorio). Es el unico camino que no
// arranca por un turno.
//
// LA ESPECIALIDAD VA ANTES DEL MEDICO
//
// Antes se elegia al FINAL (despues del formulario), cuando el medico ya
// estaba elegido: se le preguntaba al usuario un dato que ya se sabia (la
// especialidad del medico) y, si no coincidia, el servicio lo rechazaba con
// la regla 2b. Ahora la especialidad se elige antes, asi que el buscador de
// medicos sale FILTRADO por ella y el turno sale con la especialidad del
// medico por CONSTRUCCION: la contradiccion no se puede escribir.
//
// "MODIFICAR" NO CAMBIA
//
// Ahi la especialidad se sigue preguntando al final del formulario: es el
// dato HISTORICO del turno, que se puede corregir (decision D21).
//
// EL PASO DEL SELECTOR ES EL MISMO PARA LOS DOS FLUJOS
//
// El selector de la especialidad es uno solo: en "agendar" abre el buscador
// de medicos y en "modificar" cierra la operacion. Es el mismo criterio que
// usa el motor CRUD con los medicos.
//
// EL TURNO SE BUSCA, NO SE ESCRIBE
//
// Antes se pedia el id del turno en un campo de texto: un dato que nadie
// tiene en la cabeza (es una clave de un archivo, no un dato del
// consultorio). Ahora se escribe un dato que el usuario CONOCE (el nombre
// del paciente, el del medico, la especialidad, el consultorio, el estado o
// la fecha) y se elige una de las coincidencias.
//
// LA BUSQUEDA ES POR LO QUE EL TURNO MUESTRA
//
// El texto tiene que aparecer (sin distinguir mayusculas) en la FILA
// COMPLETA del turno: es la regla "lo que ves es lo que buscás", y es
// distinta de la de la pantalla "Buscar" (que es de dos pasos: criterio y
// valor). Ver `coincidenciasDelBuscador`.
//
// LA PANTALLA NO REIMPLEMENTA NINGUNA REGLA
//
// Los validadores de los campos le PREGUNTAN al dominio (a `Fecha`, a
// `Hora` y a los setters de `Turno`) si el dato sirve, y las reglas de
// negocio (el paciente existe, el medico esta activo, la especialidad
// corresponde, el horario no esta ocupado) las aplica el SERVICIO. La
// pantalla solo muestra lo que el servicio dice.
//
// ---------------------------------------------------------------------------
namespace ui {
namespace Pantallas {
namespace {

// LA ETIQUETA DEL CAMPO DE LA HORA
//
// Es la que se usa en el formulario de agendar y en el de reprogramar. El
// nombre importa: el '0' de un campo VACIO es "volver", pero el de la hora
// es un dato (ver `PantallaTurnos::esTeclaVolverConCampoVacio`).
const char* ETIQUETA_HORA = "hora";

// ---------------------------------------------------------------------------
// LOS VALIDADORES DE LOS CAMPOS
//
// LA REGLA ES LA DEL DOMINIO, NO LA DE LA PANTALLA
//
// Cada validador le PREGUNTA al dominio si el texto sirve y devuelve el
// motivo del rechazo. La pantalla no reescribe ninguna regla: si lo
// hiciera, habria dos reglas que se pueden desincronizar.
//
// LO QUE EL VALIDADOR DECIDE Y LO QUE NO
//
// El campo del formulario decide la FORMA del dato (que la fecha se vea
// como AAAA-MM-DD, que la hora se vea como HH:MM, que la duracion sea un
// numero). El RANGO (que la fecha exista, que la hora este en el horario
// de atencion, que la duracion sea multiplo de 15) NO lo decide el campo:
// lo decide el TURNO, y el error sale como MENSAJE (`ERR ...`), que es el
// canal de los errores de la aplicacion.
//
// POR QUE NO SE VALIDA EL RANGO EN EL CAMPO
//
// El mensaje del rango es el del turno ("fuera del horario de
// atencion..."), que es el mismo que usa el servicio. Si el campo lo
// rechazara, el usuario veria ese mismo texto DEBAJO del campo y el
// mensaje no seria uno solo en toda la aplicacion. Con el campo validando
// solo la forma, el error del rango sale SIEMPRE como `ERR <mensaje>`.
//
// LO QUE EL VALIDADOR NO DECIDE NUNCA
//
// Que la entidad EXISTE o que este ACTIVA es otra pregunta: la responden
// el repositorio y el servicio, y el error que muestran es el de ellos.
// ---------------------------------------------------------------------------

// Un id es un entero POSITIVO. Que exista es otra pregunta.
Campo::Validador validadorDeId() {
    return [](const std::string& texto) -> std::string {
        if (idDesdeTexto(texto) < 0) {
            return "el id tiene que ser un numero entero mayor que cero";
        }
        return "";
    };
}

// La fecha tiene que tener FORMA AAAA-MM-DD.
//
// Que la fecha EXISTA en el calendario no lo decide el campo: lo decide el
// turno (que dice "fecha inexistente").
Campo::Validador validadorDeFecha() {
    return [](const std::string& texto) -> std::string {
        if (!Utils::esFormatoFecha(texto)) {
            return "se esperaba AAAA-MM-DD";
        }
        return "";
    };
}

// La hora tiene que tener FORMA HH:MM.
//
// Que la hora este en el HORARIO DE ATENCION no lo decide el campo: lo
// decide el turno (que dice "fuera del horario de atencion...").
Campo::Validador validadorDeHora() {
    return [](const std::string& texto) -> std::string {
        if (!Utils::esFormatoHora(texto)) {
            return "se esperaba HH:MM";
        }
        return "";
    };
}

// La duracion tiene que ser un numero ENTERO de minutos.
//
// Que sea multiplo de 15 y de 240 minutos como maximo no lo decide el
// campo: lo decide el turno (que dice "se esperaba una duracion positiva,
// multiplo de 15...").
Campo::Validador validadorDeDuracion() {
    return [](const std::string& texto) -> std::string {
        if (!Utils::esEntero(texto)) {
            return "se esperaba un numero entero de minutos";
        }
        return "";
    };
}

// El consultorio no puede estar VACIO.
//
// Que tenga de 1 a 20 caracteres, con letras, digitos, espacios, '-' y
// '.', no lo decide el campo: lo decide el turno (que dice "se esperaba un
// consultorio de 1 a 20 caracteres...").
Campo::Validador validadorDeConsultorio() {
    return [](const std::string& texto) -> std::string {
        if (!Utils::esNoVacio(texto)) {
            return "el consultorio no puede estar vacio";
        }
        return "";
    };
}

// ---------------------------------------------------------------------------
// LA FECHA Y LA HORA QUE SE LE PIDEN AL TURNO
//
// EL TEXTO YA TIENE LA FORMA
//
// `Utils::esFormatoFecha` y `Utils::esFormatoHora` dicen si el texto tiene
// forma AAAA-MM-DD y HH:MM: es la validacion de FORMA, la que le toca al
// campo del formulario. El RANGO (si la fecha existe, si la hora esta en el
// horario de atencion) es otra pregunta, y la responde el TURNO.
//
// POR QUE SE ARMA EL VALOR CRUDO Y NO CON `desdeTexto`
//
// `Fecha::desdeTexto` y `Hora::desdeTexto` rechazan tambien los valores
// fuera de rango, con un mensaje PROPIO ("se esperaba HH:MM con una hora
// valida"). Lo que el usuario tiene que leer es el del TURNO ("fuera del
// horario de atencion..."), que es el mismo que usa el servicio: por eso
// aca se arma el valor CRUDO y lo deja que lo valide el turno. Asi el
// mensaje es UNO en toda la aplicacion, este o no el dato venga de la
// pantalla o de un archivo.
//
// El texto tiene la forma (el campo la valido), asi que el corte es fijo.
// ---------------------------------------------------------------------------
Fecha fechaCruda(const std::string& texto) {
    return Fecha(std::stoi(texto.substr(0, 4)), std::stoi(texto.substr(5, 2)),
                 std::stoi(texto.substr(8, 2)));
}

Hora horaCruda(const std::string& texto) {
    return Hora(std::stoi(texto.substr(0, 2)), std::stoi(texto.substr(3, 2)));
}

// ---------------------------------------------------------------------------
// EL INDICE DE UNA ESPECIALIDAD EN EL CATALOGO
//
// El numero del `enum class` NO es el indice del catalogo (el catalogo es
// una tabla y el enum su declaracion): se comparan las especialidades,
// que son la clave del catalogo.
// ---------------------------------------------------------------------------
int indiceDeEspecialidad(Especialidad especialidad) {
    const std::vector<Especialidad>& catalogo = todasLasEspecialidades();
    for (std::size_t i = 0; i < catalogo.size(); ++i) {
        if (catalogo[i] == especialidad) {
            return static_cast<int>(i);
        }
    }
    // No esta en el catalogo: se deja la primera (el `ui::Selector` ignora
    // un indice fuera de rango).
    return 0;
}

// ---------------------------------------------------------------------------
// LA ESPECIALIDAD DE UN INDICE DEL CATALOGO
//
// EL INDICE DEL SELECTOR ES LA POSICION EN EL CATALOGO
//
// El `Selector` muestra las opciones en el orden de
// `todasLasEspecialidades()`, asi que el numero que escribe el usuario es la
// POSICION de la especialidad: el indice es la forma de pedirla y la
// `Especialidad` es la forma de usarla.
//
// Un indice fuera de rango devuelve la primera: es la red de contencion
// contra un dato raro (el `ui::Selector` ya ignora un indice invalido).
// ---------------------------------------------------------------------------
Especialidad especialidadDesdeIndice(int indice) {
    const std::vector<Especialidad>& catalogo = todasLasEspecialidades();
    if (indice < 0 || indice >= static_cast<int>(catalogo.size())) {
        return catalogo.front();
    }
    return catalogo[static_cast<std::size_t>(indice)];
}

// ---------------------------------------------------------------------------
// LAS COLUMNAS Y LAS FILAS DE UN TURNO
//
// LA LISTA SE ENFOCA EN SEIS COLUMNAS
//
// El listado y los resultados de una busqueda muestran SEIS columnas: `id`,
// `fecha`, `hora`, `paciente`, `medico` y `estado`. Son las que hacen falta
// para RECONOCER un turno, y son las que entran en un terminal de 80
// columnas.
//
// QUE SE SACO DE LA LISTA Y POR QUE
//
// De las diez columnas de la especificacion (issue #16, seccion 5.4, T5):
//
//   - `dia` se DEDUCE de la fecha: la fecha sola ya dice si es un dia de
//     trabajo, y el nombre del dia es un dato DERIVADO;
//   - `especialidad` es, por la regla 2b, la del MEDICO que lo atiende:
//     repetirla en cada fila es repetir un dato que ya esta en otra columna;
//   - `duracion` tiene un rotulo de ocho letras para un dato de dos, y
//     `consultorio` tampoco ayuda a reconocer un turno.
//
// LAS CUATRO QUE SALEN NO SE PIERDEN
//
// La pantalla de DETALLE sigue mostrando las DIEZ columnas de la
// especificacion: el listado se enfoca, la ficha no.
//
// LA MEDIDA
//
// Con los datos de la semilla, la tabla de diez columnas mide 137 columnas:
// 106 de contenido, 20 de padding (dos por columna) y 11 de bordes (el
// separador que `ui::Tabla` dibuja DESPUES de cada columna). En un terminal
// de 80 quedaba cortada, y la columna `estado` no se veia.
//
// Con las seis columnas de la lista mide 79: 60 de contenido, 12 de padding
// y 7 de bordes. Entra.
//
// Y hay un test que lo verifica: el ancho natural de la vista "Listar todos"
// no puede pasar de 80 columnas.
// ---------------------------------------------------------------------------

// LAS COLUMNAS DE LA LISTA
const std::vector<std::string>& cabecerasDeTurno() {
    static const std::vector<std::string> cabeceras = {"id", "fecha", "hora", "paciente",
                                                        "medico", "estado"};
    return cabeceras;
}

// LAS COLUMNAS DE LA FICHA
//
// Son las DIEZ de la especificacion: la ficha muestra el turno entero.
const std::vector<std::string>& cabecerasCompletasDeTurno() {
    static const std::vector<std::string> cabeceras = {"id",      "paciente", "medico",
                                                        "especialidad", "fecha",   "dia",
                                                        "hora",   "duracion", "consultorio",
                                                        "estado"};
    return cabeceras;
}

// EL NOMBRE DEL PACIENTE Y DEL MEDICO
//
// El turno guarda los IDS del paciente y del medico, no sus nombres: la
// fila los resuelve con el repositorio. Es el mismo nombre que se ve en
// las tablas de las otras pantallas.
//
// CUANDO NO EXISTEN
//
// Se muestra el id con un "#" adelante: un dato que falta tiene que
// verse, no desaparecer.
//
// LA REGLA VIVE EN `ui/NombresDePersonas.h`
//
// La usan tambien los reportes: si cada pantalla la escribiera de nuevo,
// habria dos reglas que se pueden desincronizar.

// LA FILA DE UN TURNO EN LA LISTA
//
// Las celdas van en el MISMO orden que `cabecerasDeTurno()`: si no, la
// tabla queda desalineada.
std::vector<std::string> filaDe(const Turno& turno, RepositorioPacientes& pacientes,
                                RepositorioMedicos& medicos) {
    return {std::to_string(turno.getId()),
            turno.getFecha().aTexto(),
            turno.getHora().aTexto(),
            nombreDelPaciente(turno.getIdPaciente(), pacientes),
            nombreDelMedico(turno.getIdMedico(), medicos),
            estadoATexto(turno.getEstado())};
}

// LA FILA DE UN TURNO EN EL BUSCADOR
//
// Muestra fecha, hora, paciente, medico y estado (sin id): el id viaja en
// `Coincidencia::first` para no competir con el numero posicional de la lista.
std::vector<std::string> filaDelBuscadorDe(const Turno& turno, RepositorioPacientes& pacientes,
                                           RepositorioMedicos& medicos) {
    return {turno.getFecha().aTexto(),
            turno.getHora().aTexto(),
            nombreDelPaciente(turno.getIdPaciente(), pacientes),
            nombreDelMedico(turno.getIdMedico(), medicos),
            estadoATexto(turno.getEstado())};
}

// LA FILA DE UN TURNO EN LA FICHA
//
// Son los DIEZ campos de la especificacion, en el orden de
// `cabecerasCompletasDeTurno()`.
//
// LA ESPECIALIDAD SE MUESTRA CON SU DESCRIPCION
//
// Es lo que el usuario lee ("Cardiologia"): el CODIGO ("CARD") es el dato
// que viaja en el archivo.
//
// EL DIA DE LA SEMANA
//
// Es el nombre del dia ("miercoles"): la fecha sola no dice si es un dia
// de trabajo.
std::vector<std::string> filaCompletaDe(const Turno& turno, RepositorioPacientes& pacientes,
                                         RepositorioMedicos& medicos) {
    return {std::to_string(turno.getId()),
            nombreDelPaciente(turno.getIdPaciente(), pacientes),
            nombreDelMedico(turno.getIdMedico(), medicos),
            descripcionDe(turno.getEspecialidad()),
            turno.getFecha().aTexto(),
            Fecha::nombreDiaSemana(turno.getFecha().diaSemana()),
            turno.getHora().aTexto(),
            std::to_string(turno.getDuracionMin()),
            turno.getConsultorio(),
            estadoATexto(turno.getEstado())};
}

// EL RESUMEN DE UN TURNO
//
// Una linea con lo que hace falta para RECONOCERLO: el id, la fecha, la
// hora, el estado y el consultorio. Es lo que se usa para nombrar al turno
// que reemplaza a otro (y al que lo reemplaza) sin repetir la tabla
// entera.
std::string resumenDe(const Turno& turno) {
    return "#" + std::to_string(turno.getId()) + " (" + turno.getFecha().aTexto() + " "
        + turno.getHora().aTexto() + ", " + estadoATexto(turno.getEstado()) + ", "
        + turno.getConsultorio() + ")";
}

// ---------------------------------------------------------------------------
// LA FILA COMPLETA COMO UNA SOLA LINEA
//
// Es la fila por la que se BUSCA en el buscador de turnos: el texto escrito
// tiene que aparecer en ella.
//
// EL SEPARADOR ES EL DE LAS CELDAS
//
// Las celdas se unen con el mismo punto que usa el `ui::Buscador` para
// mostrar una coincidencia: asi la linea que se busca es la misma que la
// que se ve, y no dos formatos distintos.
const char* SEPARADOR_CELDAS = " · ";

// LA FILA COMPLETA DEL TURNO, EN UNA LINEA
//
// Son los DIEZ datos de `filaCompletaDe` (el id, el paciente, el medico, la
// especialidad, la fecha, el dia, la hora, la duracion, el consultorio y el
// estado): la fila que muestra la ficha.
//
// QUE SEA LA FILA COMPLETA Y NO LA DE LA LISTA
//
// La lista se enfoca en SEIS columnas (decision 31) y deja afuera la
// especialidad, el dia, la duracion y el consultorio. Si se buscara en la
// fila de la lista, "Cardiologia" y "Consultorio 2" no encontrarian nada:
// son datos que el turno MUESTRA en su ficha, y el buscador busca por lo
// que el turno muestra.
std::string filaCompletaComoTexto(const Turno& turno, RepositorioPacientes& pacientes,
                                   RepositorioMedicos& medicos) {
    const std::vector<std::string> celdas = filaCompletaDe(turno, pacientes, medicos);
    std::string linea;
    for (std::size_t i = 0; i < celdas.size(); ++i) {
        if (i > 0) {
            linea += SEPARADOR_CELDAS;
        }
        linea += celdas[i];
    }
    return linea;
}

// ---------------------------------------------------------------------------
// EL AVISO DE LA ESPECIALIDAD
//
// LA ESPECIALIDAD DEL TURNO Y LA DEL MEDICO SON DOS COSAS
//
// La especialidad del TURNO es la que se AGENDO: es un hecho del pasado. La
// del MEDICO es la que atiende HOY: gobierna las reservas nuevas.
//
// Cuando no son la misma, el turno se agendo con una especialidad que el
// medico ya no atiende (el medico cambio, o el turno se migro a mano). No
// es un error ni un dato roto: es un hecho historico. Pero si la pantalla
// no lo dice, el usuario lo lee como un bug.
//
// QUE EL AVISO ESTE EN LOS DOS RENDERES
//
// El aviso va en el render de FTXUI y en el texto plano: son las dos formas
// en que la pantalla se ve, y las dos tienen que decir lo mismo.
//
// CUANDO NO HAY AVISO
//
// Si el medico no esta en el repositorio, no hay especialidad actual con que
// comparar: no hay nada que avisar.
std::string avisoDeEspecialidad(const Turno& turno, RepositorioMedicos& medicos) {
    Medico medico;
    if (!medicos.buscarPorId(turno.getIdMedico(), medico)) {
        return "";
    }
    if (medico.getEspecialidad() == turno.getEspecialidad()) {
        return "";
    }
    return "  Aviso: el turno es de " + descripcionDe(turno.getEspecialidad()) + " y el medico "
        + "atiende " + descripcionDe(medico.getEspecialidad()) + ": difieren.";
}

} // namespace

// ---------------------------------------------------------------------------
// Construccion
// ---------------------------------------------------------------------------

PantallaTurnos::PantallaTurnos(Aplicacion& aplicacion,
                               RepositorioTurnos& turnos,
                               RepositorioPacientes& pacientes,
                               RepositorioMedicos& medicos,
                               ServicioTurnos& servicioTurnos)
    : _aplicacion(aplicacion),
      _turnos(turnos),
      _pacientes(pacientes),
      _medicos(medicos),
      _servicioTurnos(servicioTurnos),
      _titulo("TURNOS"),
      _menu("Turnos"),
      _menuCriterios("Buscar turnos"),
      _menuVacio("No hay turnos") {
    // EL MENU DEL MODULO
    //
    // El atajo es el numero que se escribe (decision D28) y el '0' es
    // "Volver" en todos los niveles.
    _menu.agregar('1', "Agendar turno", [this]() { iniciarAgendar(); });
    _menu.agregar('2', "Cancelar turno", [this]() { abrirBuscador(Accion::Cancelar); });
    _menu.agregar('3', "Reprogramar turno", [this]() { abrirBuscador(Accion::Reprogramar); });
    _menu.agregar('4', "Modificar turno", [this]() { abrirBuscador(Accion::Modificar); });
    _menu.agregar('5', "Listar todos", [this]() {
        _aplicacion.contexto().limpiarMensaje();
        irA(Vista::Listado);
    });
    _menu.agregar('6', "Buscar", [this]() { abrirCriterio(); });
    _menu.agregar('7', "Ver detalle", [this]() { abrirBuscador(Accion::Detalle); });
    _menu.agregar('0', "Volver", [this]() { volverAtras(); });

    // EL MENU DE CRITERIOS
    //
    // La busqueda es de DOS PASOS (decision 5): primero se elige el
    // criterio y despues se escribe el valor. Los criterios salen en el
    // orden de la especificacion y su atajo es la posicion.
    static const Criterio CRITERIOS[] = {Criterio::Id,           Criterio::Paciente,
                                         Criterio::Medico,       Criterio::Especialidad,
                                         Criterio::Consultorio,  Criterio::Estado};
    for (std::size_t i = 0; i < std::size(CRITERIOS); ++i) {
        _menuCriterios.agregar(static_cast<char>('1' + static_cast<int>(i)),
                                etiquetaDeCriterio(CRITERIOS[i]),
                                [this, criterio = CRITERIOS[i]]() { iniciarBusqueda(criterio); });
    }
    _menuCriterios.agregar('0', "Volver", [this]() { volverAtras(); });

    // EL MENU DEL ESTADO VACIO
    //
    // Es el menu de DOS opciones que aparece cuando el listado no tiene
    // turnos. El '1' carga el juego de ejemplo (pide confirmacion antes) y el
    // '2' vuelve al menu del modulo.
    _menuVacio.agregar('1', "Cargar ejemplo", [this]() { pedirCargaDeEjemplo(); });
    _menuVacio.agregar('2', "Volver", [this]() { volverAtras(); });
}

std::string PantallaTurnos::titulo() const {
    return _titulo;
}

// ---------------------------------------------------------------------------
// La navegacion
// ---------------------------------------------------------------------------

void PantallaTurnos::irA(Vista vista) {
    _vista = vista;
    _scroll.reiniciar();
}

void PantallaTurnos::volverAtras() {
    // EL "VOLVER" SUBE UN NIVEL
    //
    //   - desde el menu de la pantalla, se sale de la pantalla (el menu
    //     principal esta en la pila de la aplicacion);
    //   - desde la confirmacion, se vuelve a la vista del buscador;
    //   - desde el selector, se vuelve al formulario (el selector es un
    //     paso del formulario, no un nivel del menu);
    //   - desde el valor de la busqueda, se vuelve al menu de criterios
    //     (la busqueda es de dos pasos: criterio y despues valor);
    //   - desde cualquier otra vista, se vuelve al menu.
    switch (_vista) {
        case Vista::Menu:
            _aplicacion.volver();
            return;
        case Vista::Confirmar:
            _aplicacion.contexto().limpiarMensaje();
            irA(Vista::Busqueda);
            return;
        case Vista::Selector:
            // EL SELECTOR SUBE UN NIVEL, Y EL NIVEL DEPENDE DEL FLUJO
            //
            // En "modificar" el selector es un paso DEL formulario: se
            // vuelve al formulario, con todo lo que el usuario escribio
            // intacto. En "agendar" el selector va ANTES del formulario (y
            // del buscador de medicos): no hay formulario atras, asi que se
            // vuelve al menu del modulo (el flujo se cancela, como cuando
            // se cancela en cualquiera de los dos buscadores).
            _aplicacion.contexto().limpiarMensaje();
            if (_accion == Accion::Agendar) {
                irA(Vista::Menu);
                return;
            }
            irA(Vista::Formulario);
            return;
        case Vista::Valor:
            _aplicacion.contexto().limpiarMensaje();
            irA(Vista::Criterio);
            return;
        case Vista::ConfirmarEjemplo:
            _aplicacion.contexto().limpiarMensaje();
            irA(Vista::Listado);
            return;
        default:
            _aplicacion.contexto().limpiarMensaje();
            irA(Vista::Menu);
            return;
    }
}

bool PantallaTurnos::esTeclaVolver(const Evento& evento) const {
    return evento.tipo == TipoTecla::Caracter && evento.caracter == "0";
}

bool PantallaTurnos::esTeclaEscape(const Evento& evento) const {
    return evento.tipo == TipoTecla::Escape;
}

// EL '0' ES "VOLVER" SOLO SI EL CAMPO ESTA VACIO
//
// Con algo escrito el '0' es un DATO (un id puede ser 10) y se lo queda el
// campo.
//
// LA HORA ES LA EXCEPCION
//
// La hora SIEMPRE empieza con un cero ("08:00", "09:00"): si el '0' fuera
// "volver" con el campo vacio, esas horas NO SE PODRIAN ESCRIBIR (el
// usuario tendria que escribir el resto del horario para esquivarlo).
//
// Asi que, en el campo de la hora, el '0' es SIEMPRE un dato. El "volver"
// de ese campo es el `Escape`, que es la misma tecla que funciona en todos
// los demas niveles.
//
// Los demas campos (los ids, la fecha, la duracion y el consultorio) no
// empiezan con un cero: el '0' es "volver" cuando estan vacios, como en el
// resto de la aplicacion.
bool PantallaTurnos::esTeclaVolverConCampoVacio(const Evento& evento,
                                                 const Campo& campo) const {
    if (campo.etiqueta() == ETIQUETA_HORA) {
        return false;
    }
    return esTeclaVolver(evento) && campo.texto().empty();
}

// ---------------------------------------------------------------------------
// Los manejadores de cada vista
// ---------------------------------------------------------------------------

bool PantallaTurnos::manejar(const Evento& evento) {
    switch (_vista) {
        case Vista::Menu:
            return manejarMenu(evento);
        case Vista::Busqueda:
            return manejarBusqueda(evento);
        case Vista::Formulario:
            return manejarFormulario(evento);
        case Vista::Selector:
            return manejarSelector(evento);
        case Vista::Confirmar:
            return manejarConfirmacion(evento);
        case Vista::ConfirmarEjemplo:
            return manejarConfirmacionEjemplo(evento);
        case Vista::Criterio:
            return manejarMenuCriterios(evento);
        case Vista::Valor:
            return manejarCampo(evento, _campoValor, [this]() { confirmarValor(); });
        case Vista::Listado:
            return manejarListado(evento);
        case Vista::Resultados:
        case Vista::Detalle:
            return manejarLectura(evento);
    }
    return false;
}

bool PantallaTurnos::manejarMenu(const Evento& evento) {
    if (esTeclaVolver(evento)) {
        volverAtras();
        return true;
    }
    // EL `Escape` NO SE CONSUME EN EL MENU
    //
    // El menu de la pantalla es el NIVEL MAS ALTO de esta pantalla: desde
    // ahi el `Escape` tiene que sacar la pantalla ENTERA de la pila, y eso
    // lo hace la aplicacion. Si la pantalla lo consumiera, el efecto seria
    // el mismo pero quedaria repartido en dos lugares.
    return _menu.aplicarEvento(evento);
}

bool PantallaTurnos::manejarCampo(const Evento& evento,
                                   const std::unique_ptr<Campo>& campo,
                                   const std::function<void()>& alConfirmar) {
    if (!campo) {
        return false;
    }

    if (evento.tipo == TipoTecla::Enter) {
        // El campo valida y, si el valor sirve, se confirma la vista.
        campo->aplicarEvento(evento);
        if (!campo->confirmado()) {
            // El campo ya mostro el error debajo: no se sigue adelante.
            return true;
        }
        alConfirmar();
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
    if (esTeclaVolverConCampoVacio(evento, *campo)) {
        volverAtras();
        return true;
    }

    return campo->aplicarEvento(evento);
}

bool PantallaTurnos::manejarFormulario(const Evento& evento) {
    if (_campos.empty()) {
        return false;
    }

    // EL FOCO SE MUEVE CON EL TAB (y con las flechas arriba y abajo)
    if (evento.tipo == TipoTecla::Tabulador) {
        moverFoco(1);
        return true;
    }
    if (evento.tipo == TipoTecla::FlechaArriba) {
        moverFoco(-1);
        return true;
    }
    if (evento.tipo == TipoTecla::FlechaAbajo) {
        moverFoco(1);
        return true;
    }

    // ENTER CONFIRMA EL FORMULARIO ENTERO
    //
    // No solo el campo que tiene el foco: un formulario con un campo
    // invalido no se puede confirmar.
    if (evento.tipo == TipoTecla::Enter) {
        confirmarFormulario();
        return true;
    }

    // EL `Escape` SUBE UN NIVEL
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }

    // EL '0' ES "VOLVER" SOLO SI EL CAMPO ESTA VACIO
    if (esTeclaVolverConCampoVacio(evento, *_campos[_indiceCampo])) {
        volverAtras();
        return true;
    }

    return _campos[_indiceCampo]->aplicarEvento(evento);
}

bool PantallaTurnos::manejarSelector(const Evento& evento) {
    if (!_selector) {
        return false;
    }

    // EL `Escape` VUELVE AL PASO ANTERIOR
    //
    // El selector es un paso DEL flujo: el `Escape` sube un nivel, con todo
    // lo que el usuario escribio intacto. Que nivel es depende de la accion
    // (en "modificar" es el formulario; en "agendar" es el menu del modulo,
    // porque el selector va antes del formulario).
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
    // accidental no cambia la especialidad de un turno.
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

// ---------------------------------------------------------------------------
// El buscador de turnos
//
// EL TURNO SE BUSCA, NO SE ESCRIBE
//
// El `ui::Buscador` tiene DOS focos: el TEXTO (lo que se escribe) y la LISTA
// (las coincidencias). El `Escape` y el '0' los atiende la pantalla; el resto
// lo atiende el widget.
//
// EL ENTER BUSCA Y EL ENTER ELIGE
//
// El primer Enter corre la busqueda y pasa el foco a la lista; el segundo
// elige la coincidencia resaltada. Es el mismo flujo del motor CRUD.
// ---------------------------------------------------------------------------

bool PantallaTurnos::manejarBusqueda(const Evento& evento) {
    if (!_buscador) {
        return false;
    }

    // EL `Escape` VUELVE AL MENU DE LA PANTALLA
    //
    // El buscador NO lo consume (el `Escape` es una tecla de navegacion, no
    // un dato): lo atiende la pantalla, que sube un nivel.
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }

    // EL '0' ES "VOLVER" SOLO SI EL TEXTO ESTA VACIO
    //
    // Con algo escrito el '0' es un dato (un id puede ser 10) y se lo queda
    // el campo. Y solo cuando el foco esta en el TEXTO: en la lista el '0' es
    // el numero de una opcion.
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
    // accidental no cancela un turno.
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
    // numero en la pantalla: el usuario lo corrige. Sin error, la entidad
    // elegida es la que estaba resaltada.
    //
    // EL "ELEGIDO" DEL BUSCADOR ES POR EVENTO
    //
    // Si el usuario vuelve al buscador (el "No" de la confirmacion) y mueve
    // el resaltado con una flecha, esa flecha no puede volver a disparar la
    // accion: el buscador reinicia el "elegido" en cada evento (ver
    // `ui::Buscador::aplicarEvento`).
    //
    // EL BUSCADOR ELIGE UNA COSA U OTRA
    //
    // El de los turnos elige un TURNO; el de "agendar" elige una PERSONA
    // (el paciente o el medico, segun el paso en el que se este).
    if (_buscador->elegido()) {
        if (_pasoDelBuscador == PasoDelBuscador::Turno) {
            confirmarId();
        } else {
            confirmarPersona();
        }
    }
    return true;
}

bool PantallaTurnos::manejarConfirmacion(const Evento& evento) {
    if (esTeclaVolver(evento)) {
        volverAtras();
        return true;
    }
    // EL `Escape` VUELVE A LA VISTA DEL BUSCADOR
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }
    if (!_confirmacion) {
        return false;
    }

    // EL RATON LO RESUELVE LA CONFIRMACION
    //
    // La `ui::Confirmacion` tiene su propio hit-testing: la pantalla le dijo
    // en que fila se dibujan sus opciones (`definirFilaInicial`) y ella sabe
    // que opcion se toco. Por eso el clic NO se traduce a mano aca.
    if (!_confirmacion->aplicarEvento(evento)) {
        return false;
    }

    if (_confirmacion->confirmo()) {
        ejecutarCancelacion();
    } else {
        // Si NO confirma, se vuelve a la vista anterior (la del buscador).
        _aplicacion.contexto().limpiarMensaje();
        irA(Vista::Busqueda);
    }
    return true;
}

// ---------------------------------------------------------------------------
// El estado vacio CON ACCION
//
// Un listado sin turnos no es un mensaje: es un MENU con dos opciones. La
// primera carga el juego de ejemplo (pidiendo confirmacion antes) y la
// segunda vuelve al menu del modulo.
//
// El '0' y el `Escape` tambien vuelven (la regla de UX del proyecto), asi
// que el usuario no queda atrapado en el estado vacio.
// ---------------------------------------------------------------------------

void PantallaTurnos::pedirCargaDeEjemplo() {
    // LA CONFIRMACION DE DOS PASOS
    //
    // La carga pisa los datos de trabajo: no se puede deshacer, asi que se
    // pregunta antes (decision D37: los atajos son '1' y '2', no '0').
    _confirmacionEjemplo = std::make_unique<Confirmacion>(
        "Cargar los datos de ejemplo? Se pisan los datos actuales.");
    // La confirmacion se dibuja en unas filas conocidas: se lo dice para que
    // su hit-testing del raton funcione.
    _confirmacionEjemplo->definirFilaInicial(FILA_INICIAL_CONFIRMACION);
    _aplicacion.contexto().limpiarMensaje();
    irA(Vista::ConfirmarEjemplo);
}

void PantallaTurnos::ejecutarCargaDeEjemplo() {
    // LA LOGICA DE LA COPIA Y LA RECARGA VIVE EN EL HELPER COMPARTIDO
    //
    // La pantalla no sabe de archivos: solo pide la carga y muestra el
    // resultado.
    std::string error;
    if (cargarDatosDeEjemplo(_aplicacion.contexto(), error)) {
        avisarExito("Datos de ejemplo cargados.");
    } else {
        avisar(error);
    }
    // Se vuelve al listado: ahora muestra los turnos nuevos (el listado se
    // dibuja a partir del repositorio, que ya fue recargado).
    irA(Vista::Listado);
}

bool PantallaTurnos::manejarConfirmacionEjemplo(const Evento& evento) {
    if (esTeclaVolver(evento)) {
        volverAtras();
        return true;
    }
    // EL `Escape` VUELVE AL LISTADO
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }
    if (!_confirmacionEjemplo) {
        return false;
    }

    // EL RATON LO RESUELVE LA CONFIRMACION
    //
    // La pantalla le dijo en que fila se dibujan sus opciones
    // (`definirFilaInicial`), asi que el clic NO se traduce a mano aca.
    if (!_confirmacionEjemplo->aplicarEvento(evento)) {
        return false;
    }

    if (_confirmacionEjemplo->confirmo()) {
        ejecutarCargaDeEjemplo();
    } else {
        // Si NO confirma, se vuelve al listado sin hacer nada.
        _aplicacion.contexto().limpiarMensaje();
        irA(Vista::Listado);
    }
    return true;
}

bool PantallaTurnos::manejarListado(const Evento& evento) {
    // EL ESTADO VACIO TIENE SU PROPIO MENU
    //
    // Solo cuando NO hay nada que mostrar: con datos, el listado es una
    // tabla de solo lectura (como antes).
    if (_turnos.listar().empty()) {
        if (esTeclaVolver(evento)) {
            volverAtras();
            return true;
        }
        if (esTeclaEscape(evento)) {
            volverAtras();
            return true;
        }
        return _menuVacio.aplicarEvento(evento);
    }

    return manejarLectura(evento);
}

bool PantallaTurnos::manejarMenuCriterios(const Evento& evento) {
    if (esTeclaVolver(evento)) {
        volverAtras();
        return true;
    }
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }
    return _menuCriterios.aplicarEvento(evento);
}

bool PantallaTurnos::manejarLectura(const Evento& evento) {
    if (esTeclaVolver(evento)) {
        volverAtras();
        return true;
    }
    // EL `Escape` VUELVE AL MENU DE LA PANTALLA
    //
    // Las vistas de solo lectura (el listado, los resultados y la ficha)
    // no tienen ningun campo: el `Escape` sube un nivel, al menu.
    if (esTeclaEscape(evento)) {
        volverAtras();
        return true;
    }
    actualizarScrollLectura();
    return _scroll.manejarEvento(evento);
}

// ---------------------------------------------------------------------------
// Las acciones
// ---------------------------------------------------------------------------

void PantallaTurnos::iniciarAgendar() {
    _aplicacion.contexto().limpiarMensaje();
    _accion = Accion::Agendar;

    // EL PACIENTE SE ELIGE PRIMERO
    //
    // El turno es de un paciente, de una especialidad y de un medico: los
    // tres se ELIGEN (no se escriben sus ids) y el paciente va primero, que
    // es el que esta enfrente.
    _idPacienteElegido = -1;
    _idMedicoElegido = -1;

    // LA ESPECIALIDAD ARRANCA SIN ELEGIR
    //
    // Todavia no hay filtro que aplicar (el buscador de medicos todavia no
    // se abrio) y el selector arranca en la primera especialidad del
    // catalogo: aun no hay ningun turno que editar.
    _especialidadElegida.reset();
    _indiceEspecialidad = 0;

    abrirBuscadorDePacientes();
}

// ---------------------------------------------------------------------------
// EL BUSCADOR DE PERSONAS
//
// EL PACIENTE Y EL MEDICO SE BUSCAN, NO SE ESCRIBEN
//
// Los ids del paciente y del medico son claves de un archivo: el usuario no
// las tiene en la cabeza. Se escribe un dato que CONOCE (el nombre, el
// apellido, el dni, el legajo) y se elige una de las coincidencias.
//
// LOS MISMOS CRITERIOS QUE LAS PANTALLAS DE PACIENTES Y DE MEDICOS
//
// Los criterios son los compartidos (ver `ui::CriteriosDePersonas.h`), asi
// que buscar un paciente se comporta igual en las cuatro pantallas que lo
// buscan: con el texto vacio se listan los ACTIVOS (los dados de baja no se
// pueden atender) y con texto se corre el mismo criterio que corre la
// pantalla de pacientes.
//
// EL CANCELAR VUELVE AL MENU DEL MODULO
//
// Los pasos son del mismo camino: si el usuario cancela en cualquiera de
// ellos, vuelve al menu de turnos (no queda a medio camino).
//
// EL BUSCADOR DE MEDICOS FILTRA POR LA ESPECIALIDAD ELEGIDA
//
// El filtro es de ESTE buscador (el de agendar): los buscadores de medicos
// de las otras pantallas no se filtran, asi que la regla compartida no se
// toca.
// ---------------------------------------------------------------------------

void PantallaTurnos::abrirBuscadorDePacientes() {
    _pasoDelBuscador = PasoDelBuscador::Paciente;
    _buscador = std::make_unique<Buscador>(
        "Buscar paciente",
        pistaDelBuscadorDePacientes(),
        [this](const std::string& texto) { return coincidenciasDePacientes(texto); });
    irA(Vista::Busqueda);
}

void PantallaTurnos::abrirBuscadorDeMedicos() {
    _pasoDelBuscador = PasoDelBuscador::Medico;

    // EL TITULO DICE DE QUE ESPECIALIDAD SE BUSCA
    //
    // La lista sale filtrada, asi que el titulo dice cual es el filtro: el
    // usuario entiende por que la lista es corta.
    std::string titulo = "Buscar medico";
    if (_especialidadElegida.has_value()) {
        titulo += " de " + descripcionDe(*_especialidadElegida);
    }

    _buscador = std::make_unique<Buscador>(
        titulo,
        pistaDelBuscadorDeMedicos(),
        [this](const std::string& texto) { return coincidenciasDeMedicos(texto); });
    irA(Vista::Busqueda);
}

std::vector<Buscador::Coincidencia> PantallaTurnos::coincidenciasDePacientes(
    const std::string& texto) {
    return coincidenciasDelBuscadorDePacientes(_pacientes, texto);
}

std::vector<Buscador::Coincidencia> PantallaTurnos::coincidenciasDeMedicos(
    const std::string& texto) {
    // EL FILTRO POR ESPECIALIDAD
    //
    // El filtro es SOLO del buscador de MEDICOS de esta pantalla (el de
    // agendar): los buscadores de medicos de las OTRAS pantallas (el de
    // reportes y el de medicos) siguen mostrando a todos, asi que la regla
    // compartida (`ui::CriteriosDePersonas.h`) no se toca.
    if (!_especialidadElegida.has_value()) {
        return coincidenciasDelBuscadorDeMedicos(_medicos, texto);
    }

    // LA REGLA COMPARTIDA PRIMERO, EL FILTRO DESPUES
    //
    // Con el texto vacio la regla compartida lista los medicos ACTIVOS (los
    // dados de baja no pueden atender) y con texto corre los criterios (por
    // nombre o apellido y por legajo). El filtro va DESPUES: no es una
    // regla de busqueda nueva, es un recorte de lo que la regla compartida
    // ya traia.
    const std::vector<Buscador::Coincidencia> todas =
        coincidenciasDelBuscadorDeMedicos(_medicos, texto);

    std::vector<Buscador::Coincidencia> filtradas;
    for (const Buscador::Coincidencia& coincidencia : todas) {
        // LA COINCIDENCIA TRAE EL ID: EL MEDICO SE BUSCA EN EL REPOSITORIO
        //
        // La especialidad no viaja con la fila: se lee del medico. Un id
        // que no esta en el repositorio se descarta (no se puede saber de
        // que especialidad es).
        Medico medico;
        if (!_medicos.buscarPorId(coincidencia.first, medico)) {
            continue;
        }
        if (medico.getEspecialidad() != *_especialidadElegida) {
            continue;
        }
        filtradas.push_back(coincidencia);
    }
    return filtradas;
}

void PantallaTurnos::confirmarPersona() {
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

    if (_pasoDelBuscador == PasoDelBuscador::Paciente) {
        // PRIMER PASO: EL PACIENTE
        _idPacienteElegido = id;
        // SEGUNDO PASO: LA ESPECIALIDAD
        //
        // La especialidad se elige ANTES del medico: es lo que hace que el
        // buscador de medicos salga filtrado por ella y que el turno no
        // pueda quedar con la especialidad de otro medico.
        abrirSelector();
        return;
    }

    // TERCER PASO: EL MEDICO
    _idMedicoElegido = id;
    // CUARTO PASO: EL FORMULARIO
    abrirFormularioDeAgendar();
}

void PantallaTurnos::abrirFormularioDeAgendar() {
    // EL FORMULARIO DE AGENDAR
    //
    // El paciente y el medico YA ESTAN ELEGIDOS (con los buscadores): el
    // formulario solo pide lo demas (la fecha, la hora, la duracion y el
    // consultorio).
    //
    // El id del turno NO se escribe: lo propone el repositorio
    // (`proximoId()`), que es la unica forma de que dos turnos no tengan
    // el mismo id.
    std::vector<std::unique_ptr<Campo>> campos;
    campos.push_back(std::make_unique<Campo>("fecha", "", validadorDeFecha()));
    campos.push_back(std::make_unique<Campo>(ETIQUETA_HORA, "", validadorDeHora()));
    campos.push_back(std::make_unique<Campo>("duracion", "", validadorDeDuracion()));
    campos.push_back(std::make_unique<Campo>("consultorio", "", validadorDeConsultorio()));
    abrirFormulario(std::move(campos));
}

void PantallaTurnos::abrirFormulario(std::vector<std::unique_ptr<Campo>> campos) {
    _campos = std::move(campos);
    _indiceCampo = 0;
    irA(Vista::Formulario);
}

void PantallaTurnos::moverFoco(int delta) {
    if (_campos.empty()) {
        return;
    }
    const int cantidad = static_cast<int>(_campos.size());
    int indice = static_cast<int>(_indiceCampo) + delta;
    // El foco DA LA VUELTA: con un formulario largo, volver al principio es
    // tan natural como avanzar.
    while (indice < 0) {
        indice += cantidad;
    }
    _indiceCampo = static_cast<std::size_t>(indice % cantidad);
}

bool PantallaTurnos::laAccionTieneSelector() const {
    // SOLO "MODIFICAR" ABRE EL SELECTOR DESPUES DEL FORMULARIO
    //
    // En "modificar" la especialidad se corrige al FINAL: es el dato
    // HISTORICO del turno (decision D21) y se elige de la lista de las doce
    // (decision 1: el estado invalido es irrepresentable).
    //
    // En "agendar" NO: la especialidad ya se eligio ANTES del medico (es el
    // paso del selector que abre el buscador de medicos), asi que el
    // formulario ya la sabe y no la vuelve a preguntar.
    return _accion == Accion::Modificar;
}

PantallaTurnos::DatosFormulario PantallaTurnos::datosDelFormulario() const {
    // LOS DATOS SE LEEN POR ETIQUETA
    //
    // Cada campo sabe como se llama ("fecha", "hora", ...), asi que el
    // formulario se arma sin indices sueltos: agregar un campo a un
    // formulario no mueve los valores de los otros.
    //
    // EL PACIENTE Y EL MEDICO NO SON CAMPOS
    //
    // Los eligio el usuario con los buscadores de "agendar": viajan con los
    // datos de la operacion, no con el formulario.
    DatosFormulario datos;
    datos.idPaciente = _idPacienteElegido;
    datos.idMedico = _idMedicoElegido;

    // LA ESPECIALIDAD YA ESTA ELEGIDA EN "AGENDAR"
    //
    // En ese flujo se elige antes del medico (es el paso que abre el
    // buscador de medicos), asi que viaja con la operacion: el turno sale
    // con la especialidad del medico por construccion.
    //
    // En "modificar" la especialidad la pone el selector que va DESPUES del
    // formulario, asi que aca queda vacia.
    if (_accion == Accion::Agendar && _especialidadElegida.has_value()) {
        datos.especialidad = codigoDe(*_especialidadElegida);
    }

    for (const std::unique_ptr<Campo>& campo : _campos) {
        const std::string& etiqueta = campo->etiqueta();
        const std::string valor = campo->valor();
        if (etiqueta == "fecha") {
            datos.fecha = valor;
        } else if (etiqueta == ETIQUETA_HORA) {
            datos.hora = valor;
        } else if (etiqueta == "duracion") {
            datos.duracion = valor;
        } else if (etiqueta == "consultorio") {
            datos.consultorio = valor;
        }
    }
    return datos;
}

void PantallaTurnos::confirmarFormulario() {
    // VALIDAR TODOS LOS CAMPOS
    //
    // Se validan TODOS y no solo el que tiene el foco: un formulario con un
    // campo invalido no se puede confirmar.
    for (std::size_t i = 0; i < _campos.size(); ++i) {
        _campos[i]->aplicarEvento(eventoEnter());
        if (!_campos[i]->error().empty()) {
            // El foco va al campo que fallo: el usuario ve donde esta el
            // problema sin tener que buscarlo.
            _indiceCampo = i;
            return;
        }
    }

    _pendientes = datosDelFormulario();

    // CON SELECTOR: PRIMERO SE ELIGE, DESPUES SE HACE LA OPERACION
    //
    // El selector lo tiene la accion de MODIFICAR: ahi la especialidad se
    // corrige despues del formulario (es el dato historico del turno). En
    // "agendar" la especialidad ya se eligio antes del medico, asi que el
    // turno sale con la del medico por construccion.
    if (laAccionTieneSelector()) {
        abrirSelector();
        return;
    }

    ejecutarAccion(_pendientes);
}

void PantallaTurnos::abrirSelector() {
    std::vector<std::string> opciones;
    for (const Especialidad& especialidad : todasLasEspecialidades()) {
        opciones.push_back(descripcionDe(especialidad));
    }

    _selector = std::make_unique<Selector>("especialidad", std::move(opciones));

    // LA ESPECIALIDAD QUE ARRANCA ELEGIDA
    //
    // Al MODIFICAR es la que ya tiene el turno; al AGENDAR es la primera
    // de la lista (aun no hay entidad que editar).
    _selector->seleccionar(_indiceEspecialidad);

    irA(Vista::Selector);
}

void PantallaTurnos::confirmarSeleccion() {
    if (!_selector) {
        irA(Vista::Menu);
        return;
    }
    const int indice = _selector->seleccion();
    if (indice < 0 || indice >= _selector->cantidad()) {
        // No deberia pasar: es un error de programacion de la pantalla.
        irA(Vista::Formulario);
        return;
    }

    // LA ESPECIALIDAD ELEGIDA SE GUARDA PARA PODER VOLVER A ABRIR EL
    // SELECTOR
    //
    // Si el servicio rechaza la operacion, el usuario vuelve al formulario
    // y puede abrir el selector otra vez: la especialidad que habia
    // elegido sigue siendo la que arranca elegida.
    _indiceEspecialidad = indice;
    const Especialidad elegida = especialidadDesdeIndice(indice);

    // EN "AGENDAR" EL SELECTOR ABRE EL BUSCADOR DE MEDICOS
    //
    // La especialidad se elige ANTES del medico: el selector no cierra una
    // operacion, abre el paso siguiente. Y el buscador de medicos sale
    // FILTRADO por la especialidad elegida, asi que el turno sale con la del
    // medico por construccion.
    if (_accion == Accion::Agendar) {
        _especialidadElegida = elegida;

        // UNA ESPECIALIDAD SIN MEDICOS SE DICE CLARO
        //
        // Una lista vacia sin explicacion parece un error: se avisa y se
        // vuelve al selector (NO al menu), para que el usuario elija otra
        // especialidad.
        if (coincidenciasDeMedicos("").empty()) {
            avisar("no hay medicos de la especialidad " + descripcionDe(elegida));
            abrirSelector();
            return;
        }

        _aplicacion.contexto().limpiarMensaje();
        abrirBuscadorDeMedicos();
        return;
    }

    // EN "MODIFICAR" EL SELECTOR CORRIGE EL DATO HISTORICO DEL TURNO
    //
    // Ahi la especialidad se elige al final (decision D21): no se deduce del
    // medico, se corrige.
    _pendientes.especialidad = codigoDe(elegida);

    ejecutarAccion(_pendientes);
}

// ---------------------------------------------------------------------------
// El buscador de turnos
//
// EL TURNO SE BUSCA, NO SE ESCRIBE
//
// El `ui::Buscador` corre la regla de la pantalla y devuelve el id del turno
// elegido. La coincidencia DEVUELVE el id CON su fila: el id no se deduce de
// la posicion de una columna, porque la columna del id puede cambiar de lugar
// y el buscador devolveria el turno equivocado.
//
// LA REGLA DE LA BUSQUEDA
//
// El texto se busca en la FILA COMPLETA del turno (los diez datos de la
// ficha) y la comparacion no distingue mayusculas ni tildes: es la regla "lo
// que ves es lo que buscás". "Ana" encuentra el turno de Ana, "Cardiologia"
// los de cardiologia, "Consultorio 2" los de ese consultorio, "Cancelado"
// los cancelados, "2026-11-20" los de ese dia y "31" el de id 31.
//
// LAS TILDES NO CUENTAN
//
// Los datos de la clinica las tienen ("García", "Gómez", "Cardiología") y el
// usuario escribe sin tilde casi siempre (en una terminal, escribir una
// tilde es incomodo). Por eso la comparacion las ignora: "garcia" encuentra
// a "García". Es la misma forma de comparar que usa `Utils::sinTildes` con
// `Utils::aMinusculas`.
//
// POR QUE NO SON LOS CRITERIOS DE LA PANTALLA "BUSCAR"
//
// La pantalla "Buscar" es de DOS PASOS (criterio y valor) y sus criterios
// son por id, por el id del paciente, por el id del medico, por el codigo de
// la especialidad, por consultorio y por estado: para buscar por el
// paciente hay que saber su id, y para buscar por la especialidad hay que
// saber su codigo. El buscador es de UN paso y el texto se escribe como se
// escribe en un buscador de verdad. Son dos interacciones distintas, con
// propositos distintos: la primera INFORMA, la segunda ELIGE.
//
// CON EL TEXTO VACIO SE LISTAN LOS TURNOS QUE LA ACCION PUEDE OPERAR
//
// "Ver detalle" muestra TODOS los turnos (un cancelado se puede ver: es su
// historia) y las tres acciones que cambian el turno muestran solo los
// `Activo`: es la misma regla del dominio (`cancelar`, `reprogramar` y
// `modificarTurno` rechazan un turno que no esta `Activo`), y mostrar solo
// los que se pueden usar evita que el usuario elija uno y el error le
// vuelva.
// ---------------------------------------------------------------------------

void PantallaTurnos::abrirBuscador(Accion accion) {
    _aplicacion.contexto().limpiarMensaje();
    _accion = accion;
    // EL BUSCADOR DE LOS TURNOS
    //
    // El de "agendar" es otro (el de las personas): el paso dice de que se
    // esta eligiendo la entidad.
    _pasoDelBuscador = PasoDelBuscador::Turno;
    _buscador = std::make_unique<Buscador>(
        "Buscar turno",
        "Paciente, medico, especialidad, consultorio, estado o fecha",
        [this](const std::string& texto) { return coincidenciasDelBuscador(texto); });
    irA(Vista::Busqueda);
}

std::vector<Buscador::Coincidencia> PantallaTurnos::coincidenciasDelBuscador(
    const std::string& texto) {
    std::vector<Buscador::Coincidencia> coincidencias;

    // EL TEXTO VACIO Y EL TEXTO BUSCADO SON DOS CAMINOS
    //
    // Con el texto vacio se listan los turnos que la accion puede operar; con
    // un texto, se busca en la fila completa de TODOS los turnos (el texto
    // puede ser el estado: "Cancelado" tiene que encontrar los cancelados).
    const std::string buscado = Utils::sinTildes(Utils::aMinusculas(Utils::trim(texto)));
    const bool sinTexto = buscado.empty();

    for (const Turno& turno : _turnos.listar()) {
        if (sinTexto) {
            if (!laAccionPuedeOperar(turno)) {
                continue;
            }
        } else if (!laFilaContiene(turno, buscado)) {
            continue;
        }
        // LA COINCIDENCIA DEVUELVE EL ID CON LA FILA DEL BUSCADOR
        //
        // Las celdas son fecha, hora, paciente, medico y estado (sin id, que
        // viaja en `first`): son las que hacen falta para reconocer el turno
        // en una linea sin confundir el id con el numero posicional.
        coincidencias.push_back({turno.getId(), filaDelBuscadorDe(turno, _pacientes, _medicos)});
    }
    return coincidencias;
}

bool PantallaTurnos::laAccionPuedeOperar(const Turno& turno) const {
    // EL DETALLE PUEDE VER CUALQUIER TURNO
    //
    // Un turno cancelado se puede VER: es su historia. Lo que no se puede es
    // operarlo.
    if (_accion == Accion::Detalle) {
        return true;
    }

    // LAS TRES ACCIONES QUE CAMBIAN EL TURNO SOLO OPERAN TURNOS ACTIVOS
    //
    // Es la misma regla del dominio: `ServicioTurnos::cancelar`,
    // `reprogramar` y `modificarTurno` rechazan un turno que no esta
    // `Activo` ("solo un turno activo se puede..."). Mostrar solo los que se
    // pueden usar evita que el usuario elija uno y el error le vuelva.
    return turno.getEstado() == EstadoTurno::Activo;
}

bool PantallaTurnos::laFilaContiene(const Turno& turno, const std::string& buscado) const {
    // LA FILA COMPLETA DEL TURNO, EN MINUSCULAS Y SIN TILDES
    //
    // El texto buscado ya viene en esa forma: la comparacion no distingue
    // mayusculas ("ana" encuentra "Ana García") ni tildes ("garcia" encuentra
    // "García", "Cardiologia" encuentra "Cardiología").
    const std::string fila = Utils::sinTildes(
        Utils::aMinusculas(filaCompletaComoTexto(turno, _pacientes, _medicos)));
    return fila.find(buscado) != std::string::npos;
}

// ---------------------------------------------------------------------------
// El turno elegido
// ---------------------------------------------------------------------------

void PantallaTurnos::confirmarId() {
    // EL ID VIENE DEL BUSCADOR
    //
    // El buscador solo ofrece turnos que EXISTEN (los busca en el
    // repositorio), asi que el chequeo de abajo no deberia disparar nunca.
    // Se deja igual: es la red de contencion contra un dato raro.
    const int id = _buscador ? _buscador->idElegido() : -1;
    Turno turno;
    if (id < 0 || !_turnos.buscarPorId(id, turno)) {
        // EL TURNO NO EXISTE
        //
        // El mensaje es el de la excepcion del DOMINIO: la pantalla no
        // escribe su propia version de "no existe".
        avisar(EntidadNoExisteException(id, "Turno").what());
        irA(Vista::Menu);
        return;
    }

    _idTurno = id;
    _turno = turno;

    switch (_accion) {
        case Accion::Cancelar:
            // LA CANCELACION PIDE CONFIRMACION
            //
            // Son dos pasos: primero se elige el turno, despues la
            // confirmacion. El turno se cancela SOLO cuando el usuario dice
            // "Si".
            _confirmacion = std::make_unique<Confirmacion>("Cancelar el turno #"
                                                           + std::to_string(id) + "?");
            // La confirmacion se dibuja en unas filas conocidas: se lo dice
            // para que su hit-testing del raton funcione.
            _confirmacion->definirFilaInicial(FILA_INICIAL_CONFIRMACION);
            irA(Vista::Confirmar);
            return;

        case Accion::Reprogramar: {
            // LA FECHA Y LA HORA NUEVAS
            //
            // Los dos campos arrancan VACIOS: lo que se reprograma es una
            // fecha y una hora nuevas, y escribirlas de cero evita que el
            // usuario reprograme a la hora que ya tiene sin querer.
            std::vector<std::unique_ptr<Campo>> campos;
            campos.push_back(std::make_unique<Campo>("fecha", "", validadorDeFecha()));
            campos.push_back(std::make_unique<Campo>(ETIQUETA_HORA, "", validadorDeHora()));
            abrirFormulario(std::move(campos));
            return;
        }

        case Accion::Modificar: {
            // EL FORMULARIO DE MODIFICAR ARRANCA CON LOS DATOS VIEJOS
            //
            // El consultorio y la duracion son los que tiene el turno: lo
            // que se modifica es SU valor. La especialidad tambien
            // arranca con la del turno (en el selector).
            std::vector<std::unique_ptr<Campo>> campos;
            campos.push_back(std::make_unique<Campo>("consultorio", turno.getConsultorio(),
                                                     validadorDeConsultorio()));
            campos.push_back(std::make_unique<Campo>("duracion",
                                                     std::to_string(turno.getDuracionMin()),
                                                     validadorDeDuracion()));
            _indiceEspecialidad = indiceDeEspecialidad(turno.getEspecialidad());
            abrirFormulario(std::move(campos));
            return;
        }

        case Accion::Detalle:
            // LA FICHA DEL TURNO
            //
            // El turno ya esta cargado: la ficha lo muestra entero, con el
            // turno que lo reemplazo y el turno al que reemplazo.
            irA(Vista::Detalle);
            return;

        case Accion::Agendar:
            // No deberia llegar aca: "agendar" no pasa por el buscador.
            irA(Vista::Menu);
            return;
    }
}

// ---------------------------------------------------------------------------
// Lo que hace cada accion
// ---------------------------------------------------------------------------

void PantallaTurnos::ejecutarAccion(const DatosFormulario& datos) {
    try {
        switch (_accion) {
            case Accion::Agendar:
                agendarTurno(datos);
                return;
            case Accion::Reprogramar:
                reprogramarTurno(datos);
                return;
            case Accion::Modificar:
                modificarTurno(datos);
                return;
            case Accion::Cancelar:
                // No deberia llegar aca: la cancelacion tiene su propio
                // camino (la confirmacion).
                irA(Vista::Menu);
                return;
            case Accion::Detalle:
                // No deberia llegar aca: el detalle no pasa por el
                // formulario.
                irA(Vista::Menu);
                return;
        }
    } catch (const ExcepcionSistema& error) {
        // EL ERROR ES EL DEL SERVICIO
        //
        // La pantalla no reimplementa ninguna regla: muestra EXACTAMENTE el
        // mensaje de la excepcion. Y vuelve al formulario, que es donde se
        // corrige lo que esta mal.
        avisar(error.what());
        irA(Vista::Formulario);
    }
}

void PantallaTurnos::agendarTurno(const DatosFormulario& datos) {
    // EL ID LO PROPONE EL REPOSITORIO
    //
    // El turno se construye con el id que dice `proximoId()`: es la misma
    // regla que usa el resto del sistema (decision R4) y la que garantiza
    // que dos turnos no tengan el mismo id.
    //
    // LA ESPECIALIDAD ES LA ELEGIDA ANTES DEL MEDICO
    //
    // El medico que se eligio salio del buscador FILTRADO por la
    // especialidad, asi que el turno sale con la del medico por
    // construccion: la regla 2b no se puede violar desde la interfaz.
    const Turno turno(_turnos.proximoId(),
                      datos.idMedico,
                      datos.idPaciente,
                      especialidadDesdeCodigo(datos.especialidad),
                      fechaCruda(datos.fecha),
                      horaCruda(datos.hora),
                      std::stoi(datos.duracion),
                      datos.consultorio);

    // TODAS LAS REGLAS SON DEL SERVICIO
    //
    // Si el paciente esta dado de baja, si el medico no atiende esa
    // especialidad, si la fecha ya paso o si el horario esta ocupado, el
    // servicio lo dice con su excepcion y la pantalla muestra ese mensaje.
    _servicioTurnos.agendar(turno);

    avisarExito("Turno #" + std::to_string(turno.getId()) + " agendado.");
    irA(Vista::Menu);
}

void PantallaTurnos::reprogramarTurno(const DatosFormulario& datos) {
    // LA REPROGRAMACION CREA UN TURNO NUEVO
    //
    // El id del turno nuevo lo devuelve el servicio (que es el que pide el
    // id al repositorio): sin el, el mensaje "Nuevo turno #32." no se
    // puede armar.
    const int idNuevo = _servicioTurnos.reprogramar(_idTurno, fechaCruda(datos.fecha),
                                                     horaCruda(datos.hora));

    avisarExito("Turno #" + std::to_string(_idTurno) + " reprogramado. Nuevo turno #"
                + std::to_string(idNuevo) + ".");
    irA(Vista::Menu);
}

void PantallaTurnos::modificarTurno(const DatosFormulario& datos) {
    // SOLO CAMBIAN EL CONSULTORIO, LA DURACION Y LA ESPECIALIDAD
    //
    // La fecha y la hora NO se tocan: moverlas es reprogramar, y
    // reprogramar crea un turno nuevo con su propio historial.
    _servicioTurnos.modificarTurno(_idTurno, datos.consultorio, std::stoi(datos.duracion),
                                   especialidadDesdeCodigo(datos.especialidad));

    avisarExito("Turno #" + std::to_string(_idTurno) + " modificado.");
    irA(Vista::Menu);
}

void PantallaTurnos::ejecutarCancelacion() {
    try {
        _servicioTurnos.cancelar(_idTurno);
        avisarExito("Turno #" + std::to_string(_idTurno) + " cancelado.");
        irA(Vista::Menu);
    } catch (const ExcepcionSistema& error) {
        // EL ERROR ES EL DEL SERVICIO
        //
        // Un turno que no esta activo no se puede cancelar: el mensaje es
        // el del servicio y la pantalla vuelve a la vista del buscador, que
        // es donde se elige otro turno.
        avisar(error.what());
        irA(Vista::Busqueda);
    }
}

// ---------------------------------------------------------------------------
// La busqueda
//
// LA BUSQUEDA ES DE DOS PASOS
//
// Primero se elige el CRITERIO (el menu) y despues se escribe el VALOR (el
// campo). Es la decision 5 del proyecto: un buscador multi-campo obliga a
// decidir que campo se busca y es mas dificil de usar.
//
// LAS REGLAS SON LAS DEL DOMINIO
//
// La especialidad se busca por CODIGO ("CARD") y el estado por su texto
// ("Activo"): los dos los valida el dominio (`especialidadDesdeCodigo` y
// `estadoDesdeTexto`), asi que su error se muestra como el de cualquier
// otro dato.
//
// El paciente y el medico se buscan por NOMBRE: la coincidencia es
// PARCIAL e insensible a mayusculas, y es la del repositorio
// (`buscarPorNombre`), no una regla nueva de la pantalla.
// ---------------------------------------------------------------------------

void PantallaTurnos::abrirCriterio() {
    _aplicacion.contexto().limpiarMensaje();
    irA(Vista::Criterio);
}

std::string PantallaTurnos::etiquetaDeCriterio(Criterio criterio) const {
    switch (criterio) {
        case Criterio::Id:
            return "id";
        case Criterio::Paciente:
            return "paciente";
        case Criterio::Medico:
            return "medico";
        case Criterio::Especialidad:
            return "especialidad";
        case Criterio::Consultorio:
            return "consultorio";
        case Criterio::Estado:
            return "estado";
    }
    return "";
}

Campo::Validador PantallaTurnos::validadorDeCriterio(Criterio criterio) const {
    switch (criterio) {
        case Criterio::Id:
            return validadorDeId();

        case Criterio::Especialidad:
            // LA ESPECIALIDAD SE BUSCA POR CODIGO
            //
            // El codigo es el dato que viaja en el archivo, asi que es el
            // que se escribe. El dominio dice si existe.
            return [](const std::string& texto) -> std::string {
                try {
                    (void)especialidadDesdeCodigo(texto);
                } catch (const DatoInvalidoException& error) {
                    return error.motivo();
                }
                return "";
            };

        case Criterio::Estado:
            // EL ESTADO SE BUSCA POR SU TEXTO
            //
            // El texto es el que ve el usuario ("Activo", "Cancelado",
            // "Reprogramado"). El dominio dice si existe.
            return [](const std::string& texto) -> std::string {
                try {
                    (void)estadoDesdeTexto(texto);
                } catch (const DatoInvalidoException& error) {
                    return error.motivo();
                }
                return "";
            };

        case Criterio::Paciente:
        case Criterio::Medico:
        case Criterio::Consultorio:
        default:
            // Un texto libre: lo que importa es que no este vacio.
            return [](const std::string& texto) -> std::string {
                if (!Utils::esNoVacio(texto)) {
                    return "el valor a buscar no puede estar vacio";
                }
                return "";
            };
    }
}

void PantallaTurnos::iniciarBusqueda(Criterio criterio) {
    _criterioElegido = criterio;
    _campoValor = std::make_unique<Campo>("Valor a buscar", "", validadorDeCriterio(criterio));
    irA(Vista::Valor);
}

void PantallaTurnos::confirmarValor() {
    const std::string valor = _campoValor->valor();
    try {
        _filasResultado = buscarPorCriterio(_criterioElegido, valor);
    } catch (const ExcepcionSistema& error) {
        // EL VALOR NO ES VALIDO PARA EL CRITERIO
        //
        // El campo ya lo habia avisado (su validador pregunta al
        // dominio), asi que esto es la red de contencion: el mensaje se
        // muestra y el usuario vuelve a escribir el valor.
        avisar(error.what());
        irA(Vista::Valor);
        return;
    }
    irA(Vista::Resultados);
}

std::vector<std::vector<std::string>> PantallaTurnos::buscarPorCriterio(Criterio criterio,
                                                                         const std::string& valor) const {
    std::vector<std::vector<std::string>> filas;

    switch (criterio) {
        case Criterio::Id: {
            const int id = idDesdeTexto(valor);
            if (id < 0) {
                return filas;
            }
            Turno turno;
            if (_turnos.buscarPorId(id, turno)) {
                filas.push_back(filaDe(turno, _pacientes, _medicos));
            }
            return filas;
        }

        case Criterio::Paciente: {
            // POR NOMBRE, CON LA REGLA DEL REPOSITORIO
            //
            // La coincidencia es parcial e insensible a mayusculas: la
            // pregunta el repositorio, que es quien tiene el conjunto.
            for (const Paciente& paciente : _pacientes.buscarPorNombre(valor)) {
                for (const Turno& turno : _servicioTurnos.turnosDePaciente(paciente.getId())) {
                    filas.push_back(filaDe(turno, _pacientes, _medicos));
                }
            }
            return filas;
        }

        case Criterio::Medico: {
            for (const Medico& medico : _medicos.buscarPorNombre(valor)) {
                for (const Turno& turno : _servicioTurnos.turnosDeMedico(medico.getId())) {
                    filas.push_back(filaDe(turno, _pacientes, _medicos));
                }
            }
            return filas;
        }

        case Criterio::Especialidad: {
            const Especialidad especialidad = especialidadDesdeCodigo(valor);
            for (const Turno& turno : _servicioTurnos.turnosDeEspecialidad(especialidad)) {
                filas.push_back(filaDe(turno, _pacientes, _medicos));
            }
            return filas;
        }

        case Criterio::Consultorio: {
            // EL CONSULTORIO SE COMPARA EXACTO, IGNORANDO MAYUSCULAS
            //
            // El consultorio es un valor de campo ("A-1"), no un nombre: se
            // busca el que es, no los que lo contienen.
            const std::string buscado = Utils::aMinusculas(Utils::trim(valor));
            for (const Turno& turno : _turnos.listar()) {
                if (Utils::aMinusculas(turno.getConsultorio()) == buscado) {
                    filas.push_back(filaDe(turno, _pacientes, _medicos));
                }
            }
            return filas;
        }

        case Criterio::Estado: {
            const EstadoTurno estado = estadoDesdeTexto(valor);
            for (const Turno& turno : _turnos.listar()) {
                if (turno.getEstado() == estado) {
                    filas.push_back(filaDe(turno, _pacientes, _medicos));
                }
            }
            return filas;
        }
    }
    return filas;
}

// ---------------------------------------------------------------------------
// Los mensajes
// ---------------------------------------------------------------------------

void PantallaTurnos::avisar(const std::string& texto) {
    // El mensaje vive en el CONTEXTO: es lo que la pantalla anterior va a
    // mostrar cuando el usuario vuelva.
    _aplicacion.contexto().mostrarMensaje(Mensaje::error(texto));
}

void PantallaTurnos::avisarExito(const std::string& texto) {
    _aplicacion.contexto().mostrarMensaje(Mensaje::exito(texto));
}

const Mensaje& PantallaTurnos::mensajeActual() const {
    return _aplicacion.contexto().mensaje();
}

// ---------------------------------------------------------------------------
// El dibujo
// ---------------------------------------------------------------------------

ftxui::Element PantallaTurnos::encabezado() const {
    ftxui::Element elemento = ftxui::text(_aplicacion.titulo() + " - " + _titulo);
    if (const auto color = _tema.colorDe(Rol::Titulo)) {
        elemento = elemento | ftxui::color(aFtxui(*color)) | ftxui::bold;
    }
    return elemento;
}

ftxui::Element PantallaTurnos::lineaOpcion(const Menu& menu, int indice) const {
    // EL DIGITO CON EL COLOR DE REALCE
    //
    // Es la tecla que hay que apretar: la linea la dibuja el helper
    // compartido (ver `ui/Dibujo.h`), asi que es la misma en toda la
    // aplicacion.
    return lineaDeOpcion(_tema, std::string(1, menu.atajoDe(indice)),
                          menu.etiquetas()[static_cast<std::size_t>(indice)],
                          indice == menu.seleccion());
}

ftxui::Element PantallaTurnos::lineaNumeroSelector() const {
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

ftxui::Element PantallaTurnos::lineaCampo(const Campo& campo, bool enfocado) const {
    // LA ETIQUETA Y EL VALOR CON ROLES DISTINTOS
    //
    // Se lee de un vistazo que parte de la linea es el rotulo y que parte es
    // el dato (ver `ui/Dibujo.h`).
    ftxui::Element elemento = lineaDeCampo(_tema, campo.etiqueta(), campo.textoEnPantalla());
    if (enfocado) {
        elemento = elemento | ftxui::inverted;
    }
    return elemento;
}

ftxui::Element PantallaTurnos::lineaBuscador() const {
    // EL CAMPO DEL BUSCADOR
    //
    // Se invierte cuando el foco esta en el TEXTO: es la misma convencion
    // de los demas campos (el foco se ve invertido).
    ftxui::Element elemento = ftxui::text("  " + _buscador->lineaDelCampo());
    if (_buscador->focoEnElTexto()) {
        elemento = elemento | ftxui::inverted;
    }
    return elemento;
}

ftxui::Element PantallaTurnos::lineaError(const std::string& texto) const {
    ftxui::Element elemento = ftxui::text("      " + texto);
    if (const auto color = _tema.colorDe(Rol::Error)) {
        elemento = elemento | ftxui::color(aFtxui(*color));
    }
    return elemento;
}

ftxui::Element PantallaTurnos::lineaMensaje() const {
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

ftxui::Element PantallaTurnos::lineaFormulario() const {
    ftxui::Elements lineas;

    // LO QUE LA PANTALLA TRATA
    //
    // En el flujo de "agendar" el paciente, la especialidad y el medico ya
    // estan elegidos: se muestran arriba del formulario, con el color de
    // realce, para que se vea sobre que se esta reservando. Sus ids van con
    // el color secundario: son una referencia, no el dato.
    for (const ftxui::Element& elemento : lineasDeLoElegido()) {
        lineas.push_back(elemento);
    }

    for (std::size_t i = 0; i < _campos.size(); ++i) {
        lineas.push_back(lineaCampo(*_campos[i], i == _indiceCampo));
        // EL ERROR VA DEBAJO DEL CAMPO
        //
        // El error describe el ultimo intento y el texto NO se borra: el
        // usuario tiene que corregir lo que escribio, no volver a escribirlo.
        if (!_campos[i]->error().empty()) {
            lineas.push_back(lineaError(_campos[i]->error()));
        }
    }
    return ftxui::vbox(std::move(lineas));
}

ftxui::Element PantallaTurnos::lineaConfirmacion() const {
    ftxui::Elements lineas;
    if (_confirmacion) {
        lineas.push_back(ftxui::text("  " + _confirmacion->pregunta()));
        // LAS DOS OPCIONES EN DOS FILAS
        //
        // Una por fila, como en todos los otros menus: asi la pantalla sabe
        // en que fila esta cada una y puede traducir el clic del raton al
        // atajo que corresponde.
        lineas.push_back(ftxui::text("  1. Si"));
        lineas.push_back(ftxui::text("  2. No"));
    }
    return ftxui::vbox(std::move(lineas));
}

ftxui::Element PantallaTurnos::lineaConfirmacionEjemplo() const {
    ftxui::Elements lineas;
    if (_confirmacionEjemplo) {
        lineas.push_back(ftxui::text("  " + _confirmacionEjemplo->pregunta()));
        // LAS DOS OPCIONES EN DOS FILAS (como en la confirmacion de la baja).
        lineas.push_back(ftxui::text("  1. Si"));
        lineas.push_back(ftxui::text("  2. No"));
    }
    return ftxui::vbox(std::move(lineas));
}

ftxui::Element PantallaTurnos::tablaDe(const std::vector<Tabla::Fila>& filas,
                                       const std::vector<std::string>& cabeceras) const {
    Tabla tabla(cabeceras);
    for (const Tabla::Fila& fila : filas) {
        tabla.agregarFila(fila);
    }
    return tabla.renderizar();
}

ftxui::Element PantallaTurnos::tablaDeConScroll(const std::vector<Tabla::Fila>& filas,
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

int PantallaTurnos::lineasInferiores(bool conError) const {
    return (conError ? 1 : 0) + (!mensajeActual().esVacio() ? 1 : 0) + 1;
}

void PantallaTurnos::actualizarScrollLectura() {
    const int lineasArriba = 2; // encabezado + separador
    const int abajo = lineasInferiores(false);
    if (_vista == Vista::Listado) {
        const int total = static_cast<int>(_turnos.listar().size());
        const int visibles = filasVisiblesParaLista(
            Terminal::alto(), lineasArriba + Tabla::LINEAS_MARCO, abajo, total);
        _scroll.actualizar(total, visibles);
    } else if (_vista == Vista::Resultados) {
        const int total = static_cast<int>(_filasResultado.size());
        const int visibles = filasVisiblesParaLista(
            Terminal::alto(), lineasArriba + Tabla::LINEAS_MARCO, abajo, total);
        _scroll.actualizar(total, visibles);
    } else if (_vista == Vista::Detalle) {
        int total = 1 + Tabla::LINEAS_MARCO + 1; // titulo + tabla(1 fila)
        if (!avisoDeEspecialidad(_turno, _medicos).empty()) {
            total += 1;
        }
        if (_turno.getIdTurnoReemplazante() != -1) {
            total += 1;
            Turno reemplazo;
            if (_turnos.buscarPorId(_turno.getIdTurnoReemplazante(), reemplazo)) {
                total += 1;
            }
        }
        for (const Turno& otro : _turnos.listar()) {
            if (otro.getIdTurnoReemplazante() == _turno.getId()) {
                total += 1;
            }
        }
        const int visibles = filasVisiblesParaLista(Terminal::alto(), lineasArriba, abajo, total);
        _scroll.actualizar(total, visibles);
    }
}

// ---------------------------------------------------------------------------
// LO QUE LA PANTALLA TRATA
//
// En el flujo de "agendar" el paciente, la especialidad y el medico YA estan
// elegidos cuando se abre el formulario. El formulario solo pide lo demas
// (la fecha, la hora, la duracion y el consultorio), asi que sin esto el
// usuario no veria sobre que esta reservando.
//
// LOS DATOS ELEGIDOS VAN CON EL COLOR DE REALCE
//
// Son lo que la pantalla trata: tienen que saltar a la vista. Sus ids van
// con el color secundario, porque un id es una referencia y no un dato.
//
// SOLO EN EL FLUJO DE AGENDAR
//
// En los demas flujos (cancelar, reprogramar, modificar) no hay nada elegido
// todavia: las lineas serian ruido.
// ---------------------------------------------------------------------------
std::vector<ftxui::Element> PantallaTurnos::lineasDeLoElegido() const {
    std::vector<ftxui::Element> lineas;

    if (_accion != Accion::Agendar) {
        return lineas;
    }

    if (_idPacienteElegido >= 0) {
        lineas.push_back(lineaDeRealce(_tema, "Paciente",
                                       nombreDelPaciente(_idPacienteElegido, _pacientes),
                                       std::to_string(_idPacienteElegido)));
    }

    if (_especialidadElegida.has_value()) {
        lineas.push_back(
            lineaDeRealce(_tema, "Especialidad", descripcionDe(*_especialidadElegida)));
    }

    if (_idMedicoElegido >= 0) {
        lineas.push_back(lineaDeRealce(_tema, "Medico",
                                       nombreDelMedico(_idMedicoElegido, _medicos),
                                       std::to_string(_idMedicoElegido)));
    }

    return lineas;
}

// LO QUE LA PANTALLA TRATA, EN TEXTO PLANO
//
// Es el MISMO contenido que las lineas del formulario (el paciente, la
// especialidad y el medico ya elegidos), pero en texto plano: el modo sin
// terminal tiene que mostrar lo mismo que la terminal.
std::string PantallaTurnos::textoDeLoElegido() const {
    std::string salida;

    if (_accion != Accion::Agendar) {
        return salida;
    }

    if (_idPacienteElegido >= 0) {
        salida += "  Paciente: " + nombreDelPaciente(_idPacienteElegido, _pacientes) + " (#"
            + std::to_string(_idPacienteElegido) + ")\n";
    }

    if (_especialidadElegida.has_value()) {
        salida += "  Especialidad: " + descripcionDe(*_especialidadElegida) + "\n";
    }

    if (_idMedicoElegido >= 0) {
        salida += "  Medico: " + nombreDelMedico(_idMedicoElegido, _medicos) + " (#"
            + std::to_string(_idMedicoElegido) + ")\n";
    }

    return salida;
}

ftxui::Element PantallaTurnos::lineaListado(int lineasArriba) {
    // LAS FILAS CON SUS ROLES
    //
    // El id va con el rol secundario y la celda del estado con el color de su
    // estado: se ve de un vistazo que turnos estan cancelados.
    std::vector<Tabla::Fila> filas;
    for (const Turno& turno : _turnos.listar()) {
        filas.push_back(filaDeTabla(cabecerasDeTurno(), filaDe(turno, _pacientes, _medicos)));
    }
    return tablaDeConScroll(filas, cabecerasDeTurno(), lineasArriba);
}

ftxui::Element PantallaTurnos::lineaMenuVacio() const {
    // EL ESTADO VACIO ES UN MENU, NO UN MENSAJE
    //
    // Un listado sin turnos tiene una salida (cargar el ejemplo) y una
    // vuelta (volver). El menu se dibuja con el MISMO formato que todos
    // los otros menus de la aplicacion ("  N. Etiqueta").
    ftxui::Elements lineas;
    for (int i = 0; i < _menuVacio.cantidad(); ++i) {
        lineas.push_back(lineaOpcion(_menuVacio, i));
    }
    return ftxui::vbox(std::move(lineas));
}

ftxui::Element PantallaTurnos::lineaResultados(int lineasArriba) {
    if (_filasResultado.empty()) {
        return ftxui::text("  No hay coincidencias. 0: volver al menu.");
    }
    // LAS COINCIDENCIAS CON SUS ROLES
    //
    // La celda del estado va con el color de su estado: un turno cancelado
    // se ve de un vistazo, sin leer la palabra.
    return tablaDeConScroll(filasDeTabla(cabecerasDeTurno(), _filasResultado), cabecerasDeTurno(),
                            lineasArriba);
}

ftxui::Element PantallaTurnos::lineaDetalle(int lineasArriba) {
    ftxui::Elements lineas;

    lineas.push_back(ftxui::text("  Ficha de turno #" + std::to_string(_turno.getId())));

    // LA FILA DEL TURNO
    //
    // Todos los campos del turno, en las diez columnas de la
    // especificacion.
    Tabla tabla(cabecerasCompletasDeTurno());
    tabla.agregarFila(
        filaDeTabla(cabecerasCompletasDeTurno(), filaCompletaDe(_turno, _pacientes, _medicos)));
    for (ftxui::Element& linea : tabla.lineas()) {
        lineas.push_back(std::move(linea));
    }

    // EL AVISO DE LA ESPECIALIDAD
    //
    // Va DESPUES de la tabla: la tabla dice QUE especialidad tiene el turno,
    // y el aviso dice que el medico que lo atiende hoy tiene otra.
    const std::string aviso = avisoDeEspecialidad(_turno, _medicos);
    if (!aviso.empty()) {
        lineas.push_back(ftxui::text(aviso));
    }

    // EL TURNO REEMPLAZANTE
    //
    // Un turno reprogramado apunta al turno que lo reemplazo: ese es el
    // `idTurnoReemplazante`.
    if (_turno.getIdTurnoReemplazante() != -1) {
        lineas.push_back(
            ftxui::text("  idTurnoReemplazante: "
                        + std::to_string(_turno.getIdTurnoReemplazante())));
        Turno reemplazo;
        if (_turnos.buscarPorId(_turno.getIdTurnoReemplazante(), reemplazo)) {
            lineas.push_back(ftxui::text("  Reemplazante: " + resumenDe(reemplazo)));
        }
    }

    // EL TURNO QUE ESTE TURNO REEMPLAZO
    //
    // El turno NUEVO no guarda a quien reemplazo: el VIEJO es el que
    // apunta. Por eso se busca al turno que apunta a este.
    for (const Turno& otro : _turnos.listar()) {
        if (otro.getIdTurnoReemplazante() == _turno.getId()) {
            lineas.push_back(ftxui::text("  Reemplazado: " + resumenDe(otro)));
        }
    }

    return renderizarLineasConScroll(_tema, std::move(lineas), _scroll, Terminal::alto(),
                                     lineasArriba, lineasInferiores(false));
}

std::string PantallaTurnos::vacio(const std::string& queFalta) const {
    // EL ESTADO VACIO TIENE SALIDA
    //
    // Un mensaje que dice "no hay nada" y no dice como volver deja al
    // usuario atrapado: el mensaje dice las dos cosas.
    //
    // La salida (cargar el ejemplo) y la vuelta (volver) son las dos
    // opciones del menu del estado vacio.
    return "No hay " + queFalta + " para mostrar.";
}

ftxui::Element PantallaTurnos::renderizar() {
    ftxui::Elements lineas;

    lineas.push_back(encabezado());
    lineas.push_back(ftxui::separator());

    switch (_vista) {
        case Vista::Menu:
            // La opcion `i` del menu queda en la fila `filaInicial + i`: el
            // hit-testing del raton lo necesita.
            _menu.definirFilaInicial(static_cast<int>(lineas.size()));
            for (int i = 0; i < _menu.cantidad(); ++i) {
                lineas.push_back(lineaOpcion(_menu, i));
            }
            lineas.push_back(ftxui::separator());
            break;
        case Vista::Busqueda: {
            if (!_buscador) {
                break;
            }
            lineas.push_back(ftxui::text("  " + _buscador->titulo()));
            lineas.push_back(lineaBuscador());
            // La coincidencia `i` queda en la fila `filaInicial + i`: el
            // hit-testing del raton lo necesita.
            _buscador->definirFilaInicial(static_cast<int>(lineas.size()));
            _buscador->definirFilasVisibles(filasVisiblesParaLista(
                Terminal::alto(), static_cast<int>(lineas.size()),
                lineasInferiores(!_buscador->error().empty()), _buscador->cantidadDeLineas()));
            // EL DIBUJO DE LA LISTA ES EL COMPARTIDO
            //
            // Es el mismo que usa el motor CRUD (ver `ui/RenderDeSelector.h`):
            // asi el resaltado de la opcion elegida es el mismo en toda la
            // aplicacion.
            for (ftxui::Element& elemento : lineasDeBuscador(_tema, *_buscador)) {
                lineas.push_back(elemento);
            }
            if (!_buscador->error().empty()) {
                lineas.push_back(lineaError(_buscador->error()));
            }
            break;
        }
        case Vista::Formulario:
            lineas.push_back(lineaFormulario());
            break;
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
            // Es el mismo que usa el motor CRUD (ver `ui/RenderDeSelector.h`):
            // asi el resaltado de la opcion elegida es el mismo en toda la
            // aplicacion.
            for (ftxui::Element& elemento : lineasDeSelector(_tema, *_selector)) {
                lineas.push_back(elemento);
            }
            if (!_selector->error().empty()) {
                lineas.push_back(lineaError(_selector->error()));
            }
            break;
        }
        case Vista::Confirmar:
            lineas.push_back(lineaConfirmacion());
            break;
        case Vista::ConfirmarEjemplo:
            lineas.push_back(lineaConfirmacionEjemplo());
            break;
        case Vista::Listado:
            // EL ESTADO VACIO ES UN MENU
            //
            // Sin turnos, el listado no es una tabla: es un mensaje ("no hay
            // ...") mas un menu de DOS opciones ("cargar ejemplo" y "volver").
            // Con turnos, es la tabla de siempre.
            if (_turnos.listar().empty()) {
                lineas.push_back(ftxui::text("  " + vacio("turnos")));
                // La opcion `i` del menu vacio queda en la fila
                // `filaInicial + i`: el hit-testing del raton lo necesita.
                _menuVacio.definirFilaInicial(static_cast<int>(lineas.size()));
                lineas.push_back(lineaMenuVacio());
            } else {
                lineas.push_back(lineaListado(static_cast<int>(lineas.size())));
            }
            break;
        case Vista::Criterio:
            // La opcion `i` del menu de criterios queda en la fila
            // `filaInicial + i`: el hit-testing del raton lo necesita.
            _menuCriterios.definirFilaInicial(static_cast<int>(lineas.size()));
            for (int i = 0; i < _menuCriterios.cantidad(); ++i) {
                lineas.push_back(lineaOpcion(_menuCriterios, i));
            }
            lineas.push_back(ftxui::separator());
            break;
        case Vista::Valor:
            lineas.push_back(lineaCampo(*_campoValor, true));
            break;
        case Vista::Resultados:
            lineas.push_back(lineaResultados(static_cast<int>(lineas.size())));
            break;
        case Vista::Detalle:
            lineas.push_back(lineaDetalle(static_cast<int>(lineas.size())));
            break;
    }

    if (!mensajeActual().esVacio()) {
        lineas.push_back(lineaMensaje());
    }
    lineas.push_back(lineaDeAyuda(_tema, ayuda()));

    return ftxui::vbox(std::move(lineas));
}

std::string PantallaTurnos::ayuda() const {
    // LA AYUDA DICE COMO VOLVER
    //
    // Un mensaje que no dice como se vuelve deja al usuario atrapado. En las
    // vistas con un campo de texto el '0' solo vuelve si el campo esta
    // vacio, asi que la ayuda lo dice: el '0' puede ser un dato.
    switch (_vista) {
        case Vista::Menu:
            return "Flechas: mover   Enter: elegir   0: volver   Esc: volver";
        case Vista::Criterio:
            return "Flechas: mover   Enter: elegir   0: volver   Esc: volver";
        case Vista::Formulario:
            return "Tab: siguiente campo   Enter: confirmar   0: volver (campo vacio)   "
                   "Esc: volver";
        case Vista::Selector:
            // LA AYUDA DICE A DONDE VUELVE EL `Escape`
            //
            // En "modificar" el selector es un paso del formulario: el
            // `Escape` vuelve al formulario. En "agendar" el selector va
            // antes del formulario: el `Escape` cancela el flujo y vuelve al
            // menu del modulo.
            if (_accion == Accion::Agendar) {
                return "Flechas: mover   Numero: elegir   Enter: confirmar   "
                       "Esc: volver";
            }
            return "Flechas: mover   Numero: elegir   Enter: confirmar   "
                   "Esc: volver al formulario";
        case Vista::Busqueda:
            // LA AYUDA DE UN BUSCADOR DICE LOS DOS PASOS
            //
            // El buscador tiene dos focos: se escribe el texto (Enter busca)
            // y se elige de la lista (flechas o numero). El '0' vuelve SOLO
            // con el texto vacio, como en cualquier otro campo de texto (con
            // algo escrito el '0' es un dato).
            return "Enter: buscar   Flechas: elegir   Retroceso: corregir   "
                   "0: volver   Esc: volver";
        case Vista::Valor:
            return "Enter: confirmar   0: volver (campo vacio)   Esc: volver";
        case Vista::Confirmar:
            return "1: Si   2: No   0: volver   Esc: volver";
        case Vista::ConfirmarEjemplo:
            return "1: Si   2: No   0: volver   Esc: volver";
        case Vista::Listado:
            // En el listado VACIO las opciones son las del menu del estado
            // vacio; con turnos, el listado es de solo lectura.
            if (_turnos.listar().empty()) {
                return "1: cargar ejemplo   2: volver   0: volver   Esc: volver";
            }
            return "Flechas: desplazarse   0: volver   Esc: volver";
        case Vista::Resultados:
        case Vista::Detalle:
            return "Flechas: desplazarse   0: volver   Esc: volver";
    }
    return "";
}

// ---------------------------------------------------------------------------
// El texto plano (lo que se ve sin terminal)
// ---------------------------------------------------------------------------

const std::string& PantallaTurnos::nombreDeVista(Vista vista) {
    // Los nombres son ESTATICOS: son los mismos para todas las
    // pantallas y la referencia que se devuelve tiene que vivir mas que la
    // llamada.
    static const std::string menu = "Menu";
    static const std::string busqueda = "Busqueda";
    static const std::string formulario = "Formulario";
    static const std::string selector = "Selector";
    static const std::string confirmar = "Confirmar";
    static const std::string listado = "Listado";
    static const std::string criterio = "Criterio";
    static const std::string valor = "Valor";
    static const std::string resultados = "Resultados";
    static const std::string detalle = "Detalle";
    static const std::string confirmarEjemplo = "ConfirmarEjemplo";

    switch (vista) {
        case Vista::Menu:
            return menu;
        case Vista::Busqueda:
            return busqueda;
        case Vista::Formulario:
            return formulario;
        case Vista::Selector:
            return selector;
        case Vista::Confirmar:
            return confirmar;
        case Vista::Listado:
            return listado;
        case Vista::Criterio:
            return criterio;
        case Vista::Valor:
            return valor;
        case Vista::Resultados:
            return resultados;
        case Vista::Detalle:
            return detalle;
        case Vista::ConfirmarEjemplo:
            return confirmarEjemplo;
    }
    return menu;
}

const std::string& PantallaTurnos::vista() const {
    return nombreDeVista(_vista);
}

std::string PantallaTurnos::textoDeLaVista() const {
    std::string salida;

    switch (_vista) {
        case Vista::Menu: {
            for (int i = 0; i < _menu.cantidad(); ++i) {
                salida += "  " + std::string(1, _menu.atajoDe(i)) + ". "
                    + _menu.etiquetas()[static_cast<std::size_t>(i)] + "\n";
            }
            return salida;
        }
        case Vista::Criterio: {
            for (int i = 0; i < _menuCriterios.cantidad(); ++i) {
                salida += "  " + std::string(1, _menuCriterios.atajoDe(i)) + ". "
                    + _menuCriterios.etiquetas()[static_cast<std::size_t>(i)] + "\n";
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
        case Vista::Formulario: {
            // LO QUE LA PANTALLA TRATA
            //
            // Las mismas lineas que van arriba del formulario (el paciente,
            // la especialidad y el medico ya elegidos).
            salida += textoDeLoElegido();
            for (std::size_t i = 0; i < _campos.size(); ++i) {
                salida +=
                    "  " + _campos[i]->etiqueta() + ": " + _campos[i]->textoEnPantalla() + "\n";
                if (!_campos[i]->error().empty()) {
                    salida += "      " + _campos[i]->error() + "\n";
                }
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
        case Vista::Confirmar: {
            if (_confirmacion) {
                salida += "  " + _confirmacion->pregunta() + "\n";
                salida += "  1. Si\n";
                salida += "  2. No\n";
            }
            return salida;
        }
        case Vista::ConfirmarEjemplo: {
            if (_confirmacionEjemplo) {
                salida += "  " + _confirmacionEjemplo->pregunta() + "\n";
                salida += "  1. Si\n";
                salida += "  2. No\n";
            }
            return salida;
        }
        case Vista::Valor: {
            if (!_campoValor) {
                return salida;
            }
            salida += "  " + _campoValor->etiqueta() + ": " + _campoValor->textoEnPantalla() + "\n";
            if (!_campoValor->error().empty()) {
                salida += "      " + _campoValor->error() + "\n";
            }
            return salida;
        }
        case Vista::Listado: {
            const std::vector<Turno> turnos = _turnos.listar();
            for (const Turno& turno : turnos) {
                const std::vector<std::string> fila = filaDe(turno, _pacientes, _medicos);
                for (std::size_t i = 0; i < fila.size(); ++i) {
                    if (i > 0) {
                        salida += " | ";
                    }
                    salida += fila[i];
                }
                salida += "\n";
            }
            if (turnos.empty()) {
                // EL ESTADO VACIO ES UN MENU
                //
                // El texto plano conserva el formato del menu ("  N.
                // Etiqueta"), asi que lo que se ve sin terminal es lo mismo
                // que lo que se ve en la terminal.
                salida += "  " + vacio("turnos") + "\n";
                for (int i = 0; i < _menuVacio.cantidad(); ++i) {
                    salida += "  " + std::string(1, _menuVacio.atajoDe(i)) + ". "
                        + _menuVacio.etiquetas()[static_cast<std::size_t>(i)] + "\n";
                }
            }
            return salida;
        }
        case Vista::Resultados: {
            for (const std::vector<std::string>& fila : _filasResultado) {
                for (std::size_t i = 0; i < fila.size(); ++i) {
                    if (i > 0) {
                        salida += " | ";
                    }
                    salida += fila[i];
                }
                salida += "\n";
            }
            if (_filasResultado.empty()) {
                salida += "  No hay coincidencias. 0: volver al menu.\n";
            }
            return salida;
        }
        case Vista::Detalle: {
            salida += "  Ficha de turno #" + std::to_string(_turno.getId()) + "\n";
            // La ficha muestra el turno ENTERO: la fila completa, con las
            // diez columnas de la especificacion.
            const std::vector<std::string> fila = filaCompletaDe(_turno, _pacientes, _medicos);
            for (std::size_t i = 0; i < fila.size(); ++i) {
                if (i > 0) {
                    salida += " | ";
                }
                salida += fila[i];
            }
            salida += "\n";
            // EL AVISO DE LA ESPECIALIDAD
            //
            // El mismo aviso que se ve en el render de FTXUI: los dos
            // renderes tienen que decir lo mismo.
            const std::string aviso = avisoDeEspecialidad(_turno, _medicos);
            if (!aviso.empty()) {
                salida += aviso + "\n";
            }
            if (_turno.getIdTurnoReemplazante() != -1) {
                salida += "  idTurnoReemplazante: "
                    + std::to_string(_turno.getIdTurnoReemplazante()) + "\n";
                Turno reemplazo;
                if (_turnos.buscarPorId(_turno.getIdTurnoReemplazante(), reemplazo)) {
                    salida += "  Reemplazante: " + resumenDe(reemplazo) + "\n";
                }
            }
            for (const Turno& otro : _turnos.listar()) {
                if (otro.getIdTurnoReemplazante() == _turno.getId()) {
                    salida += "  Reemplazado: " + resumenDe(otro) + "\n";
                }
            }
            return salida;
        }
    }
    return salida;
}

std::string PantallaTurnos::vistaTextoPlano() const {
    // SOLO LA VISTA
    //
    // Es lo que se ve ahora, sin el encabezado ni la ayuda: es lo que
    // necesita el test para comprobar que la vista muestra lo que tiene que
    // mostrar.
    return textoDeLaVista();
}

std::string PantallaTurnos::textoPlano() const {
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

std::unique_ptr<Pantalla> crearPantallaTurnos(Aplicacion& aplicacion,
                                               RepositorioTurnos& turnos,
                                               RepositorioPacientes& pacientes,
                                               RepositorioMedicos& medicos,
                                               ServicioTurnos& servicioTurnos) {
    return std::make_unique<PantallaTurnos>(aplicacion, turnos, pacientes, medicos,
                                             servicioTurnos);
}

} // namespace Pantallas
} // namespace ui
