#include "ui/Aplicacion.h"
#include "ui/Contexto.h"
#include "ui/Pantallas/MenuPrincipal.h"

#include "exceptions/ExcepcionesSistema.h"
#include "repositories/RepositorioPacientes.h"
#include "repositories/RepositorioMedicos.h"
#include "repositories/RepositorioTurnos.h"
#include "services/ServicioTurnos.h"
#include "utils/RutasDeDatos.h"

#include <iostream>
#include <memory>

// Punto de entrada. NO tiene logica de negocio (requisito 9 de la consigna):
// solo arma la aplicacion y la corre.
//
// El `try/catch` global vive ACA y no en la capa `ui`: la capa de interfaz
// no decide como se le informa un error al usuario.
int main() {
    try {
        // LOS REPOSITORIOS
        //
        // Son los mismos objetos que implementan el CRUD y la baja logica:
        // por eso el contexto los recibe una sola vez (el repositorio
        // concreto cumple los dos papeles).
        //
        // Las rutas NO son literales relativos: la capa de rutas dice donde
        // esta la carpeta `data/`, asi que la aplicacion encuentra sus
        // datos este donde este el ejecutable.
        RepositorioPacientes pacientes(rutas::archivoDeDatos("pacientes.dat").string());
        RepositorioMedicos medicos(rutas::archivoDeDatos("medicos.dat").string());
        RepositorioTurnos turnos(rutas::archivoDeDatos("turnos.dat").string());

        // Los archivos de datos se cargan al arrancar. Si no existen, el
        // repositorio los crea vacios: la aplicacion no puede romperse por
        // un archivo faltante.
        pacientes.cargar();
        medicos.cargar();
        turnos.cargar();

        // EL SERVICIO DE REGLAS DE NEGOCIO
        ServicioTurnos servicioTurnos(pacientes, medicos, turnos);

        // EL CONTEXTO: lo que todas las pantallas necesitan.
        ui::Contexto contexto(pacientes, medicos, turnos, servicioTurnos);

        ui::Aplicacion aplicacion("Sistema de Turnos", contexto);

        aplicacion.ir([](ui::Aplicacion& app) {
            return std::make_unique<ui::Pantallas::MenuPrincipal>(app);
        });

        // Sin terminal interactiva se imprime el menu en texto plano y se
        // sale con codigo 0 (decision D31). Con terminal, arranca el ciclo
        // de eventos de FTXUI.
        aplicacion.ejecutar([&aplicacion]() { return aplicacion.textoPlanoActual(); });
    } catch (const ExcepcionSistema& e) {
        std::cerr << "Error: " << e.what() << "\n";
        // El codigo de salida NO es 0: un fallo tiene que poder detectar un
        // script, no solo un humano que mire la pantalla.
        return 1;
    }
    return 0;
}
