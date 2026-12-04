#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include "Serializador.h"

// ================================================================
//  ArbolBPlus.h  –  Árbol B+ como índice de expedientes por ID
//
//  Simula el índice de una base de datos: las claves (idPaciente)
//  viven ordenadas en las HOJAS, que están enlazadas entre sí; los
//  nodos internos solo guían la búsqueda. Esto permite:
//    - buscar un ID            : O(log n)
//    - listar en orden / rango : O(log n + k)  (k = resultados)
//  La Tabla Hash da O(1) por ID exacto, pero no puede responder
//  "todos los IDs entre P003 y P010": para eso existe este índice.
//
//  Orden (máximo de hijos) = 4  →  máximo 3 claves por nodo y
//  mínimo 1 en nodos no raíz. Un orden pequeño hace visibles los
//  splits, préstamos y fusiones en el visualizador.
//
//  Invariantes (ver verificar()):
//    1. Todas las hojas están a la misma profundidad.
//    2. Claves ordenadas dentro de cada nodo.
//    3. Hijo i < clave[i] <= hijo i+1 (separadores).
//    4. MIN <= #claves <= MAX en nodos no raíz.
//    5. La lista enlazada de hojas recorre todas las claves en orden.
// ================================================================

class ArbolBPlus {
public:
    static const int ORDEN = 4;              // máximo de hijos
    static const int MAX   = ORDEN - 1;      // máximo de claves
    static const int MIN   = 1;              // mínimo de claves (no raíz)

private:
    struct Nodo {
        bool                     hoja = true;
        std::vector<std::string> claves;
        std::vector<std::string> valores;    // solo hojas: nombre del paciente
        std::vector<Nodo*>       hijos;      // solo internos
        Nodo*                    siguiente = nullptr;   // solo hojas
    };

    Nodo* raiz;
    int   tamanio_ = 0;
    long  splits_ = 0, fusiones_ = 0, prestamos_ = 0;

    // Índice del hijo por el que bajar: cantidad de claves <= clave
    static int hijoPara(const Nodo* n, const std::string& clave) {
        return (int)(std::upper_bound(n->claves.begin(), n->claves.end(), clave) - n->claves.begin());
    }

    static void liberar(Nodo* n) {
        if (!n) return;
        for (Nodo* h : n->hijos) liberar(h);
        delete n;
    }

    // ── Inserción recursiva. Devuelve true si el nodo se dividió:
    //    'sube' es la clave separadora y 'nuevo' el nodo derecho.
    bool insertarRec(Nodo* n, const std::string& clave, const std::string& valor,
                     std::string& sube, Nodo*& nuevo, bool& insertado) {
        if (n->hoja) {
            auto it = std::lower_bound(n->claves.begin(), n->claves.end(), clave);
            size_t pos = it - n->claves.begin();
            if (it != n->claves.end() && *it == clave) {      // ya existe: actualizar
                n->valores[pos] = valor;
                insertado = false;
                return false;
            }
            n->claves.insert(it, clave);
            n->valores.insert(n->valores.begin() + pos, valor);
            insertado = true;
            if ((int)n->claves.size() <= MAX) return false;

            // Split de hoja: la mitad derecha pasa a un nodo nuevo;
            // su primera clave se COPIA hacia arriba (sigue en la hoja).
            splits_++;
            size_t mid = n->claves.size() / 2;
            Nodo* d = new Nodo();
            d->hoja = true;
            d->claves.assign(n->claves.begin() + mid, n->claves.end());
            d->valores.assign(n->valores.begin() + mid, n->valores.end());
            n->claves.resize(mid);
            n->valores.resize(mid);
            d->siguiente = n->siguiente;
            n->siguiente = d;
            sube = d->claves.front();
            nuevo = d;
            return true;
        }

        int i = hijoPara(n, clave);
        std::string subeHijo;
        Nodo* nuevoHijo = nullptr;
        if (!insertarRec(n->hijos[i], clave, valor, subeHijo, nuevoHijo, insertado)) return false;

        n->claves.insert(n->claves.begin() + i, subeHijo);
        n->hijos.insert(n->hijos.begin() + i + 1, nuevoHijo);
        if ((int)n->claves.size() <= MAX) return false;

        // Split de nodo interno: la clave central SUBE (no se copia)
        splits_++;
        size_t mid = n->claves.size() / 2;
        Nodo* d = new Nodo();
        d->hoja = false;
        sube = n->claves[mid];
        d->claves.assign(n->claves.begin() + mid + 1, n->claves.end());
        d->hijos.assign(n->hijos.begin() + mid + 1, n->hijos.end());
        n->claves.resize(mid);
        n->hijos.resize(mid + 1);
        nuevo = d;
        return true;
    }

    // ── Repara el hijo i de 'p' si quedó con menos de MIN claves ──
    void repararHijo(Nodo* p, int i) {
        Nodo* c = p->hijos[i];
        if ((int)c->claves.size() >= MIN) return;
        Nodo* izq = i > 0 ? p->hijos[i - 1] : nullptr;
        Nodo* der = i + 1 < (int)p->hijos.size() ? p->hijos[i + 1] : nullptr;

        if (c->hoja) {
            if (izq && (int)izq->claves.size() > MIN) {           // préstamo izquierdo
                prestamos_++;
                c->claves.insert(c->claves.begin(), izq->claves.back());
                c->valores.insert(c->valores.begin(), izq->valores.back());
                izq->claves.pop_back(); izq->valores.pop_back();
                p->claves[i - 1] = c->claves.front();
            } else if (der && (int)der->claves.size() > MIN) {    // préstamo derecho
                prestamos_++;
                c->claves.push_back(der->claves.front());
                c->valores.push_back(der->valores.front());
                der->claves.erase(der->claves.begin());
                der->valores.erase(der->valores.begin());
                p->claves[i] = der->claves.front();
            } else if (izq) {                                     // fusión con izquierda
                fusiones_++;
                izq->claves.insert(izq->claves.end(), c->claves.begin(), c->claves.end());
                izq->valores.insert(izq->valores.end(), c->valores.begin(), c->valores.end());
                izq->siguiente = c->siguiente;
                p->claves.erase(p->claves.begin() + i - 1);
                p->hijos.erase(p->hijos.begin() + i);
                delete c;
            } else if (der) {                                     // fusión con derecha
                fusiones_++;
                c->claves.insert(c->claves.end(), der->claves.begin(), der->claves.end());
                c->valores.insert(c->valores.end(), der->valores.begin(), der->valores.end());
                c->siguiente = der->siguiente;
                p->claves.erase(p->claves.begin() + i);
                p->hijos.erase(p->hijos.begin() + i + 1);
                delete der;
            }
            return;
        }

        // Nodo interno: los préstamos "rotan" a través del separador del padre
        if (izq && (int)izq->claves.size() > MIN) {
            prestamos_++;
            c->claves.insert(c->claves.begin(), p->claves[i - 1]);
            c->hijos.insert(c->hijos.begin(), izq->hijos.back());
            p->claves[i - 1] = izq->claves.back();
            izq->claves.pop_back(); izq->hijos.pop_back();
        } else if (der && (int)der->claves.size() > MIN) {
            prestamos_++;
            c->claves.push_back(p->claves[i]);
            c->hijos.push_back(der->hijos.front());
            p->claves[i] = der->claves.front();
            der->claves.erase(der->claves.begin());
            der->hijos.erase(der->hijos.begin());
        } else if (izq) {
            fusiones_++;
            izq->claves.push_back(p->claves[i - 1]);
            izq->claves.insert(izq->claves.end(), c->claves.begin(), c->claves.end());
            izq->hijos.insert(izq->hijos.end(), c->hijos.begin(), c->hijos.end());
            p->claves.erase(p->claves.begin() + i - 1);
            p->hijos.erase(p->hijos.begin() + i);
            c->hijos.clear();
            delete c;
        } else if (der) {
            fusiones_++;
            c->claves.push_back(p->claves[i]);
            c->claves.insert(c->claves.end(), der->claves.begin(), der->claves.end());
            c->hijos.insert(c->hijos.end(), der->hijos.begin(), der->hijos.end());
            p->claves.erase(p->claves.begin() + i);
            p->hijos.erase(p->hijos.begin() + i + 1);
            der->hijos.clear();
            delete der;
        }
    }

    bool eliminarRec(Nodo* n, const std::string& clave) {
        if (n->hoja) {
            auto it = std::lower_bound(n->claves.begin(), n->claves.end(), clave);
            if (it == n->claves.end() || *it != clave) return false;
            size_t pos = it - n->claves.begin();
            n->claves.erase(it);
            n->valores.erase(n->valores.begin() + pos);
            return true;
        }
        int i = hijoPara(n, clave);
        if (!eliminarRec(n->hijos[i], clave)) return false;
        repararHijo(n, i);
        return true;
    }

    Nodo* hojaPara(const std::string& clave) const {
        Nodo* n = raiz;
        while (!n->hoja) n = n->hijos[hijoPara(n, clave)];
        return n;
    }

    Nodo* primeraHoja() const {
        Nodo* n = raiz;
        while (!n->hoja) n = n->hijos.front();
        return n;
    }

    // ── Verificación recursiva de invariantes ────────────────────
    bool verificarRec(const Nodo* n, int prof, int& profHoja, const std::string* min,
                      const std::string* max, bool esRaiz, std::string& err) const {
        int k = (int)n->claves.size();
        if (k > MAX) { err = "nodo con mas de MAX claves"; return false; }
        if (!esRaiz && k < MIN) { err = "nodo no raiz con menos de MIN claves"; return false; }
        for (int j = 1; j < k; j++)
            if (!(n->claves[j - 1] < n->claves[j])) { err = "claves desordenadas"; return false; }
        for (const auto& c : n->claves) {
            if (min && c < *min) { err = "clave menor que el separador izquierdo"; return false; }
            if (max && !(c < *max)) { err = "clave no menor que el separador derecho"; return false; }
        }
        if (n->hoja) {
            if (n->valores.size() != n->claves.size()) { err = "valores y claves no coinciden"; return false; }
            if (profHoja < 0) profHoja = prof;
            else if (profHoja != prof) { err = "hojas a distinta profundidad"; return false; }
            return true;
        }
        if ((int)n->hijos.size() != k + 1) { err = "hijos != claves + 1"; return false; }
        for (int j = 0; j <= k; j++) {
            const std::string* lo = j == 0 ? min : &n->claves[j - 1];
            const std::string* hi = j == k ? max : &n->claves[j];
            if (!verificarRec(n->hijos[j], prof + 1, profHoja, lo, hi, false, err)) return false;
        }
        return true;
    }

    std::string nodoJson(const Nodo* n, int& contador) const {
        std::string s = "{\"id\":" + std::to_string(contador++) +
                        ",\"hoja\":" + Out::boolean(n->hoja) + ",\"claves\":[";
        for (size_t i = 0; i < n->claves.size(); i++) {
            if (i) s += ",";
            s += Out::q(n->claves[i]);
        }
        s += "]";
        if (n->hoja) {
            s += ",\"nombres\":[";
            for (size_t i = 0; i < n->valores.size(); i++) {
                if (i) s += ",";
                s += Out::q(n->valores[i]);
            }
            s += "]";
        } else {
            s += ",\"hijos\":[";
            for (size_t i = 0; i < n->hijos.size(); i++) {
                if (i) s += ",";
                s += nodoJson(n->hijos[i], contador);
            }
            s += "]";
        }
        return s + "}";
    }

public:
    ArbolBPlus() : raiz(new Nodo()) {}
    ~ArbolBPlus() { liberar(raiz); }
    ArbolBPlus(const ArbolBPlus&) = delete;
    ArbolBPlus& operator=(const ArbolBPlus&) = delete;

    int  tamanio()   const { return tamanio_; }
    long splits()    const { return splits_; }
    long fusiones()  const { return fusiones_; }
    long prestamos() const { return prestamos_; }

    int altura() const {
        int h = 1;
        for (Nodo* n = raiz; !n->hoja; n = n->hijos.front()) h++;
        return h;
    }

    // ── Insertar (si la clave existe, actualiza el valor) ────────
    //    Devuelve true si la clave es nueva.
    bool insertar(const std::string& clave, const std::string& valor) {
        std::string sube;
        Nodo* nuevo = nullptr;
        bool insertado = false;
        if (insertarRec(raiz, clave, valor, sube, nuevo, insertado)) {
            Nodo* r = new Nodo();                 // la raíz se dividió: crece la altura
            r->hoja = false;
            r->claves.push_back(sube);
            r->hijos.push_back(raiz);
            r->hijos.push_back(nuevo);
            raiz = r;
        }
        if (insertado) tamanio_++;
        return insertado;
    }

    // ── Eliminar. Devuelve false si la clave no existía ──────────
    bool eliminar(const std::string& clave) {
        if (!eliminarRec(raiz, clave)) return false;
        tamanio_--;
        if (!raiz->hoja && raiz->claves.empty()) {   // la raíz quedó vacía: baja la altura
            Nodo* vieja = raiz;
            raiz = raiz->hijos.front();
            vieja->hijos.clear();
            delete vieja;
        }
        return true;
    }

    // ── Buscar con traza: claves de cada nodo visitado ───────────
    bool buscar(const std::string& clave, std::vector<std::string>* camino = nullptr,
                int* comparaciones = nullptr, std::string* valor = nullptr) const {
        const Nodo* n = raiz;
        int comp = 0;
        while (true) {
            if (camino) {
                std::string s = n->hoja ? "Hoja [" : "Interno [";
                for (size_t i = 0; i < n->claves.size(); i++) s += (i ? " | " : "") + n->claves[i];
                camino->push_back(s + "]");
            }
            if (n->hoja) break;
            // búsqueda lineal dentro del nodo para contar comparaciones
            int i = 0;
            while (i < (int)n->claves.size()) { comp++; if (clave < n->claves[i]) break; i++; }
            n = n->hijos[i];
        }
        for (size_t i = 0; i < n->claves.size(); i++) {
            comp++;
            if (n->claves[i] == clave) {
                if (valor) *valor = n->valores[i];
                if (comparaciones) *comparaciones = comp;
                return true;
            }
        }
        if (comparaciones) *comparaciones = comp;
        return false;
    }

    // ── Consulta por rango [desde, hasta] usando las hojas enlazadas ─
    //    'hojasVisitadas' cuenta cuántas hojas se recorrieron.
    std::vector<std::pair<std::string, std::string>>
    rango(const std::string& desde, const std::string& hasta, int* hojasVisitadas = nullptr) const {
        std::vector<std::pair<std::string, std::string>> r;
        int hojas = 0;
        const Nodo* n = desde.empty() ? primeraHoja() : hojaPara(desde);
        for (; n; n = n->siguiente) {
            hojas++;
            bool fin = false;
            for (size_t i = 0; i < n->claves.size(); i++) {
                if (!desde.empty() && n->claves[i] < desde) continue;
                if (!hasta.empty() && hasta < n->claves[i]) { fin = true; break; }
                r.emplace_back(n->claves[i], n->valores[i]);
            }
            if (fin) break;
        }
        if (hojasVisitadas) *hojasVisitadas = hojas;
        return r;
    }

    // Todas las claves en orden (recorriendo la lista de hojas)
    std::vector<std::string> enOrden() const {
        std::vector<std::string> v;
        for (const Nodo* n = primeraHoja(); n; n = n->siguiente)
            v.insert(v.end(), n->claves.begin(), n->claves.end());
        return v;
    }

    // ── Verifica las 5 invariantes. 'err' explica la primera falla ─
    bool verificar(std::string& err) const {
        int profHoja = -1;
        if (!verificarRec(raiz, 0, profHoja, nullptr, nullptr, true, err)) return false;
        std::vector<std::string> v = enOrden();
        if ((int)v.size() != tamanio_) { err = "la lista de hojas no tiene todas las claves"; return false; }
        for (size_t i = 1; i < v.size(); i++)
            if (!(v[i - 1] < v[i])) { err = "la lista de hojas no esta ordenada"; return false; }
        return true;
    }

    // ── Exportación JSON para el visualizador ────────────────────
    std::string exportarJson() const {
        int contador = 0;
        std::string hojas = "[";
        bool primera = true;
        for (const Nodo* n = primeraHoja(); n; n = n->siguiente) {
            if (!primera) hojas += ",";
            primera = false;
            hojas += "[";
            for (size_t i = 0; i < n->claves.size(); i++) {
                if (i) hojas += ",";
                hojas += Out::q(n->claves[i]);
            }
            hojas += "]";
        }
        hojas += "]";
        return "{\"orden\":" + std::to_string(ORDEN)
            + ",\"maxClaves\":" + std::to_string(MAX)
            + ",\"minClaves\":" + std::to_string(MIN)
            + ",\"tamanio\":" + std::to_string(tamanio_)
            + ",\"altura\":" + std::to_string(altura())
            + ",\"splits\":" + std::to_string(splits_)
            + ",\"fusiones\":" + std::to_string(fusiones_)
            + ",\"prestamos\":" + std::to_string(prestamos_)
            + ",\"raiz\":" + nodoJson(raiz, contador)
            + ",\"hojas\":" + hojas + "}";
    }
};
