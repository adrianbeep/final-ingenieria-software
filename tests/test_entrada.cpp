#include "test_framework.h"

#include "exceptions/ExcepcionesSistema.h"
#include "ui/Campo.h"
#include "ui/Consola.h"

#include <string>

// ---------------------------------------------------------------------------
// Tests del CONTRATO DE ENTRADA: el texto se acumula, se valida al presionar
// Enter, y un dato invalido NO termina la aplicacion.
//
// QUE CAMBIO Y POR QUE
//
// La Fase 1 probaba este contrato sobre `Consola::leerEntero`, que leia de
// `std::cin` (con un `std::istringstream` en el lugar del buffer). En la TUI
// no hay ninguna llamada que espere la linea: el texto se acumula en un
// `ui::Campo` y se valida al presionar Enter.
//
// El contrato de la Fase 1 (reintentar hasta `MAX_INTENTOS` y despues
// lanzar `DatoInvalidoException`) se CAMBIO: un error de entrada es un error
// de INTERFAZ, no un fallo del sistema.
//
// Antes, al tercer intento invalido, el campo lanzaba y como ninguna pantalla
// la atrapaba en ese camino (la validacion de los campos pasa fuera de todo
// try/catch), la excepcion llegaba al `catch` global de `main` y MATABA el
// programa. Apretar Enter 3 veces en un campo vacio cerraba la aplicacion.
//
// Los tests de abajo manejan el campo con EVENTOS INYECTADOS (teclas y
// Enter) y prueban que un dato invalido NO termina el programa, que se
// reintenta, y que el error queda a la vista.
// ---------------------------------------------------------------------------

namespace {

// Un evento de un caracter.
ui::Evento eventoCaracter(char caracter) {
    ui::Evento evento;
    evento.tipo = ui::TipoTecla::Caracter;
    evento.caracter = std::string(1, caracter);
    return evento;
}

// El evento Enter.
ui::Evento eventoEnter() {
    ui::Evento evento;
    evento.tipo = ui::TipoTecla::Enter;
    return evento;
}

// El evento Retroceso.
ui::Evento eventoRetroceso() {
    ui::Evento evento;
    evento.tipo = ui::TipoTecla::Retroceso;
    return evento;
}

// Escribe un texto en el campo.
//
// EL TEXTO NO SE BORRA SOLO
//
// Cuando un intento es invalido, el campo DEJA el texto: el usuario corrige
// lo que escribio. En el test, "corregir" es borrar con Retroceso y
// escribir de nuevo: es exactamente lo que hace el usuario con el teclado.
void escribir(ui::Campo& campo, const std::string& texto) {
    while (!campo.texto().empty()) {
        campo.aplicarEvento(eventoRetroceso());
    }
    for (const char caracter : texto) {
        campo.aplicarEvento(eventoCaracter(caracter));
    }
}

// Un campo que valida un entero en el rango [min, max].
//
// El validador es el mismo que usara la pantalla: `Consola::validarEntero`
// devuelve el dato o lanza; el campo necesita el MENSAJE, asi que el
// adaptador lo saca de la excepcion.
ui::Campo campoEntero(int min, int max) {
    return ui::Campo("Edad", "", [min, max](const std::string& texto) -> std::string {
        try {
            (void)ui::Consola::validarEntero(texto, min, max);
            return "";
        } catch (const DatoInvalidoException& e) {
            return e.motivo();
        }
    });
}

} // namespace

TEST_CASE("el campo descarta la entrada no numerica y reintenta", entrada_reintenta) {
    ui::Campo campo = campoEntero(0, 120);

    escribir(campo, "abc");
    campo.aplicarEvento(eventoEnter());

    // El intento fallo: el campo lo muestra y el usuario puede reintentar.
    CHECK(campo.intentos() == 1);
    CHECK(campo.error().empty() == false);
    CHECK(campo.confirmado() == false);
    // El texto NO se borro: el usuario corrige lo que escribio.
    CHECK(campo.texto() == "abc");

    escribir(campo, "42");
    campo.aplicarEvento(eventoEnter());

    CHECK(campo.confirmado() == true);
    CHECK(campo.error().empty() == true);
    CHECK(campo.valor() == "42");
    CHECK(ui::Consola::validarEntero(campo.valor(), 0, 120) == 42);
}

TEST_CASE("el campo reintenta si el valor esta fuera de rango", entrada_fuera_de_rango) {
    ui::Campo campo = campoEntero(0, 120);

    escribir(campo, "999");
    campo.aplicarEvento(eventoEnter());

    CHECK(campo.intentos() == 1);
    CHECK(campo.confirmado() == false);
    CHECK(campo.error().empty() == false);

    escribir(campo, "50");
    campo.aplicarEvento(eventoEnter());

    CHECK(campo.confirmado() == true);
    CHECK(campo.valor() == "50");
    CHECK(ui::Consola::validarEntero(campo.valor(), 0, 120) == 50);
}

TEST_CASE("el campo NO lanza si nunca hay un valor valido", entrada_sin_valor_valido) {
    ui::Campo campo = campoEntero(0, 120);

    // Un error de entrada es un error de INTERFAZ: se muestra bajo el campo y
    // el usuario corrige. El campo NO lanza, por muchos intentos que se hagan.
    //
    // Antes, al tercer intento, el campo lanzaba `DatoInvalidoException` y
    // como ninguna pantalla la atrapaba en ese camino, la excepcion llegaba
    // al `catch` global de `main` y MATABA el programa.
    const ErrorCapturado error = capturarError([&campo]() {
        for (int intento = 0; intento < 10; ++intento) {
            escribir(campo, "abc");
            campo.aplicarEvento(eventoEnter());
        }
    });

    CHECK(error.lanzo == false);
    CHECK(campo.intentos() == 10);
    CHECK(campo.confirmado() == false);
    CHECK(campo.error().empty() == false);
}

TEST_CASE("el campo NO lanza si el valor nunca entra en rango",
           entrada_valor_fuera_de_rango) {
    ui::Campo campo = campoEntero(0, 120);

    const ErrorCapturado error = capturarError([&campo]() {
        for (int intento = 0; intento < 10; ++intento) {
            escribir(campo, "999");
            campo.aplicarEvento(eventoEnter());
        }
    });

    CHECK(error.lanzo == false);
    CHECK(campo.intentos() == 10);
    CHECK(campo.confirmado() == false);
    CHECK(campo.error().empty() == false);
}
