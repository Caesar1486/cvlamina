const { createClient, ping } = require('bedrock-protocol')
const version = process.argv[2] || '1.16.220'
const port = Number(process.argv[3] || 19140)
const name = process.argv[4] || ('Bot' + version.replace(/\./g, ''))
const timeoutMs = Number(process.argv[5] || 18000)
const transport = process.argv[6] || 'raknet'
let joined = false, gotStart = false, chunks = 0, spawned = false, ended = false
const events = []
const t0 = Date.now()
function log (o) { console.log(JSON.stringify({ t: ((Date.now() - t0) / 1000).toFixed(1), version, port, ...o }, (k, v) => typeof v === 'bigint' ? v.toString() : v)) }
let client
function finish (reason) {
  if (ended) return; ended = true
  const code = joined && gotStart ? 0 : 1
  log({ result: code === 0 ? 'OK' : 'FAIL', reason, joined, gotStart, chunks, spawned, events: events.slice(-12) })
  try { client && client.close() } catch (e) {}
  setTimeout(() => process.exit(code), 80)
}

async function main () {
  const options = {
    host: '127.0.0.1',
    port,
    username: name,
    version,
    offline: true,
    autoInitPlayer: true,
    connectTimeout: 20000,
    compressionAlgorithm: 'deflate',
    compressionLevel: 1,
    compressionThreshold: 256,
    raknetBackend: 'jsp-raknet',
    useRaknetWorkers: false,
    skipPing: true
  }
  if (transport === 'nethernet') {
    const ad = await ping({ transport: 'nethernet', host: '127.0.0.1', timeout: 5000 })
    if (!ad || ad.networkId == null) throw new Error('NetherNet discovery returned no networkId')
    log({ event: 'discovery', networkId: String(ad.networkId), motd: ad.motd, gameVersion: ad.gameVersion })
    options.transport = 'nethernet'
    options.nethernet = { signalling: 'lan', networkId: ad.networkId }
  }
  client = createClient(options)
  client.on('join', () => { joined = true; events.push('join'); log({ event: 'join' }) })
  client.on('start_game', (p) => { gotStart = true; events.push('start_game'); log({ event: 'start_game', runtime_id: p.runtime_entity_id, gamemode: p.player_gamemode, pos: p.player_position || p.spawn || p.spawn_position, tick: p.current_tick }) })
  client.on('level_chunk', () => { chunks++; if (chunks === 1) { log({ event: 'first_chunk' }); if (gotStart) setTimeout(() => finish('chunks'), 1500) } })
  client.on('player_spawn', () => { spawned = true; events.push('player_spawn'); log({ event: 'player_spawn' }) })
  client.on('spawn', () => { events.push('spawn'); log({ event: 'spawn' }) })
  client.on('kick', (p) => { log({ event: 'kick', message: p && (p.message || p) }) })
  client.on('disconnect', (p) => { log({ event: 'disconnect', reason: p && (p.message || p) }) })
  client.on('error', (e) => { events.push('error:' + e.message); log({ event: 'error', message: e.message }) })
  client.on('close', () => { events.push('close'); finish('close') })
  for (const ev of ['play_status', 'resource_packs_info', 'resource_pack_stack', 'disconnect', 'text', 'set_entity_data']) {
    client.on(ev, (p) => { if (ev === 'disconnect') events.push('disconnect:' + (p.message || p)); else if (events.filter(x => x === ev).length < 3) events.push(ev) })
  }
  setTimeout(() => finish('timeout'), timeoutMs)
}

main().catch(e => { console.error('CREATE_FAIL', e.stack || e); process.exit(2) })
