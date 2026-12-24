// turn_server.mjs PORT USER PASS : a small TURN server on this computer, to try port/net/net_turn.c against. Tests only.
import { createSocket } from "node:dgram";
import { createHash, createHmac, randomBytes } from "node:crypto";
const [port, user, pass] = process.argv.slice(2), REALM = "test", COOKIE = 0x2112a442, sides = new Map();
const key = createHash("md5").update(`${user}:${REALM}:${pass}`).digest(), nonce = randomBytes(20).toString("hex");
const main = createSocket("udp4");
const attr = (t, v) => { const b = Buffer.alloc(4 + Math.ceil(v.length / 4) * 4); b.writeUInt16BE(t, 0); b.writeUInt16BE(v.length, 2); v.copy(b, 4); return b; };
const u32 = (n) => { const b = Buffer.alloc(4); b.writeUInt32BE(n); return b; };
const address = (ip, p) => { const b = Buffer.alloc(8), q = ip.split("."); b[1] = 1; b.writeUInt16BE(p ^ 0x2112, 2); for (let i = 0; i < 4; i++) b[4 + i] = q[i] ^ (COOKIE >>> (24 - 8 * i)) & 255; return b; };
const read = (b) => { const ip = [0, 1, 2, 3].map((i) => b[4 + i] ^ ((COOKIE >>> (24 - 8 * i)) & 255)).join("."); return [ip, b.readUInt16BE(2) ^ 0x2112]; };
const mac = (m) => createHmac("sha1", key).update(m).digest();
function reply(type, id, attrs, sign, to) {
  const make = (extra) => { const body = Buffer.concat(attrs), h = Buffer.alloc(20); h.writeUInt16BE(type, 0); h.writeUInt16BE(body.length + extra, 2); h.writeUInt32BE(COOKIE, 4); id.copy(h, 8); return Buffer.concat([h, body]); };
  main.send(sign ? Buffer.concat([make(24), attr(8, mac(make(24)))]) : make(0), to.port, to.address);
}
main.on("message", (m, from) => {
  const who = from.address + ":" + from.port, side = sides.get(who), type = m.readUInt16BE(0);
  if (type === 0x4000) {
    if (side?.peer) side.sock.send(m.subarray(4, 4 + m.readUInt16BE(2)), side.peer[1], side.peer[0]);
    return;
  }
  const id = m.subarray(8, 20), a = new Map(); let macAt = 0;
  for (let i = 20; i < m.length;) { const t = m.readUInt16BE(i), n = m.readUInt16BE(i + 2); if (t === 8) macAt = i; a.set(t, m.subarray(i + 4, i + 4 + n)); i += 4 + Math.ceil(n / 4) * 4; }
  const no = (code) => reply(type | 0x110, id, [attr(9, Buffer.from([0, 0, Math.floor(code / 100), code % 100])), attr(0x14, Buffer.from(REALM)), attr(0x15, Buffer.from(nonce))], false, from);
  if (!macAt || String(a.get(6)) !== user || !mac(m.subarray(0, macAt)).equals(a.get(8))) return no(401);
  if (String(a.get(0x15)) !== nonce) return no(438);
  if (type === 3) {
    const sock = createSocket("udp4");
    sock.on("message", (d, peer) => {
      const s = sides.get(who);
      if (!s?.peer || s.peer[0] !== peer.address || s.peer[1] !== peer.port) return;
      const h = Buffer.alloc(4); h.writeUInt16BE(0x4000, 0); h.writeUInt16BE(d.length, 2);
      main.send(Buffer.concat([h, d]), from.port, from.address);
    });
    sock.bind(0, "127.0.0.1", () => { sides.set(who, { sock }); reply(0x103, id, [attr(0x16, address("127.0.0.1", sock.address().port)), attr(0xd, u32(600))], true, from); });
  } else if (type === 9 && side) { side.peer = read(a.get(0x12)); reply(0x109, id, [], true, from); }
  else if (type === 4 && side) { const life = a.get(0xd).readUInt32BE(0); reply(0x104, id, [attr(0xd, u32(life))], true, from); if (!life) side.sock.close(), sides.delete(who); }
  else no(437);
});
main.bind(Number(port), "127.0.0.1", () => console.log("ready"));
