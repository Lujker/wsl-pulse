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
assert.equal(res[1].result.tools.length,8)
assert.equal(res[1].result.tools.at(-4).name,'pulse_propose_workflow')
const summary=JSON.parse(res[2].result.content[0].text)
assert.ok(summary.revision&&summary.profiles.length===6)
assert.deepEqual(summary.profiles.map(p=>p.preset),['Original','Work','Development','Gaming','Eco','Night'])
assert.equal(summary.profiles[3].index,3)
assert.equal(res[3].result.isError,true)
assert.deepEqual(res[4].result,{})
// Replay the documented branch through the isolated stdio fixture.
const example=JSON.parse(require('node:fs').readFileSync('docs/guides/access.md','utf8').split('```json')[1].split('```')[0])
example.revision=summary.revision
const submit=rpc('tools/call',6,{name:'pulse_propose_workflow',arguments:example})
const roundTrip=spawnSync('build/widget.exe',['--test-stdio'],{input:[...requests.slice(0,2),submit,submit,requests[3]].map(j=>JSON.stringify(j)+'\n').join(''),encoding:'utf8',timeout:15000})
assert.equal(roundTrip.status,0,roundTrip.stderr)
const [,proposal,repeat,after]=roundTrip.stdout.trim().split('\n').map(line=>JSON.parse(line).result)
const draft=JSON.parse(proposal.content[0].text)
assert.ok(draft.queued&&!draft.applied)
assert.equal(repeat.isError,true)
const state=JSON.parse(after.content[0].text)
assert.equal(state.draftPending,true)
assert.equal(state.revision,summary.revision)
assert.deepEqual(state.rules,summary.rules)
const advanced={...example,requestId:'typed-1',steps:[
 {kind:'probe',name:'CPU',sensor:'cpu',out:'load',okTo:1},
 {kind:'compare',name:'High',arg:'load',value:60,op:'ge',out:'high',okTo:2},
 {kind:'branch',name:'Route',arg:'high',okTo:3,failTo:4},
 {kind:'note',name:'CPU {load}%',format:true,okTo:-1},
 {kind:'log',name:'CPU {load}%',format:true,okTo:-1}
]}
const attempt=(arg,name='pulse_propose_workflow')=>{
 const input=[...requests.slice(0,2),rpc('tools/call',7,{name,arguments:arg})].map(j=>JSON.stringify(j)+'\n').join('')
 const result=spawnSync('build/widget.exe',['--test-stdio'],{input,encoding:'utf8',timeout:15000})
 assert.equal(result.status,0,result.stderr)
 return JSON.parse(result.stdout.trim().split('\n').at(-1)).result
}
assert.equal(JSON.parse(attempt(advanced).content[0].text).queued,true)
assert.equal(summary.canvas.manualTrigger,7)
assert.equal(summary.canvas.contextStartsWorkflow,false)
const manual={...advanced,trigger:'manual',folders:['AI','Services'],canvasHost:'Demo'}
assert.equal(JSON.parse(attempt(manual).content[0].text).queued,true)
assert.equal(attempt({...manual,folders:['a/b']}).isError,true)
const wrap=steps=>[{kind:'sub',name:'Group',okTo:-1,parts:[{name:'Private name',startAt:0,steps}]}]
const nested={...manual,steps:wrap(wrap(manual.steps))}
const checked=JSON.parse(attempt(nested,'pulse_check_workflow').content[0].text)
assert.equal(checked.valid,true);assert.equal(checked.queued,false)
assert.equal(checked.steps[0].parts[0].steps[0].parts[0].steps.length,5)
assert.ok(!JSON.stringify(checked).includes('Private name'))
assert.equal(JSON.parse(attempt(nested).content[0].text).queued,true)
assert.equal(attempt({...manual,steps:wrap(wrap(wrap(nested.steps)))}).isError,true)
assert.equal(attempt({...manual,folders:['a','b','c','d','e']}).isError,true)
advanced.steps[2].arg='load'
assert.equal(attempt(advanced).isError,true)
console.log('MCP stdio, disabled proposal, typed branch and invalid input rejection passed')
