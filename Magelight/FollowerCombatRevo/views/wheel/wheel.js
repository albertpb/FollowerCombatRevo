(() => {
  'use strict';
  const wheel = document.getElementById('wheel');
  const sectors = document.getElementById('sectors');
  const center = document.getElementById('name');
  const measure = document.createElement('canvas').getContext('2d');
  const turn = 2 * Math.PI;
  const themes = new Set(['skyrim', 'uiextensions', 'oathvein']);
  let names = [];
  let selected = -1;

  function svg(parent, tag, attrs) {
    const node = document.createElementNS('http://www.w3.org/2000/svg', tag);
    for (const [key, value] of Object.entries(attrs)) node.setAttribute(key, value);
    parent.appendChild(node);
    return node;
  }

  function point(radius, angle) {
    return `${radius * Math.sin(angle)},${-radius * Math.cos(angle)}`;
  }

  function select(index) {
    if (!Number.isInteger(index) || index < 0 || index >= names.length) return;
    if (selected >= 0) sectors.children[selected].classList.remove('chosen');
    selected = index;
    sectors.children[index].classList.add('chosen');
  }

  // The center shows the current follower, not the highlighted one.
  function setActiveName(index) {
    center.textContent = names[index];
    center.removeAttribute('textLength');
    if (center.getComputedTextLength() > 122) {
      center.setAttribute('lengthAdjust', 'spacingAndGlyphs');
      center.setAttribute('textLength', 122);
    }
  }

  function open(payload) {
    let data;
    try { data = JSON.parse(payload); } catch { return; }
    if (!data || !Array.isArray(data.names) || !data.names.every(n => typeof n === 'string')) return;
    names = data.names;
    const theme = themes.has(data.theme) ? data.theme : 'skyrim';
    const oathvein = theme === 'oathvein';
    document.documentElement.dataset.theme = theme;
    selected = -1;
    sectors.textContent = center.textContent = '';
    wheel.hidden = !names.length;
    if (wheel.hidden) return;

    const step = turn / names.length;
    const size = Math.min(16, 90 * step);
    const tokenRadius = Math.max(22, Math.min(42, 135 * Math.sin(step / 2) - 6));
    measure.font = `${size}px Sovngarde, Georgia, serif`;
    names.forEach((name, i) => {
      const group = svg(sectors, 'g', {});
      const start = i * step, end = (i + 1) * step;
      const angle = names.length === 1 ? 0 : (start + end) / 2;
      const tokenX = 145 * Math.sin(angle);
      const tokenY = -145 * Math.cos(angle);
      svg(group, 'circle', { class: 'token-ring', cx: tokenX, cy: tokenY, r: tokenRadius + 5 });
      svg(group, 'circle', { class: 'token', cx: tokenX, cy: tokenY, r: tokenRadius });
      if (names.length === 1) {
        svg(group, 'circle', { class: 'face', r: 189 });
        svg(group, 'circle', { class: 'accent', r: 189 });
      } else {
        const arc = `M${point(189, start)} A189,189 0 0 1 ${point(189, end)}`;
        svg(group, 'path', { class: 'face', d: `${arc} L0,0 Z` });
        svg(group, 'path', { class: 'divider', d: `M${point(73, start)} L${point(189, start)}` });
        svg(group, 'path', { class: 'accent', d: arc });
      }
      // Dense sector wheels use radial labels, flipped on the left to stay upright.
      const rotation = oathvein || names.length <= 4 ? 0 : angle * 180 / Math.PI - 90 - (angle > Math.PI ? 180 : 0);
      const labelPoint = oathvein ? `${tokenX},${tokenY}` : point(131, angle);
      const label = svg(group, 'text', { class: 'sector-label', transform: `translate(${labelPoint}) rotate(${rotation})`,
        'font-size': size, dy: '.34em' });
      label.textContent = name;
      const width = oathvein ? tokenRadius * 1.6 : names.length === 1 ? 192 : 104;
      if (measure.measureText(name).width > width) {
        const chars = Array.from(name);
        let lo = 0, hi = chars.length;
        while (lo < hi) {
          const mid = Math.ceil((lo + hi) / 2);
          if (measure.measureText(chars.slice(0, mid).join('') + '\u2026').width <= width) lo = mid;
          else hi = mid - 1;
        }
        label.textContent = chars.slice(0, lo).join('') + '\u2026';
      }
    });
    const active = Number.isInteger(data.selected) && data.selected >= 0 && data.selected < names.length ? data.selected : 0;
    select(active);
    if (data.hasCurrent === true) setActiveName(active);
  }

  if (window.magelight) {
    window.magelight.on('wheel.open', open);
    window.magelight.on('wheel.select', value => {
      if (typeof value === 'string' && /^\d+$/.test(value)) select(Number(value));
    });
  }
})();
