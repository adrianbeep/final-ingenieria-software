#pragma once

#include "ui/ColorFtxui.h"
#include "ui/Evento.h"
#include "ui/Theme.h"

#include <ftxui.hpp>

#include <algorithm>
#include <string>

// ---------------------------------------------------------------------------
// Estado y utilidades de desplazamiento vertical (scroll) para listas y
// tablas de la capa `ui`.
//
// POR QUE VIVE ACA
//
// Las listas (`Selector`, `Buscador`), las tablas (`Tabla`) y las vistas de
// lectura con varias tablas (`Ficha`, `Bajas`, `Detalle`) comparten las
// mismas reglas de desplazamiento:
//
//   - calcular cuantas filas entran en el alto actual del terminal dejando
//     fijos el encabezado y el pie de ayuda;
//   - desplazar con las flechas arriba/abajo y la rueda del raton;
//   - limitar el desplazamiento entre 0 y `total - filasVisibles`;
//   - dibujar un indicador sutil SOLO cuando el contenido desborda.
// ---------------------------------------------------------------------------
namespace ui {

// Estado de desplazamiento vertical de una vista o tabla de solo lectura.
struct EstadoScroll {
    int desplazamiento = 0;
    int filasVisibles = 0;
    int total = 0;

    void reiniciar() {
        desplazamiento = 0;
        filasVisibles = 0;
        total = 0;
    }

    void actualizar(int totalItems, int visibles) {
        total = totalItems > 0 ? totalItems : 0;
        filasVisibles = visibles > 0 ? visibles : 0;
        limitar();
    }

    int maximo() const {
        if (filasVisibles <= 0 || total <= filasVisibles) {
            return 0;
        }
        return total - filasVisibles;
    }

    void limitar() {
        const int max = maximo();
        if (desplazamiento < 0) {
            desplazamiento = 0;
        } else if (desplazamiento > max) {
            desplazamiento = max;
        }
    }

    bool tieneScroll() const {
        return filasVisibles > 0 && total > filasVisibles;
    }

    int inicioVisible() const {
        if (!tieneScroll()) {
            return 0;
        }
        return std::min(std::max(0, desplazamiento), maximo());
    }

    int finVisible() const {
        if (total <= 0) {
            return 0;
        }
        if (!tieneScroll()) {
            return total;
        }
        return std::min(total, inicioVisible() + filasVisibles);
    }

    bool desplazar(int delta) {
        const int anterior = desplazamiento;
        desplazamiento += delta;
        limitar();
        return desplazamiento != anterior;
    }

    bool manejarEvento(const Evento& evento) {
        if (evento.boton == BotonMouse::RuedaArriba) {
            desplazar(-1);
            return true;
        }
        if (evento.boton == BotonMouse::RuedaAbajo) {
            desplazar(1);
            return true;
        }
        if (evento.esMouse()) {
            return false;
        }
        if (evento.tipo == TipoTecla::FlechaArriba) {
            desplazar(-1);
            return true;
        }
        if (evento.tipo == TipoTecla::FlechaAbajo) {
            desplazar(1);
            return true;
        }
        return false;
    }
};

// Calcula cuantas filas entran en pantalla dados el alto del terminal, las
// lineas fijas arriba, las lineas fijas abajo y el total de elementos.
// Si los elementos desbordan el espacio disponible, reserva 1 linea para el
// indicador de scroll.
inline int filasVisiblesParaLista(int altoTerminal, int lineasArriba,
                                  int lineasAbajo, int totalItems) {
    const int espacio = std::max(1, altoTerminal - lineasArriba - lineasAbajo);
    if (totalItems <= espacio) {
        return espacio;
    }
    return std::max(1, espacio - 1);
}

// Indicador sutil de desplazamiento vertical.
//
// Solo se dibuja cuando el contenido desborda la ventana visible. Usa el rol
// secundario del tema y funciona igual con `NO_COLOR`.
inline ftxui::Element lineaIndicadorScroll(const Theme& tema, int inicioVisible,
                                           int finVisible, int total) {
    std::string flechas;
    if (inicioVisible > 0) {
        flechas += "\u2191";
    }
    if (finVisible < total) {
        flechas += "\u2193";
    }

    std::string texto = "  Mostrando " + std::to_string(inicioVisible + 1) + "-"
        + std::to_string(finVisible) + " de " + std::to_string(total);
    if (!flechas.empty()) {
        texto += "  (" + flechas + ")";
    }

    ftxui::Element elemento = ftxui::text(texto);
    if (const auto color = tema.colorDe(Rol::Secundario)) {
        elemento = elemento | ftxui::color(aFtxui(*color));
    }
    return elemento;
}

// Recorta un vector de lineas segun `scroll` (actualizandolo con el espacio
// disponible en pantalla) y agrega el indicador de scroll si desborda.
inline ftxui::Element renderizarLineasConScroll(const Theme& tema,
                                                ftxui::Elements&& contenido,
                                                EstadoScroll& scroll,
                                                int altoTerminal,
                                                int lineasArriba,
                                                int lineasAbajo) {
    const int total = static_cast<int>(contenido.size());
    const int visibles = filasVisiblesParaLista(altoTerminal, lineasArriba, lineasAbajo, total);
    scroll.actualizar(total, visibles);
    if (!scroll.tieneScroll()) {
        return ftxui::vbox(std::move(contenido));
    }
    const int inicio = scroll.inicioVisible();
    const int fin = scroll.finVisible();
    ftxui::Elements ventana;
    ventana.reserve(static_cast<std::size_t>(fin - inicio) + 1u);
    for (int i = inicio; i < fin; ++i) {
        ventana.push_back(std::move(contenido[static_cast<std::size_t>(i)]));
    }
    ventana.push_back(lineaIndicadorScroll(tema, inicio, fin, total));
    return ftxui::vbox(std::move(ventana));
}

} // namespace ui
