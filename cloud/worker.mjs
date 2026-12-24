const encoder = new TextEncoder();
const reply = (data, status = 200) => Response.json(data, {
  status, headers: { "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff" }
});
const problem = status => reply({error: status}, status);
const bytes = s => encoder.encode(s).length;
const text = (s, n) => typeof s === "string" && bytes(s) <= n && !s.includes("\0");

function validBindings(keys) {
  if (!keys || Object.keys(keys).length !== 2 || !Array.isArray(keys.modules) ||
      keys.modules.length > 128) return false;
  const vk = n => Number.isInteger(n) && ((n >= 0 && n <= 255) || n === 269);
  if (!vk(keys.menu_key) || [0,1,2,27,35,91,92].includes(keys.menu_key)) return false;
  const seen = new Set();
  for (const entry of keys.modules) {
    if (!text(entry?.id,128) || !entry.id || seen.has(entry.id) ||
        Object.keys(entry).length !== (entry.hotkeys === undefined ? 2 : 3) || !vk(entry.keybind)) return false;
    if (entry.hotkeys !== undefined) {
      if (!Array.isArray(entry.hotkeys) || !entry.hotkeys.length || entry.hotkeys.length > 4 ||
          (entry.hotkeys[0] & 511) !== entry.keybind) return false;
      const codes = new Set();
      for (const bits of entry.hotkeys) {
        const code = bits & 511;
        if (!Number.isInteger(bits) || bits < 1 || bits > 8191 || ((bits >> 9) & 3) > 2 ||
            !vk(code) || [0,27,35,45,91,92].includes(code) || codes.has(code)) return false;
        codes.add(code);
      }
    }
    seen.add(entry.id);
  }
  return true;
}

function valid(data) {
  const hasKeys = data?.keybinds !== undefined;
  if (hasKeys && !validBindings(data.keybinds)) return false;
  if (!Array.isArray(data?.friends) || !Array.isArray(data.configs) ||
      Object.keys(data).length !== (hasKeys ? 3 : 2) || data.friends.length > 8192 ||
      data.configs.length > 512 || !data.friends.every(s => text(s, 128) && s.trim())) return false;
  const ids = new Set();
  for (const c of data.configs) {
    if (!Number.isInteger(c?.id) || c.id < 1 || c.id > 2147483647 || ids.has(c.id) ||
        !text(c.name,128) || !c.name.trim() || !text(c.description,4096) ||
        !text(c.author_name,128) || !text(c.created_at,64) || !text(c.updated_at,64) ||
        !Number.isInteger(c.module_count) || c.module_count < 0 || c.module_count > 128 ||
        !text(c.payload,98304) || Object.keys(c).length !== 8) return false;
    ids.add(c.id);
    const list = JSON.parse(c.payload)?.modules;
    if (!Array.isArray(list) || list.length > 128 ||
        !list.every(m => m && typeof m.id === "string" && (!("keybind" in m) || m.keybind === 0))) return false;
  }
  return true;
}

async function handle(req, env) {
  const path = new URL(req.url).pathname;
  const method = req.method;
  const ip = req.headers.get("CF-Connecting-IP") || "local";
  if (!(await env.LIMIT.limit({key:ip})).success) return problem(429);
  const shared = /^\/v1\/shared\/([a-f0-9]{32})$/.exec(path);
  if (shared && method === "GET") {
    const row = await env.DB.prepare(
      "SELECT j.value AS item FROM shares s JOIN profiles p ON p.owner=s.owner, json_each(p.body,'$.configs') j WHERE s.code=? AND json_extract(j.value,'$.id')=s.config_id"
    ).bind(shared[1]).first();
    if (!row) return problem(404);
    const {name,description,payload,module_count} = JSON.parse(row.item);
    return reply({name,description,payload,module_count});
  }
  const match = /^Bearer ([a-f0-9]{64})$/.exec(req.headers.get("Authorization") || "");
  if (!match) return problem(401);
  // The client derives a separate capability from its recovery seed.
  const owner = Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",encoder.encode(match[1]))),
    b => b.toString(16).padStart(2,"0")).join("");
  const query = (sql,...args) => env.DB.prepare(sql).bind(owner,...args).first();
  if (path === "/v1/profile" && method === "GET") {
    const row = await query("SELECT revision,body FROM profiles WHERE owner=?");
    return row ? reply({...row,hotkey_version:1}) : reply({error:404,hotkey_version:1},404);
  }
  const community = /^\/v1\/community\/(0|[1-9]\d{0,9})$/.exec(path);
  if (community && method === "GET") {
    if (!await query("SELECT 1 FROM profiles WHERE owner=?")) return problem(404);
    const page = Number(community[1]);
    if (page > 1000000) return problem(400);
    const {results} = await env.DB.prepare(`
      SELECT s.code, json_extract(j.value,'$.name') AS name,
             json_extract(j.value,'$.description') AS description
      FROM (SELECT rowid AS seq,code,owner,config_id FROM shares WHERE listed=1
            ORDER BY rowid DESC LIMIT 21 OFFSET ?) s
      JOIN profiles p ON p.owner=s.owner, json_each(p.body,'$.configs') j
      WHERE json_extract(j.value,'$.id')=s.config_id
      ORDER BY s.seq DESC
    `).bind(page * 20).all();
    return reply({entries:results});
  }
  const share = /^\/v1\/share\/([1-9]\d{0,9})$/.exec(path);
  if (share && method === "DELETE") {
    await query("DELETE FROM shares WHERE owner=? AND config_id=? RETURNING config_id",Number(share[1]));
    return reply({ok:true});
  }
  const tag = req.headers.get("If-Match");
  if (!/^"(0|[1-9]\d{0,8})"$/.test(tag)) return problem(428);
  const rev = Number(tag.slice(1,-1));
  if ((share || community) && method === "POST") {
    const id = Number((share || community)[1]);
    const result = await env.DB.prepare(
      "INSERT INTO shares(owner,config_id,code,listed) SELECT owner,?,?,? FROM profiles WHERE owner=? AND revision=? AND EXISTS (SELECT 1 FROM json_each(body,'$.configs') WHERE json_extract(value,'$.id')=?) ON CONFLICT(owner,config_id) DO UPDATE SET code=excluded.code,listed=excluded.listed RETURNING code"
    ).bind(id,crypto.randomUUID().replaceAll("-",""),community ? 1 : 0,owner,rev,id).first();
    return result ? reply(result) : problem(409);
  }
  if (path !== "/v1/profile" || method !== "PUT") return problem(404);
  if (!req.headers.has("Content-Length") || Number(req.headers.get("Content-Length")) > 524288)
    return problem(413);
  if (req.headers.get("Content-Type") !== "application/json") return problem(415);
  const body = await req.text();
  try { if (!valid(JSON.parse(body))) return problem(422); }
  catch { return problem(422); }
  if (!rev && !(await env.CREATE.limit({key:ip})).success) return problem(429);
  const result = rev
    ? await env.DB.prepare("UPDATE profiles SET body=?1,revision=revision+1,updated=unixepoch() WHERE owner=?2 AND revision=?3 AND (json_type(body,'$.keybinds') IS NULL OR json_type(?1,'$.keybinds')='object') RETURNING revision").bind(body,owner,rev).first()
    : await query("INSERT INTO profiles(owner,body) VALUES(?,?) ON CONFLICT DO NOTHING RETURNING revision",body);
  return result ? reply(result) : problem(409);
}

export default {
  async fetch(request,env) {
    try { return await handle(request,env); }
    catch { console.error(JSON.stringify({event:"sync_failed"})); return problem(503); }
  }
};
