// viz/bplus.js · Árbol B+ (índice por ID): nodos por nivel, hojas enlazadas y consulta por rango
import { get, enc } from '../api.js';
import { $, esc, svg, badgeNivel } from '../util.js';

const ANCHO_CLAVE = 46, ALTO_NODO = 30, SEP_HOJA = 26, DY = 92, MARGEN = 30;
let anterior = null;          // {splits, fusiones, prestamos} del refresco previo
let resaltadas = new Set();   // claves del último rango consultado

const anchoNodo = (n) => Math.max(1, n.claves.length) * ANCHO_CLAVE + 8;

/** Ubica hojas de izquierda a derecha y centra cada interno sobre sus hijos */
function disponer(raiz) {
  const niveles = [];
  let x = MARGEN;
  (function visitar(n, prof) {
    (niveles[prof] ||= []).push(n);
    n.prof = prof;
    if (n.hoja) {
      n.x = x;
      x += anchoNodo(n) + SEP_HOJA;
    } else {
      n.hijos.forEach((h) => visitar(h, prof + 1));
      const a = n.hijos[0], b = n.hijos[n.hijos.length - 1];
      n.x = (a.x + b.x + anchoNodo(b)) / 2 - anchoNodo(n) / 2;
    }
    n.y = MARGEN + prof * DY;
  })(raiz, 0);
  return { niveles, ancho: x + MARGEN };
}

function dibujar(bp) {
  const cont = $('#bplus-svg');
  const { niveles, ancho } = disponer(bp.raiz);
  const alto = MARGEN * 2 + (niveles.length - 1) * DY + ALTO_NODO + 24;
  const w = Math.max(700, ancho);
  cont.innerHTML = '';
  const s = svg('svg', { width: w, height: alto, viewBox: `0 0 ${w} ${alto}` }, cont);
  const defs = svg('defs', {}, s);
  const m = svg('marker', { id: 'flecha-bp', viewBox: '0 0 10 10', refX: 9, refY: 5, markerWidth: 7, markerHeight: 7, orient: 'auto' }, defs);
  svg('path', { d: 'M 0 0 L 10 5 L 0 10 z', fill: '#0f9d8a' }, m);

  // Aristas padre → hijo (salen del espacio entre claves)
  for (const nivel of niveles) for (const n of nivel) {
    if (n.hoja) continue;
    n.hijos.forEach((h, i) => {
      const x1 = n.x + 4 + i * ANCHO_CLAVE;
      svg('line', { x1, y1: n.y + ALTO_NODO, x2: h.x + anchoNodo(h) / 2, y2: h.y, stroke: '#94a3b8', 'stroke-width': 1.6 }, s);
    });
  }

  // Lista enlazada de hojas
  const hojas = niveles[niveles.length - 1];
  for (let i = 0; i + 1 < hojas.length; i++) {
    const a = hojas[i], b = hojas[i + 1];
    svg('line', {
      x1: a.x + anchoNodo(a), y1: a.y + ALTO_NODO / 2, x2: b.x - 2, y2: b.y + ALTO_NODO / 2,
      stroke: '#0f9d8a', 'stroke-width': 2, 'marker-end': 'url(#flecha-bp)',
    }, s);
  }

  // Nodos
  for (const nivel of niveles) for (const n of nivel) {
    const g = svg('g', { class: 'node' }, s);
    svg('rect', {
      x: n.x, y: n.y, width: anchoNodo(n), height: ALTO_NODO, rx: 6,
      fill: n.hoja ? '#e6f6f3' : '#e6f0fb', stroke: n.hoja ? '#0f9d8a' : '#0b6bcb', 'stroke-width': 1.6,
    }, g);
    n.claves.forEach((c, i) => {
      const cx = n.x + 4 + i * ANCHO_CLAVE;
      if (i) svg('line', { x1: cx, y1: n.y + 4, x2: cx, y2: n.y + ALTO_NODO - 4, stroke: '#b6c6d8' }, g);
      if (resaltadas.has(c) && n.hoja)
        svg('rect', { x: cx + 2, y: n.y + 3, width: ANCHO_CLAVE - 4, height: ALTO_NODO - 6, rx: 4, fill: '#f59e0b' }, g);
      const t = svg('text', {
        x: cx + ANCHO_CLAVE / 2, y: n.y + 19, 'text-anchor': 'middle', 'font-size': 12, 'font-weight': 600,
        fill: resaltadas.has(c) && n.hoja ? '#fff' : '#1e293b',
      }, g);
      t.textContent = c.length > 6 ? c.slice(0, 5) + '…' : c;
    });
    if (!n.claves.length) {
      const t = svg('text', { x: n.x + anchoNodo(n) / 2, y: n.y + 19, 'text-anchor': 'middle', 'font-size': 11, fill: '#94a3b8' }, g);
      t.textContent = 'vacío';
    }
    svg('title', {}, g).textContent = n.hoja
      ? 'Hoja: ' + n.claves.map((c, i) => `${c} (${n.nombres[i]})`).join(', ')
      : 'Nodo interno (separadores): ' + n.claves.join(' | ');
  }

  const lt = svg('text', { x: MARGEN, y: alto - 8, 'font-size': 11, fill: '#64748b' }, s);
  lt.textContent = 'Azul: nodos internos (guían la búsqueda) · Verde: hojas con los datos · Flechas verdes: lista enlazada de hojas';
}

export async function refrescarBPlus() {
  let bp;
  try { bp = (await get('/api/estructuras/bplus')).bplus; }
  catch (e) { $('#bplus-svg').innerHTML = `<div class="empty">${esc(e.message)}</div>`; return; }

  $('#bplus-stats').innerHTML = `
    <span class="stat">Claves: ${bp.tamanio}</span>
    <span class="stat">Altura: ${bp.altura}</span>
    <span class="stat">Orden: ${bp.orden} (máx ${bp.maxClaves} claves)</span>
    <span class="stat">Splits: ${bp.splits}</span>
    <span class="stat">Préstamos: ${bp.prestamos}</span>
    <span class="stat">Fusiones: ${bp.fusiones}</span>`;

  const banner = $('#bplus-banner');
  if (anterior) {
    const d = { s: bp.splits - anterior.splits, p: bp.prestamos - anterior.prestamos, f: bp.fusiones - anterior.fusiones };
    const partes = [];
    if (d.s) partes.push(`${d.s} split(s): un nodo se llenó y se dividió en dos`);
    if (d.p) partes.push(`${d.p} préstamo(s) de un hermano`);
    if (d.f) partes.push(`${d.f} fusión(es) de nodos`);
    if (bp.altura !== anterior.altura) partes.push(`la altura cambió de ${anterior.altura} a ${bp.altura}`);
    banner.className = 'banner' + (partes.length ? ' split' : '');
    banner.textContent = partes.length ? 'Última operación: ' + partes.join(' · ') + '.' : 'La última operación no reorganizó el árbol.';
  } else {
    banner.className = 'banner';
    banner.textContent = `${bp.tamanio} IDs indexados en ${bp.hojas.length} hoja(s).`;
  }
  anterior = { splits: bp.splits, prestamos: bp.prestamos, fusiones: bp.fusiones, altura: bp.altura };
  dibujar(bp);
}

async function consultarRango() {
  const desde = $('#rango-desde').value.trim(), hasta = $('#rango-hasta').value.trim();
  const caja = $('#rango-resultado');
  try {
    const r = await get(`/api/indice/rango?desde=${enc(desde)}&hasta=${enc(hasta)}`);
    resaltadas = new Set(r.resultados.map((p) => p.id));
    caja.className = 'resultado ok';
    caja.innerHTML = `
      <h4>${r.total} expediente(s) entre ${esc(desde || 'el inicio')} y ${esc(hasta || 'el final')}</h4>
      <div class="metrics">
        <span class="metric">${esc(r.complejidad)}</span>
        <span class="metric">Hojas recorridas: ${r.hojasVisitadas}</span>
        <span class="metric">Tiempo: ${esc(r.microsegundos)} µs</span>
      </div>
      <ol>${r.resultados.map((p) => `<li><b>${esc(p.id)}</b> · ${esc(p.nombre)} ${p.nivelTriage ? badgeNivel(p.nivelTriage) : ''}</li>`).join('')}</ol>`;
  } catch (e) {
    resaltadas = new Set();
    caja.className = 'resultado no';
    caja.textContent = e.message;
  }
  caja.classList.remove('hidden');
  refrescarBPlus();
}

export function iniciarBPlus() {
  $('#rango-buscar').addEventListener('click', consultarRango);
  for (const id of ['#rango-desde', '#rango-hasta'])
    $(id).addEventListener('keydown', (e) => { if (e.key === 'Enter') consultarRango(); });
}
