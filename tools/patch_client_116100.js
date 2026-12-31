#!/usr/bin/env node
// Adds the 1.16.100 (protocol 419) client schema to an installed bedrock-protocol.
// 1.16.100 shares the 1.16.201 wire layout; the data tables are copied and re-versioned.
const fs = require('fs')
const path = require('path')

const base = path.resolve(process.argv[2] || 'node_modules')
const mc = path.join(base, 'minecraft-data')
const data = path.join(mc, 'minecraft-data', 'data')
const bed = path.join(data, 'bedrock')
const src = path.join(bed, '1.16.201')
const dst = path.join(bed, '1.16.100')

if (!fs.existsSync(src)) throw new Error('missing ' + src)

if (!fs.existsSync(dst)) {
  fs.cpSync(src, dst, { recursive: true })
}
fs.writeFileSync(path.join(dst, 'version.json'), JSON.stringify({ version: 419, minecraftVersion: '1.16.100', majorVersion: '1.16', releaseType: 'release' }))

const rw = (file, fn) => {
  const obj = JSON.parse(fs.readFileSync(file, 'utf8'))
  const out = fn(obj, dir => dir)
  fs.writeFileSync(file, JSON.stringify(out))
}
rw(path.join(bed, 'common', 'protocolVersions.json'), list => {
  if (!list.some(v => v.version === 419)) list.push({ version: 419, minecraftVersion: '1.16.100', majorVersion: '1.16', releaseType: 'release' })
  return list
})
rw(path.join(bed, 'common', 'versions.json'), list => {
  if (!list.includes('1.16.100')) list.push('1.16.100')
  return list
})
rw(path.join(data, 'dataPaths.json'), obj => {
  obj.bedrock['1.16.100'] = JSON.parse(JSON.stringify(obj.bedrock['1.16.201']).replaceAll('bedrock/1.16.201', 'bedrock/1.16.100'))
  return obj
})

const dataJs = path.join(mc, 'data.js')
let s = fs.readFileSync(dataJs, 'utf8')
if (!s.includes("'1.16.100': {")) {
  const start = s.indexOf("    '1.16.201': {")
  const end = s.indexOf("    '1.16.210': {", start)
  if (start < 0 || end < 0) throw new Error('1.16.201 entry not found in data.js')
  const block = s.slice(start, end).replace("'1.16.201':", "'1.16.100':").replaceAll('/1.16.201/', '/1.16.100/')
  fs.writeFileSync(dataJs, s.slice(0, start) + block + s.slice(start))
}

const opts = path.join(base, 'bedrock-protocol', 'src', 'options.js')
if (fs.existsSync(opts)) {
  let o = fs.readFileSync(opts, 'utf8')
  o = o.replace("const MIN_VERSION = '1.16.201'", "const MIN_VERSION = '1.16.100'")
  fs.writeFileSync(opts, o)
}
console.log('bedrock-protocol: 1.16.100 (419) client schema ready at ' + base)
