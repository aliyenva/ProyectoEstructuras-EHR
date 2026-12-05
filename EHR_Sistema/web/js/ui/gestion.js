// ui/gestion.js · Panel de gestión clínica: alta/edición, buscador y tabla (CRUD)
import { get, post, put, del, enc } from '../api.js';
import { emit, on } from '../store.js';
import { $, $$, esc, debounce, toast, badgeNivel, chipsTrace } from '../util.js';

let pacientes = [];       // última lista recibida
let editando = null;      // id en edición, o null (alta)
let pacienteEdit = null;  // objeto original en edición

const COMPONENTES = [
  ['respiratorio', 'Respiratorio'], ['coagulacion', 'Coagulación'], ['hepatico', 'Hepático'],
  ['cardiovascular', 'Cardiovascular'], ['neurologico', 'Neurológico'], ['renal', 'Renal'],
];

// ── Parámetros SOFA del formulario ───────────────────────────────
function leerParametros() {
  return {
    pao2fio2: +$('#s-pao2fio2').value,
    ventilado: $('#s-ventilado').checked,
    plaquetas: +$('#s-plaquetas').value,
    bilirrubina: +$('#s-bilirrubina').value,
    pam: +$('#s-pam').value,
    vasopresor: +$('#s-vasopresor').value,
    glasgow: +$('#s-glasgow').value,
    creatinina: +$('#s-creatinina').value,
  };
}

function escribirParametros(p) {
  $('#s-pao2fio2').value = p.pao2fio2;
  $('#s-ventilado').checked = !!p.ventilado;
  $('#s-plaquetas').value = p.plaquetas;
  $('#s-bilirrubina').value = p.bilirrubina;
  $('#s-pam').value = p.pam;
  $('#s-vasopresor').value = p.vasopresor;
  $('#s-glasgow').value = p.glasgow;
  $('#s-creatinina').value = p.creatinina;
}

/** Pide el cálculo al backend (única fuente de verdad del SOFA) */
async function calcularSOFA() {
  try {
    const r = await post('/api/sofa/calcular', leerParametros());
    const total = $('#sofa-total');
    total.textContent = r.total;
    total.parentElement.className = 'sofa-total' + (r.total >= 12 ? ' alto' : r.total >= 6 ? ' medio' : '');
    $('#sofa-bars').innerHTML = COMPONENTES.map(([k, nombre]) => {
      const v = r.componentes[k];
      return `<div class="bar-row"><span>${nombre}</span><div class="bar"><i class="${v >= 2 ? 'l' + v : ''}" style="width:${v * 25}%"></i></div><b>${v}</b></div>`;
    }).join('');
  } catch (e) {
    $('#sofa-bars').innerHTML = `<span class="muted small">${esc(e.message)}</span>`;
  }
}
const calcularSOFADebounce = debounce(calcularSOFA, 250);

// ── Signos vitales y NEWS2 (todos los pacientes) ─────────────────
const numOpc = (id) => ($('#' + id).value === '' ? 0 : +$('#' + id).value);

function leerSignos() {
  return {
    sistolica: numOpc('v-sistolica'),
    saturacion: numOpc('v-saturacion'),
    fc: numOpc('v-fc'),
    fr: numOpc('v-fr'),
    temperatura: numOpc('v-temperatura'),
    oxigeno: $('#v-oxigeno').checked,
    alerta: !$('#v-noalerta').checked,
  };
}

function escribirSignos(s) {
  const v = (n) => (n ? n : '');      // 0 = no medido -> campo vacío
  $('#v-sistolica').value = v(s.sistolica);
  $('#v-saturacion').value = v(s.saturacion);
  $('#v-fc').value = v(s.fc);
  $('#v-fr').value = v(s.fr);
  $('#v-temperatura').value = v(s.temperatura);
  $('#v-oxigeno').checked = !!s.oxigeno;
  $('#v-noalerta').checked = s.alerta === false;
}

/** El backend calcula el NEWS2 (misma regla que usa el heap para desempatar) */
async function calcularNEWS2() {
  const s = leerSignos();
  const caja = $('#news2-box'), riesgo = $('#news2-riesgo'), nota = $('#news2-nota');
  if (!s.sistolica || !s.saturacion || !s.fc) {
    $('#news2-total').textContent = '–';
    caja.className = 'sofa-total';
    riesgo.className = 'riesgo';
    riesgo.textContent = 'Ingrese presión, saturación y frecuencia cardíaca';
    nota.textContent = '';
    return;
  }
  try {
    const r = await post('/api/news2/calcular', s);
    $('#news2-total').textContent = r.total;
    caja.className = 'sofa-total' + (r.riesgo === 'alto' ? ' news-alto' : r.riesgo === 'bajo' ? '' : ' news-medio');
    riesgo.className = 'riesgo ' + r.riesgo;
    riesgo.textContent = `Riesgo ${r.riesgo}`;
    nota.textContent = r.completo
      ? 'Desempata la cola de triaje entre pacientes del mismo nivel.'
      : 'Parcial: falta frecuencia respiratoria o temperatura (no suman puntos).';
  } catch (e) {
    $('#news2-total').textContent = '–';
    riesgo.className = 'riesgo';
    riesgo.textContent = e.message;
    nota.textContent = '';
  }
}
const calcularNEWS2Debounce = debounce(calcularNEWS2, 250);

/** Muestra u oculta el SOFA según "Ingresa a UCI" */
function actualizarVisibilidadSOFA() {
  const uci = $('#f-uci').checked;
  $('#sofa-fieldset').classList.toggle('hidden', !uci);
  $('#sofa-off').classList.toggle('hidden', uci);
  if (!uci) CAMPOS.filter((c) => c.sofa).forEach((c) => limpiarError(c.id));
}

// ── Validación de campos obligatorios ────────────────────────────
// Cada campo obligatorio se marca con * y muestra su mensaje debajo.
// El backend repite estas validaciones (no se confía solo en el navegador).
const rango = (nombre, min, max, entero = false) => (v) => {
  if (v === '') return `${nombre} es obligatorio.`;
  const n = Number(v);
  if (!Number.isFinite(n)) return `${nombre} debe ser un número.`;
  if (entero && !Number.isInteger(n)) return `${nombre} debe ser un número entero.`;
  if (n < min || n > max) return `${nombre} debe estar entre ${min} y ${max}.`;
  return null;
};

// Campo opcional: vacío es válido; si tiene valor, se valida el rango
const opcional = (check) => (v) => (v === '' ? null : check(v));

const CAMPOS = [
  { id: 'f-id', etiqueta: 'ID del paciente',
    check: (v) => !v.trim() ? 'El ID del paciente es obligatorio.'
      : /\s/.test(v.trim()) ? 'El ID no puede contener espacios.' : null },
  { id: 'f-nombre', etiqueta: 'Nombre completo',
    check: (v) => !v.trim() ? 'El nombre completo es obligatorio.'
      : v.trim().length < 3 ? 'El nombre debe tener al menos 3 caracteres.' : null },
  { id: 'f-edad', etiqueta: 'Edad', check: rango('La edad', 0, 130, true) },
  { id: 'f-sangre', etiqueta: 'Tipo de sangre', check: (v) => (v ? null : 'Seleccione el tipo de sangre.') },
  { id: 'f-diag', etiqueta: 'Diagnóstico', check: (v) => (v.trim() ? null : 'El diagnóstico es obligatorio.') },
  { id: 'f-triage', etiqueta: 'Nivel de triaje', check: (v) => (v ? null : 'Seleccione el nivel de triaje.') },
  // Signos vitales: obligatorios para todos (FR y temperatura son opcionales)
  { id: 'v-sistolica', etiqueta: 'Presión sistólica', check: rango('La presión sistólica', 40, 300, true) },
  { id: 'v-saturacion', etiqueta: 'Saturación SpO₂', check: rango('La saturación', 50, 100, true) },
  { id: 'v-fc', etiqueta: 'Frecuencia cardíaca', check: rango('La frecuencia cardíaca', 20, 250, true) },
  { id: 'v-fr', etiqueta: 'Frecuencia respiratoria', opcional: true, check: opcional(rango('La frecuencia respiratoria', 4, 70, true)) },
  { id: 'v-temperatura', etiqueta: 'Temperatura', opcional: true, check: opcional(rango('La temperatura', 30, 44)) },
  // Parámetros SOFA: obligatorios solo si el paciente ingresa a UCI
  { id: 's-pao2fio2', etiqueta: 'PaO₂/FiO₂', sofa: true, check: rango('PaO₂/FiO₂', 1, 700) },
  { id: 's-plaquetas', etiqueta: 'Plaquetas', sofa: true, check: rango('Las plaquetas', 0, 1500) },
  { id: 's-bilirrubina', etiqueta: 'Bilirrubina', sofa: true, check: rango('La bilirrubina', 0, 60) },
  { id: 's-pam', etiqueta: 'PAM', sofa: true, check: rango('La PAM', 0, 200) },
  { id: 's-glasgow', etiqueta: 'Glasgow', sofa: true, check: rango('El Glasgow', 3, 15, true) },
  { id: 's-creatinina', etiqueta: 'Creatinina', sofa: true, check: rango('La creatinina', 0, 30) },
];

/** ¿Se calculará el SOFA con los parámetros del formulario? Solo en UCI. */
function sofaActivo() {
  if (!$('#f-uci').checked) return false;
  if (!editando || pacienteEdit.sofaMedido || !pacienteEdit.sofaDisponible) return true;
  return $('#f-usar-params').checked;   // paciente antiguo con SOFA manual
}

function marcarError(id, mensaje) {
  const el = $('#' + id);
  el.classList.add('invalid');
  el.setAttribute('aria-invalid', 'true');
  const sp = $('#err-' + id);
  if (sp) sp.textContent = mensaje;
}

function limpiarError(id) {
  const el = $('#' + id);
  el.classList.remove('invalid');
  el.removeAttribute('aria-invalid');
  const sp = $('#err-' + id);
  if (sp) sp.textContent = '';
}

function limpiarErrores() {
  CAMPOS.forEach((c) => limpiarError(c.id));
  $('#form-errores').classList.add('hidden');
}

/** Valida todo el formulario. Devuelve true si se puede enviar. */
function validar() {
  const fallos = [];
  for (const c of CAMPOS) {
    limpiarError(c.id);
    if (c.sofa && !sofaActivo()) continue;
    const msg = c.check($('#' + c.id).value);
    if (msg) { marcarError(c.id, msg); fallos.push({ c, msg }); }
  }
  const caja = $('#form-errores');
  if (!fallos.length) { caja.classList.add('hidden'); return true; }

  caja.innerHTML = `<b>No se puede guardar todavía. Revise ${fallos.length} campo(s):</b><ul>`
    + fallos.map((f) => `<li><b>${esc(f.c.etiqueta)}:</b> ${esc(f.msg)}</li>`).join('') + '</ul>';
  caja.classList.remove('hidden');
  const primero = $('#' + fallos[0].c.id);
  primero.scrollIntoView({ behavior: 'smooth', block: 'center' });
  primero.focus({ preventScroll: true });
  toast(`Faltan datos obligatorios o hay valores inválidos (${fallos.length})`, 'err');
  return false;
}

/** Agrega el asterisco, el espacio del mensaje y la limpieza al escribir */
function instalarValidacion() {
  for (const c of CAMPOS) {
    const el = $('#' + c.id);
    const label = el.closest('label');
    if (!c.opcional) {
      const ast = document.createElement('b');
      ast.className = 'ast'; ast.textContent = '*'; ast.title = 'Campo obligatorio';
      // El texto de la etiqueta y el asterisco van juntos en una sola línea
      const lbl = document.createElement('span');
      lbl.appendChild(label.firstChild);
      lbl.appendChild(ast);
      label.insertBefore(lbl, label.firstChild);
    }
    const sp = document.createElement('span');
    sp.className = 'err'; sp.id = 'err-' + c.id; sp.setAttribute('role', 'alert');
    label.appendChild(sp);
    el.addEventListener('input', () => limpiarError(c.id));
    el.addEventListener('change', () => limpiarError(c.id));
  }
}

// ── Formulario ───────────────────────────────────────────────────
function limpiarFormulario() {
  editando = null; pacienteEdit = null;
  $('#form-paciente').reset();
  limpiarErrores();
  $('#f-id').readOnly = false;
  instantanea = null;
  $('#form-titulo').textContent = 'Nuevo paciente';
  $('#btn-guardar').textContent = 'Registrar paciente';
  $('#btn-cancelar-edicion').classList.add('hidden');
  $('#btn-limpiar').classList.remove('hidden');
  $('#banner-edicion').classList.add('hidden');
  $('#row-usar-params').classList.add('hidden');
  $('#sofa-grid').classList.remove('off');
  $('#trace-form').classList.add('hidden');
  escribirParametros({ pao2fio2: 400, ventilado: false, plaquetas: 200, bilirrubina: 0.5, pam: 80, vasopresor: 0, glasgow: 15, creatinina: 0.8 });
  actualizarVisibilidadSOFA();
  calcularSOFA();
  calcularNEWS2();
}

// ── Modo edición: detectar cambios sin guardar ───────────────────
let instantanea = null;   // cuerpo del formulario al abrir la edición

function hayCambios() {
  return !!editando && instantanea !== null && JSON.stringify(cuerpoFormulario()) !== instantanea;
}

/** Pide confirmación si hay cambios sin guardar. Devuelve true si se puede salir. */
function confirmarDescartar() {
  return !hayCambios() || confirm(`Hay cambios sin guardar en el expediente ${editando}. ¿Descartarlos?`);
}

/** Botón "Cancelar": descarta la edición y vuelve a Expedientes */
function cancelarEdicion() {
  if (!confirmarDescartar()) return;
  limpiarFormulario();
  emit('ir', 'expedientes');
}

/** Clic en la pestaña "Registro de pacientes": siempre abre un formulario nuevo */
function abrirRegistroNuevo() {
  if (!editando) return;
  if (confirmarDescartar()) limpiarFormulario();
}

function editar(id) {
  const p = pacientes.find((x) => x.idPaciente === id);
  if (!p) return;
  if (editando && editando !== id && !confirmarDescartar()) { emit('ir', 'registro'); return; }
  limpiarErrores();
  editando = id; pacienteEdit = p;
  $('#f-id').value = p.idPaciente; $('#f-id').readOnly = true;
  $('#f-nombre').value = p.nombre;
  $('#f-edad').value = p.edad;
  $('#f-sangre').value = p.tipoSangre || 'O+';
  $('#f-diag').value = p.diagnostico;
  $('#f-alergias').value = (p.alergias || []).join(', ');
  $('#f-triage').value = p.nivelTriage;
  $('#f-uci').checked = p.enUCI;
  escribirParametros(p.sofaParams);

  $('#form-titulo').textContent = `Editar paciente ${p.idPaciente}`;
  $('#btn-guardar').textContent = 'Guardar cambios';
  $('#btn-cancelar-edicion').classList.remove('hidden');
  $('#btn-limpiar').classList.add('hidden');
  const banner = $('#banner-edicion');
  banner.innerHTML = `✎ Editando el expediente <b>${esc(p.idPaciente)}</b> · ${esc(p.nombre)}. Los cambios no se guardan hasta pulsar <b>Guardar cambios</b>.`;
  banner.classList.remove('hidden');

  escribirSignos(p.signos);

  // Pacientes antiguos: SOFA ingresado a mano, sin parámetros clínicos
  const manual = !p.sofaMedido && p.sofaDisponible;
  $('#row-usar-params').classList.toggle('hidden', !manual);
  $('#f-usar-params').checked = false;
  $('#sofa-manual-nota').textContent = manual ? `(SOFA actual ${p.scoreSOFA}, registrado manualmente)` : '';
  $('#sofa-grid').classList.toggle('off', manual);
  actualizarVisibilidadSOFA();
  calcularSOFA();
  calcularNEWS2();
  instantanea = JSON.stringify(cuerpoFormulario());   // punto de comparación para "cambios sin guardar"
  emit('ir', 'registro');          // el formulario está en otra pantalla
  window.scrollTo({ top: 0, behavior: 'smooth' });
}

function cuerpoFormulario() {
  const b = {
    idPaciente: $('#f-id').value.trim(),
    nombre: $('#f-nombre').value.trim(),
    edad: +$('#f-edad').value || 0,
    tipoSangre: $('#f-sangre').value,
    diagnostico: $('#f-diag').value.trim(),
    alergias: $('#f-alergias').value.split(',').map((s) => s.trim()).filter(Boolean),
    nivelTriage: +$('#f-triage').value,
    enUCI: $('#f-uci').checked,
    ...leerSignos(),
  };
  // SOFA solo para UCI. Fuera de UCI no se envía (queda "no medido").
  // Paciente antiguo en UCI con SOFA manual: se conserva salvo que se marque la casilla.
  if (sofaActivo()) Object.assign(b, leerParametros(), { sofaMedido: true });
  else if (b.enUCI) b.sofaMedido = false;
  return b;
}

function mostrarTrace(trace) {
  const t = $('#trace-form');
  t.innerHTML = '<strong class="small muted" style="width:100%">Efecto en las estructuras:</strong>' + chipsTrace(trace);
  t.classList.remove('hidden');
}

async function guardar(ev) {
  ev.preventDefault();
  if (!validar()) return;
  const btn = $('#btn-guardar');
  btn.disabled = true;
  try {
    const b = cuerpoFormulario();
    const r = editando
      ? await put(`/api/pacientes/${enc(editando)}`, b)
      : await post('/api/pacientes', b);
    toast(`${r.mensaje}: ${r.paciente.nombre} · NEWS2 ${r.paciente.news2 ?? '–'}`
      + (r.paciente.sofaDisponible ? ` · SOFA ${r.paciente.scoreSOFA}` : ''));
    const id = r.paciente.idPaciente;
    const tipo = editando ? 'actualizar' : 'insertar';
    const eraEdicion = !!editando;
    limpiarFormulario();
    mostrarTrace(r.trace);
    emit('mutacion', { tipo, id, trace: r.trace, origen: 'gestion' });
    await cargarLista(id);
    if (eraEdicion) emit('ir', 'expedientes');   // tras editar, volver a la lista
  } catch (e) {
    if (e.status === 409) { marcarError('f-id', e.message); $('#f-id').focus(); }  // ID duplicado
    toast(e.message, 'err');
  } finally {
    btn.disabled = false;
  }
}

// ── Tabla ────────────────────────────────────────────────────────
function celdaNEWS2(p) {
  if (p.news2 === null) return '<span class="na">sin signos</span>';
  return `<span class="riesgo ${esc(p.news2Riesgo)}" title="Riesgo ${esc(p.news2Riesgo)}">${p.news2}</span>`;
}

function pintarTabla(resaltar) {
  const tb = $('#tabla-pacientes tbody');
  if (!pacientes.length) {
    tb.innerHTML = '<tr><td colspan="9" class="empty">Sin resultados</td></tr>';
    return;
  }
  tb.innerHTML = pacientes.map((p) => `
    <tr class="${p.idPaciente === resaltar ? 'flash' : ''}">
      <td><b>${esc(p.idPaciente)}</b></td>
      <td>${esc(p.nombre)}</td>
      <td>${p.edad || '–'}</td>
      <td>${badgeNivel(p.nivelTriage)}</td>
      <td>${celdaNEWS2(p)}</td>
      <td>${p.sofaDisponible
        ? `${esc(p.scoreSOFA)}<span class="tag ${p.sofaMedido ? 'auto' : 'manual'}">${p.sofaMedido ? 'auto' : 'manual'}</span>`
        : '<span class="na">no medido</span>'}</td>
      <td>${p.enUCI ? '<span class="uci-si">UCI</span>' : '–'}</td>
      <td>${esc(p.diagnostico) || '<span class="muted">–</span>'}</td>
      <td class="row-actions">
        <button class="btn-secondary" data-editar="${esc(p.idPaciente)}">Editar</button>
        <button class="btn-secondary" data-eliminar="${esc(p.idPaciente)}">Eliminar</button>
      </td>
    </tr>`).join('');
}

async function cargarLista(resaltar) {
  const q = $('#q').value.trim();
  try {
    const r = await get(`/api/pacientes${q ? '?q=' + enc(q) : ''}`);
    pacientes = r.pacientes;
    $('#cnt-pacientes').textContent = q ? `(${pacientes.length} de ${r.total})` : `(${r.total})`;
    pintarTabla(resaltar);
  } catch (e) {
    $('#tabla-pacientes tbody').innerHTML = `<tr><td colspan="9" class="empty">${esc(e.message)}</td></tr>`;
  }
}

async function eliminar(id) {
  if (!confirm(`¿Eliminar el expediente ${id}? Se borra del hash, del árbol, del heap y de MongoDB.`)) return;
  try {
    const r = await del(`/api/pacientes/${enc(id)}`);
    toast(`Paciente ${id} eliminado`);
    if (editando === id) limpiarFormulario();
    mostrarTrace(r.trace);
    emit('mutacion', { tipo: 'eliminar', id, trace: r.trace, origen: 'gestion' });
    await cargarLista();
    buscar();
  } catch (e) { toast(e.message, 'err'); }
}

// ── Buscador ─────────────────────────────────────────────────────
function viaActual() { return $('input[name="via"]:checked').value; }

async function buscar() {
  const q = $('#q').value.trim();
  const caja = $('#resultado-busqueda');
  await cargarLista();
  if (!q) { caja.classList.add('hidden'); return; }

  const via = viaActual();
  let url = `/api/pacientes/${enc(q)}?via=${via}`;
  const sofa = $('#q-sofa').value;
  if (via === 'arbol' && sofa !== '') url += `&sofa=${enc(sofa)}`;
  try {
    const r = await get(url);
    const nombreVia = r.via === 'hash' ? 'Tabla Hash' : 'Árbol Rojo-Negro';
    const pasos = r.pasos.map((p) => `<li>${esc(p)}</li>`).join('');
    caja.className = 'resultado ' + (r.encontrado ? 'ok' : 'no');
    caja.innerHTML = `
      <h4>${r.encontrado ? '✔ Encontrado' : '✘ No encontrado'} mediante ${nombreVia}</h4>
      <div class="metrics">
        <span class="metric">Complejidad: ${esc(r.complejidad)}</span>
        <span class="metric">Comparaciones: ${r.comparaciones}</span>
        <span class="metric">Tiempo: ${esc(r.microsegundos)} µs</span>
        ${r.bucket !== undefined ? `<span class="metric">Bucket: ${r.bucket}</span>` : ''}
      </div>
      ${r.encontrado ? `<div>${esc(r.paciente.nombre)} · ${badgeNivel(r.paciente.nivelTriage)} · NEWS2 ${r.paciente.news2 ?? '–'} · SOFA ${r.paciente.sofaDisponible ? esc(r.paciente.scoreSOFA) : 'no medido'}
        <button class="btn-link" data-editar="${esc(r.paciente.idPaciente)}">Editar</button>
        <button class="btn-link" data-eliminar="${esc(r.paciente.idPaciente)}">Eliminar</button></div>` : ''}
      ${r.nota ? `<p class="small"><b>Nota:</b> ${esc(r.nota)}</p>` : ''}
      <ol>${pasos}</ol>`;
    caja.classList.remove('hidden');
  } catch (e) {
    caja.className = 'resultado no';
    caja.innerHTML = esc(e.message);
    caja.classList.remove('hidden');
  }
}
const buscarDebounce = debounce(buscar, 300);

// ── Inicialización ───────────────────────────────────────────────
export function iniciarGestion() {
  instalarValidacion();
  $('#form-paciente').addEventListener('submit', guardar);
  $('#btn-limpiar').addEventListener('click', limpiarFormulario);
  $('#btn-cancelar-edicion').addEventListener('click', cancelarEdicion);
  on('nuevo-registro', abrirRegistroNuevo);   // clic en la pestaña "Registro de pacientes"
  $('#btn-refrescar').addEventListener('click', () => cargarLista());

  $$('#sofa-grid input, #sofa-grid select').forEach((el) => {
    el.addEventListener('input', calcularSOFADebounce);
    el.addEventListener('change', calcularSOFADebounce);
  });
  $$('.signos input').forEach((el) => {
    el.addEventListener('input', calcularNEWS2Debounce);
    el.addEventListener('change', calcularNEWS2Debounce);
  });
  $('#f-uci').addEventListener('change', actualizarVisibilidadSOFA);
  $('#f-usar-params').addEventListener('change', (e) => {
    $('#sofa-grid').classList.toggle('off', !e.target.checked);
  });

  $('#q').addEventListener('input', buscarDebounce);
  $('#q-sofa').addEventListener('input', buscarDebounce);
  $$('input[name="via"]').forEach((r) => r.addEventListener('change', () => {
    $('#lbl-sofa-clave').classList.toggle('hidden', viaActual() !== 'arbol');
    buscar();
  }));

  // Delegación de acciones en tabla y resultado
  document.addEventListener('click', (ev) => {
    const ed = ev.target.closest('[data-editar]');
    if (ed) { editar(ed.dataset.editar); return; }
    const el = ev.target.closest('[data-eliminar]');
    if (el) eliminar(el.dataset.eliminar);
  });

  // Si otra pestaña modifica datos (triaje, simulador), refrescar la lista
  on('mutacion', (m) => { if (m.origen !== 'gestion') cargarLista(); });

  limpiarFormulario();
  cargarLista();
}

export { cargarLista };
