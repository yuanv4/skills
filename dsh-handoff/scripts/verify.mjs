import assert from 'node:assert/strict'
import { randomUUID } from 'node:crypto'
import { withGateway } from './gateway.mjs'

const create = process.argv.includes('--create')
const prompt = process.argv.includes('--prompt')
assert(!prompt || create, '--prompt requires --create')
assert(process.env.DSH_SESSION_ID, 'Run inside the invoking DSH session')
assert(process.env.DSH_WEB_URL, 'DSH_WEB_URL is required')

const unauthenticated = await fetch(new URL('api/session/create', `${process.env.DSH_WEB_URL.replace(/\/$/, '')}/`), {
  method: 'POST',
  headers: { 'content-type': 'application/json' },
  body: JSON.stringify({ args: { request: {} } }),
  signal: AbortSignal.timeout(10000),
})
assert.equal(unauthenticated.status, 401, 'The host must still require authentication')
console.log('PASS unauthenticated session/create returns 401')

await withGateway(async call => {
  const sourceId = process.env.DSH_SESSION_ID
  const workspaceFrame = await call.first('workspace/follow', {})
  assert.equal(workspaceFrame.type, 'baseline')
  const workspace = workspaceFrame.value.items.find(item => item.sessionIds.includes(sourceId))
  assert(workspace, 'Invoking session must belong to a registered workspace')
  const source = await call.first('session/follow', {
    request: { address: { kind: 'session', sessionId: sourceId }, maxMessages: 1 },
  })
  assert.equal(source.type, 'snapshot')
  assert.equal(source.header.cwd, workspace.path, 'Source directory must match its workspace')
  console.log('PASS authenticated workspace and session reads')
  if (!create) return

  const requestedId = `session-${randomUUID()}`
  console.log(`Creating verification session ${requestedId}`)
  const created = await call('session/create', {
    request: {
      sessionId: requestedId,
      workspaceId: workspace.workspaceId,
      ...(source.header.agentPreset ? { agentPreset: source.header.agentPreset } : {}),
    },
  })
  console.log(`Created verification session ${created.sessionId}`)
  assert.equal(created.sessionId, requestedId, 'Fresh requested identity must be returned')
  const placed = await call.first('workspace/follow', {})
  const destination = placed.value.items.find(item => item.workspaceId === workspace.workspaceId)
  assert(destination?.sessionIds.includes(created.sessionId), 'Created session must join the source workspace')
  const snapshot = await call.first('session/follow', {
    request: { address: { kind: 'session', sessionId: created.sessionId }, maxMessages: 1 },
  })
  assert.equal(snapshot.header.cwd, source.header.cwd, 'Created session must preserve the source directory')
  assert.equal(snapshot.header.agentPreset, source.header.agentPreset, 'Created session must preserve the source preset')
  await call('session/rename', {
    request: { sessionId: created.sessionId, title: 'dsh-handoff 认证验证' },
  })
  console.log(JSON.stringify({ result: 'PASS authenticated session/create and placement', sessionId: created.sessionId, workspaceId: workspace.workspaceId, cwd: snapshot.header.cwd, agentPreset: snapshot.header.agentPreset }))
  if (!prompt) return

  const requestId = randomUUID()
  const request = {
    requestId,
    sessionId: created.sessionId,
    mode: 'queue',
    content: [{ type: 'text', text: '这是 dsh-handoff 认证修复的投递验证。仅回复 HANDOFF_AUTH_OK。不要调用工具，不要修改文件，不要创建会话。' }],
  }
  assert.equal((await call('session/prompt', { request })).accepted, true)
  assert.equal((await call('session/prompt', { request })).accepted, true)
  const state = await call('session/state', { request: { sessionId: created.sessionId } })
  assert.equal(state.active, true)
  console.log(JSON.stringify({ result: 'PASS prompt acceptance and same-request retry', sessionId: created.sessionId, requestId, running: state.running, cursor: state.cursor }))
  await call('session/wait', { request: { sessionId: created.sessionId, timeoutMs: 10000, maxMessages: 2 } })
  const page = await call('session/events', {
    request: { address: { kind: 'session', sessionId: created.sessionId }, maxMessages: 10 },
  })
  const answers = page.records.filter(record => record.event?.type === 'assistant/message')
    .flatMap(record => record.event.data.message.content)
    .filter(part => part.type === 'text').map(part => part.text)
  assert(answers.some(text => text.includes('HANDOFF_AUTH_OK')), 'Verification reply must be recorded')
  const deliveries = page.records.filter(record => record.event?.type === 'user/message' && record.event.data.source?.rpcId === requestId)
  assert.equal(deliveries.length, 1, 'Retry must record exactly one delivered message')
  console.log('PASS recorded HANDOFF_AUTH_OK and exactly one delivered message')
})
