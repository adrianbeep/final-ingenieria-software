#pragma once

#include "ui/Menu.h"
#include "ui/Pantalla.h"
#include "ui/Theme.h"

#include <string>

// ---------------------------------------------------------------------------
// El menu principal de la aplicacion.
//
// NACE CON LAS OPCIONES CUYO MODULO YA EXISTE (decision D33)
//
// El menu no promete pantallas que todavia no estan: las opciones son las que
// ya tienen modulo. Los PRs siguientes van agregar su opcion en su lugar, asi
// que la lista nunca promete nada que no funcione.
//
// SON NUEVE OPCIONES
//
// "1. Pacientes", "2. Medicos", "3. Turnos", "4. Reportes", "5. Calendario",
// "6. Configuracion", "7. Acerca de", "8. Tema" y "0. Salir". El '0' esta
// reservado para salir y no se puede usar para otra cosa.
//
// EL TEMA ESTA AL ALCANCE DE LA MANO
//
// El tema de color es la unica preferencia que el usuario puede cambiar en
// cualquier momento, asi que tiene su propia entrada en el menu principal (y
// tambien esta en Configuracion, que es donde viven las preferencias).
//
// EL MENSAJE DE LA ULTIMA OPERACION
//
// La pantalla guarda el mensaje de la ultima operacion y lo muestra, para que
// el usuario vea el "OK  Paciente #7 registrado." al volver del motor CRUD. El
// mensaje vive en el contexto (es lo unico que se comparte entre pantallas).
// ---------------------------------------------------------------------------
namespace ui {

class Aplicacion;

namespace Pantallas {

class MenuPrincipal : public Pantalla {
public:
    // La fila de la pantalla donde se dibuja la PRIMERA opcion del menu.
    //
    // El hit-testing del raton compara la fila del clic con
    // `FILA_INICIAL + i`. Se expone como constante publica para que los tests
    // y el dibujo compartan exactamente el mismo desplazamiento vertical:
    //   - filas 0..4:  banner superior (borde doble, altura 5)
    //   - fila  5:     separacion (altura 1)
    //   - filas 6..9:  fila de 4 tarjetas KPI (borde redondeado, altura 4)
    //   - fila  10:    separacion (altura 1)
    //   - fila  11:    borde superior de la caja de modulos
    //   - fila  12:    encabezado "MODULOS DEL SISTEMA"
    //   - fila  13:    separador
    //   - filas 14..22: las 9 opciones del menu (una por linea)
    static constexpr int FILA_INICIAL = 14;

    explicit MenuPrincipal(Aplicacion& aplicacion);

    std::string titulo() const override;
    ftxui::Element renderizar() override;
    bool manejar(const Evento& evento) override;
    std::string textoPlano() const override;

private:
    void abrirPacientes();
    void abrirMedicos();
    void abrirTurnos();
    void abrirReportes();
    void abrirCalendario();
    void abrirConfiguracion();
    void abrirAcercaDe();
    void abrirTema();

    ftxui::Element bannerSuperior() const;
    ftxui::Element tarjetaKpi(const std::string& etiqueta,
                              const std::string& valor,
                              Rol rol) const;
    ftxui::Element filaKpis() const;
    ftxui::Element cajaModulos() const;
    ftxui::Element lineaOpcion(int indice) const;
    ftxui::Element lineaMensaje() const;

    Aplicacion& _aplicacion;
    Menu _menu;
    Theme _tema;
};

} // namespace Pantallas
} // namespace ui
