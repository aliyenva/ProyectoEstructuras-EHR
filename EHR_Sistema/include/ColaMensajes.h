#pragma once
#include <deque>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <atomic>
#include <chrono>
#include <ctime>
#include "Paciente.h"
#include "Serializador.h"

// ================================================================
//  ColaMensajes.h  –  Servicio de colas para comunicación asincrónica
//
//  Patrón productor-consumidor entre dos componentes:
//    - Productor : EHRManager (cada alta, cambio o baja encola un
//                  mensaje y responde al usuario SIN esperar a la nube).
//    - Consumidor: un hilo trabajador que toma los mensajes en orden
//                  FIFO y los envía a MongoDB, con reintentos.
//
//  Garantías:
//    - Orden: un solo consumidor → los mensajes de un mismo paciente
//      (INSERT, UPDATE, DELETE) llegan a la nube en el orden en que
//      se generaron.
//    - Concurrencia: la cola se protege con std::mutex y el
//      consumidor duerme en una std::condition_variable (sin espera
//      activa).
//    - Reintentos: hasta MAX_INTENTOS con espera creciente; si todos
//      fallan, el mensaje queda en el historial como "fallido".
//    - Cierre: detener() deja que el consumidor vacíe la cola antes
//      de terminar el hilo (no se pierden mensajes al salir del menú).
//
//  Complejidad: encolar O(1), desencolar O(1).
// ================================================================

struct MensajeSync {
    long long   id = 0;
    std::string tipo;           // INSERT | UPDATE | DELETE
    std::string idPaciente;
    Paciente    paciente;       // copia de los datos a enviar
    std::string estado = "pendiente";   // pendiente | procesando | ok | fallido
    int         intentos = 0;
    int         codigo = 0;     // último código HTTP
    long        ms = 0;         // duración total del envío
    std::string encolado, terminado;    // HH:MM:SS
};

class ColaMensajes {
public:
    // Devuelve true si el envío tuvo éxito; debe llenar codigo y ms
    using Procesador = std::function<bool(MensajeSync&)>;
    static const int MAX_INTENTOS = 3;
    static const size_t MAX_HISTORIAL = 40;

private:
    std::deque<MensajeSync> pendientes;
    std::deque<MensajeSync> historial;     // procesados (más reciente al final)
    MensajeSync             actual;
    bool                    hayActual = false;

    mutable std::mutex      mtx;
    std::condition_variable cv;
    std::thread             trabajador;
    Procesador              procesar;
    bool                    cerrando = false;
    bool                    pausada  = false;

    long long siguienteId = 1;
    long long encolados = 0, exitosos = 0, fallidos = 0;

    static std::string hora() {
        std::time_t t = std::time(nullptr);
        char b[16];
        std::strftime(b, sizeof b, "%H:%M:%S", std::localtime(&t));
        return b;
    }

    // ── Bucle del consumidor ─────────────────────────────────────
    void bucle() {
        while (true) {
            MensajeSync m;
            {
                std::unique_lock<std::mutex> lock(mtx);
                // Duerme hasta que haya trabajo (y no esté en pausa) o se pida cerrar.
                // detener() quita la pausa, así que al cerrar siempre se drena.
                cv.wait(lock, [this] { return (!pendientes.empty() && !pausada) || cerrando; });
                if (pendientes.empty()) return;      // cerrando y sin trabajo
                if (pausada) continue;
                m = pendientes.front();
                pendientes.pop_front();
                m.estado = "procesando";
                actual = m;
                hayActual = true;
            }

            // Envío fuera del lock: los productores no se bloquean por la red
            auto t0 = std::chrono::steady_clock::now();
            bool ok = false;
            for (int intento = 1; intento <= MAX_INTENTOS && !ok; intento++) {
                m.intentos = intento;
                ok = procesar ? procesar(m) : false;
                if (!ok && intento < MAX_INTENTOS)
                    std::this_thread::sleep_for(std::chrono::milliseconds(400 * intento));
            }
            m.ms = (long)std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count();

            std::lock_guard<std::mutex> lock(mtx);
            m.estado = ok ? "ok" : "fallido";
            m.terminado = hora();
            if (ok) exitosos++; else fallidos++;
            historial.push_back(m);
            if (historial.size() > MAX_HISTORIAL) historial.pop_front();
            hayActual = false;
        }
    }

    static std::string mensajeJson(const MensajeSync& m) {
        return "{\"id\":" + std::to_string(m.id)
            + ",\"tipo\":" + Out::q(m.tipo)
            + ",\"idPaciente\":" + Out::q(m.idPaciente)
            + ",\"nombre\":" + Out::q(m.paciente.nombre)
            + ",\"estado\":" + Out::q(m.estado)
            + ",\"intentos\":" + std::to_string(m.intentos)
            + ",\"codigo\":" + std::to_string(m.codigo)
            + ",\"ms\":" + std::to_string(m.ms)
            + ",\"encolado\":" + Out::q(m.encolado)
            + ",\"terminado\":" + Out::q(m.terminado) + "}";
    }

public:
    ColaMensajes() = default;
    ~ColaMensajes() { detener(); }
    ColaMensajes(const ColaMensajes&) = delete;
    ColaMensajes& operator=(const ColaMensajes&) = delete;

    // Arranca el hilo consumidor con la función que envía cada mensaje
    void iniciar(Procesador p) {
        std::lock_guard<std::mutex> lock(mtx);
        if (trabajador.joinable()) return;
        procesar = std::move(p);
        cerrando = false;
        trabajador = std::thread([this] { bucle(); });
    }

    // Productor: encola y regresa de inmediato. Devuelve el id del mensaje.
    long long encolar(const std::string& tipo, const Paciente& p) {
        long long id;
        {
            std::lock_guard<std::mutex> lock(mtx);
            MensajeSync m;
            m.id = id = siguienteId++;
            m.tipo = tipo;
            m.idPaciente = p.idPaciente;
            m.paciente = p;
            m.encolado = hora();
            pendientes.push_back(m);
            encolados++;
        }
        cv.notify_one();
        return id;
    }

    // Pausar el consumidor (demostración: los mensajes se acumulan
    // mientras el sistema sigue respondiendo).
    void pausar(bool p) {
        { std::lock_guard<std::mutex> lock(mtx); pausada = p; }
        cv.notify_one();
    }

    // Vacía la cola y termina el hilo. Si está pausada, se reanuda para drenar.
    void detener() {
        {
            std::lock_guard<std::mutex> lock(mtx);
            if (!trabajador.joinable()) return;
            cerrando = true;
            pausada = false;
        }
        cv.notify_one();
        trabajador.join();
    }

    size_t pendientesCount() const {
        std::lock_guard<std::mutex> lock(mtx);
        return pendientes.size() + (hayActual ? 1 : 0);
    }

    bool estaPausada() const { std::lock_guard<std::mutex> lock(mtx); return pausada; }

    std::string exportarJson() const {
        std::lock_guard<std::mutex> lock(mtx);
        std::string s = "{\"pausada\":" + Out::boolean(pausada)
            + ",\"activa\":" + Out::boolean(trabajador.joinable())
            + ",\"encolados\":" + std::to_string(encolados)
            + ",\"exitosos\":" + std::to_string(exitosos)
            + ",\"fallidos\":" + std::to_string(fallidos)
            + ",\"maxIntentos\":" + std::to_string(MAX_INTENTOS)
            + ",\"actual\":" + (hayActual ? mensajeJson(actual) : std::string("null"))
            + ",\"pendientes\":[";
        for (size_t i = 0; i < pendientes.size(); i++) {
            if (i) s += ",";
            s += mensajeJson(pendientes[i]);
        }
        s += "],\"historial\":[";
        for (size_t i = historial.size(); i-- > 0;) {        // más reciente primero
            if (i != historial.size() - 1) s += ",";
            s += mensajeJson(historial[i]);
        }
        return s + "]}";
    }
};
