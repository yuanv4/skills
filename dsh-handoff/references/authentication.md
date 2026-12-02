# Authenticate to the DSH Gateway

Use `scripts/gateway.mjs` for the current Web host. Set `DSH_WEB_URL`, `DSH_HOME`, and `DSH_INSTALL_DIR` to the values supplied by the current session. The helper resolves `ws` and the stream frame parser from the installed DSH package. It does not install packages.

The helper finds a launch URL in the newest matching `web*.log` under `$DSH_HOME/logs`. It reads at most the last 1 MiB of each log and requires the URL origin and base path to match `DSH_WEB_URL`. To supply a URL explicitly, set `DSH_HANDOFF_LAUNCH_URL` or pass `options.launchUrl` to `withGateway`. The explicit URL must match the same origin and base path.

If no matching token is available, use a native ordinary-session creation tool if available. Otherwise stop and return the documented paste-ready handoff prompt. Do not scan credential stores, disable authentication, or retry session creation without first checking its chosen ID.

The helper exchanges the token at `/connect` for an API cookie, opens an authenticated WebSocket, and closes it after the callback. The token and cookie stay in memory. Do not print or save either value, include them in an RPC URL, or pass them in an Authorization header. A plain HTTP connection exposes the cookie in transit; use the host's configured transport.

## Call the host

Choose each endpoint and its named arguments from the installed DSH contracts. `call` returns the unwrapped RPC value and throws on transport or RPC failure. Several calls inside one callback share an authenticated peer. `call.first` returns the first stream item and cancels that stream. Neither method retries an operation.

```js
import { withGateway } from './gateway.mjs'

const result = await withGateway(async call => {
	const workspaces = await call.first('workspace/follow', {})
	const sessions = await call('session/list', { _request: {} })
	return { workspaces, sessions }
})
```

For one unary call, run the CLI with an endpoint and a JSON object. Each CLI invocation authenticates independently and closes its peer.

```powershell
node "$env:DSH_HOME/skills/dsh-handoff/scripts/gateway.mjs" session/list '{"_request":{}}'
```

RPC and stream calls time out after 15 seconds. The helper rejects a mismatched launch URL and reports sanitized errors. It supports JSON unary responses, not binary attachments.

## Verify the host

Run `node "$env:DSH_HOME/skills/dsh-handoff/scripts/verify.mjs"` inside the invoking session. The default checks are read-only and do not create a session. `--create` creates and names a test ordinary session. `--create --prompt` also sends a fixed verification message. Run those options only when that test session is intended.
