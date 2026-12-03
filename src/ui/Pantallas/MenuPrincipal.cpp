#include "ui/Pantallas/MenuPrincipal.h"

#include "entities/Turno.h"
#include "ui/Aplicacion.h"
#include "ui/ColorFtxui.h"
#include "ui/Contexto.h"
#include "ui/Dibujo.h"
#include "ui/Mensaje.h"
#include "ui/Pantallas/AcercaDe.h"
#include "ui/Pantallas/Calendario.h"
#include "ui/Pantallas/Configuracion.h"
#include "ui/Pantallas/Pacientes.h"
#include "ui/Pantallas/Medicos.h"
#include "ui/Pantallas/Reportes.h"
#include "ui/Pantallas/Tema.h"
#include "ui/Pantallas/Turnos.h"
#include "ui/Reloj.h"

#include <ftxui.hpp>

#include <cstddef>
#include <string>
#include <utility>

namespace ui {
namespace Pantallas {
namespace {

constexpr std::size_t ANCHO_COLUMNA_ETIQUETA = 20;

std::string descripcionDe(char atajo) {
    switch (atajo) {
        case '1':
            return "Altas, bajas, modificaciones y fichas";
        case '2':
            return "Especialidades, legajos y fichas";
        case '3':
            return "Agendar, reprogramar, cancelar y detalle";
        case '4':
            return "Por fecha, persona, especialidad y ocupacion";
        case '5':
            return "Vista mensual, mapa de calor y agenda";
        case '6':
            return "Datos de ejemplo y ajustes del sistema";
        case '7':
            return "Informacion del sistema y atajos";
        case '8':
            return "Cambiar paleta oscuro, claro o sin color";
        case '0':
            return "Cerrar la aplicacion";
        default:
            return "";
    }
}

std::string rellenarADerecha(const std::string& texto, std::size_t ancho) {
    if (texto.size() >= ancho) {
        return texto + "  ";
    }
    return texto + std::string(ancho - texto.size(), ' ');
}

ftxui::Element espaciadorHorizontal() {
    return ftxui::text("") | ftxui::xflex;
}

} // namespace

MenuPrincipal::MenuPrincipal(Aplicacion& aplicacion)
    : _aplicacion(aplicacion), _menu("Sistema de Turnos") {
    // El atajo es el numero que se escribe (decision D28) y el '0' es
    // "Volver" en todos los niveles (aca, "Salir").
    _menu.agregar('1', "Pacientes", [this]() { abrirPacientes(); });
    _menu.agregar('2', "Medicos", [this]() { abrirMedicos(); });
    _menu.agregar('3', "Turnos", [this]() { abrirTurnos(); });
    _menu.agregar('4', "Reportes", [this]() { abrirReportes(); });
    _menu.agregar('5', "Calendario", [this]() { abrirCalendario(); });
    _menu.agregar('6', "Configuracion", [this]() { abrirConfiguracion(); });
    _menu.agregar('7', "Acerca de", [this]() { abrirAcercaDe(); });
    _menu.agregar('8', "Tema", [this]() { abrirTema(); });
    _menu.agregar('0', "Salir", [this]() { _aplicacion.salir(); });

    // El menu se dibuja a partir de la fila FILA_INICIAL: el hit-testing del
    // raton lo necesita para saber que opcion se toco.
    _menu.definirFilaInicial(FILA_INICIAL);
}

std::string MenuPrincipal::titulo() const {
    return "Menu principal";
}

void MenuPrincipal::abrirPacientes() {
    // Los repositorios y el servicio salen del CONTEXTO: la pantalla no
    // recibe collaborators por parametro, los pide al contexto de la
    // aplicacion.
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaPacientes(app, app.contexto().pacientes(),
                                    app.contexto().servicioTurnos());
    });
}

void MenuPrincipal::abrirMedicos() {
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaMedicos(app, app.contexto().medicos(),
                                       app.contexto().servicioTurnos());
    });
}

void MenuPrincipal::abrirTurnos() {
    // LA PANTALLA DE TURNOS NECESITA LOS TRES REPOSITORIOS
    //
    // El de turnos para listar y para leer, el de pacientes y el de medicos
    // para resolver los NOMBRES de la tabla (el turno guarda los ids, no
    // los nombres) y el servicio, que es donde estan las reglas.
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaTurnos(app, app.contexto().turnos(), app.contexto().pacientes(),
                                   app.contexto().medicos(), app.contexto().servicioTurnos());
    });
}

void MenuPrincipal::abrirReportes() {
    // LA PANTALLA DE REPORTES NECESITA LOS DOS REPOSITORIOS DE PERSONAS
    //
    // Los de pacientes y de medicos para resolver los NOMBRES de las
    // tablas (el turno guarda los ids, no los nombres) y el servicio, que
    // es donde estan las consultas de los reportes.
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaReportes(app, app.contexto().pacientes(), app.contexto().medicos(),
                                      app.contexto().servicioTurnos());
    });
}

void MenuPrincipal::abrirCalendario() {
    // LA PANTALLA DE CALENDARIO NECESITA LOS DOS REPOSITORIOS DE PERSONAS
    //
    // Los de pacientes y de medicos para resolver los NOMBRES de la tabla
    // del detalle del dia (el turno guarda los ids, no los nombres) y el
    // servicio, que es donde estan las consultas de los turnos.
    //
    // Y LA FECHA DE HOY
    //
    // La pantalla NO la consulta: la RECIBE. Aca se le pasa la del reloj
    // del sistema (ver `ui/Reloj.h`), asi que la pantalla no tiene una regla
    // que no sea la suya y los tests pueden fijarla.
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaCalendario(app, app.contexto().pacientes(), app.contexto().medicos(),
                                       app.contexto().servicioTurnos(), ui::hoyDelSistema());
    });
}

void MenuPrincipal::abrirConfiguracion() {
    // LA PANTALLA DE CONFIGURACION
    //
    // No necesita nada del contexto: el toggle de los colores escribe el
    // estado COMPARTIDO de la paleta (ver `ui::Theme`) y la carga de datos de
    // ejemplo usa el contexto (que es donde estan los repositorios).
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaConfiguracion(app);
    });
}

void MenuPrincipal::abrirAcercaDe() {
    // LA PANTALLA DE "ACERCA DE"
    //
    // Es de SOLO LECTURA: no necesita ni el contexto ni ningun repositorio.
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaAcercaDe(app);
    });
}

void MenuPrincipal::abrirTema() {
    // LA PANTALLA DEL TEMA
    //
    // No necesita nada del contexto: el tema es un estado COMPARTIDO de la
    // paleta (ver `ui::Theme`), asi que la pantalla escribe ese estado y
    // todas las demas lo ven.
    _aplicacion.ir([](ui::Aplicacion& app) {
        return crearPantallaTema(app);
    });
}

bool MenuPrincipal::manejar(const Evento& evento) {
    // El menu se encarga de todo: las flechas, Enter, los atajos y el clic.
    return _menu.aplicarEvento(evento);
}

std::string MenuPrincipal::textoPlano() const {
    std::string salida = _menu.textoPlano();
    const Mensaje& mensaje = _aplicacion.contexto().mensaje();
    if (!mensaje.esVacio()) {
        salida += "\n" + mensaje.texto();
    }
    return salida;
}

ftxui::Element MenuPrincipal::renderizar() {
    ftxui::Elements lineas;

    // Filas 0..4 (altura 5): banner superior con borde doble.
    lineas.push_back(bannerSuperior());
    // Fila 5 (altura 1): espacio entre banner y tarjetas KPI.
    lineas.push_back(ftxui::text(""));
    // Filas 6..9 (altura 4): fila de 4 tarjetas KPI con datos en vivo.
    lineas.push_back(filaKpis());
    // Fila 10 (altura 1): espacio entre tarjetas KPI y caja de modulos.
    lineas.push_back(ftxui::text(""));
    // Filas 11..23 (altura 13): caja de modulos con las 9 opciones en FILA_INICIAL + i.
    lineas.push_back(cajaModulos());

    // EL MENSAJE DE LA ULTIMA OPERACION
    //
    // Va debajo de la caja de modulos: es el resultado de lo que se hizo en la
    // pantalla anterior (por ejemplo, el alta de un paciente).
    const Mensaje& mensaje = _aplicacion.contexto().mensaje();
    if (!mensaje.esVacio()) {
        lineas.push_back(lineaMensaje());
    }

    lineas.push_back(lineaDeAyuda(_tema, "Flechas: mover   Enter: elegir   0: salir   Esc: salir"));

    return ftxui::vbox(std::move(lineas));
}

ftxui::Element MenuPrincipal::bannerSuperior() const {
    ftxui::Element titulo = ftxui::text(" " + _aplicacion.titulo()) | ftxui::bold;
    if (const auto color = _tema.colorDe(Rol::Titulo)) {
        titulo = titulo | ftxui::color(aFtxui(*color));
    }

    ftxui::Element subtitulo = ftxui::text("Panel principal ");
    if (const auto color = _tema.colorDe(Rol::Secundario)) {
        subtitulo = subtitulo | ftxui::color(aFtxui(*color));
    }

    ftxui::Element fecha = ftxui::text(" Fecha: " + hoyDelSistema().aTextoArgentino());
    if (const auto color = _tema.colorDe(Rol::Secundario)) {
        fecha = fecha | ftxui::color(aFtxui(*color));
    }

    ftxui::Element contenido = ftxui::vbox({
        ftxui::hbox({std::move(titulo), espaciadorHorizontal(), std::move(subtitulo)}),
        ftxui::separator(),
        std::move(fecha)
    });

    if (const auto color = _tema.colorDe(Rol::Titulo)) {
        return std::move(contenido) | ftxui::borderStyled(ftxui::DOUBLE, aFtxui(*color));
    }
    return std::move(contenido) | ftxui::borderDouble;
}

ftxui::Element MenuPrincipal::tarjetaKpi(const std::string& etiqueta,
                                         const std::string& valor,
                                         Rol rol) const {
    ftxui::Element lineaEtiqueta = ftxui::text(etiqueta);
    if (const auto color = _tema.colorDe(Rol::Secundario)) {
        lineaEtiqueta = std::move(lineaEtiqueta) | ftxui::color(aFtxui(*color));
    }

    ftxui::Element lineaValor = ftxui::text(valor) | ftxui::bold;
    if (const auto color = _tema.colorDe(rol)) {
        lineaValor = std::move(lineaValor) | ftxui::color(aFtxui(*color));
    }

    ftxui::Element contenido = ftxui::vbox({
        std::move(lineaEtiqueta) | ftxui::hcenter,
        std::move(lineaValor) | ftxui::hcenter
    });

    if (const auto color = _tema.colorDe(rol)) {
        return std::move(contenido)
            | ftxui::borderStyled(ftxui::ROUNDED, aFtxui(*color))
            | ftxui::xflex;
    }
    return std::move(contenido) | ftxui::borderRounded | ftxui::xflex;
}

ftxui::Element MenuPrincipal::filaKpis() const {
    const Contexto& contexto = _aplicacion.contexto();

    const std::size_t medActivos = contexto.medicos().listarActivos().size();
    const std::size_t medTotal = contexto.medicos().contar();

    const std::size_t pacActivos = contexto.pacientes().listarActivos().size();
    const std::size_t pacTotal = contexto.pacientes().contar();

    const Fecha hoy = hoyDelSistema();
    std::size_t turnosActivos = 0;
    std::size_t turnosHoy = 0;
    for (const Turno& turno : contexto.turnos().listar()) {
        if (turno.getEstado() == EstadoTurno::Activo) {
            ++turnosActivos;
            if (turno.getFecha() == hoy) {
                ++turnosHoy;
            }
        }
    }

    return ftxui::hbox({
        tarjetaKpi("MEDICOS ACTIVOS",
                   std::to_string(medActivos) + " / " + std::to_string(medTotal),
                   Rol::EtiquetaDeCampo),
        tarjetaKpi("PACIENTES ACTIVOS",
                   std::to_string(pacActivos) + " / " + std::to_string(pacTotal),
                   Rol::Titulo),
        tarjetaKpi("TURNOS ACTIVOS",
                   std::to_string(turnosActivos),
                   Rol::Advertencia),
        tarjetaKpi("TURNOS HOY",
                   std::to_string(turnosHoy),
                   Rol::EstadoActivo)
    });
}

ftxui::Element MenuPrincipal::cajaModulos() const {
    ftxui::Element encabezadoCaja = ftxui::text(" MODULOS DEL SISTEMA") | ftxui::bold;
    if (const auto color = _tema.colorDe(Rol::Titulo)) {
        encabezadoCaja = std::move(encabezadoCaja) | ftxui::color(aFtxui(*color));
    }

    ftxui::Elements filas;
    filas.push_back(std::move(encabezadoCaja));
    filas.push_back(ftxui::separator());

    for (int i = 0; i < _menu.cantidad(); ++i) {
        filas.push_back(lineaOpcion(i));
    }

    ftxui::Element contenido = ftxui::vbox(std::move(filas));
    if (const auto color = _tema.colorDe(Rol::TablaBorde)) {
        return std::move(contenido) | ftxui::borderStyled(ftxui::ROUNDED, aFtxui(*color));
    }
    return std::move(contenido) | ftxui::borderRounded;
}

ftxui::Element MenuPrincipal::lineaOpcion(int indice) const {
    const char atajo = _menu.atajoDe(indice);
    const bool elegida = (indice == _menu.seleccion());
    const std::string& etiqueta = _menu.etiquetas()[static_cast<std::size_t>(indice)];
    const std::string descripcion = descripcionDe(atajo);

    ftxui::Elements partes;
    partes.push_back(ftxui::text("  "));

    ftxui::Element digito = ftxui::text(std::string(1, atajo));
    if (!elegida) {
        const Rol rolAtajo = (atajo == '0') ? Rol::Error : Rol::Realce;
        if (const auto color = _tema.colorDe(rolAtajo)) {
            digito = std::move(digito) | ftxui::color(aFtxui(*color));
        }
    }
    partes.push_back(std::move(digito));

    partes.push_back(ftxui::text(". " + rellenarADerecha(etiqueta, ANCHO_COLUMNA_ETIQUETA)));

    if (!descripcion.empty()) {
        ftxui::Element textoDesc = ftxui::text(descripcion);
        if (!elegida) {
            if (const auto color = _tema.colorDe(Rol::Secundario)) {
                textoDesc = std::move(textoDesc) | ftxui::color(aFtxui(*color));
            }
        }
        partes.push_back(std::move(textoDesc));
    }

    partes.push_back(espaciadorHorizontal());

    ftxui::Element elemento = ftxui::hbox(std::move(partes));
    if (elegida) {
        elemento = std::move(elemento) | ftxui::inverted;
    }
    return elemento;
}

ftxui::Element MenuPrincipal::lineaMensaje() const {
    const Mensaje& mensaje = _aplicacion.contexto().mensaje();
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

} // namespace Pantallas
} // namespace ui
