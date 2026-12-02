import { createRequire } from 'node:module'
import { randomUUID } from 'node:crypto'
import { open, readdir, stat } from 'node:fs/promises'
import { realpathSync } from 'node:fs'
import path from 'node:path'
import { pathToFileURL } from 'node:url'

const timeout = 15_000
const logLimit = 1024 * 1024

function parseBase(value) {
  try {
    const url = new URL(value)
    if (!['http:', 'https:'].includes(url.protocol) || url.username || url.password || url.search || url.hash) throw 0
    url.pathname = `${url.pathname.replace(/\/+$/, '')}/`
    return url
  } catch {
    throw new Error('DSH_WEB_URL must be an HTTP(S) base URL without credentials or query')
  }
}

function parseLaunch(value, base) {
  try {
    const url = new URL(value)
    const pathname = `${url.pathname.replace(/\/+$/, '')}/`
    if (url.origin !== base.origin || pathname !== base.pathname || url.username || url.password || url.hash || url.searchParams.getAll('token').length !== 1 || !url.searchParams.get('token')) throw 0
    return url.searchParams.get('token')
  } catch {
    throw new Error('Launch URL must match DSH_WEB_URL origin and base path and contain one token')
  }
}

async function findToken(base) {
  if (!process.env.DSH_HOME) throw new Error('No launch token found; set DSH_HANDOFF_LAUNCH_URL to the current launch URL')
  const dir = path.join(process.env.DSH_HOME, 'logs')
  let names
  try { names = await readdir(dir) } catch { names = [] }
  const files = (await Promise.all(names.filter(name => /^web.*\.log$/i.test(name)).map(async name => {
    const file = path.join(dir, name)
    try { const info = await stat(file); return info.isFile() ? { file, time: info.mtimeMs, size: info.size } : null } catch { return null }
  }))).filter(Boolean).sort((a, b) => b.time - a.time)
  for (const file of files) {
    let handle
    try {
      handle = await open(file.file, 'r')
      const size = Math.min(file.size, logLimit)
      const buffer = Buffer.alloc(size)
      const { bytesRead } = await handle.read(buffer, 0, size, Math.max(0, file.size - size))
      const urls = buffer.subarray(0, bytesRead).toString('utf8').match(/https?:\/\/[^\s\x1b"'<>]+/g) ?? []
      for (const candidate of urls.reverse()) {
        try { return parseLaunch(candidate, base) } catch {}
      }
    } catch {} finally { await handle?.close() }
  }
  throw new Error('No matching launch token found; set DSH_HANDOFF_LAUNCH_URL to the current launch URL')
}

async function request(url, init, label) {
  try { return await fetch(url, { ...init, signal: AbortSignal.timeout(timeout), redirect: 'manual' }) }
  catch { throw new Error(`${label} failed or timed out`) }
}

export async function withGateway(operation, options = {}) {
  if (typeof operation !== 'function') throw new Error('Gateway operation must be a function')
  const base = parseBase(process.env.DSH_WEB_URL)
  const launch = options.launchUrl ?? process.env.DSH_HANDOFF_LAUNCH_URL
  const token = launch === undefined ? await findToken(base) : parseLaunch(launch, base)
  if (!process.env.DSH_INSTALL_DIR) throw new Error('DSH_INSTALL_DIR is required to resolve ws')
  let WebSocket, parseStream
  try {
    const require = createRequire(path.join(process.env.DSH_INSTALL_DIR, 'package.json'))
    WebSocket = require('ws')
    ;({ parseRemoteStreamServerMessage: parseStream } = await import(pathToFileURL(require.resolve('@deepseek-ai/dsh-api-gateway/stream-protocol')).href))
  } catch { throw new Error('Cannot resolve Gateway dependencies from DSH_INSTALL_DIR') }
  const connect = new URL('connect', base)
  connect.searchParams.set('token', token)
  connect.searchParams.set('interactions', 'none')
  const exchange = await request(connect, {}, 'Gateway authentication')
  if (exchange.status !== 302) throw new Error(`Gateway authentication failed: HTTP ${exchange.status}`)
  const cookie = exchange.headers.get('set-cookie')?.split(';', 1)[0]
  const location = exchange.headers.get('location')
  if (!cookie || !location) throw new Error('Gateway authentication returned an invalid response')
  const mux = new URL(location, connect)
  if (mux.origin !== base.origin || mux.pathname !== new URL('api/remote.mux', base).pathname || mux.search || mux.hash) throw new Error('Gateway returned an invalid socket location')
  mux.protocol = mux.protocol === 'https:' ? 'wss:' : 'ws:'
  let socket
  try {
    socket = new WebSocket(mux, { headers: { Cookie: cookie }, handshakeTimeout: timeout })
    await new Promise((resolve, reject) => {
      socket.once('open', resolve)
      socket.once('error', () => reject(new Error('Gateway socket failed')))
    })
    const call = async (endpoint, args = {}) => {
      if (typeof endpoint !== 'string' || !endpoint.split('/').every(s => s && s !== '.' && s !== '..' && /^[A-Za-z0-9_$.-]+$/.test(s))) throw new Error('Invalid RPC endpoint')
      if (!args || typeof args !== 'object' || Array.isArray(args)) throw new Error('RPC args must be an object')
      const rpcId = randomUUID()
      const response = await request(new URL(`api/${endpoint}`, base), {
        method: 'POST', headers: { 'content-type': 'application/json', Cookie: cookie },
        body: JSON.stringify({ type: 'client-request', rpcId, method: endpoint, payload: { args } }),
      }, 'Gateway RPC')
      if (!response.ok) throw new Error(`Gateway RPC failed: HTTP ${response.status}`)
      let body
      try { body = await response.json() } catch { throw new Error('Gateway RPC returned invalid JSON') }
      if (body?.type !== 'server-response' || body.rpcId !== rpcId || typeof body.result?.ok !== 'boolean') throw new Error('Gateway RPC returned an invalid envelope')
      if (!body.result.ok) {
        const code = body.result.error?.code
        throw new Error(`Gateway RPC rejected${typeof code === 'string' && /^[\w/.-]+$/.test(code) ? `: ${code}` : ''}`)
      }
      return body.result.value
    }
    call.first = async (endpoint, args = {}) => {
      if (typeof endpoint !== 'string' || !endpoint.split('/').every(s => s && s !== '.' && s !== '..' && /^[A-Za-z0-9_$.-]+$/.test(s))) throw new Error('Invalid RPC endpoint')
      if (!args || typeof args !== 'object' || Array.isArray(args)) throw new Error('RPC args must be an object')
      const streamId = randomUUID()
      return await new Promise((resolve, reject) => {
        let terminal = false
        const finish = (error, value) => {
          clearTimeout(timer)
          socket.off('message', onMessage)
          socket.off('close', onClose)
          if (!terminal && socket.readyState === WebSocket.OPEN) socket.send(JSON.stringify({ type: 'cancel', streamId }))
          error ? reject(error) : resolve(value)
        }
        const onClose = () => finish(new Error('Gateway socket closed'))
        const onMessage = data => {
          let frame
          try { frame = parseStream(data.toString()) } catch { return finish(new Error('Gateway stream returned an invalid frame')) }
          if (frame.streamId !== streamId) return
          if (frame.type === 'item') return finish(null, frame.value)
          terminal = true
          if (frame.type === 'end') return finish(new Error('Gateway stream ended without an item'))
          const code = frame.error.code
          finish(new Error(`Gateway stream rejected${/^[\w/.-]+$/.test(code) ? `: ${code}` : ''}`))
        }
        const timer = setTimeout(() => finish(new Error('Gateway stream timed out')), timeout)
        socket.on('message', onMessage)
        socket.once('close', onClose)
        try { socket.send(JSON.stringify({ type: 'open', streamId, endpoint, payload: { args } })) }
        catch { finish(new Error('Gateway stream failed')) }
      })
    }
    return await operation(call)
  } finally {
    if (socket) {
      socket.on('error', () => {})
      if (socket.readyState === WebSocket.OPEN) {
        await new Promise(resolve => {
          const timer = setTimeout(() => { socket.terminate(); resolve() }, 1000)
          socket.once('close', () => { clearTimeout(timer); resolve() })
          socket.close()
        })
      } else if (socket.readyState !== WebSocket.CLOSED) socket.terminate()
    }
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(realpathSync(process.argv[1])).href) {
  try {
    if (process.argv.length !== 4) throw new Error('Usage: node gateway.mjs endpoint args-json')
    let args
    try { args = JSON.parse(process.argv[3]) } catch { throw new Error('RPC args must be valid JSON') }
    const result = await withGateway(call => call(process.argv[2], args))
    console.log(JSON.stringify(result ?? null))
  } catch (error) {
    console.error(error instanceof Error ? error.message : 'Gateway operation failed')
    process.exitCode = 1
  }
}
