// Archived standalone HTML renderer for the pre-Studio regression suites only.
// The desktop application embeds Studio and does not ship these screens.
module.exports=async page=>{
 const fs=require('node:fs'),path=require('node:path')
 const source=fs.readFileSync(path.resolve(__dirname,'../src/dashboard.html'),'utf8')
 const [views,handlers]=fs.readFileSync(path.join(__dirname,'legacy-views.txt'),'utf8').replaceAll('\r','').split('// ORDER COMMANDS\n')
 const html=source.replace(/function automations\(\)\{[\s\S]+?\n\}\nfunction testRule/,()=>views+'function testRule')
  .replace(" if(k==='unitEdit')",()=>handlers+" if(k==='unitEdit')")
  .replace('function configure(c){','function configure(c){\n acceptOrder(c.rules)')
 await page.route('**/dashboard.html',route=>route.fulfill({contentType:'text/html',body:html}))
}
