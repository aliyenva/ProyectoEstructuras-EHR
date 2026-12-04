// ================================================================
//  tests/pruebas.cpp  –  Pruebas unitarias del sistema EHR
//
//  Sin librerías externas: un mini-framework con CHECK y suites.
//  No depende de MongoDB ni de la red (no incluye MongoAPI.h), por
//  lo que corre igual en local y en integración continua.
//
//  Compilar y ejecutar:  .\pruebas.ps1
//  Código de salida: 0 si todo pasa, 1 si alguna prueba falla.
// ================================================================
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <set>
#include <map>
#include <random>
#include <algorithm>
#include <chrono>
#include <thread>
#include <atomic>

#include "../include/SOFA.h"
#include "../include/NEWS2.h"
#include "../include/Paciente.h"
#include "../include/TablaHash.h"
#include "../include/ArbolRojoNegro.h"
#include "../include/ColaPrioridad.h"
#include "../include/Grafo.h"
#include "../include/ArbolBPlus.h"
#include "../include/ColaMensajes.h"

// ── Mini-framework ───────────────────────────────────────────────
static int g_total = 0, g_fallos = 0, s_total = 0, s_fallos = 0;

#define CHECK(cond, msg)                                                   \
    do {                                                                   \
        g_total++; s_total++;                                              \
        if (!(cond)) {                                                     \
            g_fallos++; s_fallos++;                                        \
            std::cout << "    FALLA: " << msg << "  (" #cond ", linea "    \
                      << __LINE__ << ")\n";                                \
        }                                                                  \
    } while (0)

template <class F>
static void suite(const std::string& nombre, F cuerpo) {
    s_total = s_fallos = 0;
    auto t0 = std::chrono::steady_clock::now();
    cuerpo();
    long ms = (long)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    std::cout << "  " << (s_fallos ? "[FALLA]" : "[ OK  ]") << " " << std::left << std::setw(34)
              << nombre << std::right << std::setw(6) << s_total << " verificaciones"
              << std::setw(7) << ms << " ms\n";
}

static Paciente pac(const std::string& id, int triage, double sofa, bool uci = false) {
    Paciente p(id, "Paciente " + id, "O+", triage, sofa, uci);
    return p;
}

// ================================================================
int main() {
    std::cout << "\n  Pruebas unitarias - Sistema EHR\n"
              << "  ---------------------------------------------------------------\n";

    // ── SOFA ─────────────────────────────────────────────────────
    suite("SOFA: calculo por sistemas", [] {
        ParametrosSOFA normal;
        CHECK(SOFA::total(normal) == 0, "valores normales deben dar 0");

        ParametrosSOFA s;   // caso usado en la demostración
        s.pao2fio2 = 150; s.ventilado = true; s.plaquetas = 45; s.bilirrubina = 2.5;
        s.pam = 65; s.vasopresor = 1; s.glasgow = 11; s.creatinina = 2.2;
        ComponentesSOFA c = SOFA::calcular(s);
        CHECK(c.respiratorio == 3 && c.coagulacion == 3 && c.hepatico == 2, "componentes 1-3");
        CHECK(c.cardiovascular == 2 && c.neurologico == 2 && c.renal == 2, "componentes 4-6");
        CHECK(c.total() == 14, "total del caso de ejemplo = 14");

        ParametrosSOFA m;   // máximo posible
        m.pao2fio2 = 80; m.ventilado = true; m.plaquetas = 10; m.bilirrubina = 15;
        m.vasopresor = 3; m.glasgow = 3; m.creatinina = 6;
        CHECK(SOFA::total(m) == 24, "maximo = 24");

        ParametrosSOFA sinVent = s; sinVent.ventilado = false;
        CHECK(SOFA::calcular(sinVent).respiratorio == 2, "PaO2/FiO2 < 200 sin ventilacion = 2");
    });

    // ── NEWS2 ────────────────────────────────────────────────────
    suite("NEWS2: signos vitales", [] {
        SignosVitales n; n.sistolica = 120; n.saturacion = 98; n.fc = 75; n.fr = 16; n.temperatura = 36.8;
        CHECK(NEWS2::total(n) == 0, "signos normales = 0");
        CHECK(std::string(NEWS2::riesgo(NEWS2::calcular(n))) == "bajo", "riesgo bajo");

        SignosVitales g; g.sistolica = 95; g.saturacion = 90; g.fc = 120; g.fr = 26;
        g.temperatura = 39.5; g.alerta = false;
        CHECK(NEWS2::total(g) == 15, "caso grave = 15");
        CHECK(std::string(NEWS2::riesgo(NEWS2::calcular(g))) == "alto", "riesgo alto (>=7)");

        SignosVitales r = n; r.fr = 7;       // un solo parámetro en 3 puntos
        CHECK(NEWS2::total(r) == 3, "FR 7 = 3 puntos");
        CHECK(std::string(NEWS2::riesgo(NEWS2::calcular(r))) == "bajo-medio", "parametro rojo = bajo-medio");

        SignosVitales parcial; parcial.sistolica = 120; parcial.saturacion = 98; parcial.fc = 75;
        CHECK(NEWS2::total(parcial) == 0, "FR/temperatura no medidas no suman");

        Paciente sin; CHECK(sin.urgenciaNEWS2() == 5, "sin signos se asume 5, nunca 0");
    });

    // ── Tabla Hash lineal ────────────────────────────────────────
    suite("Tabla Hash: linear hashing", [] {
        TablaHash t;
        int splitsPrevios = t.splits();
        bool cargaOk = true;
        for (int i = 0; i < 500; i++) {
            t.insertar(pac("H" + std::to_string(i), 3, 0));
            if (t.carga() > 0.75 + 1e-9) cargaOk = false;
        }
        CHECK(t.elementos() == 500, "500 elementos");
        CHECK(cargaOk, "el factor de carga nunca supera 0.75 tras insertar");
        CHECK(t.splits() > splitsPrevios, "hubo splits dinamicos");
        CHECK(t.buckets() == 8 + t.splits(), "cada split agrega exactamente un bucket");

        bool todos = true;
        for (int i = 0; i < 500; i++) if (!t.buscar("H" + std::to_string(i))) todos = false;
        CHECK(todos, "todos los IDs se encuentran despues de los splits");
        CHECK(t.buscar("NO-EXISTE") == nullptr, "ID inexistente devuelve nullptr");

        t.insertar(pac("H7", 1, 0));
        CHECK(t.elementos() == 500 && t.buscar("H7")->nivelTriage == 1, "insertar duplicado actualiza");

        for (int i = 0; i < 500; i += 2) t.eliminar("H" + std::to_string(i));
        CHECK(t.elementos() == 250, "eliminar la mitad");
        CHECK(!t.buscar("H0") && t.buscar("H1"), "eliminados no aparecen; el resto si");
    });

    // ── Árbol Rojo-Negro ─────────────────────────────────────────
    suite("Arbol Rojo-Negro: invariantes", [] {
        std::mt19937 rng(42);
        ArbolRojoNegro t;
        std::map<std::string, double> ref;       // id -> sofa
        bool invariantes = true;
        std::string err;
        for (int op = 0; op < 3000; op++) {
            std::string id = "U" + std::to_string(rng() % 300);
            if (rng() % 3 && !ref.count(id)) {
                double sofa = (rng() % 241) / 10.0;
                t.insertar(pac(id, 2, sofa, true));
                ref[id] = sofa;
            } else if (ref.count(id)) {
                CHECK(t.eliminar(ref[id], id), "eliminar por clave existente");
                ref.erase(id);
            }
            if (!t.verificar(err)) { invariantes = false; break; }
        }
        CHECK(invariantes, "propiedades RN tras 3000 operaciones: " + err);
        CHECK(t.tamanio() == (int)ref.size(), "tamanio coincide con la referencia");

        auto rank = t.rankingUCI();
        bool desc = true;
        for (size_t i = 1; i < rank.size(); i++) if (rank[i - 1].scoreSOFA < rank[i].scoreSOFA) desc = false;
        CHECK(desc, "rankingUCI ordenado por SOFA descendente");

        bool clave = true;
        for (auto& kv : ref) if (!t.buscarPorClave(kv.second, kv.first)) clave = false;
        CHECK(clave, "buscarPorClave encuentra todos (O(log n))");
        CHECK(!t.buscarPorClave(99, "U1"), "clave con SOFA incorrecto no se encuentra");
        if (!ref.empty()) CHECK(t.buscar(ref.begin()->first) != nullptr, "buscar solo por id (O(n))");
    });

    // ── Max-Heap de triaje ───────────────────────────────────────
    suite("Max-Heap: orden de triaje", [] {
        std::mt19937 rng(7);
        ColaPrioridad h;
        std::vector<Paciente> todos;
        for (int i = 0; i < 300; i++) {
            Paciente p = pac("T" + std::to_string(i), 1 + rng() % 5, 0);
            if (rng() % 2) { p.signos.medido = true; p.signos.sistolica = 80 + rng() % 80;
                             p.signos.saturacion = 85 + rng() % 15; p.signos.fc = 50 + rng() % 90; }
            h.insertar(p);
            todos.push_back(p);
        }
        // Cambios de prioridad en caliente
        for (int i = 0; i < 60; i++) {
            Paciente& p = todos[rng() % todos.size()];
            p.nivelTriage = 1 + rng() % 5;
            h.actualizarPaciente(p);
        }
        auto antes = [](const Paciente& a, const Paciente& b) {
            if (a.nivelTriage != b.nivelTriage) return a.nivelTriage < b.nivelTriage;
            if (a.urgenciaNEWS2() != b.urgenciaNEWS2()) return a.urgenciaNEWS2() > b.urgenciaNEWS2();
            return a.idPaciente < b.idPaciente;
        };
        std::sort(todos.begin(), todos.end(), antes);
        bool orden = true;
        for (const Paciente& esperado : todos) {
            Paciente p = h.extraerUrgente();
            if (p.idPaciente != esperado.idPaciente) { orden = false; break; }
        }
        CHECK(orden, "extraccion = nivel asc, NEWS2 desc, id asc (incluye actualizaciones)");
        CHECK(h.vacia(), "heap vacio al final");

        ColaPrioridad e;
        e.insertar(pac("A", 3, 0)); e.insertar(pac("B", 1, 0)); e.insertar(pac("C", 2, 0));
        CHECK(e.eliminar("B") && e.verUrgente().idPaciente == "C", "eliminar la raiz reordena");
    });

    // ── Grafo de derivaciones ────────────────────────────────────
    suite("Grafo: Dijkstra y BFS", [] {
        Grafo g;   // trae la red de ejemplo
        std::vector<std::string> camino;
        int min = 0;
        CHECK(g.rutaMasCorta("H-SUR", "C-REHAB", camino, min), "existe ruta H-SUR -> C-REHAB");
        CHECK(min == 65, "tiempo minimo = 65 min (via E-TRAUMA)");
        CHECK(camino.size() == 3 && camino[1] == "E-TRAUMA", "camino H-SUR, E-TRAUMA, C-REHAB");
        CHECK(!g.rutaMasCorta("C-REHAB", "H-NORTE", camino, min), "sin ruta de vuelta (grafo dirigido)");

        auto alc = g.alcanzables("H-NORTE");
        CHECK(alc.front() == "H-NORTE" && alc.size() == 8, "desde H-NORTE se alcanzan los 8 nodos");

        int aristas = g.numAristas();
        CHECK(g.agregarNodo({"H-ESTE", "Hospital Este", "hospital"}), "agregar nodo");
        CHECK(!g.agregarNodo({"H-ESTE", "Duplicado", "hospital"}), "no admite IDs duplicados");
        CHECK(g.agregarArista("H-ESTE", "H-CENTRAL", 15), "agregar arista");
        CHECK(g.derivar("P001", "H-ESTE", "H-CENTRAL", "UCI") > 0, "derivar por arista existente");
        CHECK(g.derivar("P001", "H-CENTRAL", "H-ESTE", "x") == 0, "no deriva sin arista");
        CHECK(g.eliminarNodo("H-ESTE") && g.numAristas() == aristas, "eliminar nodo borra sus aristas");
    });

    // ── Árbol B+ ─────────────────────────────────────────────────
    suite("Arbol B+: indice y rangos", [] {
        std::mt19937 rng(2026);
        ArbolBPlus t;
        std::set<std::string> ref;
        bool invariantes = true, coincide = true;
        std::string err;
        for (int op = 0; op < 4000; op++) {
            char b[8]; std::snprintf(b, sizeof b, "P%03u", (unsigned)(rng() % 400));
            std::string k = b;
            if (rng() % 3) { t.insertar(k, "N" + k); ref.insert(k); }
            else if (t.eliminar(k) != (ref.erase(k) > 0)) coincide = false;
            if (!t.verificar(err)) { invariantes = false; break; }
        }
        CHECK(invariantes, "invariantes B+ tras 4000 operaciones: " + err);
        CHECK(coincide, "eliminar devuelve lo mismo que la referencia");
        CHECK(t.tamanio() == (int)ref.size(), "tamanio coincide");
        CHECK(t.enOrden() == std::vector<std::string>(ref.begin(), ref.end()), "hojas enlazadas en orden");
        CHECK(t.splits() > 0 && t.fusiones() > 0 && t.prestamos() > 0, "hubo splits, fusiones y prestamos");

        int hojas = 0;
        auto r = t.rango("P100", "P199", &hojas);
        std::vector<std::string> esperado;
        for (auto& k : ref) if (k >= "P100" && k <= "P199") esperado.push_back(k);
        bool rangoOk = r.size() == esperado.size();
        for (size_t i = 0; rangoOk && i < r.size(); i++) rangoOk = r[i].first == esperado[i];
        CHECK(rangoOk, "rango [P100, P199] correcto");
        CHECK(hojas <= (int)esperado.size() + 2, "el rango solo recorre las hojas necesarias");

        std::vector<std::string> camino;
        std::string valor;
        if (!ref.empty()) {
            const std::string& k = *ref.begin();
            CHECK(t.buscar(k, &camino, nullptr, &valor) && valor == "N" + k, "buscar devuelve el valor");
            CHECK((int)camino.size() == t.altura(), "la busqueda visita un nodo por nivel");
        }

        ArbolBPlus v;
        for (int i = 0; i < 50; i++) v.insertar("K" + std::to_string(100 + i), "");
        for (int i = 0; i < 50; i++) v.eliminar("K" + std::to_string(100 + i));
        CHECK(v.tamanio() == 0 && v.altura() == 1 && v.verificar(err), "vaciar el arbol reduce la altura a 1");
    });

    // ── Cola de mensajes (productor-consumidor) ──────────────────
    suite("Cola de mensajes: asincronia", [] {
        // 1) Orden FIFO con varios productores concurrentes
        {
            ColaMensajes c;
            std::vector<long long> recibidos;
            std::mutex m;
            c.iniciar([&](MensajeSync& msg) {
                std::lock_guard<std::mutex> l(m); recibidos.push_back(msg.id); msg.codigo = 200; return true;
            });
            std::vector<std::thread> productores;
            for (int p = 0; p < 4; p++)
                productores.emplace_back([&c, p] {
                    for (int i = 0; i < 50; i++) c.encolar("INSERT", pac("Q" + std::to_string(p * 100 + i), 3, 0));
                });
            for (auto& th : productores) th.join();
            c.detener();                       // drena antes de terminar
            CHECK(recibidos.size() == 200, "los 200 mensajes se procesan (detener drena la cola)");
            CHECK(std::is_sorted(recibidos.begin(), recibidos.end()), "se procesan en orden FIFO");
        }
        // 2) El productor no espera al consumidor
        {
            ColaMensajes c;
            c.iniciar([](MensajeSync&) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); return true; });
            auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < 5; i++) c.encolar("UPDATE", pac("L" + std::to_string(i), 3, 0));
            long ms = (long)std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count();
            CHECK(ms < 50, "encolar 5 mensajes lentos tarda < 50 ms (no bloquea)");
            CHECK(c.pendientesCount() >= 4, "los mensajes quedan pendientes mientras el consumidor trabaja");
            c.detener();
            CHECK(c.pendientesCount() == 0, "cola vacia tras detener");
        }
        // 3) Reintentos y fallos
        {
            ColaMensajes c;
            std::atomic<int> llamadas{0};
            c.iniciar([&](MensajeSync& msg) { return ++llamadas >= 3 && msg.tipo == "INSERT"; });
            c.encolar("INSERT", pac("R1", 3, 0));   // falla 2 veces, la 3ra funciona
            c.encolar("DELETE", pac("R2", 3, 0));   // falla siempre
            c.detener();
            std::string j = c.exportarJson();
            CHECK(j.find("\"exitosos\":1") != std::string::npos, "un mensaje exitoso tras reintentos");
            CHECK(j.find("\"fallidos\":1") != std::string::npos, "un mensaje fallido tras 3 intentos");
            CHECK(llamadas == 3 + ColaMensajes::MAX_INTENTOS, "3 intentos + MAX_INTENTOS llamadas");
        }
        // 4) Pausa: se acumulan y se envían al reanudar
        {
            ColaMensajes c;
            std::atomic<int> enviados{0};
            c.iniciar([&](MensajeSync&) { enviados++; return true; });
            c.pausar(true);
            for (int i = 0; i < 3; i++) c.encolar("INSERT", pac("Z" + std::to_string(i), 3, 0));
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            CHECK(enviados == 0 && c.pendientesCount() == 3, "en pausa nada se envia");
            c.pausar(false);
            c.detener();
            CHECK(enviados == 3, "al reanudar se envian los 3");
        }
    });

    std::cout << "  ---------------------------------------------------------------\n"
              << "  Total: " << g_total << " verificaciones, " << g_fallos << " fallo(s)\n\n";
    return g_fallos ? 1 : 0;
}
