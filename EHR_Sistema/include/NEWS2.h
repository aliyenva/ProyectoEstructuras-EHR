#pragma once

// ================================================================
//  NEWS2.h  –  National Early Warning Score 2 (Royal College of
//  Physicians, 2017). Puntaje de deterioro clinico calculado con los
//  signos vitales que se toman a TODOS los pacientes en la consulta.
//  Rango 0-20 (mayor = mas riesgo).
//
//  Un valor 0 en un campo opcional significa "no medido" y no suma puntos.
//  Obligatorios en el sistema: sistolica, saturacion y fc.
//  Riesgo clinico: 0-4 bajo | un parametro en 3 = bajo-medio |
//                  5-6 medio | >=7 alto
// ================================================================

struct SignosVitales {
    bool   medido      = false;  // true si estan los 3 obligatorios
    int    sistolica   = 0;      // presion arterial sistolica (mmHg)
    int    saturacion  = 0;      // SpO2 (%)
    int    fc          = 0;      // frecuencia cardiaca (lpm)
    int    fr          = 0;      // frecuencia respiratoria (rpm), 0 = no medida
    double temperatura = 0;      // grados C, 0 = no medida
    bool   oxigeno     = false;  // recibe oxigeno suplementario
    bool   alerta      = true;   // consciente y alerta (ACVPU = A)
};

struct ComponentesNEWS2 {
    int fr = 0, saturacion = 0, oxigeno = 0, sistolica = 0;
    int fc = 0, conciencia = 0, temperatura = 0;
    int total() const {
        return fr + saturacion + oxigeno + sistolica + fc + conciencia + temperatura;
    }
    bool parametroRojo() const {   // algun parametro individual con 3 puntos
        return fr == 3 || saturacion == 3 || sistolica == 3 ||
               fc == 3 || conciencia == 3 || temperatura == 3;
    }
};

namespace NEWS2 {

inline ComponentesNEWS2 calcular(const SignosVitales& s) {
    ComponentesNEWS2 c;

    if (s.fr > 0) {
        if      (s.fr <= 8)  c.fr = 3;
        else if (s.fr <= 11) c.fr = 1;
        else if (s.fr <= 20) c.fr = 0;
        else if (s.fr <= 24) c.fr = 2;
        else                 c.fr = 3;
    }
    if (s.saturacion > 0) {                       // escala 1
        if      (s.saturacion <= 91) c.saturacion = 3;
        else if (s.saturacion <= 93) c.saturacion = 2;
        else if (s.saturacion <= 95) c.saturacion = 1;
    }
    if (s.oxigeno) c.oxigeno = 2;
    if (s.sistolica > 0) {
        if      (s.sistolica <= 90)  c.sistolica = 3;
        else if (s.sistolica <= 100) c.sistolica = 2;
        else if (s.sistolica <= 110) c.sistolica = 1;
        else if (s.sistolica <= 219) c.sistolica = 0;
        else                         c.sistolica = 3;
    }
    if (s.fc > 0) {
        if      (s.fc <= 40)  c.fc = 3;
        else if (s.fc <= 50)  c.fc = 1;
        else if (s.fc <= 90)  c.fc = 0;
        else if (s.fc <= 110) c.fc = 1;
        else if (s.fc <= 130) c.fc = 2;
        else                  c.fc = 3;
    }
    if (!s.alerta) c.conciencia = 3;
    if (s.temperatura > 0) {
        if      (s.temperatura <= 35.0) c.temperatura = 3;
        else if (s.temperatura <= 36.0) c.temperatura = 1;
        else if (s.temperatura <= 38.0) c.temperatura = 0;
        else if (s.temperatura <= 39.0) c.temperatura = 1;
        else                            c.temperatura = 2;
    }
    return c;
}

inline int total(const SignosVitales& s) { return calcular(s).total(); }

inline const char* riesgo(const ComponentesNEWS2& c) {
    int t = c.total();
    if (t >= 7) return "alto";
    if (t >= 5) return "medio";
    if (c.parametroRojo()) return "bajo-medio";
    return "bajo";
}

} // namespace NEWS2
