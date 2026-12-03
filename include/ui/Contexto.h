#pragma once

#include "repositories/RepositorioPacientes.h"
#include "repositories/RepositorioMedicos.h"
#include "repositories/RepositorioTurnos.h"
#include "services/ServicioTurnos.h"
#include "ui/Mensaje.h"

#include <string>

// ---------------------------------------------------------------------------
// El contexto de la aplicacion: lo que TODAS las pantallas necesitan.
//
// QUE ES Y QUE NO ES
//
// Es el punto unico donde se juntan los repositorios y el servicio de turnos.
// No es un "contenedor de inyeccion" ni un service locator: son CUATRO
// referencias, una por cada collaborator, y todas se pasan por el
// constructor. Con tres repositorios, un contenedor seria ruido.
//
// POR QUE GUARDA REFERENCIAS Y NO PUNTEROS
//
// La vida de los repositorios es la de la aplicacion: viven en el `main`
// hasta que el programa termina. Guardarlos por referencia hace imposible
// el error clasico del puntero colgante, y deja claro (en la firma) que el
// contexto NO es dueño de nada.
//
// LOS REPOSITORIOS CONCRETOS, NO LAS INTERFACES
//
// El contexto expone los repositorios CONCRETOS (`RepositorioPacientes`,
// `RepositorioMedicos` y `RepositorioTurnos`) y no sus interfaces.
//
// La razon son las REGLAS DE BUSQUEDA: esas reglas viven en el repositorio,
// que es quien tiene el conjunto de las entidades. `buscarPorNombre` es una
// coincidencia PARCIAL e insensible a mayusculas sobre el nombre o el
// apellido; `existeDni` y `existeLegajo` son una coincidencia EXACTA
// sobre el dni y el legajo.
//
// Si el contexto entregara el repositorio por su INTERFAZ, esas reglas no
// estarian disponibles y la pantalla tendria que REESCRIBIRLAS: dos reglas
// que se pueden desincronizar, y la aplicacion contradiciendose a si misma.
//
// La pantalla que no necesita una regla concreta (el motor CRUD) sigue
// trabajando contra las interfaces: eso es lo que permite que sus tests
// injecten fakes. Lo que cambia es DE DONDE salen los repositorios, no el
// contrato que usa el motor.
//
// LA BAJA LOGICA NO ES UN REPOSITORIO MAS
//
// `IRepositorioBajaLogica<T>` NO es un cuarto y un quinto repositorio: es una
// INTERFAZ que el repositorio concreto ya implementa. El motor CRUD la
// recibe por parametro, y el mismo objeto concreto cumple los dos papeles a
// la vez. Por eso el contexto tiene TRES referencias y no CINCO.
//
// EL MENSAJE DE LA ULTIMA OPERACION
//
// Vive en el contexto (y no en una variable global) porque las pantallas lo
// escriben al terminar una operacion ("OK  Paciente #7 registrado.",
// "ERR ...") y lo dibujan en su propio pie. Al navegar a otra pantalla
// (`Aplicacion::ir` / `Aplicacion::volver`) o cancelar/cambiar de subvista,
// se limpia con `limpiarMensaje()` para que no quede pegado en pantallas que
// ya no tienen relacion con esa operacion.
//
// OJO: el mensaje NO es un error del dominio: es un dato de la capa `ui`,
// asi que vive en `ui::Mensaje` y no en la capa de dominio.
// ---------------------------------------------------------------------------
namespace ui {

class Contexto {
public:
    // Los repositorios CONCRETOS: la pantalla trabaja contra la clase que
    // sabe las reglas de busqueda (ver el comentario de arriba).
    //
    // El servicio de turnos va aparte porque no es un repositorio: es la
    // capa de reglas de negocio, y por eso recibe los repositorios por
    // interfaz.
    Contexto(RepositorioPacientes& pacientes,
             RepositorioMedicos& medicos,
             RepositorioTurnos& turnos,
             ServicioTurnos& servicioTurnos);

    RepositorioPacientes& pacientes() const;
    RepositorioMedicos& medicos() const;
    RepositorioTurnos& turnos() const;
    ServicioTurnos& servicioTurnos() const;

    // EL MENSAJE DE LA ULTIMA OPERACION
    //
    // Lo escribe la pantalla que termina una operacion y se limpia al navegar
    // entre pantallas o al volver/cambiar de subvista. Es un DATO, no una
    // impresion: el motor dibuja la pantalla entera y un `std::cout` en el
    // medio se cuela entre dos frames (decision D38).
    void mostrarMensaje(const Mensaje& mensaje);
    void limpiarMensaje();
    const Mensaje& mensaje() const;

private:
    RepositorioPacientes& _pacientes;
    RepositorioMedicos& _medicos;
    RepositorioTurnos& _turnos;
    ServicioTurnos& _servicioTurnos;

    // El ultimo mensaje. Empieza vacio: todavia no paso ninguna operacion.
    Mensaje _mensaje;
};

} // namespace ui
