#pragma once

#include "ui/Evento.h"

#include <cstddef>
#include <functional>
#include <string>

// ---------------------------------------------------------------------------
// El campo de entrada de texto.
//
// EL TEXTO SE ACUMULA, NO SE PIDE
//
// En la consola clasica, leer un dato era una LLAMADA que esperaba la linea:
// `Consola::leerEntero` imprimia el prompt, leia de `std::cin` y reintentaba
// en un bucle. En una TUI no hay ninguna llamada que espere: el usuario
// escribe, la pantalla redibuja, y el texto se acumula en este widget. El
// dato se VALIDA cuando el usuario aprieta Enter.
//
// EL CONTRATO DE LA FASE 1 NO SE CUMPLE ENTERO, Y ES A PROPOSITO
//
// La Fase 1 prometo tres reintentos y despues una `DatoInvalidoException` con
// `campo() == "entrada"`. Ese contrato se cambio: el campo ya NO lanza por
// intentos agotados.
//
// POR QUE
//
// Un error de entrada es un error de INTERFAZ, no un fallo del sistema: se
// muestra DEBAJO del campo y el usuario corrige. Terminar el programa por un
// nombre vacio es una desproporcion: el usuario perdia todo lo que habia
// escrito, en una pantalla que todavia estaba mostrando el error.
//
// Antes, el tercer Enter invalido lanzaba `DatoInvalidoException`, y como
// NINGUNA pantalla la atrapaba en ese camino (la validacion de los campos
// pasa fuera de todo try/catch), la excepcion llegaba al `catch` global de
// `main` y MATABA el programa.
//
// El campo cuenta los intentos igual (sirve para el diagnostico y para los
// tests), pero ya no son un limite: no hay ningun numero de intentos que
// termine la aplicacion.
//
// EL TEXTO NO SE BORRA AL FALLAR
//
// Cuando el intento es invalido, el texto queda como estaba: el usuario
// TIENE que corregir lo que escribio, no volver a escribirlo desde cero.
// Borrarlo seria tirar su trabajo (un nombre de veinte caracteres) por un
// error de una letra.
// ---------------------------------------------------------------------------
namespace ui {

class Campo {
public:
    // El validador recibe el texto y DEVELVE el mensaje de error, o una
    // cadena vacia si el texto sirve.
    //
    // POR QUE DEVUELVE EL MENSAJE Y NO LANZA
    //
    // El campo necesita MOSTRAR el error (en la pantalla) y recien despues,
    // si se agotan los intentos, propagarlo como excepcion. Un validador que
    // lanzaria obligaria al campo a distinguir "error mostrable" de "error
    // fatal" en cada llamada; con un mensaje, la excepcion se arma en un
    // solo lugar (el que agota los intentos).
    using Validador = std::function<std::string(const std::string&)>;

    // El valor inicial es solo el texto con el que arranca el campo (un
    // valor por defecto de la pantalla). NO esta confirmado: para obtener el
    // dato, el usuario tiene que apretar Enter.
    Campo(std::string etiqueta, std::string valorInicial, Validador validador);

    // Aplica un evento: caracteres, espacio, Retroceso, flechas izquierda y
    // derecha (el cursor) y Enter (que valida). Devuelve true si el campo
    // consumio el evento.
    bool aplicarEvento(const Evento& evento);

    const std::string& etiqueta() const;

    // El texto acumulado.
    const std::string& texto() const;

    // El ultimo error. Queda vacio si el ultimo intento fue valido.
    //
    // El error NO se borra al editar el texto: describe el ultimo intento, y
    // el usuario tiene que ver por que le reboto hasta que apriete Enter otra
    // vez.
    const std::string& error() const;

    // Cuantos intentos invalidos lleva.
    //
    // Es un CONTADOR, no un limite: no hay ningun valor que termine la
    // aplicacion (ver la nota de arriba). Sirve para el diagnostico y para
    // que los tests puedan verificar que el campo cuenta.
    int intentos() const;

    // Si el ultimo Enter resulto valido.
    bool confirmado() const;

    // El texto validado.
    //
    // Es el texto TAL COMO esta en el campo (el mismo que paso la
    // validacion): decide el validador que hacer con los espacios, no el
    // campo.
    //
    // Lanza `DatoInvalidoException` con `campo() == "entrada"` si el texto no
    // pasa la validacion o si el campo nunca fue confirmado. Es la operacion
    // que la pantalla llama cuando el usuario confirma.
    const std::string& valor() const;

    // El texto tal como se ve en pantalla, con el cursor.
    //
    // El cursor se marca con una barra vertical en la posicion en la que se
    // esta escribiendo: el texto que se ve TIENE que mostrar donde va el
    // proximo caracter.
    std::string textoEnPantalla() const;

private:
    void insertar(const std::string& caracteres);
    void borrarAnterior();
    void moverCursorIzquierda();
    void moverCursorDerecha();
    void validar();

    std::string _etiqueta;
    std::string _texto;
    std::string _error;

    // La posicion del cursor: un indice de BYTES que siempre cae en un limite
    // de codepoint (nunca en el medio de un caracter UTF-8). Ver los helpers
    // de `src/ui/Campo.cpp`.
    std::size_t _cursor = 0;

    int _intentos = 0;
    bool _confirmado = false;
    Validador _validador;
};

} // namespace ui
