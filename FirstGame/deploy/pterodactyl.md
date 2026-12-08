# Deploying BoomGL on Pterodactyl + karimamr.me

One Node process serves both the built client and the game WebSocket (`/ws`) on a single port,
so it needs just one Pterodactyl allocation. nginx on the host terminates TLS and proxies to it.

```
browser ──https/wss──▶ nginx (host, :443) ──http/ws──▶ Pterodactyl container (Node 22, allocation port)
```

## 1. DNS

At your DNS provider for `karimamr.me`, add:

| Type | Name | Value |
|------|------|-------|
| A    | @    | your VPS public IPv4 |
| A    | www  | your VPS public IPv4 |

(Optional: an `AAAA` record if the VPS has IPv6.) If the domain is on Cloudflare with the orange cloud
(proxied), also check that **Network → WebSockets** is on. It's on by default.

## 2. Get the code onto the server

Pick one:

- **Git (recommended):** push this project to a GitHub repo. Private works too: give the egg a
  personal access token as the git password / in the URL.
- **Upload:** zip the project **without** `node_modules` and `client/dist`, upload it in the panel's
  File Manager (or SFTP), and unzip it in `/home/container`.

## 3. Create the server in the panel

1. **Admin → Servers → Create New**.
2. **Nest / Egg:** the generic **Node.js** egg (from `parkervcp/eggs`, "Generic Nodejs").
   If you don't have it, import the egg JSON from that repository first (Admin → Nests → Import Egg).
3. **Docker image:** `ghcr.io/parkervcp/yolks:nodejs_22`. The image list is under the Startup tab after creation; Node 20 also works.
4. **Allocation:** pick a free port, e.g. `25565`. This is the port nginx will proxy to.
5. **Resources:** 1 CPU core and 512 MB RAM are plenty for several 6-player rooms. Disk: 1 GB.

## 4. Startup settings (Startup tab)

Set these egg variables:

| Variable | Value |
|---|---|
| Git Repo Address | `https://github.com/<you>/boomgl.git` (skip if you uploaded files) |
| Install Branch | `main` |
| Auto Update | `1` (pulls on every restart) |
| Main file | `server/index.js` |

Then replace the **startup command** with this one-liner:

```bash
if [ -d .git ] && [ "${AUTO_UPDATE}" = "1" ]; then git pull; fi; npm ci --include=dev && npm run build && NODE_ENV=production node server/index.js
```

- `--include=dev` is needed because the client build uses Vite, which is a dev dependency.
- The server reads the allocation port from `SERVER_PORT`; Pterodactyl sets that automatically.
- If you'd rather not rebuild on every restart, run `npm ci --include=dev && npm run build` once from
  the console and use just `node server/index.js` as the startup.

The panel waits for a "started" line. Set the egg's **Startup → "Done" text** to `listening on`.
Our server prints `[BoomGL] v0.1.0 listening on http://0.0.0.0:25565 (ws path /ws)`.

Start the server, then check the console for that line. From the VPS shell, run:

```bash
curl http://127.0.0.1:25565/health
# {"ok":true,"game":"BoomGL","version":"0.1.0","rooms":0}
```

## 5. nginx + HTTPS on the host

```bash
sudo apt install nginx certbot python3-certbot-nginx     # if not installed yet
sudo cp deploy/nginx-karimamr.me.conf /etc/nginx/sites-available/karimamr.me
sudo nano /etc/nginx/sites-available/karimamr.me     # set the allocation port in "upstream"
sudo ln -s /etc/nginx/sites-available/karimamr.me /etc/nginx/sites-enabled/
sudo nginx -t && sudo systemctl reload nginx
sudo certbot --nginx -d karimamr.me -d www.karimamr.me
```

If you already have a `server` block for `karimamr.me` (for example one copied from Pterodactyl's panel
config), don't add a second one. Copy the `map` block and the `location /ws` block from the file into it.
Without them the page loads but the WebSocket never connects.

**Firewall:** allow 80 and 443. Once nginx works you can close the allocation port to the outside
world (`ufw deny 25565`). Only nginx needs it, and Docker binds it locally anyway.

## 6. Invites

Room invites look like `https://karimamr.me/#K7QXM`, which can be shared directly.

## 7. Verify

1. Open `https://karimamr.me`. The menu loads with a map flying in the background.
2. DevTools → Network → WS: `wss://karimamr.me/ws` shows status **101** and messages flowing.
3. Or from any PC, run the command below. The first line must be `HTTP/1.1 101 Switching Protocols`;
   `200 OK` means something on the way is dropping the `Upgrade` header.
   ```bash
   curl -s -i -m 5 --http1.1 -H "Connection: Upgrade" -H "Upgrade: websocket" -H "Sec-WebSocket-Version: 13" -H "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==" https://karimamr.me/ws
   ```
4. Create a room, open the invite link on a second device, and play a round.

## Troubleshooting

| Symptom | Fix |
|---|---|
| "Connection lost — reconnecting…" forever | WebSocket blocked: check that the `/ws` location has the `Upgrade`/`Connection` headers and that certbot's 443 block kept them (`sudo nginx -T \| grep -A8 "location /ws"`). |
| 502 Bad Gateway | Game server not running or wrong port in `upstream`. Test with `curl 127.0.0.1:<port>/health`. |
| Page shows "Client not built" | The build step didn't run: execute `npm ci --include=dev && npm run build` in the console. |
| Panel stuck on "Starting" | Set the egg's Done text to `listening on`. |
| Rubber-banding | High ping to the VPS. The game has prediction and lag compensation, but more than ~150 ms still feels heavy. |
