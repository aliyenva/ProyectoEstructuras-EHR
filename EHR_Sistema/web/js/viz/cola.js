// viz/cola.js · Cola de mensajes (productor-consumidor) hacia MongoDB
import { get, post } from '../api.js';
import { state } from '../store.js';
import { $, esc, toast } from '../util.js';

let pausada = false;

const chip = (m, clase = '') =>
  `<span class="msg ${esc(m.tipo)} ${clase}" title="Mensaje #${m.id} · encolado ${esc(m.encolado)}"><b>#${m.id}</b>${esc(m.tipo)} ${esc(m.idPaciente)}</span>`;

export async function refrescarCola() {
  let r;
  try { r = await get('/api/estructuras/cola'); } catch (e) {
    $('#cola-pendientes').innerHTML = `<span class="muted small">${esc(e.message)}</span>`;
    return;
  }
  const c = r.cola;
  pausada = c.pausada;
  const enEspera = c.pendientes.length + (c.actual ? 1 : 0);

  const btn = $('#cola-pausar');
  btn.textContent = pausada ? 'Reanudar consumidor' : 'Pausar consumidor';
  btn.classList.toggle('on', pausada);

  const cnt = $('#cnt-cola');
  cnt.textContent = enEspera;
  cnt.classList.toggle('hidden', enEspera === 0);

  $('#cola-stats').innerHTML = `
    <div class="stat-card"><b>${enEspera}</b><span>En espera</span></div>
    <div class="stat-card"><b>${c.encolados}</b><span>Encolados (total)</span></div>
    <div class="stat-card"><b>${c.exitosos}</b><span>Enviados</span></div>
    <div class="stat-card"><b style="color:${c.fallidos ? 'var(--red)' : ''}">${c.fallidos}</b><span>Fallidos (tras ${c.maxIntentos} intentos)</span></div>
    <div class="stat-card"><b>${pausada ? 'Pausado' : c.activa ? 'Activo' : 'Detenido'}</b><span>Consumidor</span></div>`;

  $('#cola-pendientes').innerHTML = c.pendientes.length
    ? c.pendientes.map((m) => chip(m)).join('')
    : '<span class="muted small">Vacía</span>';
  $('#cola-actual').innerHTML = c.actual
    ? `${chip(c.actual, 'run')}<div class="small muted">enviando… intento ${c.actual.intentos || 1}</div>`
    : `<span class="muted small">${pausada ? 'En pausa' : 'Esperando mensajes'}</span>`;
  $('#cola-nube').innerHTML = r.nube
    ? 'Conectada · colección <code>pacientes_ehr</code>'
    : '<span class="estado-fallido">Sin conexión</span>: en modo local no se encolan mensajes';

  $('#tabla-cola tbody').innerHTML = c.historial.length
    ? c.historial.map((m) => `
      <tr>
        <td>${m.id}</td><td><span class="msg ${esc(m.tipo)}">${esc(m.tipo)}</span></td>
        <td>${esc(m.idPaciente)} ${m.nombre ? '· ' + esc(m.nombre) : ''}</td>
        <td class="estado-${esc(m.estado)}">${m.estado === 'ok' ? '✔ enviado' : '✘ fallido'}</td>
        <td>${m.intentos}</td><td>${m.codigo || '—'}</td><td>${m.ms} ms</td>
        <td>${esc(m.encolado)}</td><td>${esc(m.terminado)}</td>
      </tr>`).join('')
    : '<tr><td colspan="9" class="empty">Aún no se ha enviado ningún mensaje.</td></tr>';
}

export function iniciarCola() {
  $('#cola-pausar').addEventListener('click', async () => {
    try {
      const r = await post('/api/cola/pausar', { pausada: !pausada });
      toast(r.pausada
        ? 'Consumidor en pausa: los cambios se seguirán guardando en memoria y se encolarán'
        : 'Consumidor reanudado: enviando mensajes pendientes a MongoDB', r.pausada ? 'warn' : 'ok');
    } catch (e) { toast(e.message, 'err'); }
    refrescarCola();
  });
  // Refresco frecuente solo mientras la vista está abierta (el contador sigue vía /api/estado)
  setInterval(() => {
    if (state.tabActual === 'estructuras' && state.subActual === 'cola') refrescarCola();
  }, 1200);
}
