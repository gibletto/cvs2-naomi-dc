// turn_try.mjs KEYS TEST [SECONDS] : asks Cloudflare for ten minutes' use of its TURN service and runs TEST (test_net_turn)
// with it. KEYS is a file outside the repo with TURN_KEY_ID= and TURN_KEY_TOKEN= lines. Nothing secret is shown.
import { readFileSync } from "node:fs";
import { spawnSync } from "node:child_process";
const [keys, test, seconds = "10"] = process.argv.slice(2);
const at = (name) => new RegExp(`^${name}=(.+)$`, "m").exec(readFileSync(keys, "utf8"))?.[1].trim();
const r = await fetch(`https://rtc.live.cloudflare.com/v1/turn/keys/${at("TURN_KEY_ID")}/credentials/generate-ice-servers`,
  { method: "POST", headers: { Authorization: "Bearer " + at("TURN_KEY_TOKEN"), "Content-Type": "application/json" }, body: '{"ttl":600}' });
if (!r.ok) throw new Error("Cloudflare said " + r.status);
const turn = [(await r.json()).iceServers].flat().find((s) => s.username);
process.exit(spawnSync(test, ["turn.cloudflare.com:3478", turn.username, turn.credential, seconds], { stdio: "inherit" }).status);
