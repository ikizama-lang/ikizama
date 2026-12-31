// T94: the page of the panel of the profiles (profilepanel.js): the memory of a program in the time, with the work of the
// garbage collector below it, and the tables of who spends the time and who allocates. While the program runs it gets
// what was recorded so far ({kind: 'live'}); at the end the whole profile ({kind: 'end'}), and then a part of the time can
// be chosen with the mouse: the tables are of it. U37: of an application also its frames, above the memory: the ones slower
// than the screen are red, and each says what the program did for it (`frames` of docs/tools.md).
'use strict';

(() => {
    const vscode = acquireVsCodeApi();
    const element = (id) => document.getElementById(id);
    const SVG = 'http://www.w3.org/2000/svg';
    // More points than this are joined two by two.
    const MAX_POINTS = 4000;
    const ROWS = 100;
    const CHARTS = ['frames-chart', 'memory-chart', 'collector-chart'];
    const HEIGHT = {frames: 130, memory: 190, collector: 80};
    // A frame is drawn no higher than this: the first one would flatten all the others.
    const HIGHEST_FRAME = 100000;
    const MARGIN = {left: 62, right: 16, top: 8, bottom: 20};

    // The points: [{time, bytes, most, allocated, collector, pause, cycles}], times in microseconds.
    let points = [];
    let step = 25000;
    let live = null;
    let time = null;
    let memory = null;
    let objects = null;
    let selection = null;
    let tab = null;
    let ended = false;
    // U37: the frames, [{time, cost, vm, main, drawn}], and the slow ones with their work; the one chosen.
    let frames = [];
    let budget = 0;
    let slowFrames = [];
    let slowCount = 0;
    let frame = null;

    // --- Texts ---

    function bytesText(bytes) {
        const units = ['B', 'KB', 'MB', 'GB', 'TB'];
        let unit = 0;
        while (bytes >= 1023.95 && unit < units.length - 1) {
            bytes /= 1024;
            ++unit;
        }
        return `${unit === 0 ? Math.round(bytes) : bytes.toFixed(1)} ${units[unit]}`;
    }

    function timeText(microseconds) {
        if (microseconds >= 1e7) {
            return `${(microseconds / 1e6).toFixed(1)} s`;
        }
        if (microseconds >= 1e6) {
            return `${(microseconds / 1e6).toFixed(2)} s`;
        }
        return microseconds >= 1e5 ? `${(microseconds / 1e3).toFixed(0)} ms`
             : microseconds >= 1e2 ? `${(microseconds / 1e3).toFixed(1)} ms` : `${(microseconds / 1e3).toFixed(2)} ms`;
    }

    const percentText = (part, all) => (all > 0 ? `${(100 * part / all).toFixed(1)}%` : '');

    // --- Elements ---

    function make(name, attributes = {}, ...children) {
        const node = document.createElement(name);
        for (const [key, value] of Object.entries(attributes)) {
            if (key === 'text') {
                node.textContent = value;
            } else if (key.startsWith('on')) {
                node.addEventListener(key.slice(2), value);
            } else {
                node.setAttribute(key, value);
            }
        }
        node.append(...children);
        return node;
    }

    function shape(parent, name, attributes, text) {
        const node = document.createElementNS(SVG, name);
        for (const [key, value] of Object.entries(attributes)) {
            node.setAttribute(key, value);
        }
        if (text !== undefined) {
            node.textContent = text;
        }
        parent.append(node);
        return node;
    }

    // --- Charts ---

    // About count round values from 0 to at least most; base 1024 for the bytes.
    function ticks(most, count, binary) {
        if (!(most > 0)) {
            return [0, 1];
        }
        const unit = binary ? 1024 ** Math.floor(Math.log(Math.max(most, 1)) / Math.log(1024)) : 1;
        const rough = most / unit / count;
        const power = 10 ** Math.floor(Math.log10(rough));
        const size = [1, 2, 5, 10].find((candidate) => candidate * power >= rough) * power * unit;
        const values = [];
        for (let i = 0; i * size < most + size; ++i) {
            values.push(i * size);
        }
        return values;
    }

    const extent = () => Math.max(ended && memory ? memory.duration : 0, points.length > 0 ? points.at(-1).time + step : 0,
                                  frames.length > 0 ? frames.at(-1).time + frames.at(-1).cost : 0, 1);

    function chart(host, height, {most, binary, label, draw, axis}) {
        const width = Math.max(host.clientWidth, 260);
        const svg = document.createElementNS(SVG, 'svg');
        svg.setAttribute('viewBox', `0 0 ${width} ${height}`);
        svg.setAttribute('height', height);
        svg.setAttribute('role', 'img');
        svg.setAttribute('aria-label', label);
        const bottom = height - (axis ? MARGIN.bottom : 4);
        const end = extent();
        const values = ticks(most, height > 120 ? 4 : 2, binary);
        const x = (value) => MARGIN.left + value / end * (width - MARGIN.left - MARGIN.right);
        const y = (value) => bottom - value / values.at(-1) * (bottom - MARGIN.top);
        y.most = values.at(-1);
        for (const value of values) {
            shape(svg, 'line', {class: 'grid', x1: MARGIN.left, x2: width - MARGIN.right, y1: y(value), y2: y(value)});
            shape(svg, 'text', {x: MARGIN.left - 8, y: y(value) + 4, 'text-anchor': 'end'},
                  binary ? bytesText(value).replace('.0 ', ' ') : `${+(value / 1000).toFixed(2)} ms`);
        }
        if (axis) {
            for (const value of ticks(end, Math.max(2, Math.floor(width / 140)), false).filter((v) => v <= end)) {
                shape(svg, 'text', {x: x(value), y: height - 5,
                                    'text-anchor': value === 0 ? 'start' : x(value) > width - 40 ? 'end' : 'middle'},
                      value === 0 ? '0' : timeText(value).replace(/(\.\d*?)0+ /, '$1 ').replace('. ', ' '));
            }
        }
        if (selection) {
            shape(svg, 'rect', {class: 'selection', x: x(selection[0]), width: Math.max(1, x(selection[1]) - x(selection[0])),
                                y: MARGIN.top, height: bottom - MARGIN.top});
        }
        draw(svg, x, y, bottom);
        shape(svg, 'line', {class: 'crosshair', y1: MARGIN.top, y2: bottom, visibility: 'hidden'});
        host.replaceChildren(svg);
        host.scale = {x, y, end, width};
    }

    function drawMemory(svg, x, y, bottom) {
        if (points.length === 0) {
            return;
        }
        let path = '';
        let last = null;
        for (const point of points) {
            // Nothing happened in the points left out.
            if (last && point.time > last.time + step) {
                path += `L${x(point.time).toFixed(1)} ${y(last.bytes).toFixed(1)}`;
            }
            path += `${path ? 'L' : 'M'}${x(point.time).toFixed(1)} ${y(point.most).toFixed(1)}` +
                    `L${x(point.time + step).toFixed(1)} ${y(point.bytes).toFixed(1)}`;
            last = point;
        }
        path += `L${x(extent()).toFixed(1)} ${y(last.bytes).toFixed(1)}`;
        shape(svg, 'path', {d: `${path}L${x(extent()).toFixed(1)} ${bottom}L${x(points[0].time).toFixed(1)} ${bottom}Z`,
                            fill: 'var(--series-memory)', opacity: 0.1});
        shape(svg, 'path', {class: 'line', d: path, stroke: 'var(--series-memory)'});
    }

    function drawCollector(svg, x, y, bottom) {
        const width = Math.max(1.5, Math.min(24, x(step) - x(0) - 1));
        for (const point of points) {
            if (point.collector > 0) {
                const top = Math.min(y(point.collector), bottom - 1);
                shape(svg, 'rect', {x: x(point.time).toFixed(1), y: top.toFixed(1), width: width.toFixed(1),
                                    height: (bottom - top).toFixed(1), rx: width > 6 ? 3 : 0, fill: 'var(--series-collector)'});
            }
        }
    }

    // U37: a bar per frame, or per pixel (the slowest one there), and the time a frame has on a screen of 60 Hz.
    function drawFrames(svg, x, y, bottom) {
        const width = x(budget) - x(0);
        const columns = new Map();
        for (const one of frames) {
            const column = width >= 3 ? x(one.time) : Math.round(x(one.time) / 2) * 2;
            if (!(columns.get(column)?.cost > one.cost)) {
                columns.set(column, one);
            }
        }
        const wide = Math.max(1.5, Math.min(24, width - 1));
        for (const [left, one] of columns) {
            const top = Math.min(y(Math.min(one.cost, y.most)), bottom - 1);
            shape(svg, 'rect', {x: left.toFixed(1), y: top.toFixed(1), width: wide.toFixed(1), height: (bottom - top).toFixed(1),
                                rx: wide > 6 ? 3 : 0, fill: `var(--series-${one.cost > budget ? 'slow' : 'memory'})`});
        }
        shape(svg, 'line', {class: 'budget', x1: x(0), x2: x(extent()), y1: y(budget), y2: y(budget)});
        if (frame) {
            const at = x(frame.time);
            shape(svg, 'path', {class: 'chosen', d: `M${at - 5} 0L${at + 5} 0L${at} 7Z`});
        }
    }

    function drawCharts() {
        element('charts').hidden = points.length === 0 && frames.length === 0;
        element('frames-part').hidden = frames.length === 0;
        element('memory-part').hidden = points.length === 0;
        if (frames.length > 0) {
            chart(element('frames-chart'), HEIGHT.frames, {
                most: Math.min(HIGHEST_FRAME, Math.max(2 * budget, ...frames.map((one) => one.cost))), binary: false,
                draw: drawFrames, axis: points.length === 0,
                label: `The time of the frames: ${slowCount} of ${frames.length} slower than ${timeText(budget)}`,
            });
        }
        if (points.length === 0) {
            return;
        }
        chart(element('memory-chart'), HEIGHT.memory, {
            most: Math.max(...points.map((point) => point.most)), binary: true, draw: drawMemory, axis: false,
            label: 'Memory in use in the time',
        });
        chart(element('collector-chart'), HEIGHT.collector, {
            most: Math.max(100, ...points.map((point) => point.collector)), binary: false, draw: drawCollector, axis: true,
            label: 'Time of the garbage collector',
        });
    }

    // The point that holds a time: the last one that starts before it.
    function pointAt(value) {
        let low = 0;
        let high = points.length;
        while (low < high) {
            const middle = (low + high) >> 1;
            if (points[middle].time <= value) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        return points[Math.max(0, low - 1)];
    }

    function tooltipRow(color, value, name) {
        return make('div', {}, make('span', {class: 'key', style: `background:${color}`}), make('b', {text: value}),
                    make('span', {class: 'name', text: name}));
    }

    function pointTo(value) {
        const tooltip = element('tooltip');
        for (const host of CHARTS.map(element)) {
            const line = host.querySelector('.crosshair');
            if (!line) {
                continue;
            }
            line.setAttribute('visibility', value === null ? 'hidden' : 'visible');
            if (value !== null) {
                line.setAttribute('x1', host.scale.x(value));
                line.setAttribute('x2', host.scale.x(value));
            }
        }
        tooltip.hidden = value === null;
        if (value === null) {
            return;
        }
        const rows = [make('div', {class: 'name', text: timeText(value)})];
        const one = frameAt(value);
        if (one) {
            const slow = one.cost > budget;
            rows.push(tooltipRow(`var(--series-${slow ? 'slow' : 'memory'})`, timeText(one.cost),
                                 `${slow ? 'a slow frame' : 'a frame'}: ${timeText(one.vm)} the program, ${timeText(one.main)} the drawing`));
        }
        if (points.length > 0) {
            rows.push(...memoryAt(value));
        }
        tooltip.replaceChildren(...rows);
        const {x, width} = element(frames.length > 0 ? 'frames-chart' : 'memory-chart').scale;
        const left = x(value);
        tooltip.style.left = left > width / 2 ? '' : `${left + 12}px`;
        tooltip.style.right = left > width / 2 ? `${width - left + 12}px` : '';
    }

    // The slowest frame near a time (some pixels), null when there is none.
    function frameAt(value, pixels = 3, all = frames) {
        const near = pixels * extent() / Math.max(1, element('frames-chart').clientWidth);
        let found = null;
        for (const one of all) {
            if (one.time - near <= value && value <= one.time + one.cost + near && !(found?.cost > one.cost)) {
                found = one;
            }
        }
        return found;
    }

    function memoryAt(value) {
        const point = pointAt(value);
        const here = value < point.time + step ? point : {...point, allocated: 0, collector: 0, pause: 0, cycles: 0};
        return [
            tooltipRow('var(--series-memory)', bytesText(here.bytes), 'in use'),
            tooltipRow('transparent', bytesText(here.allocated), `allocated in ${timeText(step)}`),
            tooltipRow('var(--series-collector)', timeText(here.collector),
                       here.cycles > 0 ? 'garbage collector, a cycle ended' : 'garbage collector')];
    }

    function followPointer(host) {
        let from = null;
        const timeOf = (event) => {
            const box = host.getBoundingClientRect();
            const {end, width} = host.scale;
            const part = (event.clientX - box.left - MARGIN.left) / (width - MARGIN.left - MARGIN.right);
            return Math.min(1, Math.max(0, part)) * end;
        };
        host.addEventListener('pointerdown', (event) => {
            if ((ended || host.id === 'frames-chart') && event.button === 0) {
                from = timeOf(event);
                host.setPointerCapture(event.pointerId);
            }
        });
        host.addEventListener('pointermove', (event) => {
            if (!host.scale) {
                return;
            }
            const now = timeOf(event);
            if (ended && from !== null && Math.abs(now - from) > host.scale.end / 200) {
                select([Math.min(from, now), Math.max(from, now)]);
            }
            pointTo(now);
        });
        host.addEventListener('pointerup', (event) => {
            // A click takes the selection away; on a slow frame, it chooses it.
            if (from !== null && Math.abs(timeOf(event) - from) <= host.scale.end / 200) {
                const one = host.id === 'frames-chart' ? frameAt(from, 6, slowFrames) : null;
                if (one) {
                    chooseFrame(one);
                } else {
                    select(null);
                }
            }
            from = null;
        });
        host.addEventListener('pointerleave', () => pointTo(null));
    }

    // With the keyboard: the arrows move the crosshair, with Shift they choose the time; Escape chooses it all.
    function followKeys(host) {
        let at = 0;
        let from = null;
        host.addEventListener('keydown', (event) => {
            if (!host.scale) {
                return;
            }
            const move = {ArrowLeft: -1, ArrowRight: 1}[event.key];
            if (move) {
                from = event.shiftKey ? from ?? at : null;
                at = Math.min(extent(), Math.max(0, at + move * extent() / 100));
                if (from !== null && ended) {
                    select([Math.min(from, at), Math.max(from, at)]);
                }
                pointTo(at);
                event.preventDefault();
            } else if (event.key === 'Enter' && host.id === 'frames-chart') {
                const one = frameAt(at, 6, slowFrames);
                if (one) {
                    chooseFrame(one);
                }
            } else if (event.key === 'Escape') {
                from = null;
                select(null);
            }
        });
        host.addEventListener('blur', () => pointTo(null));
    }

    // --- Tables ---

    // A link to a line of the source.
    function place(files, file, line, name) {
        const source = files?.[file];
        const text = source ? `${source.name}:${line}` : '';
        const open = () => vscode.postMessage({kind: 'open', path: source.path, line});
        const link = (label) => make('a', {
            text: label, tabindex: 0, role: 'link', onclick: open,
            onkeydown: (event) => event.key === 'Enter' && open(),
        });
        const known = source?.path && line > 0;
        if (name === undefined) {
            return [known ? link(text) : text];
        }
        return [known ? link(name) : name, make('span', {class: 'place', text})];
    }

    function table(titles, rows) {
        if (rows.length === 0) {
            return make('p', {class: 'empty', text: 'Nothing was recorded here.'});
        }
        const body = make('tbody', {}, ...rows.slice(0, ROWS).map((cells) => make('tr', {}, ...cells.map((cell) => {
            if (cell && typeof cell === 'object' && 'share' in cell) {
                return make('td', {class: cell.slow ? 'bars slow' : 'bars'},
                            make('span', {class: 'bar', style: `width:${Math.max(1, Math.round(cell.share * 80))}px`}));
            }
            return Array.isArray(cell) ? make('td', {}, ...cell) : make('td', {text: cell});
        }))));
        const parts = [make('table', {}, make('thead', {}, make('tr', {}, ...titles.map((title) => make('th', {text: title})))),
                            body)];
        if (rows.length > ROWS) {
            parts.push(make('p', {class: 'empty', text: `... and ${rows.length - ROWS} more`}));
        }
        return make('div', {}, ...parts);
    }

    function timeRows(entries, all, placeOf) {
        const most = Math.max(...entries.map((entry) => entry.self), 1);
        return entries.map((entry) => [timeText(entry.self), percentText(entry.self, all), {share: entry.self / most},
                                       timeText(entry.total), percentText(entry.total, all), placeOf(entry)]);
    }

    const TIME_TITLES = ['Self', '', '', 'Total', ''];

    // Of the selection: what was allocated in it, and what of it is still in use at its end.
    function memoryRows(keyOf, entryOf) {
        const {allocations} = memory;
        const rows = new Map();
        const [from, to] = selection ?? [0, Infinity];
        const peak = selection ? to : memory.peak.time;
        for (let i = 0; i < allocations.time.length; ++i) {
            const start = allocations.time[i];
            const freed = allocations.freed[i] < 0 ? Infinity : allocations.freed[i];
            const allocated = start >= from && start <= to;
            const inUse = start <= peak && freed > peak;
            if (!allocated && !inUse) {
                continue;
            }
            const key = keyOf(i);
            if (key === null) {
                continue;
            }
            if (!rows.has(key)) {
                rows.set(key, {allocated: 0, peak: 0, end: 0, entry: entryOf(key, i)});
            }
            const row = rows.get(key);
            row.allocated += allocated ? allocations.bytes[i] : 0;
            row.peak += inUse ? allocations.bytes[i] : 0;
            row.end += freed === Infinity ? allocations.bytes[i] : 0;
        }
        return [...rows.values()].sort((a, b) => b.allocated - a.allocated || b.peak - a.peak);
    }

    function memoryTable(rows, title) {
        const all = rows.reduce((sum, row) => sum + row.allocated, 0);
        const most = Math.max(...rows.map((row) => row.allocated), 1);
        const atEnd = !selection && ended;
        const middle = selection ? 'In use at the end of it' : ended ? 'At the peak' : 'In use now';
        return table(['Allocated', '', '', middle, ...(atEnd ? ['At the end'] : []), title],
                     rows.map((row) => [bytesText(row.allocated), percentText(row.allocated, all),
                                        {share: row.allocated / most}, bytesText(ended ? row.peak : row.end),
                                        ...(atEnd ? [bytesText(row.end)] : []), row.entry]));
    }

    // The nearest function of the program at or above a node.
    function programNode(node) {
        const {nodes, functions} = memory;
        while (node >= 0 && !['script', 'function'].includes(functions[nodes.function[node]].kind)) {
            node = nodes.parent[node];
        }
        return node;
    }

    function linesOfMemory() {
        if (!memory) {
            return memoryTable(live.memory.lines.map((line) => ({...line, entry: place(live.files, line.file, line.line)})),
                               'Line');
        }
        const {nodes, functions, files} = memory;
        const program = nodes.function.map((_, node) => programNode(node));
        const placeOf = (i) => {
            const node = program[memory.allocations.node[i]];
            return node < 0 ? null : [functions[nodes.function[node]].file, nodes.line[node]];
        };
        return memoryTable(memoryRows((i) => {
            const at = placeOf(i);
            return !at || at[0] === undefined || at[1] < 1 ? null : `${at[0]}:${at[1]}`;
        }, (key) => place(files, ...key.split(':').map(Number))), 'Line');
    }

    function functionsOfMemory() {
        const {nodes, functions, files, allocations} = memory;
        return memoryTable(memoryRows((i) => nodes.function[allocations.node[i]], (key) => {
            const {name, file, line} = functions[key];
            return place(files, file, line, name);
        }), 'Function');
    }

    function typesOfMemory() {
        if (!memory) {
            return memoryTable(live.memory.types.map((type) => ({...type, entry: type.type})), 'Type');
        }
        return memoryTable(memoryRows((i) => memory.allocations.type[i], (key) => memory.types[key]), 'Type');
    }

    function objectsInUse() {
        const all = objects.reduce((sum, type) => sum + type.bytes, 0);
        const most = Math.max(...objects.map((type) => type.bytes), 1);
        return table(['Bytes', '', '', 'Objects', 'Type'],
                     objects.map((type) => [bytesText(type.bytes), percentText(type.bytes, all), {share: type.bytes / most},
                                            type.objects.toLocaleString('en'), type.type]));
    }

    const functionsOfTime = () => table([...TIME_TITLES, 'Function'],
        timeRows(time.functions, time.time, (entry) => place(time.files, entry.file, entry.line, entry.name)));
    const linesOfTime = () => table([...TIME_TITLES, 'Line'],
        timeRows(time.lines, time.time, (entry) => place(time.files, entry.file, entry.line)));

    // --- The slow frames (U37) ---

    const KINDS = {start: 'The start of the program', handler: 'Handler', change: 'Handler of a change', timer: 'Timer',
                   binding: 'Binding', elements: 'Elements of', state: 'State'};
    const VM_PARTS = {events: 'events', timers: 'timers', animations: 'animations', bindings: 'bindings', layout: 'layout',
                      scene: 'scene'};
    const MAIN_PARTS = {receive: 'scene received', flatten: 'scene flattened', prepare: 'glyphs, images and batches',
                        record: 'commands recorded', submit: 'commands submitted'};

    // Something with its place: `{name, file, path, line}`.
    const placed = (entry, name) => place(entry.file ? [{name: entry.file, path: entry.path}] : [], 0, entry.line, name);

    const workOf = (work) => placed(work, `${KINDS[work.kind] ?? work.kind}${work.name ? ` ${work.name}` : ''}`);

    function chooseFrame(one) {
        frame = one;
        tab = SLOW_FRAMES;
        drawCharts();
        drawTables();
    }

    const SLOW_FRAMES = 'Slow frames';

    function slowFramesTable() {
        if (frame) {
            return frameDetails(frame);
        }
        const [from, to] = selection ?? [0, Infinity];
        const shown = slowFrames.filter((one) => one.time <= to && one.time + one.cost >= from)
            .sort((a, b) => b.cost - a.cost);
        if (shown.length === 0) {
            return make('p', {class: 'empty', text: `No frame took more than ${timeText(budget)}: the application is smooth.`});
        }
        const most = shown[0].cost;
        return table(['Time', '', 'After', 'Mostly'], shown.map((one) => {
            const drawing = one.main > one.vm;
            const what = drawing || one.work.length === 0
                ? [`${drawing ? 'The drawing' : 'The library'}: ${partsText(one, drawing).split(',')[0]}`] : workOf(one.work[0]);
            return [[make('a', {text: timeText(one.cost), tabindex: 0, role: 'button', title: 'What made it slow',
                                onclick: () => chooseFrame(one),
                                onkeydown: (event) => event.key === 'Enter' && chooseFrame(one)})],
                    {share: one.cost / most, slow: true}, timeText(one.time), what];
        }));
    }

    // The parts of a frame on a thread, the longest first.
    function partsText(one, drawing) {
        const names = drawing ? MAIN_PARTS : VM_PARTS;
        return Object.entries(drawing ? one.mainParts : one.vmParts).filter(([, value]) => value >= 100)
            .sort(([, a], [, b]) => b - a).map(([name, value]) => `${names[name] ?? name} ${timeText(value)}`).join(', ');
    }

    function frameDetails(one) {
        const sentence = (name, value, parts) => make('p', {}, `${name}: `, make('b', {text: timeText(value)}),
                                                      parts ? ` (${parts})` : '');
        const nodes = [
            make('div', {class: 'chosen-frame'},
                 make('h2', {text: `The frame after ${timeText(one.time)}`}),
                 make('button', {text: 'All the Slow Frames', onclick: () => chooseFrame(null)})),
            sentence('The program and the layout', one.vm, partsText(one, false)),
            sentence('The drawing', one.main, partsText(one, true)),
        ];
        if (one.work.length > 0) {
            const most = Math.max(...one.work.map((work) => work.self), 1);
            nodes.push(table(['Self', '', '', 'Total', 'Times', 'What the program did'],
                             one.work.map((work) => [timeText(work.self), percentText(work.self, one.vm), {share: work.self / most},
                                                     timeText(work.total), String(work.count), workOf(work)])));
        }
        if (one.calls.length > 0) {
            const rows = [];
            const add = (call, depth) => {
                const [name, ...rest] = placed(call, call.name);
                rows.push([timeText(call.total), timeText(call.self),
                           [make('span', {class: 'call', style: `padding-left:${depth * 16}px`}, name), ...rest]]);
                call.calls?.forEach((inside) => add(inside, depth + 1));
            };
            one.calls.forEach((call) => add(call, 0));
            nodes.push(make('h2', {class: 'calls', text: 'The calls'}), table(['Total', 'Self', 'Function'], rows));
        }
        return make('div', {}, ...nodes);
    }

    function tabs() {
        const all = [];
        if (frames.length > 0) {
            all.push([SLOW_FRAMES, slowFramesTable]);
        }
        if (time && !selection) {
            all.push(['Time by function', functionsOfTime], ['Time by line', linesOfTime]);
        }
        if (memory || live?.memory) {
            all.push(['Memory by line', linesOfMemory]);
            if (memory) {
                all.push(['Memory by function', functionsOfMemory]);
            }
            all.push(['Memory by type', typesOfMemory]);
        }
        if (objects) {
            all.push(['Objects in use', objectsInUse]);
        }
        return all;
    }

    function drawTables() {
        const all = tabs();
        const chosen = all.find(([name]) => name === tab) ?? all[0];
        element('tabs').replaceChildren(...all.map(([name], index) => make('button', {
            text: name, role: 'tab', 'aria-selected': name === chosen[0], tabindex: name === chosen[0] ? 0 : -1,
            onclick: () => chooseTab(name),
            onkeydown: (event) => {
                const move = {ArrowLeft: -1, ArrowRight: 1}[event.key];
                if (move) {
                    chooseTab(all[(index + move + all.length) % all.length][0]);
                    element('tabs').querySelector('[aria-selected=true]').focus();
                }
            },
        })));
        element('table').replaceChildren(...(chosen ? [chosen[1]()] : []));
    }

    function chooseTab(name) {
        tab = name;
        drawTables();
    }

    // --- The page ---

    function tile(label, value, note) {
        return make('div', {class: 'tile'}, make('div', {class: 'label', text: label}), make('div', {class: 'value', text: value}),
                    make('div', {class: 'note', text: note ?? ''}));
    }

    function drawTiles() {
        const tiles = [];
        if (frames.length > 0) {
            const slowest = Math.max(...frames.map((one) => one.cost));
            tiles.push(tile('Slow frames', slowCount.toLocaleString('en'),
                            `of ${frames.length.toLocaleString('en')}, slower than ${timeText(budget)}`),
                       tile('Slowest frame', timeText(slowest)));
        }
        if (time) {
            tiles.push(tile('Time at work', timeText(time.time), time.waiting > 0 ? `${timeText(time.waiting)} waiting` : ''));
        }
        if (points.length > 0) {
            const peak = memory ? memory.peak.bytes : live.memory.peak;
            tiles.push(ended && memory ? tile('Memory at the end', bytesText(memory.end), 'without the garbage')
                                       : tile('Memory in use', bytesText(points.at(-1).bytes)),
                       tile('Peak', bytesText(peak), memory ? `after ${timeText(memory.peak.time)}` : ''),
                       tile('Allocated', bytesText(memory ? memory.allocated : live.memory.allocated)));
            const collector = memory?.collector ?? {
                time: points.reduce((sum, point) => sum + point.collector, 0),
                pause: Math.max(...points.map((point) => point.pause)),
                cycles: points.reduce((sum, point) => sum + point.cycles, 0),
            };
            tiles.push(tile('Garbage collector', timeText(collector.time),
                            collector.time > 0 ? `${collector.cycles} cycles, longest pause ${timeText(collector.pause)}` : ''));
        }
        element('tiles').replaceChildren(...tiles);
    }

    function select(range) {
        selection = range;
        frame = null;
        drawScope();
        drawCharts();
        drawTables();
    }

    function drawScope() {
        element('scope').hidden = points.length === 0 && frames.length === 0;
        element('scope-text').textContent = selection
            ? `From ${timeText(selection[0])} to ${timeText(selection[1])}`
            : ended ? 'The whole program. Drag over the graph to choose a part of the time.' : 'The program so far.';
        element('scope-all').hidden = !selection;
    }

    function draw() {
        element('waiting').hidden = Boolean(live || time || memory);
        drawTiles();
        drawScope();
        drawCharts();
        drawTables();
        vscode.postMessage({kind: 'drawn', points: points.length, tabs: tabs().map(([name]) => name),
                            frames: frames.length, slow: slowCount,
                            rows: element('table').querySelectorAll('tbody tr').length, ended});
    }

    function pointsOf(columns) {
        return columns.time.map((start, i) => ({
            time: start, bytes: columns.bytes[i], most: columns.most[i], allocated: columns.allocated[i],
            collector: columns.collector[i], pause: columns.pause[i], cycles: columns.cycles[i],
        }));
    }

    // U37: the frames of a line, or of the whole profile.
    function framesOf(columns) {
        return columns.time.map((start, i) => ({
            time: start, vm: columns.vm[i], main: columns.main[i], cost: Math.max(columns.vm[i], columns.main[i]),
            drawn: columns.drawn[i] === 1,
        }));
    }

    const withCost = (slow) => slow.map((one) => ({...one, cost: Math.max(one.vm, one.main)}));

    // The same as the profiler does (Profiler::addPoint()).
    function join(all, length) {
        const joined = [];
        for (const point of all) {
            const start = Math.floor(point.time / length) * length;
            const last = joined.at(-1);
            if (last?.time === start) {
                last.bytes = point.bytes;
                last.most = Math.max(last.most, point.most);
                last.allocated += point.allocated;
                last.collector += point.collector;
                last.pause = Math.max(last.pause, point.pause);
                last.cycles += point.cycles;
            } else {
                joined.push({...point, time: start});
            }
        }
        return joined;
    }

    const receive = {
        start({title, state}) {
            points = [];
            step = 25000;
            live = time = memory = objects = selection = frame = null;
            frames = [];
            slowFrames = [];
            slowCount = 0;
            ended = false;
            element('title').textContent = title;
            element('state').textContent = state;
            element('calls').hidden = true;
        },
        state({state}) {
            element('state').textContent = state;
        },
        live({lines}) {
            for (const line of lines) {
                live = line;
                if (line.time) {
                    time = {...line.time, files: line.files};
                }
                points.push(...(line.points ? pointsOf(line.points) : []));
                if (line.frames) {
                    budget = line.frames.budget;
                    frames.push(...framesOf(line.frames));
                    slowFrames.push(...withCost(line.frames.slow));
                    slowCount += line.frames.slowCount;
                }
            }
            points = join(points, step);
            while (points.length > MAX_POINTS) {
                step *= 2;
                points = join(points, step);
            }
        },
        objects({types}) {
            objects = types;
        },
        end({cpu, heap, state, calls}) {
            ended = true;
            time = cpu ?? time;
            memory = heap ?? null;
            if (heap) {
                points = pointsOf(heap.points);
                step = heap.step;
            }
            if (cpu?.frames) {
                budget = cpu.frames.budget;
                frames = framesOf(cpu.frames);
                slowFrames = withCost(cpu.frames.slow);
                slowCount = cpu.frames.slowCount;
                // The one being looked at is still there.
                frame = frame && (slowFrames.find((one) => one.time === frame.time) ?? null);
            }
            element('state').textContent = state;
            element('calls').hidden = !calls;
        },
    };

    window.addEventListener('message', ({data}) => {
        receive[data.kind](data);
        draw();
    });
    element('scope-all').addEventListener('click', () => select(null));
    element('calls').addEventListener('click', () => vscode.postMessage({kind: 'calls'}));
    for (const id of CHARTS) {
        followPointer(element(id));
        followKeys(element(id));
    }
    new ResizeObserver(drawCharts).observe(document.body);
    vscode.postMessage({kind: 'ready'});
})();
