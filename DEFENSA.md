# Guía de Defensa Oral — TurnosMedicos

**Materia:** Ingeniería de Software I — Analista de Sistemas (2° año, HILET)
**Trabajo Práctico Final:** Sistema de Turnos en C++
**Versión actual:** `1.0.4` | **Suite de pruebas:** 650+ casos automatizados (`ctest`), 0 warnings (`-Wall -Wextra -Wpedantic -Wshadow`)

> Este documento resume cómo el proyecto cumple cada requisito de las pautas del final, qué decisiones de diseño defender en la mesa oral y dónde tocar el código si piden una modificación en vivo. Para el detalle exhaustivo de las 57 decisiones ver `docs/decisiones.md` y el guion ampliado en `docs/defensa.md`.

---

## 1. Arquitectura y Diagrama de Clases

El sistema está dividido en capas estrictas: **Dominio** no hace E/S (`iostream`/`fstream`), **Servicio** no conoce archivos ni árboles (recibe repositorios por interfaz), y **UI** solo presenta y captura sin duplicar reglas de negocio. El CI valida estas fronteras automáticamente en cada push.

```mermaid
classDiagram
    class Persona {
        <<abstract>>
        #int id
        -string nombre
        -string apellido
        -string email
        -string telefono
        -bool activo
        -optional~Fecha~ fechaNacimiento
        +getTipo()* string
        +setFechaNacimiento(Fecha, Fecha)
        +calcularEdad(Fecha) optional~int~
        +operator==(Persona) bool
        +operator<(Persona) bool
    }

    class Medico {
        -string legajo
        -Especialidad especialidad
        +EDAD_MINIMA = 18
        #validarFechaNacimiento(Fecha, Fecha)
        +operator<<(ostream, Medico) friend
    }

    class Paciente {
        -string dni
        -string observaciones
        +operator<<(ostream, Paciente) friend
    }

    class Turno {
        -int id
        -int idMedico
        -int idPaciente
        -Especialidad especialidad
        -Fecha fecha
        -Hora hora
        -int duracionMin
        -string consultorio
        -EstadoTurno estado
        -int idTurnoReemplazante
        +operator<<(ostream, Turno) friend
    }

    class ArbolBST~T~ {
        -Nodo* raiz
        -size_t cantidad
        +insertar(T) bool
        +eliminar(T) bool
        +buscar(T) bool
        +inOrder() vector~T~
        +construirDesdeOrdenados(vector~T~)
    }

    class ListaEnlazada~T~ {
        -Nodo* cabeza
        +agregarAlFinal(T)
        +tamanio() size_t
    }

    class ArchivoTexto~T~ {
        +VERSION_FORMATO = 4
        +VERSION_ANTERIOR = 3
        +guardar(ListaEnlazada~T~)
        +cargar() ListaEnlazada~T~
    }

    class RepositorioCRUD~T~ {
        -ArbolBST~T~ indice
        -ArchivoTexto~T~ archivo
        +alta(T)
        +modificar(T)
        +baja(int)
        +buscarPorId(int, T) bool
        +listar() vector~T~
    }

    class ServicioTurnos {
        -IRepositorio~Medico~& medicos
        -IRepositorio~Paciente~& pacientes
        -IRepositorio~Turno~& turnos
        +agendarTurno(Turno)
        +cancelarTurno(int)
        +reprogramarTurno(int, Fecha, Hora, string)
        +modificarTurno(...)
        -verificarSolapamiento(Turno, int)
    }

    Persona <|-- Medico
    Persona <|-- Paciente
    Turno --> Medico : idMedico
    Turno --> Paciente : idPaciente
    RepositorioCRUD~T~ *-- ArbolBST~T~
    RepositorioCRUD~T~ *-- ArchivoTexto~T~
    ArchivoTexto~T~ ..> ListaEnlazada~T~
    ServicioTurnos --> RepositorioCRUD~T~ : via IRepositorio~T~
```

---

## 2. Cumplimiento de los 9 Requisitos Obligatorios

| # | Requisito de la consigna | Cómo se cumple en TurnosMedicos | Dónde mostrarlo en el código |
|---|---|---|---|
| **1** | **POO** (2 entidades + turno, encapsulamiento, constructores/destructor, sobrecarga de operador, `friend` justificada) | Jerarquía polimórfica `Persona` -> `Medico` y `Paciente` (destructor virtual, Regla de Cinco) + `Turno`. Operadores `==` y `<` en `Persona`/`Turno`/`Fecha`/`Hora`. Función libre `friend operator<<` en `Medico`, `Paciente` y `Turno` para serializar estado privado sin romper ADL ni ensanchar la API pública. | `include/entities/Persona.h`, `Medico.h`, `Paciente.h`, `Turno.h` |
| **2** | **Persistencia en archivos** (guardar y recuperar al iniciar) | Archivos de texto con delimitador `\|` y cabecera versionada (`#ENTIDAD\|4\|N`, compatible hacia atrás con v3). Escritura **atómica** (archivo temporal + rename) y rollback en memoria si falla el disco. Semilla de ejemplo con **100 pacientes, 100 médicos y 100 turnos** en `data/` y `data/ejemplo/`. | `include/persistence/ArchivoTexto.h`, `data/*.dat`, `data/ejemplo/*.dat` |
| **3** | **Menú con ABML/CRUD completo + baja lógica** | CRUD completo para Pacientes, Médicos y Turnos (alta, baja, modificación, listado, búsqueda, ficha). Baja lógica (`activo = false`) con reactivación en `Paciente` y `Medico`; cancelación lógica (`EstadoTurno::Cancelado`) en `Turno`. | `include/ui/CrudPersonas.h`, `src/ui/Pantallas/Pacientes.cpp`, `Medicos.cpp`, `Turnos.cpp` |
| **4** | **Reglas de negocio en turnos** (sin duplicados/solapamientos, validar existencia, cancelar, reprogramar) | `ServicioTurnos` valida existencia y estado activo de médico y paciente, coincidencia de especialidad, horario de atención (`08:00`–`22:00`), **solapamiento por intervalos** (`inicioA < finB && inicioB < finA`) tanto por médico como por paciente (en agendar, reprogramar y modificar), y liberación de horario al cancelar/reprogramar. | `src/services/ServicioTurnos.cpp:87`, `480-515`, `tests/test_servicio.cpp` |
| **5** | **Templates** (clase o función genérica reutilizada) | `ArbolBST<T>`, `ListaEnlazada<T>`, `ArchivoTexto<T>`, `IRepositorio<T>`, `RepositorioCRUD<T>` y `ui::CrudPersonas<T>`. | `include/structures/`, `include/persistence/`, `include/repositories/`, `include/ui/CrudPersonas.h` |
| **6** | **Excepciones** (`try/catch` + jerarquía propia) | Jerarquía `ExcepcionSistema` -> `DatoInvalidoException`, `IdDuplicadoException`, `EntidadNoEncontradaException`, `TurnoOcupadoException`, `ReglaDeNegocioException`, `ArchivoException`, `FormatoDesconocidoException`. `try/catch` global en `src/main.cpp` y captura controlada en formularios UI. | `include/exceptions/ExcepcionesSistema.h`, `src/main.cpp:58` |
| **7** | **Estructura de datos implementada por el alumno** | `ArbolBST<T>` (árbol binario de búsqueda genérico, `size()` en O(1), balanceo `construirDesdeOrdenados()` en O(n)) y `ListaEnlazada<T>` (lista simplemente enlazada usada en la costura con persistencia). | `include/structures/ArbolBST.h`, `include/structures/ListaEnlazada.h` |
| **8** | **Validación de entradas** (no se rompe ante datos inválidos) | Validación en capa UI (`Campo`, `Consola`, validadores por campo) **y** en el dominio (setters que lanzan `DatoInvalidoException`). Fechas en formato argentino `DD/MM/AAAA` en UI (ISO-8601 en disco), rechazo de fechas futuras (sin edades negativas), edad mínima de 18 años en `Medico`, y sin `std::cin` crudo vulnerable a loops infinitos. | `include/utils/Fecha.h`, `include/entities/Persona.h`, `src/entities/Medico.cpp`, `src/ui/Campo.cpp` |
| **9** | **Organización y comentarios** | Separación limpia `include/` (`.h`) y `src/` (`.cpp`) por capa, comentarios explicando el *por qué* de cada decisión (no el *qué*), más compilación con `-Wall -Wextra -Wpedantic -Wshadow`. | `CMakeLists.txt`, `include/`, `src/`, `docs/decisiones.md` |

---

## 3. Opcionales Implementados (Suman a la Nota)

- **Cada entidad como librería estática propia:** en `CMakeLists.txt`, `core`, `medicos`, `pacientes`, `turnos`, `repositorios_concretos`, `servicios` y `ui` se compilan como librerías independientes enlazadas al ejecutable `TurnosMedicos`.
- **Interfaz de consola cuidada (TUI con FTXUI):** dashboard inicial con banner doble borde, 4 KPIs reales en vivo (`Médicos activos`, `Pacientes activos`, `Turnos activos`, `Turnos hoy`), temas Oscuro/Claro/Sin Color (`NO_COLOR`), tablas alineadas, scroll vertical con flechas y rueda del mouse en buscadores/selectores/tablas, fechas en formato argentino `DD/MM/AAAA`.
- **Recursión justificada:** recorridos `inOrder`, `preOrder`, `postOrder`, cálculo de altura, destrucción de nodos y `construirDesdeOrdenados` en `ArbolBST<T>`.
- **Reportes y calendario:** turnos por fecha, por paciente, por médico, por especialidad, ocupación semanal con porcentajes, altas/bajas, y calendario mensual con mapa de calor y agenda diaria.
- **Persistencia de la estructura de datos:** al iniciar, `RepositorioCRUD<T>` carga los registros ordenados desde `ArchivoTexto<T>` y reconstruye un `ArbolBST<T>` balanceado en O(n) mediante `construirDesdeOrdenados()`.

---

## 4. Decisiones Clave que Te Pueden Preguntar

1. **¿Por qué guardan `fechaNacimiento` y NO `edad`?**
   Porque la edad es un **dato derivado** que queda desactualizado cada año. Se persiste el hecho inmutable (`fechaNacimiento` en ISO `AAAA-MM-DD`) y la edad se calcula al vuelo con `Persona::calcularEdad(referencia)` (`Fecha::aniosCumplidos`). Además, `Persona::setFechaNacimiento` rechaza fechas futuras (nunca puede haber edades negativas) y `Medico` sobrescribe `validarFechaNacimiento` (patrón Template Method) para exigir `>= 18` años, mientras que `Paciente` admite desde 0 años (hay especialidad Pediatría).
2. **¿Por qué `DD/MM/AAAA` en pantalla y `AAAA-MM-DD` en `.dat`?**
   **Separación entre presentación y persistencia.** ISO-8601 en disco es estándar, ordenable alfabéticamente e inequívoco; `DD/MM/AAAA` en la UI (`Fecha::aTextoArgentino` / `desdeTextoArgentino`) es natural para usuarios en Argentina.
3. **¿Cómo garantizan que no se solapen turnos por hora?**
   En `ServicioTurnos::verificarSolapamiento()` (`src/services/ServicioTurnos.cpp:480`) se comparan **intervalos** `[inicio, inicio + duracion)` con `inicioA < finB && inicioB < finA` tanto para el **médico** como para el **paciente**, en alta, reprogramación y modificación. Solo cuentan los turnos `Activo` (cancelar o reprogramar libera el horario).
4. **¿Qué pasa si falla la escritura en disco?**
   `ArchivoTexto::guardar()` escribe primero en un archivo temporal y luego reemplaza atómicamente (`rename`). Si falla, `RepositorioCRUD` revierte el cambio en memoria para que disco y memoria nunca queden desincronizados.
5. **¿Cómo evitan que el `ArbolBST` se degenere en una lista?**
   Los IDs crecen en forma ascendente; insertar 1..100 directo degeneraría el árbol a altura 100. Al cargar desde disco, `RepositorioCRUD` usa `ArbolBST::construirDesdeOrdenados()`, que toma el elemento medio recursivamente y deja altura `O(log n)`.

---

## 5. Machete para Modificaciones en Vivo durante la Defensa

| Si el profesor pide... | Archivo exacto a tocar |
|---|---|
| Cambiar la edad mínima de médicos (ej. de 18 a 21 o 25) | `include/entities/Medico.h` -> `static constexpr int EDAD_MINIMA = 18;` |
| Cambiar el horario de atención de la clínica (ej. 08:00–22:00) | `include/utils/Fecha.h` -> `Hora::HORA_INICIO` / `Hora::HORA_FIN` |
| Agregar una nueva especialidad médica | `include/domain/Especialidad.h` + `src/domain/Especialidad.cpp` |
| Cambiar regla de solapamiento (ej. también por consultorio) | `src/services/ServicioTurnos.cpp` -> `verificarSolapamiento()` |
| Agregar un KPI o cambiar el menú principal | `src/ui/Pantallas/MenuPrincipal.cpp` -> `filaKpis()` / `cajaModulos()` |
| Compilar y verificar todo en 1 comando | `cmake --build build && ctest --test-dir build --output-on-failure` |
| Abrir y compilar en **Code::Blocks** (`.cbp`) | `cmake -S . -B build-cb -G "CodeBlocks - Ninja"` (o `"CodeBlocks - MinGW Makefiles"`) y abrir `build-cb/TurnosMedicos.cbp` -> target `TurnosMedicos` -> **F9** |
