#!/usr/bin/env node
'use strict'
/*
 * CrossVersion Gateway — 旧版 Bedrock 客户端接入 1.26 BDS 的独立代理。
 * 只监听旧客户端端口；新客户端请直连 BDS。
 * 设计：下游 Relay Server 终结旧版 RakNet/CFB8，上游 Client 以 1.26 加密连 BDS，
 * 登录时按客户端实际协议号上报，由 CVLL 按会话的目标协议翻译下行包。
 */
const fs = require('fs')
const path = require('path')

const ROOT = __dirname
const cfgPath = process.env.GATEWAY_CONFIG || path.join(ROOT, 'config.json')
const cfg = JSON.parse(fs.readFileSync(cfgPath, 'utf8'))
const logPath = path.join(ROOT, cfg.log_file || 'connections.log')
function logLine (obj) {
  const line = JSON.stringify({ ts: new Date().toISOString(), ...obj })
  fs.appendFileSync(logPath, line + '\n')
  if (cfg.verbose) console.log('[gateway]', line)
}
global.__cvllGatewayLog = logLine
logLine({ event: 'boot', node: process.version, cwd: ROOT, upstream_transport: cfg.upstream_transport || 'nethernet', upstream_version: cfg.upstream_version || '1.26.60' })

// bedrock-protocol@3.59.0 的 src/relay.js 有两处要补，干净 npm install 的包没有：
//   1. RelayPlayer 定义了但没导出（只导出 Relay）；
//   2. 建上游 Client 时版本用的是 this.options.version（下游 1.16），没读 upstreamVersion。
// 在 require 之前直接改 node_modules 里的这个文件，只改这两行。
function patchBedrockProtocol () {
  const file = require.resolve('bedrock-protocol/src/relay.js')
  const raw = fs.readFileSync(file, 'utf8')
  let src = raw
    .replace(/module\.exports\s*=\s*\{\s*Relay\s*\}\s*;?\s*$/, 'module.exports = { Relay, RelayPlayer }\n')
    .replace(/\bversion:\s*this\.options\.version\b,/, 'version: this.options.upstreamVersion || this.options.version,')
    .replace(/\bthis\.server\.deserializer\b/g, 'this.deserializer')
    .replace(/\bthis\.server\.serializer\b/g, 'this.serializer')
  if (!src.includes('options.realProtocol')) {
    src = src.replace('const client = new Client(options)', 'options.realProtocol = ds._protocol\n    const client = new Client(options)')
  }
  if (!src.includes('__cvllGLog')) {
    src = src.replace('const client = new Client(options)', 'const client = new Client(options)\n    const __cvllGLog = (o) => global.__cvllGatewayLog && global.__cvllGatewayLog(o)\n    client.conLog = (...a) => __cvllGLog({ event: \'upstream_client\', msg: a.map(String).join(\' \') })\n    client.on(\'loggingIn\', () => __cvllGLog({ event: \'upstream_logging_in\' }))\n    client.on(\'disconnect\', (p) => __cvllGLog({ event: \'upstream_disconnect_packet\', message: p && p.message }))\n    client.on(\'error\', (e) => __cvllGLog({ event: \'upstream_client_error\', error: e.message }))\n    client.on(\'close\', (r) => __cvllGLog({ event: \'upstream_client_close\', reason: String(r || \'\') }))\n    client.on(\'join\', () => __cvllGLog({ event: \'upstream_client_join\' }))')
  }
  if (src !== raw) fs.writeFileSync(file, src)
  const spfile = require.resolve('bedrock-protocol/src/serverPlayer.js')
  const sp = fs.readFileSync(spfile, 'utf8')
  const sp2 = sp.replace('var des = this.server.deserializer.parsePacketBuffer(packet)', 'var des = this.deserializer.parsePacketBuffer(packet)')
  if (sp2 !== sp) fs.writeFileSync(spfile, sp2)
}
try { patchBedrockProtocol() } catch (e) { logLine({ event: 'patch_error', error: e.stack || String(e) }); throw e }
logLine({ event: 'patch_ok' })

const { Relay, ping } = require('bedrock-protocol')
const { Client } = require('bedrock-protocol/src/client')
const { createSerializer, createDeserializer } = require('bedrock-protocol/src/transforms/serializer')
const { RelayPlayer } = require('bedrock-protocol/src/relay')
const { Versions } = require('bedrock-protocol/src/options')
const PROTO_TO_VERSION = {}
for (const [name, proto] of Object.entries(Versions)) if (!(proto in PROTO_TO_VERSION)) PROTO_TO_VERSION[proto] = name
function versionForProtocol (proto) { return PROTO_TO_VERSION[Number(proto)] || null }

function makeAuth (self, opts) {
  // 内部统一用客户端（1.16）坐标系：_pos 由 move_player 直接写入，spawn 初值也换算成客户端坐标。
  let cpos = self._pos ? { x: self._pos.x, y: self._pos.y, z: self._pos.z } : null
  if (!cpos && opts.block) {
    cpos = { x: Number(opts.block.x) + 0.5, y: Number(opts.block.y) + 1.0, z: Number(opts.block.z) + 0.5 }
  }
  if (!cpos) cpos = { x: 0.5, y: 136, z: 0.5 }
  // 1.16 老客户端坐标从 0 起算（地表约 136）；1.18 起客户端坐标已经是世界坐标（-64 起），只在 <475 时减 64。
  const legacy = (self._protocol || 422) < 475
  const p = { x: cpos.x, y: Number(cpos.y) - (legacy ? 64 : 0) + 1.62, z: cpos.z }
  // 方块坐标原样透传：1.16 客户端发的就是客户端坐标，
  // 但有些测试工具会直接给服务端坐标，究竟减不减 64 交给插件按玩家实际位置择优。
  const block = opts.block
    ? { x: Number(opts.block.x), y: Number(opts.block.y), z: Number(opts.block.z) }
    : { x: Math.floor(p.x), y: Math.floor(p.y) - 1, z: Math.floor(p.z) }
  const tick = ++self._tick
  const params = {
    pitch: opts.block_action ? 90 : (self._rot?.pitch || 0), yaw: self._rot?.yaw || 0, head_yaw: self._rot?.head_yaw || 0,
    position: { x: p.x, y: p.y, z: p.z },
    move_vector: { x: 0, z: 0 }, input_data: opts.input_data || [],
    input_mode: 1, play_mode: 0, interaction_model: 1,
    interact_rotation: { x: 0, z: 0 }, tick,
    delta: { x: 0, y: 0, z: 0 },
    transaction: null, item_stack_request: null,
    block_action: opts.block_action ? [{ action: opts.block_action, position: block, face: opts.face || 0 }] : null,
    vehicle_rotation: null, predicted_vehicle: null,
    analogue_move_vector: { x: 0, z: 0 }, camera_orientation: { x: 0, y: 0, z: 0 },
    raw_move_vector: { x: 0, z: 0 }
  }
  try {
    const buf = authSerializer.createPacketBuffer({ name: 'player_auth_input', params })
    self.upstream?.sendBuffer(buf, true)
    // auth 每 50ms 一次，逐条落盘一天能写几百 MB；没有方块动作时一秒最多记一条
    const now = Date.now()
    if (opts.block_action || now - (self._lastAuthLog || 0) >= 1000) {
      self._lastAuthLog = now
      logLine({ event: 'auth', address: self.connection.address, tick, pos: { x: p.x, y: Number(p.y.toFixed(2)), z: p.z }, action: opts.block_action || 'move', block: opts.block_action ? block : null })
    }
  } catch (e) {
    logLine({ event: 'auth_error', address: self.connection.address, error: e.stack || String(e) })
  }
}

logLine({ event: 'modules_loaded' })
// 上游认证包必须按上游服务端版本（即 BDS 版本）序列化，不能写死 1.26.60。
const upstreamVersion = cfg.upstream_version || '1.26.60'
const upstreamProtocol = Number(Versions[upstreamVersion] || 2225)
const authSerializer = createSerializer(upstreamVersion)
const upstreamDeserializer = createDeserializer(upstreamVersion)
if (!cfg.gateway_enabled) {
  console.log('[gateway] gateway_enabled=false，退出')
  process.exit(0)
}
// 上游 Client：加密/协议数据仍用 1.26，只把登录协议号改成 422，
// BDS 的 crossversion 插件会把它改回 2225，并按 422 翻译下行包。
const origConnect = Client.prototype.connect
Client.prototype.connect = function () {
  const real = this.options.realProtocol || this._realProtocol || cfg.login_protocol || 422
  this._realProtocol = real
  const w = this.write.bind(this)
  this.write = (name, params) => {
    if (name === 'login') {
      logLine({ event: 'upstream_login_write', real, sent: real, options_protocol: this.options?.protocolVersion, transport: this.options?.transport })
      params = { ...params, protocol_version: real }
    } else if (name === 'request_network_settings') {
      logLine({ event: 'upstream_req_net_write', real, sent: real, options_protocol: this.options?.protocolVersion })
      params = { ...params, client_protocol: real }
    }
    return w(name, params)
  }
  const q = this.queue.bind(this)
  this.queue = (name, params) => {
    if (name === 'request_network_settings') {
      logLine({ event: 'upstream_req_net_queue', real, sent: real, options_protocol: this.options?.protocolVersion })
      params = { ...params, client_protocol: real }
    }
    return q(name, params)
  }
  return origConnect.call(this)
}

class GatewayPlayer extends RelayPlayer {
  constructor (server, conn) {
    super(server, conn)
    this._connectedAt = Date.now()
    this._logged = false
    this._pos = null
    this._rot = { pitch: 0, yaw: 0, head_yaw: 0 }
    this._tick = 0
    this._breaking = null
    this._breakStart = false
    this._breakStop = false
    this._lastAuthLog = 0
    this._protocol = null
    this._clientVersion = cfg.downstream_version || '1.16.201'
    logLine({ event: 'connect', address: conn.address, raknet: Number(conn.version || 10), client_version: cfg.downstream_version || '1.16.201', protocol: null })
    this.once('close', (reason) => {
      if (this._authTimer) { clearInterval(this._authTimer); this._authTimer = null }
      logLine({ event: 'disconnect', address: conn.address, raknet: Number(conn.version || 10), client_version: this._clientVersion || cfg.downstream_version || '1.16.201', protocol: this._protocol || cfg.login_protocol || 422, ms: Date.now() - this._connectedAt, reason: String(reason || '') })
    })
  }

  handleClientProtocolVersion (clientVersion) {
    return !!versionForProtocol(clientVersion)
  }

  _protoNumber () { return this._protocol || this.options.protocolVersion || 0 }
  versionLessThan (v) { return this._protoNumber() < (typeof v === 'string' ? Versions[v] : v) }
  versionGreaterThan (v) { return this._protoNumber() > (typeof v === 'string' ? Versions[v] : v) }
  versionGreaterThanOrEqualTo (v) { return this._protoNumber() >= (typeof v === 'string' ? Versions[v] : v) }
  versionLessThanOrEqualTo (v) { return this._protoNumber() <= (typeof v === 'string' ? Versions[v] : v) }

  _switchVersion (proto, version) {
    this._protocol = proto
    this._clientVersion = version
    this.version = version
    this.serializer = createSerializer(version)
    this.deserializer = createDeserializer(version)
    try {
      const mcData = require('minecraft-data')('bedrock_' + version)
      this.features = {
        compressorInHeader: mcData.supportFeature('compressorInPacketHeader'),
        newLoginIdentityFields: mcData.supportFeature('newLoginIdentityFields')
      }
    } catch (e) { /* keep server features */ }
    logLine({ event: 'version', address: this.connection.address, protocol: proto, version })
  }

  _detectProtocol (packet) {
    if (this._protocol || !Buffer.isBuffer(packet) || packet.length < 2) return
    let i = 0; let id = 0; let shift = 0; let b = 0
    while (i < packet.length && i < 5) {
      b = packet[i++]
      id |= (b & 0x7f) << shift
      if (!(b & 0x80)) break
      shift += 7
    }
    if ((id !== 1 && id !== 193) || packet.length < i + 4) return
    const proto = packet.readInt32BE(i)
    const version = versionForProtocol(proto)
    if (!version) {
      logLine({ event: 'unsupported_protocol', address: this.connection.address, protocol: proto })
      return
    }
    this._switchVersion(proto, version)
  }

  _pumpAuth () {
    if (!this._rid) return
    // 合成的 PlayerAuthInput 按上游 BDS 版本（1.26.x）编码；会话声明的是旧协议时
    // BDS 会按声明协议解析并判定包体非法，连接在进服约 1 秒后被直接断开。
    // 只给原生协议会话发送，旧协议客户端的进服与区块同步不依赖这个包。
    if (this._protocol && this._protocol !== upstreamProtocol) return
    let action = null
    let block = null
    let face = 0
    if (this._breakStop && this._breaking) {
      action = 'stop_break'; block = this._breaking.block; face = this._breaking.face
      this._breakStop = false; this._breaking = null
    } else if (this._breaking && this._breakStart) {
      action = 'start_break'; block = this._breaking.block; face = this._breaking.face
      this._breakStart = false
    }
    makeAuth(this, {
      input_data: action ? ['block_action'] : [],
      block_action: action,
      block: block || undefined,
      face
    })
  }

  readPacket (packet) {
    this._detectProtocol(packet)
    try {
      const d = this.deserializer.parsePacketBuffer(packet)
      const name = d.data.name
      const p = d.data.params || {}
      if (name === 'login') {
        const proto = p.protocol_version
        if (this._protocol !== proto) {
          const ver = versionForProtocol(proto)
          if (ver) this._switchVersion(proto, ver)
        }
        logLine({ event: 'login', address: this.connection.address, raknet: Number(this.connection.version || 10), client_version: this._clientVersion, protocol: proto })
      }
      if (name === 'player_auth_input') {
        if (p.position) this._pos = { x: p.position.x, y: p.position.y, z: p.position.z }
        if (p.pitch != null) this._rot = { pitch: p.pitch || 0, yaw: p.yaw || 0, head_yaw: p.head_yaw || 0 }
        if (p.tick != null) this._tick = Number(p.tick)
        return
      }
      if (name === 'resource_pack_client_response' && upstreamProtocol >= 2168) {
        // 1.26.40 起 status 3 表示 completed（布局也变了），老客户端回包不能原样透传。
        this.upstream?.queue('resource_pack_client_response', { response_status: 3, resourcepackids: [] })
        return
      }
      if (name === 'resource_pack_client_response' && (this._protocol || 0) >= 2168) {
        // 新客户端 -> 旧服务端：把 1.26 的 0/1/2/3 映射回旧版 1/2/3/4。
        const rawStatus = p.response_status
        const legacyMap = { refused: 1, send_packs: 2, have_all_packs: 3, completed: 4, none: 0 }
        const legacyStatus = typeof rawStatus === 'string'
          ? (legacyMap[rawStatus] ?? 0)
          : ({ 0: 1, 1: 2, 2: 3, 3: 4 }[Number(rawStatus)] ?? 0)
        this.upstream?.queue('resource_pack_client_response', { response_status: legacyStatus, resourcepackids: p.resourcepackids || [] })
        return
      }
      // 1.16 的移动/动作在 1.26 服务端已改走 PlayerAuthInput；网关只做传输层映射，
      // 业务包仍由 crossversion 插件处理。动作包没有可改 ID 的事件入口，只能在这里换包。
      if (name === 'move_player') {
        this._pos = { x: p.position.x, y: p.position.y, z: p.position.z }
        this._rot = { pitch: p.pitch || 0, yaw: p.yaw || 0, head_yaw: p.head_yaw || 0 }
        return
      }
      if (name === 'player_action') {
        const act = String(p.action)
        if (act === 'start_break' || act === '0') {
          this._breaking = { block: p.position, face: p.face }
          this._breakStart = true
          this._breakStop = false
        } else if (act === 'continue_break' || act === '18') {
          if (!this._breaking) this._breaking = { block: p.position, face: p.face }
        } else if (act === 'stop_break' || act === '2') {
          this._breakStop = true
        }
        return
      }
    } catch (e) { /* fall through */ }
    return super.readPacket(packet)
  }

  readUpstream (packet) {
    try {
      const d = upstreamDeserializer.parsePacketBuffer(packet)
      if (d.data.name === 'start_game') {
        const p = d.data.params
        this._rid = Number(p.runtime_entity_id)
        const sp = p.spawn_position
        if (sp) {
          // 插件下发的 StartGame 按目标协议组织；只有 1.16（<475）客户端才是 0 起算的坐标。
          let sy = Number(sp.y)
          if ((this._protocol || 422) < 475 && sy < 100) sy += 64
          this._pos = { x: Number(sp.x) + 0.5, y: sy + 1.0, z: Number(sp.z) + 0.5 }
        }
        const ct = p.current_tick
        this._tick = Number(Array.isArray(ct) ? ct[ct.length - 1] : (ct ?? this._tick ?? 0))
        if (!this._tick) this._tick = 3568000
        // 1.16 的 set_local_player_as_initialized 不能直接透传给 1.26；
        // 用 1.26 serializer 补一个，否则 BDS 不进入可交互状态，动作会被静默忽略。
        try {
          const buf = authSerializer.createPacketBuffer({ name: 'set_local_player_as_initialized', params: { runtime_entity_id: Number(p.runtime_entity_id) } })
          this.upstream?.sendBuffer(buf, true)
          logLine({ event: 'auth_initialized', address: this.connection.address, rid: Number(p.runtime_entity_id) })
        } catch (e) { logLine({ event: 'auth_init_error', address: this.connection.address, error: String(e) }) }
        logLine({ event: 'auth_start_game', address: this.connection.address, pos: this._pos, tick: this._tick })
        if (this._authTimer) clearInterval(this._authTimer)
        this._authTimer = setInterval(() => this._pumpAuth(), 50)
      }
    } catch (e) { /* drop unparsable, never kill the relay */ }
    try { return super.readUpstream(packet) } catch (e) { /* isolate */ }
  }
}

const upstreamTransport = cfg.upstream_transport || 'nethernet'
const upstreamDestination = {
  host: cfg.upstream_host || '127.0.0.1',
  port: cfg.upstream_port || 19132,
  offline: true,
  transport: upstreamTransport
}
if (upstreamTransport === 'nethernet') upstreamDestination.nethernet = { signalling: 'lan' }

process.on('uncaughtException', (e) => logLine({ event: 'uncaught', error: e.stack || String(e) }))
process.on('unhandledRejection', (e) => logLine({ event: 'unhandled', error: String(e) }))

async function startRelay () {
  if (upstreamTransport === 'nethernet') {
    try {
      logLine({ event: 'nether_discover_start' })
      const ad = await ping({ transport: 'nethernet', host: cfg.upstream_host || '127.0.0.1', timeout: 5000 })
      if (ad && ad.networkId != null) {
        upstreamDestination.nethernet.networkId = ad.networkId
        logLine({ event: 'upstream_nether_discovered', networkId: String(ad.networkId), motd: ad.motd, version: ad.gameVersion })
      } else {
        logLine({ event: 'upstream_nether_no_ad' })
      }
    } catch (e) {
      logLine({ event: 'upstream_nether_discover_error', error: e.message || String(e) })
    }
  }
  const relay = new Relay({
    host: cfg.listen_host || '0.0.0.0',
    port: cfg.listen_port || 19134,
    version: cfg.downstream_version || '1.16.201',
    offline: true,
    upstreamVersion: cfg.upstream_version || '1.26.60',
    destination: upstreamDestination,
    logging: !!cfg.packet_log,
    omitParseErrors: true,
    relayPlayer: GatewayPlayer
  })

  relay.on('join', (down, up) => {
    logLine({ event: 'upstream_join', address: down.connection.address, raknet: Number(down.connection.version || 10),
      protocol: down._protocol || up.options?.protocolVersion, version: down._clientVersion || up.options?.version, handshake_ms: Date.now() - down._connectedAt,
      upstream: cfg.upstream_version })
    const downVersion = down._clientVersion || cfg.downstream_version || '1.16.201'
    // CVLL 的登录钩子把协议号改回 BDS 原生版本，上游 BDS 按原生布局读包；
    // 所以发往上游的包必须用原生版本重新编码，不能沿用客户端旧协议布局。
    up.serializer = createSerializer(upstreamVersion)
    up.deserializer = createDeserializer(upstreamVersion)
    up.on('error', (e) => logLine({ event: 'upstream_error', address: down.connection.address, error: e.message }))
    up.on('close', (r) => logLine({ event: 'upstream_close', address: down.connection.address, reason: String(r || '') }))
  })
  relay.on('error', (e) => logLine({ event: 'relay_error', error: e.stack || String(e) }))
  logLine({ event: 'listen_start', port: cfg.listen_port })
  await relay.listen()
  console.log(`[gateway] listening ${cfg.listen_host || '0.0.0.0'}:${cfg.listen_port || 19134} -> ${cfg.upstream_host || '127.0.0.1'}:${cfg.upstream_port || 19132} (${upstreamTransport})`)
  logLine({ event: 'start', listen: cfg.listen_port, upstream: cfg.upstream_port, upstream_transport: upstreamTransport, downstream: cfg.downstream_version, upstream_version: cfg.upstream_version })
}
startRelay().catch((e) => { logLine({ event: 'start_error', error: e.stack || String(e) }); console.error(e); process.exit(1) })
