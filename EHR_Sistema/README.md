# EHR · Plataforma de Salud Digital

![CI](https://github.com/aliyenva/ProyectoEstructuras-EHR/actions/workflows/ci.yml/badge.svg)

Proyecto final de Estructuras de Datos II. Backend en C++17 con interfaz web y de consola, sin dependencias externas: el `.exe` incluye su propio servidor HTTP (WinSock2) y sirve la carpeta `web/`.

| Estructura / componente | Archivo | Uso |
|---|---|---|
| Tabla hash dinámica (linear hashing) | `include/TablaHash.h` | Expediente por ID en O(1) |
| Árbol B+ (orden 4, hojas enlazadas) | `include/ArbolBPlus.h` | Índice ordenado de IDs y consultas por rango |
| Árbol Rojo-Negro | `include/ArbolRojoNegro.h` | Ranking de UCI por SOFA |
| Max-Heap | `include/ColaPrioridad.h` | Cola de triaje |
| Grafo dirigido ponderado | `include/Grafo.h` | Derivaciones entre centros (Dijkstra, BFS) |
| Cola de mensajes productor-consumidor | `include/ColaMensajes.h` | Sincronización asincrónica con MongoDB |
| MongoDB en la nube | `include/MongoAPI.h` | Persistencia (colección `pacientes_ehr`) |

## Compilar (MinGW / MSYS2 ucrt64)

```powershell
cd EHR_Sistema
.\compilar.ps1
```

Comando equivalente:

```powershell
g++ -std=c++17 -Wall -O2 -Iinclude src\main.cpp -o build\ehr_sistema.exe -lwinhttp -lws2_32
```

## Pruebas

```powershell
.\pruebas.ps1
```

Compila y ejecuta `tests/pruebas.cpp`: 8 suites (SOFA, NEWS2, hash, Rojo-Negro, heap, grafo, B+, cola de mensajes) con más de 1100 verificaciones, incluidas invariantes tras miles de operaciones aleatorias. No necesita red.

## Integración continua

`.github/workflows/ci.yml` corre en cada push o pull request a `main`: compila con `-Werror`, ejecuta las pruebas y publica `EHR_Sistema.zip` (ejecutable + web + datos) como artefacto. Al crear una etiqueta `v*` también publica un Release:

```powershell
git tag v1.0.0
git push origin v1.0.0
```

## Ejecutar

| Modo | Comando |
|---|---|
| Consola (menú original) | `cd build` → `.\ehr_sistema.exe` |
| Web | `cd build` → `.\ehr_sistema.exe --server` y abrir <http://127.0.0.1:8080> |

Opciones: `--port 8090` (otro puerto), `--web <ruta>` (carpeta del frontend; por defecto busca `web`, `..\web`).
El servidor solo escucha en `127.0.0.1`. Ejecute siempre desde `build\` (lee `data\pacientes.csv`).
Si el puerto 8080 está ocupado, use `--port`.

## Signos vitales (NEWS2) y SOFA

- **Todos los pacientes**: signos vitales. Obligatorios presión sistólica, SpO₂ y frecuencia cardíaca;
  opcionales frecuencia respiratoria y temperatura, más oxígeno suplementario y estado de alerta.
  Con ellos se calcula el **NEWS2** (0-20, `include/NEWS2.h`), que **desempata la cola de triaje**
  entre pacientes del mismo nivel. Sin signos medidos se asume NEWS2 = 5 (riesgo medio), nunca 0.
- **Solo pacientes en UCI**: el **SOFA** (0-24, `include/SOFA.h`), calculado con PaO₂/FiO₂, plaquetas,
  bilirrubina, PAM/vasopresores, Glasgow y creatinina. Es la clave del árbol Rojo-Negro.
  Fuera de UCI el SOFA queda "no medido" (no se guarda como 0).
- Orden del Max-Heap: nivel de triaje (1 primero) → mayor NEWS2 → ID.
- Los pacientes antiguos (CSV/Mongo) aparecen "sin signos" hasta que se editen; los de UCI conservan su SOFA manual.

## Sincronización asincrónica con MongoDB

Cada alta, cambio o baja actualiza las estructuras en memoria, **encola** un mensaje y responde de inmediato. Un hilo trabajador envía los mensajes a MongoDB en orden FIFO, con hasta 3 reintentos. En la vista *Estructuras → Cola de mensajes* se puede pausar el consumidor para ver cómo se acumulan. Al salir del menú de consola, el programa espera a que la cola se vacíe.

## Interfaz web

- **Registro de pacientes**: formulario en dos columnas con validación de campos obligatorios, NEWS2 en vivo y SOFA solo para UCI.
- **Expedientes**: buscador por Tabla Hash, Árbol B+ o Árbol Rojo-Negro (solo UCI), con pasos, comparaciones y tiempo en µs; edición y baja.
- **Triaje**: cola del Max-Heap, despacho con flujo paso a paso, cambio de nivel con reubicación.
- **Estructuras de datos**: Rojo-Negro (colores, alturas, recorridos animados), Hash (buckets, colisiones, carga, splits), Max-Heap (árbol y arreglo), Grafo (editable, ruta más corta, derivaciones), Árbol B+ (nodos, hojas enlazadas, consulta por rango) y Cola de mensajes.
- **Barra superior**: estado del backend y de MongoDB, última petición y bitácora.

Enlaces directos: `#registro`, `#expedientes`, `#triaje`, `#estructuras/arbol|hash|heap|grafo|bplus|cola`.

## API (JSON)

`GET /api/estado` · `GET|POST /api/pacientes` · `GET|PUT|DELETE /api/pacientes/{id}?via=hash|bplus|arbol[&sofa=x]` ·
`POST /api/sofa/calcular` · `POST /api/news2/calcular` · `GET /api/triage` · `POST /api/triage/despachar` ·
`GET /api/estructuras/{arbol|hash|heap|bplus|cola}` · `GET /api/indice/rango?desde=&hasta=` · `POST /api/cola/pausar` ·
`GET /api/grafo` (+ `nodos`, `aristas`, `ruta`, `alcanzables`, `derivar`) · `GET /api/eventos?desde=N` · `POST /api/nube/reconectar`.
