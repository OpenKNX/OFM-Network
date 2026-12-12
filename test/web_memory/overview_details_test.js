// Runs web/assets/base.js against a minimal DOM: node test/web_memory/overview_details_test.js
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const source = fs.readFileSync(path.join(__dirname, '../../web/assets/base.js'), 'utf8');

const details = { serial: '00FA:1', firmware: 'Test', version: '1.0', modules: [['KNX', '2.0']] };
const ok = { ok: true, status: 200, json: () => Promise.resolve(details) };
const busy = { ok: false, status: 503 };

function element() {
    const rows = [];
    return {
        hidden: true, className: '', addEventListener() {}, rows,
        set textContent(v) { this.text = String(v); if (v === '') rows.length = 0; },
        get textContent() { return this.text || ''; },
        insertRow() {
            const cells = [];
            rows.push(cells);
            return { insertCell() { const cell = {}; cells.push(cell); return cell; } };
        }
    };
}

// responses: one entry per expected fetch, null = the connection is aborted
function page(responses) {
    const elements = {};
    const timers = [];
    const sockets = [];
    let fetches = 0;
    const get = (id) => elements[id] || (elements[id] = element());
    class WebSocket {
        constructor() { this.readyState = 0; sockets.push(this); }
        send() {}
        close() {}
    }
    const window = { addEventListener() {} };
    const context = {
        window, WebSocket, console,
        location: { protocol: 'http:', host: 'device' },
        document: { getElementById: get, addEventListener() {}, visibilityState: 'visible' },
        setTimeout: (fn) => { timers.push(fn); return timers.length; },
        clearTimeout: (id) => { if (id) timers[id - 1] = null; },
        setInterval: () => 0,
        clearInterval() {},
        fetch() {
            const next = responses[Math.min(fetches++, responses.length - 1)];
            return next ? Promise.resolve(next) : Promise.reject(new Error('aborted'));
        }
    };
    Object.defineProperty(context, 'OpenKNX', { get: () => window.OpenKNX });
    vm.runInNewContext(source, context);

    const settle = () => new Promise((resolve) => setImmediate(resolve));
    return {
        get, settle,
        get fetches() { return fetches; },
        async runTimers() {
            timers.splice(0, timers.length, ...timers.map(() => null)).forEach((fn) => fn && fn());
            await settle();
        },
        async openSocket() {
            const ws = sockets[sockets.length - 1];
            ws.readyState = 1;
            ws.onopen();
            await settle();
        }
    };
}

(async function () {
    // Aborted connection, then 503, then success: the page fills without a reload.
    const retried = page([null, busy, ok]);
    await retried.settle();
    assert.strictEqual(retried.get('ov-details-error').hidden, false);
    await retried.runTimers();
    await retried.runTimers();
    assert.strictEqual(retried.fetches, 3, 'the details are fetched again after a failure');
    assert.strictEqual(retried.get('ov-serial').textContent, '00FA:1');
    assert.strictEqual(retried.get('ov-details-error').hidden, true);

    // Once loaded, neither a timer nor a reconnect fetches again or duplicates rows.
    await retried.runTimers();
    await retried.openSocket();
    assert.strictEqual(retried.fetches, 3);
    assert.strictEqual(retried.get('ov-modules').rows.length, 1);

    // A socket that opens means the device is reachable: no waiting for the timer.
    const reconnected = page([busy, ok]);
    await reconnected.settle();
    await reconnected.openSocket();
    assert.strictEqual(reconnected.fetches, 2, 'an opening socket retries at once');
    assert.strictEqual(reconnected.get('ov-serial').textContent, '00FA:1');

    console.log('Overview details retry checks passed');
})().catch((error) => {
    console.error(error.message);
    process.exit(1);
});
