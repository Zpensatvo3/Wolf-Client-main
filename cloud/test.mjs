import {DatabaseSync} from "node:sqlite";
import {readFileSync} from "node:fs";
import assert from "node:assert/strict";
import worker from "./worker.mjs";
const db = new DatabaseSync(":memory:");
db.exec(readFileSync("migrations/0001_profiles.sql","utf8"));
const limit = {limit: async () => ({success:true})};
const env = {LIMIT:limit,CREATE:limit,DB:{prepare:sql=>({bind:(...args)=>({
  first:async()=>db.prepare(sql).get(...args)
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
const keybinds={menu_key:45,modules:[{id:"example",keybind:65}]};
await call("PUT","profile",422,"a",2,{...profile,keybinds:{...keybinds,modules:[...keybinds.modules,...keybinds.modules]}});
await call("PUT","profile",200,"a",2,{...profile,keybinds});
await call("PUT","profile",409,"a",3,profile);
const privateLink=await call("POST","share/1",200,"a",3);
const shared=await call("GET","shared/"+privateLink.code,200,"");
assert.deepEqual(Object.keys(shared).sort(),["description","module_count","name","payload"]);
assert.deepEqual(JSON.parse((await call("GET","profile",200)).body).keybinds,keybinds);
db.close();
