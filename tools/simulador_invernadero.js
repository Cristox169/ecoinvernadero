// Simulador de laboratorio del Wemos del invernadero.
// Emula la trama seq|TIPO|payload|ts|hmac16 del protocolo real para probar
// la app Android sin hardware. Uso: node tools/simulador_invernadero.js
// En el emulador: adb reverse tcp:8080 tcp:8080 y conectar a 127.0.0.1:8080.
const net = require('net');
const crypto = require('crypto');

const KEY = process.env.DEVICE_KEY || 'CAMBIA_CLAVE_INVERNADERO_2026';
const PORT = Number(process.env.TCP_PORT || 8080);

function hmac16(base) {
  return crypto.createHmac('sha256', KEY).update(base).digest('hex').slice(0, 16);
}

function frame(seq, type, payload) {
  const ts = Math.floor(Date.now() / 1000);
  const base = `${seq}|${type}|${payload}|${ts}`;
  return `${base}|${hmac16(base)}\n`;
}

let outSeq = 100;

net.createServer((socket) => {
  console.log('cliente conectado', socket.remoteAddress);
  let nivel = 62;
  let luz = 700;
  let modoAuto = true;
  let abrirManual = false;
  let silencio = false;
  let umbralNivel = 30;
  let umbralLuz = 600;

  const timer = setInterval(() => {
    nivel = Math.max(0, nivel - (Math.random() < 0.3 ? 1 : 0));
    if (nivel <= 5) {
      nivel = 72;
      console.log('estanque rellenado a 72%');
    }
    luz = Math.max(0, Math.min(1023, luz + Math.round((Math.random() - 0.5) * 60)));

    const alarma = nivel <= umbralNivel;
    const vent = modoAuto ? (!alarma && luz >= umbralLuz) : abrirManual;
    const sirena = alarma && !silencio;
    const dist = 40 - Math.round(nivel * 40 / 100);

    const payload = JSON.stringify({
      seq: outSeq, dist, nivel, luz, servo: vent ? 90 : 0,
      vent, alarma, sirena, modo: modoAuto ? 'AUTO' : 'MANUAL',
      ts: Math.floor(Date.now() / 1000)
    });
    socket.write(frame(outSeq++, 'TELEMETRIA', payload));
  }, 3000);

  let buffer = '';
  socket.on('data', (chunk) => {
    buffer += chunk.toString('utf8');
    let idx;
    while ((idx = buffer.indexOf('\n')) >= 0) {
      const line = buffer.slice(0, idx).trim();
      buffer = buffer.slice(idx + 1);
      if (!line) continue;
      const parts = line.split('|');
      if (parts.length < 5) {
        console.log('trama invalida:', line);
        continue;
      }
      const [seq, type, payload, ts, sig] = parts;
      const base = `${seq}|${type}|${payload}|${ts}`;
      const ok = hmac16(base) === sig.toLowerCase();
      console.log(`rx seq=${seq} type=${type} hmac=${ok ? 'OK' : 'INVALIDO'} payload=${payload}`);
      if (!ok) continue;
      if (type === 'PING') {
        socket.write(frame(seq, 'PONG', '{}'));
        continue;
      }
      if (type !== 'CMD') continue;

      let cmd = '';
      try {
        cmd = String(JSON.parse(payload).cmd || '');
      } catch (e) {
        socket.write(frame(seq, 'ACK', '{"ok":false}'));
        continue;
      }
      if (cmd === 'VENT_OPEN') { modoAuto = false; abrirManual = true; }
      else if (cmd === 'VENT_CLOSE') { modoAuto = false; abrirManual = false; }
      else if (cmd === 'AUTO') { modoAuto = true; abrirManual = false; }
      else if (cmd === 'ALARM_OFF') { silencio = true; }
      else if (cmd === 'ALARM_ON') { silencio = false; }
      else if (cmd === 'TH') {
        try {
          const body = JSON.parse(payload);
          if (body.nivel >= 5 && body.nivel <= 80) umbralNivel = body.nivel;
          if (body.luz > 0) umbralLuz = body.luz;
        } catch (e) {}
      } else {
        socket.write(frame(seq, 'ACK', '{"ok":false}'));
        continue;
      }
      socket.write(frame(seq, 'ACK', '{"ok":true}'));
    }
  });

  socket.on('close', () => {
    clearInterval(timer);
    console.log('cliente desconectado');
  });
  socket.on('error', (e) => console.log('socket error', e.message));
}).listen(PORT, '0.0.0.0', () => {
  console.log(`simulador EcoInvernadero escuchando en ${PORT} (clave ${KEY})`);
});
