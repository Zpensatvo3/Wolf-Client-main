import {DatabaseSync} from "node:sqlite";
import {readFileSync} from "node:fs";
import assert from "node:assert/strict";
import worker from "./worker.mjs";
const db = new DatabaseSync(":memory:");
db.exec(readFileSync("migrations/0001_profiles.sql","utf8"));
db.exec(readFileSync("migrations/0002_community.sql","utf8"));
const limit = {limit: async () => ({success:true})};
const env = {LIMIT:limit,CREATE:limit,DB:{prepare:sql=>({bind:(...args)=>({
  first:async()=>db.prepare(sql).get(...args),
  all:async()=>({results:db.prepare(sql).all(...args)})
})})}};
const c = {id:1,name:"test",description:"",created_at:"",updated_at:"",author_name:"private",
           module_count:0,payload:'{"modules":[]}'};
const profile = {friends:["secret"],configs:[c]};
async function call(method,path,status,account="a",rev=0,doc=profile) {
  const body = method==="PUT"?JSON.stringify(doc):undefined;
  const headers = {"If-Match":'"'+rev+'"',"Content-Type":"application/json"};
  if(body) headers["Content-Length"]=String(Buffer.byteLength(body));
  if(account) headers.Authorization="Bearer "+account.repeat(64);
  const response = await worker.fetch(new Request("https://test/v1/"+path,{headers,method,body}),env);
  assert.equal(response.status,status,method+" "+path);
  return response.json();
}
await call("GET","profile",401,"");
await call("PUT","profile",422,"a",0,{...profile,keybinds:[]});
await call("PUT","profile",200);
await call("PUT","profile",409);
await call("GET","profile",404,"b");
await call("PUT","profile",409,"b",1);
assert.deepEqual(JSON.parse((await call("GET","profile",200)).body),profile);
await call("POST","share/1",409,"b",1);
const {code}=await call("POST","share/1",200,"a",1);
await call("DELETE","share/1",200,"b");
const result=await call("GET","shared/"+code,200,"");
assert.deepEqual(Object.keys(result).sort(),["description","module_count","name","payload"]);
await call("DELETE","share/1",200);
await call("GET","shared/"+code,404,"");
const link=await call("POST","share/1",200,"a",1);
await call("PUT","profile",200,"a",1,{...profile,configs:[]});
await call("GET","shared/"+link.code,404,"");
assert.equal((await call("GET","profile",200)).hotkey_version,1);
const keybinds={menu_key:45,modules:[{id:"example",keybind:65},{id:"mouse",keybind:5,hotkeys:[517,2054]}]};
for (const hotkeys of [[1],[65,65],[65,8192],[65,1537],[65,45],[65,1,2,4,5]]) {
  await call("PUT","profile",422,"a",2,{...profile,keybinds:{menu_key:45,modules:[{id:"example",keybind:65,hotkeys}]}});
}
await call("PUT","profile",422,"a",2,{...profile,keybinds:{...keybinds,modules:[...keybinds.modules,...keybinds.modules]}});
await call("PUT","profile",200,"a",2,{...profile,keybinds});
await call("PUT","profile",409,"a",3,profile);
const privateLink=await call("POST","share/1",200,"a",3);
const shared=await call("GET","shared/"+privateLink.code,200,"");
assert.deepEqual(Object.keys(shared).sort(),["description","module_count","name","payload"]);
assert.deepEqual(JSON.parse((await call("GET","profile",200)).body).keybinds,keybinds);
await call("GET","community/0",401,"");
await call("PUT","profile",200,"b",0,{friends:[],configs:[]});
const pool = async () => (await call("GET","community/0",200,"b")).entries;
assert.deepEqual(await pool(),[]);
await call("POST","community/1",409,"b",1);
await call("POST","community/1",409,"a",2);
const listed = await call("POST","community/1",200,"a",3);
assert.deepEqual(await pool(),[{code:listed.code,name:c.name,description:c.description}]);
await call("GET","shared/"+listed.code,200,"b");
await call("DELETE","share/1",200,"b");
assert.equal((await pool()).length,1);
await call("POST","share/1",200,"a",3);
assert.deepEqual(await pool(),[]);
await call("GET","shared/"+listed.code,404,"");
await call("POST","community/1",200,"a",3);
await call("DELETE","share/1",200,"a");
assert.deepEqual(await pool(),[]);
await call("POST","community/1",200,"a",3);
await call("PUT","profile",200,"a",3,{...profile,keybinds,configs:[{...c,name:"edited"}]});
assert.deepEqual(await pool(),[]);
await call("GET","community/0",404,"c");
const configs=Array.from({length:22},(_,i)=>({...c,id:i+1,name:"config "+i}));
await call("PUT","profile",200,"a",4,{...profile,keybinds,configs});
for (const item of configs) await call("POST","community/"+item.id,200,"a",5);
const firstPage=await pool();
assert.equal(firstPage.length,21);
const lastPage=(await call("GET","community/1",200,"b")).entries;
assert.equal(lastPage.length,2);
assert.equal(lastPage[0].code,firstPage[20].code);
assert.equal(new Set([...firstPage,...lastPage].map(row=>row.code)).size,22);
db.close();
