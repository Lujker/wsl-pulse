// The fixture redirects HKCU to a volatile key before enabling the MCP endpoint.
const {spawnSync}=require('node:child_process')
const assert=require('node:assert/strict')
const rpc=(method,id,params)=>({jsonrpc:'2.0',method,id,params})
const requests=[
 rpc('initialize',1,{protocolVersion:'2025-11-25',capabilities:{},clientInfo:{name:'Pulse-Test',version:'1'}}),
 rpc('notifications/initialized'),rpc('tools/list',2),
 rpc('tools/call',3,{name:'pulse_summary',arguments:{}}),
 rpc('tools/call',4,{name:'invalid',arguments:{}}),rpc('ping',5)
]
const child=spawnSync('build/widget.exe',['--test-stdio'],{input:requests.map(j=>JSON.stringify(j)+'\n').join(''),encoding:'utf8',timeout:15000})
assert.equal(child.status,0,child.stderr)
const res=child.stdout.trim().split('\n').map(line=>JSON.parse(line))
assert.deepEqual(res.map(j=>j.id),[1,2,3,4,5])
assert.equal(res[0].result.protocolVersion,'2025-11-25')
assert.equal(res[1].result.tools.length,4)
const summary=JSON.parse(res[2].result.content[0].text)
assert.ok(summary.revision&&summary.profiles.length===6)
assert.deepEqual(summary.profiles.map(p=>p.preset),['Original','Work','Development','Gaming','Eco','Night'])
assert.equal(summary.profiles[3].index,3)
assert.equal(res[3].result.isError,true)
assert.deepEqual(res[4].result,{})
console.log('MCP stdio transport passed')
