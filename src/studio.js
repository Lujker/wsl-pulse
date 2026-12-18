// Free canvas. The shadow tree stays alive across dashboard refreshes and page changes.
function createPulseStudio(host,io){
 const shadow=host.attachShadow({mode:'open'});
 shadow.innerHTML=`<div id="pulse-studio"  aria-label="WSL Pulse · Свободный холст">
 <section class="editor">
 <div class="tools">
  <button data-a="add" title="Библиотека компонентов · A"><i data-lucide="blocks"></i> Библиотека</button>
  <button data-a="group" title="Ctrl+G · объединить выбранные блоки или создать группу"><i data-lucide="group"></i> Группа</button>
  <button data-a="undo" aria-label="Отменить" title="Отменить · Ctrl+Z" disabled><i data-lucide="undo-2"></i></button>
  <button data-a="redo" aria-label="Повторить" title="Повторить · Ctrl+Y" disabled><i data-lucide="redo-2"></i></button>
  <span class="spacer"></span>
  <button class="accent" data-a="run"><i data-lucide="play"></i> Проверить</button>
  <button data-a="stop" hidden aria-label="Остановить просмотр"><i data-lucide="square"></i></button>
  <button data-a="panel" aria-expanded="true" aria-controls="pulse-inspector"><i data-lucide="panel-right"></i><span>Свойства</span></button>
 </div>
 <div class="work">
  <div class="space">
   <div class="view" role="group" aria-label="Холст. Перемещайте блоки за заголовок, соединяйте точки справа и слева. Стрелки сдвигают выбранный блок.">
    <div class="stage"></div>
   </div>
   <div class="bar">
    <button data-a="out" aria-label="Уменьшить"><i data-lucide="minus"></i></button>
    <output>100%</output>
    <button data-a="in" aria-label="Увеличить"><i data-lucide="plus"></i></button>
    <button data-a="fit" aria-label="Показать всю доску" title="Вместить все блоки"><i data-lucide="scan"></i></button>
    <span class="spacer"></span><span class="stats"></span>
   </div>
  </div>
  <aside id="pulse-inspector" aria-label="Параметры блока"></aside>
 </div>
 <div class="commit"><div class="changes"></div><span class="spacer"></span><button data-a="revert">Откатить</button><button data-a="apply">Применить</button></div>
 <footer aria-live="polite"></footer>
 </section>
</div>
<style>
#pulse-studio{container-type:inline-size;color-scheme:dark;background:#202023;color:#f0f1f3;border:1px solid #424346;border-radius:10px;font:13px/1.35 "Segoe UI",system-ui,sans-serif;--mut:#b8bdc7;--cyan:#68d6ff;--edge:#3b3d42;--grid:22px;--wire:2.4px}
#pulse-studio *{box-sizing:border-box;min-width:0}
#pulse-studio [hidden]{display:none!important}
#pulse-studio :is(header,.tools,button,.bar,.heading,.summary,.tag,footer,.row){display:flex;align-items:center;gap:8px}
#pulse-studio header{padding:10px 14px;flex-wrap:wrap}
#pulse-studio b,#pulse-studio h2{font-weight:600;margin:0}
#pulse-studio .divider{height:16px;width:1px;background:#4b4c51;margin:0 6px}
#pulse-studio small{color:var(--mut);font-size:12px}
#pulse-studio header small{font-size:11px;border:1px solid #45474b;padding:2px 6px;border-radius:4px}
#pulse-studio :is(.tools,.bar){flex-wrap:wrap;gap:4px;background:#272729;padding:6px 10px;border-block:1px solid var(--edge)}
#pulse-studio .spacer{flex:1}
#pulse-studio :is(button,input,select){color:inherit;font:inherit;border:1px solid transparent;background:transparent;min-height:32px;padding:5px 8px;border-radius:5px}
#pulse-studio button{cursor:pointer;justify-content:center;text-align:left}
#pulse-studio button:disabled{opacity:.34;cursor:default}
#pulse-studio button:enabled:hover{background:#393b3e}
#pulse-studio svg{flex:none}
#pulse-studio .tools button:first-child{background:#323337;border-color:#494a4d}
#pulse-studio .tools .accent,#pulse-studio .tools button[aria-expanded=true]{color:var(--cyan);background:#253840;border-color:#39525b}
#pulse-studio .work{display:flex;align-items:stretch}
#pulse-studio .space{flex:1;display:flex;flex-direction:column}
#pulse-studio .view{position:relative;overflow:hidden;isolation:isolate;flex:1;min-height:260px;touch-action:none;user-select:none;cursor:grab;background-color:#1b1c1e;background-image:radial-gradient(circle,#414247 1px,transparent 1.15px);background-size:var(--grid) var(--grid)}
#pulse-studio .edgeLabel{position:absolute;transform:translate(-50%,-50%);z-index:8;min-height:25px;padding:3px 7px;font-size:12px;border:1px solid var(--ink);border-radius:6px;white-space:nowrap;color:var(--ink);background:#22262a;box-shadow:0 2px 6px #0005}
#pulse-studio .edgeLabel.current{color:#172126;background:var(--cyan);border-color:var(--cyan)}
#pulse-studio .edgeLabel.current:hover{color:var(--cyan)}
#pulse-studio .edgeLabel:before{content:"";border-block:4px solid transparent;border-left:5px solid currentColor}
#pulse-studio .cables.cross{z-index:6}
#pulse-studio .heading .insert{font-size:12px;padding:4px 8px;white-space:nowrap;color:var(--c)}
#pulse-studio .heading .insert svg{width:13px}
#pulse-studio .tagline{padding:10px 0;color:#b6dde7;font-size:12px;line-height:1.55;border-top:1px solid var(--edge)}
#pulse-studio aside .target{font-size:14px;display:grid;grid-template-columns:16px 1fr;gap:7px;align-items:center}
#pulse-studio .target small{grid-column:2}
#pulse-studio aside .pair{display:flex;align-items:center;gap:6px;flex-wrap:wrap}
#pulse-studio .pair button{font-size:12px;border:1px solid #494b51;flex:1}
#pulse-studio .pair button[aria-pressed=true]{border-color:#5acbf9;color:var(--cyan);background:#293b44}
#pulse-studio .heading .move b{font-size:13px}
#pulse-studio .node .port{z-index:9}
#pulse-studio .port:focus-visible{outline:2px solid var(--cyan)}
#pulse-studio .port.incoming:before{box-shadow:0 0 0 3px #68d6ff4a}
#pulse-studio .expanded.off>.heading{text-decoration:line-through}
#pulse-studio aside .connected{gap:0}
#pulse-studio aside .connected button{min-height:25px}
#pulse-studio aside{row-gap:11px}
#pulse-studio .stage{position:absolute;left:0;top:0;width:1px;height:1px;transform-origin:0 0}
#pulse-studio .bar{border-bottom:0;padding:4px 8px;background:#242527;color:#c5cad3;font-size:12px}
#pulse-studio output{font-variant-numeric:tabular-nums;min-width:40px;text-align:center}
#pulse-studio .node{position:absolute;background:#2c2d31;box-shadow:0 4px 12px #0005,inset 0 0 0 1px #505258;border-radius:9px;color:#f4f4f6;--tint:color-mix(in srgb,var(--c) 16%,#26282c)}
#pulse-studio .node.expanded{background:#242629;box-shadow:inset 0 0 0 1px color-mix(in srgb,var(--c) 54%,#36383e),0 6px 14px #0003}
#pulse-studio .node.chosen{box-shadow:0 0 0 2px var(--cyan),0 0 16px #59ccff21}
#pulse-studio .node.running{box-shadow:0 0 0 2px #73e5b3,0 0 20px #4fc79635}
#pulse-studio .heading{height:38px;border-radius:9px 9px 0 0;background:var(--tint);gap:0;position:relative;z-index:2}
#pulse-studio .heading button{height:100%;padding:0 9px;color:var(--c)}
#pulse-studio .heading .move{flex:1;cursor:grab;justify-content:flex-start;gap:7px;touch-action:none}
#pulse-studio .move b{white-space:nowrap;overflow:hidden;text-overflow:ellipsis;font-size:14px;color:#fafafa}
#pulse-studio .heading .fold{padding:0 6px;width:29px}
#pulse-studio .heading .badge{margin-right:12px;font-size:12px;color:var(--c)}
#pulse-studio .summary{width:100%;height:calc(100% - 38px);padding:4px 16px;flex-direction:column;justify-content:center;align-items:flex-start;gap:3px;cursor:grab;touch-action:none}
#pulse-studio .summary span{white-space:nowrap;max-width:100%;overflow:hidden;text-overflow:ellipsis}
#pulse-studio .summary .minor{color:var(--mut);font-size:12px}
#pulse-studio .node.off>.summary{text-decoration:line-through;color:var(--mut)}
#pulse-studio .node.child .heading{height:35px}
#pulse-studio .node.child .summary{height:calc(100% - 35px);font-size:13px;padding:3px 12px}
#pulse-studio .child .move b{font-size:13px}
#pulse-studio .port{position:absolute;border-radius:50%;width:30px;height:30px;min-height:0;padding:0;z-index:5;transform:translate(-50%,-50%);cursor:crosshair;touch-action:none}
#pulse-studio .port:before{content:"";width:13px;height:13px;box-sizing:border-box;border-radius:50%;background:#212326;border:2px solid var(--pin);box-shadow:0 0 0 2px #212326}
#pulse-studio .port.wired:before{background:var(--pin)}
#pulse-studio .port:hover:before,#pulse-studio .port.mark:before,#pulse-studio .port.snap:before{transform:scale(1.3);background:#fff;box-shadow:0 0 9px var(--pin)}
#pulse-studio .port.available:before{box-shadow:0 0 0 4px #72e6bb48;border-color:#88ffce}
#pulse-studio .port:enabled:hover{background:transparent}
#pulse-studio .cables{width:1px;height:1px;overflow:visible;pointer-events:none;position:absolute;top:0;left:0}
#pulse-studio .cord{stroke-width:var(--wire);fill:none}
#pulse-studio .hit{stroke:transparent;stroke-width:17;fill:none;cursor:pointer;pointer-events:stroke}
#pulse-studio .hit:hover+.cord,#pulse-studio .cord.trace{stroke:#edf9ff;stroke-width:3.5px}
#pulse-studio .cord.flow{stroke-dasharray:7 7;stroke:#77efbd;animation:pulsedash .55s linear infinite}
@keyframes pulsedash{to{stroke-dashoffset:-28}}
@media(prefers-reduced-motion:reduce){#pulse-studio .cord.flow{animation:none}}
#pulse-studio .dragging,#pulse-studio .dragging *{cursor:grabbing!important}
#pulse-studio aside{flex:0 0 224px;display:flex;flex-direction:column;gap:14px;background:#252628;border-left:1px solid var(--edge);padding:15px;overflow-wrap:anywhere}
#pulse-studio aside h2{font-size:17px;margin-top:5px}
#pulse-studio .tag{font-size:12px;color:var(--cyan)}
#pulse-studio aside label{display:grid;gap:5px;color:#cbd0d9;font-size:12px}
#pulse-studio aside :is(select,input:not([type=checkbox])){width:100%;font-size:13px;background:#303135;border-color:#4a4b50;color:white}
#pulse-studio aside .row{justify-content:space-between;font-size:13px}
#pulse-studio input[type=checkbox]{appearance:auto;width:17px;height:17px;min-height:0;accent-color:var(--cyan)}
#pulse-studio .rule{height:1px;background:var(--edge)}
#pulse-studio .danger{color:#ffaeac;font-size:12px;align-self:start;padding-left:2px}
#pulse-studio .choice{justify-content:start;padding:9px;background:#303135;border:1px solid #45464c}
#pulse-studio .choice svg{color:var(--cyan)}
#pulse-studio .connected{display:grid;gap:4px}
#pulse-studio .connected button{justify-content:start;text-align:left;font-size:12px;overflow-wrap:anywhere;padding-left:0}
#pulse-studio .connected button svg{color:var(--cyan)}
#pulse-studio footer{padding:10px 14px;min-height:39px;border-top:1px solid var(--edge);color:var(--mut);font-size:12px;overflow-wrap:anywhere}
#pulse-studio footer svg{color:var(--cyan)}
@container(max-width:660px){
 #pulse-studio .work{flex-direction:column}
 #pulse-studio aside{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(158px,100%),1fr));align-items:start;gap:10px;flex-basis:auto;border-left:0;border-top:1px solid var(--edge)}
 #pulse-studio .rule{display:none}
 #pulse-studio .view{min-height:486px}
}
@container(max-width:490px){
 #pulse-studio .tools button span{display:none}
 #pulse-studio .tools{padding:5px;gap:1px}
 #pulse-studio .tools button{padding:5px 6px}
 #pulse-studio .stats{display:none}
 #pulse-studio .view{min-height:566px}
 #pulse-studio header{gap:5px;padding:9px}
}
@media(pointer:coarse){
 #pulse-studio :is(.tools,.bar,aside) button{min-height:44px;min-width:44px}
 #pulse-studio aside :is(select,input:not([type=checkbox])){font-size:16px}
 #pulse-studio .port{width:44px;height:44px}
}
#pulse-studio aside{flex-basis:254px;padding:14px;gap:11px}
#pulse-studio .mode{display:flex;padding:3px;background:#1f2022;border-radius:6px;gap:3px}
#pulse-studio .mode button{flex:1;min-height:28px;padding:3px 4px;font-size:12px}
#pulse-studio .mode [aria-pressed=true]{color:var(--cyan);background:#30404a}
#pulse-studio .duo{display:grid;grid-template-columns:1fr 1fr;gap:9px}
#pulse-studio .duo label{align-content:end}
#pulse-studio .proof{padding:10px 11px;background:#243631;border:1px solid #33564c;display:grid;gap:5px;border-radius:7px;line-height:1.45;font-size:12px;color:#c3e6dc}
#pulse-studio .proof.bad{background:#402b2e;border-color:#734148;color:#ffc1bf}
#pulse-studio .proof .tag{font-weight:600;color:inherit}
#pulse-studio .proof small{color:inherit}
#pulse-studio .palette{display:grid;grid-template-columns:1fr 1fr;gap:6px;align-content:start}
#pulse-studio .palette button{display:flex;align-items:flex-start;justify-content:center;flex-direction:column;gap:4px;padding:7px 8px;min-height:57px;background:#2e3034;border:1px solid #424549;font-size:12px}
#pulse-studio .palette button:enabled:hover{border-color:var(--cyan)}
#pulse-studio .palette svg{color:var(--col)}
#pulse-studio .palette small{grid-column:1/-1}
#pulse-studio .choice.tint{color:var(--cyan);background:#253a44;border-color:#365969;justify-content:center}
#pulse-studio .pinpoint{position:absolute;top:-6px;left:-5px;width:13px;height:13px;border:2px solid #242529;border-radius:50%;background:#ff7269;z-index:3;pointer-events:none}
#pulse-studio .node.failed{box-shadow:0 0 0 2px #ff8e88}
#pulse-studio .node.pending{box-shadow:0 0 0 2px #edba79}
#pulse-studio .node.passed:not(.chosen){box-shadow:0 0 0 1px #6bceae}
#pulse-studio .outcome{position:absolute;top:-9px;right:9px;color:#90f4c9;background:#213e34;border:1px solid #457462;padding:2px 6px;border-radius:5px;font-size:11px;z-index:3;pointer-events:none}
#pulse-studio .failed>.outcome{background:#492b30;border-color:#904448;color:#ffaba5}
#pulse-studio .mark{display:flex;align-items:center;gap:7px;color:var(--mut);font-size:12px}
#pulse-studio .mark i{height:7px;width:7px;border-radius:50%;background:#6bdcad}
#pulse-studio .mark.failure i{background:#ff8e88}
#pulse-studio .result{display:grid;gap:5px;border-top:1px solid var(--edge);padding-top:9px}
#pulse-studio .result:empty{display:none}
#pulse-studio .prop{align-self:start;display:grid;grid-template-columns:minmax(0,1fr);width:100%;min-width:0;gap:8px}
#pulse-studio .three{grid-template-columns:repeat(3,minmax(0,1fr));gap:5px}
#pulse-studio .three label{font-size:11px}
#pulse-studio .three input{padding:4px}
#pulse-studio aside .intro{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:4px}
#pulse-studio .intro h2{margin:0}
#pulse-studio aside .prop .proof{padding:8px 10px}
#pulse-studio .result{padding-top:0;border-top:0}
#pulse-studio .prop .row{font-size:12px}
#pulse-studio .prop .choice{padding:6px 9px}
#pulse-studio .helper{font-size:12px;line-height:1.5;color:var(--mut)}
#pulse-studio aside input[data-find]{border-color:#5a9eb8}
@container(max-width:660px){
 #pulse-studio aside{flex-basis:auto;display:grid;grid-template-columns:repeat(auto-fit,minmax(min(195px,100%),1fr))}
 #pulse-studio aside .intro,#pulse-studio .mode,#pulse-studio .palette{grid-column:1/-1}
 #pulse-studio .palette{grid-template-columns:repeat(auto-fit,minmax(min(115px,100%),1fr))}
}
#pulse-studio .commit{display:flex;align-items:center;gap:7px;flex-wrap:wrap;padding:8px 12px;border-top:1px solid var(--edge);background:#26272a}
#pulse-studio .changes{font-size:12px;color:var(--mut)}
#pulse-studio .changes.changed{color:#ffd28a}
#pulse-studio .commit button{border:1px solid #48494c;padding-inline:14px}
#pulse-studio button[data-a=apply]{background:#73d8ff;color:#12272e;font-weight:600}
#pulse-studio button[data-a=apply]:enabled:hover{background:#a4e7ff}
#pulse-studio .node.chosen{box-shadow:0 0 0 2px var(--cyan),0 0 14px #59ccff31}
#pulse-studio .node.child .fold{min-width:24px;padding:2px;width:24px}
#pulse-studio .node.child .heading .move{gap:5px;padding:0 8px}
#pulse-studio .node.child .heading .move b{font-size:13px}
#pulse-studio .node .join{position:absolute;display:flex;gap:0;align-items:center;left:50%;bottom:-17px;transform:translateX(-50%);background:#22262a;border:1px solid #5d686f;border-radius:6px;padding:2px;box-shadow:0 3px 8px #0005;z-index:10}
#pulse-studio .join button{font-size:12px;padding:3px 9px;min-height:25px;color:#cdd5dc}
#pulse-studio .join [aria-pressed=true],#pulse-studio .gate [aria-pressed=true]{background:#67d2fc;color:#10242e;font-weight:600}
#pulse-studio .gate{display:grid;grid-template-columns:1fr 1fr;gap:5px}
#pulse-studio .gate button{border:1px solid #4d555b;font-size:12px;padding:6px 3px}
#pulse-studio .linked{display:grid;gap:8px;border-block:1px solid #414449;padding-block:12px}
#pulse-studio .example{font-size:12px;line-height:1.55;color:#cee4ee;background:#26363e;padding:10px;border-radius:7px}
#pulse-studio .sample{color:#f2c786;font-size:11px;letter-spacing:.3px}
#pulse-studio .toggleMap{display:flex;align-items:center;justify-content:space-between;gap:5px;background:#303234;padding:7px;border-radius:5px}
#pulse-studio .toggleMap button{min-height:26px;font-size:12px;border:1px solid #536167;background:#25272b;padding:3px 6px}
#pulse-studio .sign{font-size:13px;display:grid;gap:8px;border-block:1px solid var(--edge);padding-block:12px}
#pulse-studio .marquee{position:absolute;background:#62caff22;border:1px solid #62caff;pointer-events:none;z-index:18}
#pulse-studio .tools{gap:3px}
#pulse-studio .sub{color:#a7e8ce;font-size:12px}
#pulse-studio .off .sub{color:var(--mut)}
#pulse-studio .tools button{padding-inline:7px}
#pulse-studio .node[data-node="10"] .heading{background:#2b4842}
#pulse-studio .tools [data-a=group]{color:#cebcff}
#pulse-studio .stats{white-space:pre}
#pulse-studio aside .list{display:grid;gap:6px}
#pulse-studio aside .list button{justify-content:flex-start;background:#303135;padding:6px 7px;font-size:12px;min-height:27px}
#pulse-studio .keys{font-size:12px;color:#bcc7d4;line-height:1.7}
@container(max-width:660px){#pulse-studio .linked{grid-column:1/-1;grid-template-columns:repeat(auto-fit,minmax(min(180px,100%),1fr));align-items:center}}
#pulse-studio nav{display:flex;align-items:center;gap:4px;padding:0 10px 6px;flex-wrap:wrap}
#pulse-studio nav button{gap:7px;position:relative;color:#c6c8cf}
#pulse-studio nav [aria-pressed=true]{background:#313438;color:var(--cyan)}
#pulse-studio nav [aria-pressed=true]:after{content:"";position:absolute;bottom:0;left:25%;right:25%;height:2px;background:var(--cyan)}
#pulse-studio .directory{border-top:1px solid var(--edge);background:#222325;padding:14px;min-height:564px;border-radius:0 0 10px 10px}
#pulse-studio .directory header{padding:0 0 12px}
#pulse-studio .directory .topline,#pulse-studio .libtop,#pulse-studio .dirs,#pulse-studio .pages,#pulse-studio .lineup{display:flex;gap:6px;align-items:center;flex-wrap:wrap}
#pulse-studio .directory .topline{margin:8px 0 12px}
#pulse-studio .directory h2{font-size:17px}
#pulse-studio .directory .topline :is(input,select){background:#2c2d31;border-color:#494c54;flex:1}
#pulse-studio .directory header button,#pulse-studio .directory .dirAdd{color:var(--cyan);background:#273840}
#pulse-studio .dirGrid{display:grid;grid-template-columns: minmax(0,2fr) minmax(0,1.3fr) minmax(0,1fr) 118px;align-items:center;gap:12px;padding:8px 10px;border-bottom:1px solid #393a3d;overflow-wrap:anywhere}
#pulse-studio .dirGrid:nth-child(odd){background:#28292c}
#pulse-studio .dirGrid.labels{color:var(--mut);font-size:12px;background:#303135}
#pulse-studio .dirGrid .lineup{flex-wrap:nowrap;gap:10px}
#pulse-studio .dirGrid .lineup svg{color:#8fbbd6}
#pulse-studio .dirGrid .lineup span{display:grid;gap:2px}
#pulse-studio .dirGrid .dirAdd{font-size:12px;padding:4px}
#pulse-studio .dirGrid .dirAdd:hover{background:#37464d}
#pulse-studio .pages{justify-content:space-between;font-size:12px;color:var(--mut)}
#pulse-studio .pages button{min-height:28px;padding:3px 6px}
#pulse-studio .dirFoot{color:var(--mut);font-size:12px;padding:12px 0}
#pulse-studio .shortcuts{position:absolute;bottom:18px;left:19px;right:19px;display:grid;gap:8px}
#pulse-studio .shortcuts button{background:#303338;border:1px solid #494d53;text-align:left;justify-content:start;padding:9px 10px;gap:10px;min-height:54px}
#pulse-studio .shortcuts button:hover{border-color:var(--cyan);background:#343e45}
#pulse-studio .shortcuts svg{color:var(--cyan);width:18px;height:18px}
#pulse-studio .shortcuts svg:last-child{margin-left:auto;color:#b8c2ca;width:15px}
#pulse-studio .shortcuts button{justify-content:flex-start}
#pulse-studio .shortcuts button span,#pulse-studio .items .copy{flex:1}
#pulse-studio .shortcuts button>svg:last-child,#pulse-studio .items button>svg:last-child{margin-left:auto}
#pulse-studio .emptyStep{position:absolute;inset:50px 13px 15px;display:grid;place-items:center}
#pulse-studio .emptyStep button{width:100%;height:100%;border:1px dashed #52575d;color:#aac7d3;font-size:12px}
#pulse-studio .smallFields{display:grid;gap:8px;margin-top:8px}
#pulse-studio .badgeRun{font-size:11px;color:#cdbbff;padding-right:3px}
#pulse-studio .shortcuts span{display:grid;gap:2px}
#pulse-studio .shortcuts small{font-size:12px}
#pulse-studio .shortcuts .fixed{display:flex;gap:6px;align-items:center;color:#b4bbc3;font-size:11px}
#pulse-studio .shortcuts .fixed svg{margin:0;width:12px;height:12px}
#pulse-studio .facts{position:absolute;top:48px;left:24px;color:#b7c8d1;font-size:12px;line-height:1.55}
#pulse-studio .node .facts b{color:#89dbbd;font-size:12px}
#pulse-studio .node .fold{width:27px}
#pulse-studio .node.child .summary{padding-left:15px;padding-right:15px}
#pulse-studio .node .insert{padding-inline:6px}
#pulse-studio .heading .move b{font-size:14px}
#pulse-studio .node .summary .minor{font-size:12px}
#pulse-studio .tools [data-a=add][aria-pressed=true],#pulse-studio .dirs button[aria-pressed=true]{color:var(--cyan);background:#263c46;border:1px solid #385764}
#pulse-studio aside{flex-basis:272px;padding:13px;gap:10px}
#pulse-studio aside.library{display:flex;flex-direction:column;gap:9px}
#pulse-studio .libtop b{font-size:15px}
#pulse-studio .libtop button{padding:3px;min-height:27px}
#pulse-studio .dirs{gap:4px}
#pulse-studio .dirs button{font-size:12px;background:#303235;padding:4px 7px;min-height:27px}
#pulse-studio .items{display:grid;grid-template-columns:1fr;gap:4px}
#pulse-studio .items button{background:#2d2f32;justify-content:flex-start;padding:7px 8px;gap:9px;min-height:40px;cursor:grab}
#pulse-studio .items button:hover{background:#353940;border-color:#555e68}
#pulse-studio .items .symbol{display:grid;place-items:center;flex:0 0 26px;height:26px;border-radius:6px;background:color-mix(in srgb,var(--ink) 12%,#242527);color:var(--ink)}
#pulse-studio .items button>svg{margin-left:auto;color:#9da1a7;width:14px}
#pulse-studio .items .copy{display:grid;gap:1px;line-height:1.3}
#pulse-studio .items .copy small{font-size:11.5px}
#pulse-studio .view .node.accept{box-shadow:0 0 0 2px #81ebbe,0 0 22px #81ebbe33}
#pulse-studio .view.drop{box-shadow:inset 0 0 0 2px #81ebbe}
#pulse-studio .dropHint{position:absolute;width:136px;padding:10px;border:1px dashed #7ee9bc;border-radius:7px;background:#1f3935;color:#9cf4cc;pointer-events:none;z-index:60;font-size:12px}
#pulse-studio .summary .live{color:#8bddc5;font-size:12px}
#pulse-studio .deploy{display:grid;gap:8px;border-block:1px solid #444649;padding:11px 0}
#pulse-studio .groupNote{color:#b4c1cc;font-size:12px;line-height:1.45}
#pulse-studio .library details{font-size:12px}
#pulse-studio .library details summary,#pulse-studio aside summary{color:#bcd3de;cursor:pointer}
#pulse-studio .library details[open] summary,#pulse-studio aside details[open] summary{margin-bottom:7px}
#pulse-studio .library .targetLabel{font-size:12px;color:#bdd1de}
#pulse-studio .library .targetLabel button{display:inline;padding:0 4px;color:var(--cyan);font-size:12px;min-height:20px}
#pulse-studio .library .pages{border-top:1px solid #3c3e41;padding-top:5px}
#pulse-studio .library .endnote{font-size:11.5px;color:var(--mut)}
@container(max-width:660px){
 #pulse-studio aside{flex-basis:auto}
 #pulse-studio .items{grid-template-columns:repeat(auto-fit,minmax(min(185px,100%),1fr))}
}
@container(max-width:590px){
 #pulse-studio .dirGrid{grid-template-columns:minmax(0,1fr) minmax(85px,.65fr);gap:6px}
 #pulse-studio .dirGrid.labels{display:none}
 #pulse-studio nav button{font-size:12px;padding:4px 6px}
 #pulse-studio .directory{padding:10px}
}
:host{display:block;min-height:0;height:100%}
#pulse-studio,#pulse-studio .editor{display:flex;flex-direction:column;min-height:0;height:100%;border:0}
#pulse-studio .work{min-height:0;flex:1}
#pulse-studio aside{overflow:auto;scrollbar-width:thin;scrollbar-color:#555 transparent}
#pulse-studio .space{min-height:0}
#pulse-studio .items button .copy{overflow-wrap:anywhere}
#pulse-studio .tools{padding-block:5px}
#pulse-studio footer{padding:5px 12px;min-height:28px;overflow-wrap:anywhere;max-height:68px;overflow:auto}
#pulse-studio .warning{color:#fac678}
#pulse-studio .commit{padding-block:5px}
#pulse-studio .bar{padding-block:3px}
#pulse-studio .node .move b{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
#pulse-studio .items button svg{flex-shrink:0}
#pulse-studio .items button .copy small{overflow-wrap:anywhere}
@container(max-width:660px){#pulse-studio .work{position:relative}#pulse-studio aside{position:absolute;inset:0 0 0 auto;z-index:5;display:flex;width:min(280px,80%)}#pulse-studio .view{min-height:210px}}
#pulse-studio .launchList{display:grid;grid-template-columns:minmax(0,1fr);gap:4px;padding-block:6px;border-top:1px solid var(--edge)}
#pulse-studio .launchList>b{font-size:12px;color:#a6d9f4;margin:3px 0}
#pulse-studio .launchRow{display:flex;align-items:center;gap:3px;padding:4px 6px;border-radius:6px;background:#303135}
#pulse-studio .launchRow[draggable=true]{cursor:grab}
#pulse-studio .launchRow.landing{box-shadow:inset 0 2px var(--cyan)}
#pulse-studio .launchRow.queueBoundary{background:#223943}
#pulse-studio .launchRow>svg{color:#929ba4;flex:none}
#pulse-studio .launchRow button{display:grid;grid-template-columns:minmax(0,1fr);min-width:0;justify-items:start;text-align:left;gap:2px;flex:1;padding:2px;font-size:12px}
#pulse-studio .launchRow button span,#pulse-studio .launchRow button small{display:block;min-width:0;line-height:1.35;width:100%;text-overflow:ellipsis;overflow:hidden;white-space:nowrap}
#pulse-studio .launchRow select{flex:0 0 46px;min-width:0;width:46px;padding:2px;min-height:26px}
#pulse-studio .runtime{padding-block:8px;border-block:1px solid var(--edge)}
#pulse-studio .prop [data-live-run]:empty{display:none}
#pulse-studio .prop [data-live-run]{display:grid;gap:4px;overflow-wrap:anywhere}
#pulse-studio .presets{display:grid;gap:5px}
#pulse-studio .presets button{justify-content:start;padding:5px 7px;font-size:12px}
#pulse-studio .component textarea{display:block;width:100%;height:160px;background:#1c1d20;border:1px solid #444;color:#d6e0e6;padding:6px;resize:vertical;font:12px Consolas,monospace}
#pulse-studio .testRoute small{white-space:pre-wrap;overflow-wrap:anywhere}
#pulse-studio .orderBadge{position:absolute;left:8px;top:-11px;border:1px solid #477284;color:#abe2ff;border-radius:7px;background:#22353c;padding:1px 5px;font-size:11px;z-index:5;pointer-events:none}
</style>`;
const root=shadow.querySelector('#pulse-studio'),q=s=>root.querySelector(s),view=q('.view'),stage=q('.stage'),aside=q('aside');
const shapes={x:'M5 5l14 14M19 5L5 19',minus:'M5 12h14',scan:'M3 9V4h5m8 0h5v5M3 15v5h5m8 0h5v-5', 'undo-2':'M8 4L3 9l5 5M3 9h11a6 6 0 010 12h-2','redo-2':'M16 4l5 5-5 5M21 9H10a6 6 0 000 12h2',terminal:'M4 5l7 7-7 7m9-1h7',layers:'M2 7l10-5 10 5-10 5zM2 12l10 5 10-5M2 17l10 5 10-5',container:'M12 2l9 5v10l-9 5-9-5V7zM3 7l9 5 9-5m-9 5v10M8 5l9 5',blocks:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z','arrow-up-right':'M5 19L19 5M6 5h13v13','log-in':'M15 4h6v16h-6m-5-3l5-5-5-5m5 5H2','grip-vertical':'M9 5h.3M15 5h.3M9 12h.3M15 12h.3M9 19h.3M15 19h.3','chevrons-down-up':'M7 3l5 5 5-5M7 21l5-5 5 5','chevrons-up-down':'M7 8l5-5 5 5M7 16l5 5 5-5'};
const ico=k=>shapes[k]?'<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="'+(k==='grip-vertical'?3:1.75)+'" stroke-linecap="round" stroke-linejoin="round"><path d="'+shapes[k]+'"/></svg>':io.icon(k),icons=()=>root.querySelectorAll('i[data-lucide]').forEach(x=>x.outerHTML=ico(x.dataset.lucide)),esc=s=>String(s??'').replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
const types={
 win:['panels-top-left','#62caff','Система','Windows','Вход в систему'],
 login:['log-in','#65cbff','Событие','Вход в ОС','Профиль Pulse'],
 ws:['settings-2','#ffcc7c','Служба','Служба Windows','Запустить'],
 auto:['app-window','#94bdff','Автозагрузка','Приложение','Автозапуск'],
 backup:['archive','#b79cff','Вручную','Копия проекта','Архив WSL'],
 wsl:['terminal','#ff9c6a','Дистрибутив','WSL','Запуск WSL'],
 queue:['list-ordered','#c4a0ff','Группа','Очередь Pulse','После входа'],
 start:['power','#ffac80','WSL','Запуск WSL','До готовности'],
 svc:['server-cog','#ffb18a','Служба','systemd','Запустить'],
 app:['app-window','#7cccf9','Приложение','Приложение','Запустить'],
 wait:['timer','#e9c678','Таймер','Пауза','Подождать'],
 note:['bell','#6cdfb4','Уведомление','Уведомить','Всё готово'],
 cmd:['square-terminal','#b3acff','Команда','Команда','echo ready'],
 probe:['radio','#6cdfb4','Готовность','Проверка TCP','127.0.0.1:8080'],
 folder:['layers','#bd9aff','Группа','Группа','Вручную'],
 frame:['layers','#bba6ff','Группа','Группа','Раскладка'],
 docker:['container','#71beff','Дистрибутив Docker','docker-desktop','Под управлением Docker'],
 admin:['shield-check','#78d7c2','Служба Windows','Права Pulse','Постоянный режим']
};
const make=(id,t,x,y,p=0,title=types[t][3],delay=0)=>({id,t,x,y,p,title,delay,on:true,detail:types[t][4]});
const kinds={start:'При старте',success:'После успеха',fail:'При ошибке',end:'При завершении',ref:'Только привязка'};
const rule=k=>s.rules[k]||{when:'success',delay:0};
const isNative=n=>['app','auto'].includes(n.t)&&n.mode==='Windows'||n.t==='ws'&&n.mode!=='Вручную';
let drag=null,armed=null,edge=null,adding=null,run=null,history=[],future=[],zoom=1,tx=0,ty=0;
const node=id=>s.nodes.find(n=>n.id===id),children=p=>s.nodes.filter(n=>n.p===p),group=n=>['win','queue','wsl','folder','frame'].includes(n.t),shade=n=>types[n.t][1],visible=n=>!n.p||node(n.p).open&&visible(node(n.p));
const shown=n=>visible(n)?n:shown(node(n.p)),under=(n,p)=>!!n.p&&(n.p===p||under(node(n.p),p));
const same=(a,b)=>io.stable(a)===io.stable(b);
const fingerprint=a=>{
 let h=2166136261,j=31;
 for(const c of io.stable(a)){h=Math.imul(h^c.codePointAt(0),16777619);j=Math.imul(j,131)+c.codePointAt(0)|0}
 return h+'_'+j
};
const records={services:[],startup:[],linux:[]},catalogs={ws:[],auto:[]};
let base=io.read(),pending=false,stale=false,units=[],distros=[],protectedIds=new Set(),s;
const envName=p=>{for(let a=node(p);a;a=node(a.p))if(a.host)return a.host;return 'Windows'};
const statusOf=n=>{const m=io.current(n.host);return !m?'Недоступно':m.running?'Работает':'Остановлен'};
const unitName=id=>id.slice(id.indexOf('/')+1).replace(/\.service$/,'');
const listUnits=m=>records.linux.filter(r=>r[4]===m).map(r=>r[1]);
let catalogStamp='';const catalogKey=()=>[records.services.length,records.linux.length,records.startup.length].join(':');
function inventory(){
 Object.assign(records,io.catalog());
 catalogs.ws=records.services.map(r=>r[0]);catalogs.auto=records.startup.map(r=>r[0]);
 units=records.linux.map(r=>r[1]);
 distros=base.machines.filter(m=>m.managed&&!m.linked).map(m=>m.name)
}
 function loadSteps(parent,steps,graph){
 const add=(t,p,title,i)=>{const a=make(s.next++,t,22+(i%2)*237,66+Math.floor(i/2)*113,p,title);s.nodes.push(a);return a}
 const wire=(a,b,when='success')=>{s.links.push([a,b]);s.rules[a+'-'+b]={when,delay:0}}
  const ids=steps.map((x,i)=>{
   const t=({unit:'svc',service:'ws',script:'cmd',note:'note',app:'app',distro:'distro',wait:'wait'})[x.kind]||'custom';
   const n=add(t,parent,t==='svc'?unitName(x.name):t==='app'?x.name.split('\\').pop():x.name||x.kind,i);
   Object.assign(n,{step:i,on:x.on!==false,delay:x.delay||0,timeout:x.timeout,machine:x.machine,mode:t==='ws'?'Вручную':'В составе группы'});
   if(t==='svc')Object.assign(n,{unit:x.name,scope:x.name.split('/')[0]});
   if(t==='ws')n.service=x.name;
   if(t==='app')Object.assign(n,{path:x.name,args:x.args});
   if(t==='cmd'||t==='note'){n.detail=x.name;n.env=x.machine||'Windows'}
   if(t==='custom')n.legacy=true;
   if(t==='distro')n.value='Запустить';
   hydrateStep(n,x);
   return n.id
  });
  if(graph)steps.forEach((x,i)=>{
   const next=graph.v===2?x.okTo:x.on!==false&&x.finish?-1:i+1;
   const bad=x.failTo??(graph.v===1&&x.skip?i+1:-1)
   if(ids[next])wire(ids[i],ids[next],bad===next?'end':'success');
   if(ids[bad]&&bad!==next)wire(ids[i],ids[bad],'fail')
  })
 };

function project(){
 const prior=base.layout;
 s=valid(prior)?structuredClone(prior):{v:6,page:'setup',nodes:[
  {...make(1,'win',16,17),open:true,fixed:true},
  {...make(11,'login',26,61,1),fixed:true},
  {...make(6,'queue',23,423),fixed:true}
 ],links:[],rules:{},next:20,sel:1,panel:true,cam:null};
 const add=(t,p,title,i=0)=>{const a=make(s.next++,t,22+(i%2)*237,66+Math.floor(i/2)*113,p,title);s.nodes.push(a);return a};
 const wire=(a,b,when='success',delay=0)=>{s.links.push([a,b]);s.rules[a+'-'+b]={when,delay}};
 const drop=n=>erase(s.nodes.filter(a=>a===n||under(a,n.id)).map(a=>a.id));
 const place=n=>{
  const roots=children(0).filter(a=>a!==n);
  for(let i=0;;i++){
   const x=18+386*(i%2),y=423+Math.floor(i/2)*131;
   if(roots.every(a=>a.x+size(a).w<x-8||a.x>x+300||a.y+size(a).h<y-8||a.y>y+115)){n.x=x;n.y=y;return}
  }
 };
 for(const h of s.nodes.filter(a=>a.host))if(!base.machines.some(m=>m.name===h.host))drop(h);
 let first=!s.nodes.some(n=>n.host)&&!valid(prior);
 for(const m of [...base.machines].sort((a,b)=>Number(b.managed)-Number(a.managed))){
  let h=s.nodes.find(a=>a.host===m.name);
  if(!h){
   h=add(!m.managed&&/^docker-desktop/i.test(m.name)?'docker':'wsl',0,m.name);
   h.host=m.name;h.fixed=true;
   if(first){h.x=402;h.y=17;h.open=h.t==='wsl';first=false}else place(h)
  }
  h.managed=!!m.managed&&!m.linked;
  if(h.revisionKey===fingerprint([m.start,m.keep,m.recover,m.delay,m.plan]))continue;
  h.revisionKey=fingerprint([m.start,m.keep,m.recover,m.delay,m.plan]);
  Object.assign(h,{keep:!!m.keep,recover:!!m.recover,managed:!!m.managed&&!m.linked,login:!!m.start,seconds:m.delay??15});
  for(const a of children(h.id).filter(n=>n.profile))drop(a);
  const k='1-'+h.id;
  s.links=s.links.filter(l=>key(l)!==k);delete s.rules[k];
  if(h.login)wire(1,h.id,'start',h.seconds);
  for(const optional of [false,true]){
   const list=(m.plan||[]).map((u,index)=>({...u,index})).filter(u=>!!u.optional===optional);
   if(!list.length)continue;
   const f=add('folder',h.id,optional?'Дополнительные':'Основные');
   Object.assign(f,{profile:true,fixed:true,required:!optional,x:26,y:optional?235:103});
   list.forEach((u,i)=>Object.assign(add('svc',f.id,unitName(u.id),i),{unit:u.id,scope:u.id.split('/')[0],machine:m.name,required:!optional,planIndex:u.index}))
  }
 }
 const queue=node(6);
 if(queue.hash!==fingerprint(base.steps)){
  for(const a of children(6))drop(a);
  loadSteps(6,base.steps);queue.hash=fingerprint(base.steps)
 }
 const seen=new Set();
 for(const n of s.nodes.filter(n=>n.binding)){
  const i=base.rules.findIndex((r,i)=>!seen.has(i)&&n.binding===fingerprint(r));
  if(i<0){if(group(n))drop(n);else{delete n.binding;delete n.index;n.on=false;n.unbound=true}continue}
  n.index=i;seen.add(i)
 }
 base.rules.forEach((r,i)=>{
  if(seen.has(i))return;
  const g=add('folder',0,r.name);
  Object.assign(g,{beforeQueue:!!r.beforeQueue,index:i,binding:fingerprint(r),on:r.on,trigger:triggerName(r.t),atTime:r.time,legacy:!r.graph,original:true});
  place(g);if(r.t===0)wire(1,g.id,'start');
  if(r.graph)loadSteps(g.id,r.graph,r)
 });
 if(!valid(prior)){
  // Reserve the first column for Windows and the Pulse queue. Keep each distribution visible.
  const compact=base.machines.length>2||base.rules.length>1;
  const roots=children(0).filter(n=>n.id!==1&&n.id!==6);
  if(compact){
   roots.forEach((n,i)=>{n.open=false;n.x=390+Math.floor(i/4)*333;n.y=17+(i%4)*131});
  }else if(roots.length>2){roots[2].x=780;roots[2].y=17}
  if(!roots.length){node(6).x=403;node(6).y=17}
 }
 if(!node(s.sel))s.sel=1;
 for(const n of s.nodes){
   if(n.binding&&base.rules[n.index])loadMeta(n,base.rules[n.index])
   if(n.step==null)continue
   let owner=node(n.p)
   while(owner&&!owner.binding)owner=node(owner.p)
   const step=under(n,6)?base.steps[n.step]:base.rules[owner?.index]?.graph?.[n.step]
   hydrateStep(n,step)
 }
 protectedIds=new Set(s.nodes.filter(n=>n.fixed||n.binding||n.origin).map(n=>n.id));
}
function changeBase(next){
 return !same([base.rules,base.steps,base.machines.map(x=>[x.name,x.revision]),base.token],[next.rules,next.steps,next.machines.map(x=>[x.name,x.revision]),next.token])
}
function refresh(){
 if(pending||libDrag||drag)return;
 const next=io.read();
 if((base.login!==next.login||base.pulse!==next.pulse)&&!drag){base.login=next.login;base.pulse=next.pulse;draw()}
 if(changeBase(next)){
  if(identity()!==savedKey){stale=true;changes();status('Профиль изменился. Откати черновик для загрузки новой версии.');return}
  reload(next);return
 }
 inventory();
 if(adding&&!libDrag&&q('.items')&&catalogStamp!==catalogKey()){catalogStamp=catalogKey();filterPalette(searchTerm)}
 const live=q('[data-live-run]')
 if(live){const next=liveTools();if(live._last!==next){live.innerHTML=next;live._last=next}}
 const reportNode=q('[data-report]')
 if(reportNode)reportNode.textContent=(io.live().report||[]).join(' · ')
 for(const el of stage.querySelectorAll('[data-health]'))el.textContent=statusOf(node(+el.dataset.health))
}
function reload(next){
 base=next;stale=false;reset();history=[];future=[];report={};inventory();project();
 baseline=clone();savedKey=identity();draw();center()
}
function answer(ok,why){
 pending=false;root.inert=false;
 if(ok){approved=true;reload(io.read());status(why||'Изменения применены','check')}
 else{changes();status(why||'Изменения отклонены. Черновик сохранён.')}
}
function commit(apply){
 if(pending)return;
 if(!apply){const current=io.read();reload(current);status('Черновик отменён. Восстановлено последнее применённое состояние.','check');return}
 if(stale||changeBase(io.read())){stale=true;status('Изменения в профиле. Откати черновик и повтори.');return}
 if(savedKey===identity())return;
 try{
  stop();const payload=compileBoard();
  if(JSON.stringify(payload).length>302000)throw Error('Доска слишком большая для сохранения');
  pending=true;root.inert=true;status('Проверка и сохранение…');io.apply(payload);
 }catch(e){answer(false,e.message)}
}
const triggerName=t=>['При входе','По расписанию','Остановка службы','Порог памяти','Запуск приложения','Пробуждение','Запуск WSL','Вручную'][t];
function size(n){
 if(!n.open)return n.p?{w:(n.id===11||n.profile)?221:n.unit?196:165,h:86}:{w:(n.id===6||n.host||n.binding)?264:179,h:95};
 const x=n.id===1?150:0;
 return {w:Math.max((n.id===1||n.host)?275:205,...children(n.id).map(a=>a.x+size(a).w+25)),h:Math.max((n.id===1||n.host)?366:168,...children(n.id).map(a=>a.y+size(a).h+27+x))}
}
const at=n=>{const a=n.p?at(node(n.p)):{x:0,y:0};return {x:n.x+a.x,y:n.y+a.y}};
const port=(n,out)=>{const a=at(n),d=size(n);return {x:a.x+(out?d.w:0),y:a.y+(n.open?d.h*.54:n.p?60:68)}};
let multi=[],baseline='',approved=false;
const selected=()=>multi.length?multi:[s.sel],isSelected=id=>selected().includes(id)&&!edge&&!adding;
const identity=()=>JSON.stringify({nodes:s.nodes.map(({open,shifts,...a})=>{
 for(const b of s.nodes)for(const [id,x,y,xx,yy] of [...b.shifts||[]].reverse())if(id===a.id&&a.x===xx&&a.y===yy){a.x=x;a.y=y}
 return a
}),links:s.links,rules:s.rules});
let savedKey='';
const local=(x,y)=>{const r=view.getBoundingClientRect();return {x:(x-r.left-tx)/zoom,y:(y-r.top-ty)/zoom}};
const links=id=>s.links.filter(l=>l.includes(id)),key=l=>l.join('-');
const clone=()=>JSON.stringify(s);
function changes(){
 const dirty=identity()!==savedKey||stale;
 q('[data-a=apply]').disabled=!dirty||stale;q('[data-a=revert]').disabled=!dirty;
 q('.changes').textContent=stale?'Профиль изменён · откатите черновик':dirty?'Черновик · есть изменения':approved?'Изменения применены':'Текущий профиль';
 q('.changes').classList.toggle('changed',dirty)
}
function save(){changes()}
function valid(t){
 if(t?.v!==6||!Array.isArray(t.nodes)||!Array.isArray(t.links)||!t.rules)return false;
 const byId=new Map(t.nodes.map(n=>[n.id,n]));
 return byId.size===t.nodes.length&&byId.has(t.sel)&&byId.get(1)?.t==='win'&&byId.get(11)?.t==='login'&&byId.get(6)?.t==='queue'&&Number.isInteger(t.next)&&t.next>Math.max(...byId.keys())&&t.nodes.every(n=>{
  if(!Object.hasOwn(types,n.t)||!Number.isInteger(n.id)||typeof n.title!=='string'||!Number.isFinite(n.x)||!Number.isFinite(n.y))return false;
  for(let a=n,k=0;a.p;k++){if(k>t.nodes.length||!byId.has(a.p))return false;a=byId.get(a.p)}
  return true
 })&&t.links.every(l=>l.length===2&&l.every(i=>byId.has(i)))
}
function status(t='Ctrl + ЛКМ — несколько блоков · Ctrl+G — группа · Shift + протяжка — рамка',i='mouse-pointer-2'){q('footer').innerHTML=ico(i)+esc(t);icons()}
function steps(n){const k=children(n.id).length;return k+' '+(k%10===1&&k!==11?'шаг':k%10>=2&&k%10<=4&&(k<10||k>=20)?'шага':'шагов')}
function reset(){armed=null;edge=null;adding=null;multi=[];stop()}
let report={},pickedTest=0;
function stop(){if(run){clearInterval(run.timer);run=null;stage.querySelectorAll('.pending').forEach(el=>el.classList.remove('pending'));q('[data-a=run]').innerHTML=ico('play')+'Проверить';q('[data-a=stop]').hidden=true;icons();wires()}}
function clearReport(){report={};pickedTest=0;badges();if(q('.result'))q('.result').innerHTML=''}
function buttons(){q('[data-a=undo]').disabled=!history.length;q('[data-a=redo]').disabled=!future.length;q('.stats').textContent='Блоки · '+s.nodes.length+'     /     Связи · '+s.links.length}
function remember(snapshot=clone()){history.push(snapshot);if(history.length>35)history.shift();future=[];stop();clearReport();buttons()}
function undo(redo){const from=redo?future:history;if(!from.length)return;(redo?history:future).push(clone());s=JSON.parse(from.pop());reset();clearReport();draw();center();save();status(redo?'Правка повторена':'Правка отменена','history')}
function camera(){
 stage.style.transform='translate('+tx+'px,'+ty+'px) scale('+zoom+')';
 view.style.backgroundSize=22*zoom+'px '+22*zoom+'px';view.style.backgroundPosition=tx+'px '+ty+'px';q('output').textContent=Math.round(zoom*100)+'%';
}
function center(){
 if(!view.clientWidth)return;
 if(s.cam){zoom=s.cam.z;tx=view.clientWidth/2-s.cam.x*zoom;ty=view.clientHeight/2-s.cam.y*zoom}
 else fit(false);
 camera();
}
function snapshot(){s.cam={x:(view.clientWidth/2-tx)/zoom,y:(view.clientHeight/2-ty)/zoom,z:zoom}}
function fit(explicit){
 const list=children(0),x=Math.min(...list.map(n=>n.x)),y=Math.min(...list.map(n=>n.y)),w=Math.max(...list.map(n=>n.x+size(n).w))-x,h=Math.max(...list.map(n=>n.y+size(n).h))-y;
 zoom=Math.max(.16,Math.min(1.3,(view.clientWidth-34)/w,(view.clientHeight-34)/h));
 tx=(view.clientWidth-w*zoom)/2-x*zoom;ty=(Math.min(575,view.clientHeight)-h*zoom)/2-y*zoom;
 if(h*zoom>541)ty=(view.clientHeight-h*zoom)/2-y*zoom;
 if(!explicit&&zoom<.70){zoom=.74;tx=14-x*zoom;ty=12-y*zoom}
 if(explicit)snapshot();camera();
}
function scale(f,x=view.clientWidth/2,y=view.clientHeight/2){const z=Math.max(.16,Math.min(2.2,zoom*f));tx=x-(x-tx)*z/zoom;ty=y-(y-ty)*z/zoom;zoom=z;camera();snapshot();save()}
function position(n){const {w,h}=size(n);return 'left:'+n.x+'px;top:'+n.y+'px;width:'+w+'px;height:'+h+'px;--c:'+shade(n)}
function pin(n,out){
 const side=out?'out':'in',p=port(n,out),a=at(n),label=(out?'Выход · ':'Вход · ')+n.title;
 return '<button class="port '+(s.links.some(l=>l[out?0:1]===n.id)?'wired':'')+'" aria-label="'+esc(label)+'" data-port="'+side+'" data-id="'+n.id+'" style="left:'+(p.x-a.x)+'px;top:'+(p.y-a.y)+'px;--pin:'+shade(n)+'"></button>';
}
function text(n){
 const t=n.t,summary=group(n)?steps(n):n.detail;
 const first=n.on?(t==='wait'?n.delay+' с':n.p&&n.delay?'Через '+n.delay+' с':summary):'Отключено';
 const second=t==='win'?'Вход в систему':!s.links.some(l=>l[1]===n.id&&rule(key(l)).when!=='ref'&&rule(key(l)).on!==false)&&!n.p?'Вручную':n.delay&&t!=='wait'?'Через '+n.delay+' с':group(n)?'По связи':types[t][2];
 if(n.id===11)return '<span class="sub">Автовход · '+esc(base.login||'—')+'</span><span class="minor">WSL Pulse · '+(base.pulse?'вкл.':'выкл.')+'</span>';
 if(n.host)return '<span class="sub" data-health="'+n.id+'">'+statusOf(n)+'</span><small>'+(!n.managed?'Внешнее управление':n.login?'При входе':n.keep?'Удержание':'Вручную')+'</small>';
 if(n.id===6)return '<span>'+steps(n)+'</span><small>Пользовательская очередь</small>';
 if(n.t==='frame'||n.t==='folder'&&!n.profile)return '<span>'+steps(n)+'</span><small>'+esc(n.dry?'Только моделирование':!n.on?'Отключено':n.t==='frame'?'Без своего запуска':n.trigger||'Вручную')+'</small>';
 if(n.raw)return '<span>'+esc(proOptions()[n.raw.kind]||n.raw.kind)+'</span><small>'+esc(n.raw.out?'→ '+n.raw.out:n.raw.arg||n.raw.machine||'')+'</small>'
 if(n.lib)return '<span>'+esc(n.value||n.detail)+'</span><small>'+esc(!executable.has(n.t)?'Только моделирование':n.env||'Локально')+'</small>';
 if(n.demo)return '<span class="sample">Пример · входов '+inbound(n).length+'</span>';
 if(n.profile)return '<span class="minor">'+steps(n)+'</span><span>'+ (n.required===false?'По выбору':'Обязательные')+'</span>';
 if(t==='svc'&&n.unit)return '<span class="minor">'+(n.unit.endsWith('.timer')?'Таймер':'Служба')+' · '+(n.scope==='system'?'система':'пользователь')+'</span>';
 if(t==='auto'||t==='app'||t==='ws')return '<span class="minor">'+(t==='ws'?'Служба Windows':'Приложение')+'</span><span>'+esc(!n.on?'Отключено':t!=='ws'?n.mode:n.mode==='Вручную'?n.detail:n.mode)+'</span>';
 return '<span '+(first.length>17?'title="'+esc(first)+'"':'')+'>'+esc(first)+'</span>'+(n.p?'':'<span class="minor">'+esc(second)+'</span>');
}
function anchored(n){
 if(!n.open)return '';
 if(n.id===1)return '<div class="shortcuts"><span class="fixed">'+ico('lock-keyhole')+'Закреплённые разделы</span>'+
 '<button data-nav="services">'+ico('server-cog')+'<span><b>Службы</b><small>Windows и WSL</small></span>'+ico('arrow-up-right')+'</button>'+
 '<button data-nav="startup">'+ico('list-restart')+'<span><b>Автозагрузка</b><small>Приложения и задачи</small></span>'+ico('arrow-up-right')+'</button></div>';
 if(n.host)return '<div class="facts"><b data-health="'+n.id+'">'+statusOf(n)+'</b><br>'+[!n.managed?'Внешнее управление':n.keep?'Удержание':'Без удержания',n.recover?'Восстановление':''].filter(Boolean).join(' · ')+'</div>';
 if(group(n)&&!children(n.id).length)return '<div class="emptyStep"><button data-inside="'+n.id+'">'+ico('plus')+'Добавить блок</button></div>';
 return ''
}
function card(n){
 const a=group(n),name=esc(n.title);
 const rank=loginRanks.get(n.id);
 return '<div class="node '+(n.p?'child ':'')+(n.open?'expanded ':'')+(isSelected(n.id)?'chosen ':'')+(n.on?'':'off')+'" data-node="'+n.id+'" style="'+position(n)+'">'+
 '<div class="heading"><button class="move" data-move="'+n.id+'" aria-label="'+name+'" '+(n.title.length>13?'title="'+name+'"':'')+'>'+ico(types[n.t][0])+'<b>'+name+'</b></button>'+
 (a?(n.open&&size(n).w>245?'<button data-inside="'+n.id+'" class="insert">'+ico('plus')+'Шаг</button>':'')+'<button class="fold" data-fold="'+n.id+'" aria-expanded="'+!!n.open+'" aria-label="'+(n.open?'Свернуть ':'Раскрыть ')+name+'">'+ico(n.open?'chevrons-down-up':'chevrons-up-down')+'</button>':'')+'</div>'+
 (rank!=null&&loginRanks.size>1?'<span class="orderBadge">'+tr2('Вход','Sign-in')+' · '+(rank+1)+'</span>':'')+
 (n.open?layer(n.id)+anchored(n):'<button class="summary" data-move="'+n.id+'">'+text(n)+'</button>')+(n.pause?'<span class="pinpoint"></span>':'')+
 (n.t==='frame'?'':pin(n,false)+pin(n,true))+(inbound(n).length>1?gate(n,'join'):'')+'</div>';
}
function layer(id){return '<svg class="cables" data-layer="'+id+'" aria-hidden="true"></svg>'+children(id).map(card).join('')+(id?'':'<svg class="cables cross" data-layer="-1" aria-hidden="true"></svg><div class="labels"></div>')}
function curve(a,b){
 if(b.x<=a.x&&Math.abs(b.y-a.y)>=96){
  const y=(a.y+b.y)*.5+(b.y>a.y?-15:15),x=(a.x+b.x)*.5;
  return 'M'+a.x+' '+a.y+' C'+(a.x+38)+' '+a.y+' '+(a.x+38)+' '+y+' '+x+' '+y+' S'+(b.x-38)+' '+b.y+' '+b.x+' '+b.y;
 }
 const bend=Math.max(22,Math.abs(b.x-a.x)*.5);
 return 'M'+a.x+' '+a.y+' C'+(a.x+bend)+' '+a.y+' '+(b.x-bend)+' '+b.y+' '+b.x+' '+b.y;
}
function wires(){
 const layers={0:'','-1':''};s.nodes.filter(n=>n.open).forEach(n=>layers[n.id]='');
 let labels='';const slots={},taken=[];
 for(const l of s.links){
  const [i,j]=l,src=node(i),dst=node(j);if(!src||!dst)continue;
  const a=shown(src),b=shown(dst);
  if(a===b)continue;
  const start=port(a,true),end=port(b,false),k=key(l),r=rule(k);
  const pair=a.id+'-'+b.id,idx=slots[pair]||0;slots[pair]=idx+1;
  const offset=idx?(idx%2?1:-1)*Math.ceil(idx/2)*50:0;
  let d=curve(start,end);
  if(offset){
   const span=Math.max(26,(end.x-start.x)*.5);
   d='M'+start.x+' '+start.y+' C'+(start.x+span)+' '+(start.y+offset*4/3)+' '+(end.x-span)+' '+(end.y+offset*4/3)+' '+end.x+' '+end.y;
  }
  const color=r.on===false?'#96979e':r.when==='fail'?'#ff9b94':r.when==='ref'?'#bdafde':r.when==='end'?'#f2ca84':shade(a);
  const lane=a.p===b.p?a.p:-1;
  const gap=end.x-start.x,dy=end.y-start.y;
  const obstacles=s.nodes.filter(n=>visible(n)&&!n.open&&n!==a&&n!==b);
  let bypass=null;
  if(lane===-1&&gap>90){
   const between=obstacles.filter(n=>{
    const p=at(n),h=size(n),y=start.y+dy*(p.x+h.w/2-start.x)/gap;
    return p.x>start.x&&p.x+h.w<end.x&&p.y-6<y&&p.y+h.h+6>y
   });
   if(between.length){
    const above=Math.min(...between.map(n=>at(n).y))-20,below=Math.max(...between.map(n=>at(n).y+size(n).h))+24;
    bypass=Math.abs(above-start.y)+Math.abs(above-end.y)<Math.abs(below-start.y)+Math.abs(below-end.y)?above:below;
    const x1=start.x+20,x2=end.x-22;
    d='M'+start.x+' '+start.y+' C'+x1+' '+start.y+' '+start.x+' '+bypass+' '+x1+' '+bypass+' L'+x2+' '+bypass+' C'+end.x+' '+bypass+' '+x2+' '+end.y+' '+end.x+' '+end.y;
   }
  }
  layers[lane]+='<path class="hit" data-edge="'+k+'" d="'+d+'"/><path class="cord '+(edge===k?'trace ':'')+(run?.fired.has(k)?'flow':'')+'" stroke="'+color+'" stroke-dasharray="'+(r.when==='ref'?'4 6':r.when==='fail'?'9 4':'none')+'" d="'+d+'"/>';
  let label=({start:'Старт',success:'Успех',fail:'Ошибка',end:'Финиш',ref:'Привязка'})[r.when];
  if(r.delay&&r.when!=='ref')label=(gap>142?label+' · ':'')+'+'+r.delay+' с';
  if(r.on===false)label='Выкл.';
  if((r.when!=='success'||r.delay||edge===k||r.on===false)&&(gap>100||Math.abs(dy)>113&&gap<1)){
   let y=bypass??((start.y+end.y)/2+offset+(!offset&&gap<=0?(dy>0?-15:15):0));
   const x=(start.x+end.x)/2;
   while(taken.some(p=>Math.abs(p.x-x)<80&&Math.abs(p.y-y)<27))y+=28;
   if(obstacles.some(n=>{const p=at(n),z=size(n);return x>p.x-22&&x<p.x+z.w+22&&y>p.y-10&&y<p.y+z.h+10}))continue;
   taken.push({x,y});
   labels+='<button class="edgeLabel '+(edge===k?'current':'')+'" data-line="'+k+'" style="--ink:'+color+';left:'+(start.x+end.x)/2+'px;top:'+y+'px" aria-label="'+esc(src.title+' → '+dst.title+' · '+label)+'">'+label+'</button>';
  }
 }
 const host=stage.querySelector('.labels');if(host&&host.contentKey!==labels){host.innerHTML=labels;host.contentKey=labels}
 if(armed?.point){
  const n=node(armed.id),a=port(n,armed.out),b=armed.point;
  layers[-1]+='<path class="cord" stroke="#90e4ff" stroke-dasharray="6 4" d="'+(armed.out?curve(a,b):curve(b,a))+'"/>';
 }
 stage.querySelectorAll('svg[data-layer]').forEach(svg=>{
  const id=+svg.dataset.layer,n=node(id);
  const o=n?at(n):{x:0,y:0};
  svg.innerHTML='<g transform="translate('+(-o.x)+' '+(-o.y)+')">'+layers[id]+'</g>';
 });
}
function sync(){
 stage.querySelectorAll('[data-node]').forEach(el=>{
  const n=node(+el.dataset.node);el.style.cssText=position(n);
  el.classList.toggle('chosen',isSelected(n.id));
  el.classList.toggle('off',!n.on);
  el.querySelectorAll(':scope > .port').forEach(btn=>{const p=port(n,btn.dataset.port==='out'),a=at(n);btn.style.left=p.x-a.x+'px';btn.style.top=p.y-a.y+'px'});
 });
 wires();
}
function line(l){
 const left=l[0]===s.sel,other=node(l[left?1:0]);
 return '<button data-line="'+key(l)+'">'+ico(left?'arrow-right':'arrow-left')+esc(other.title)+'</button>';
}
function go(to){if(to!=='board'){stop();io.go(to)}}
function pagesHtml(page,total,attr){
 if(total<2)return '';
 return '<div class="pages"><button data-'+attr+'="-1" '+(page?'':'disabled')+' aria-label="Назад">'+ico('left')+'</button><span>'+(page+1)+' / '+total+'</span><button data-'+attr+'="1" '+(page+1>=total?'disabled':'')+' aria-label="Далее">'+ico('right')+'</button></div>'
}
function reveal(id){
 go('board');const n=node(id);if(!n)return;
 for(let a=node(n.p);a;a=node(a.p)){a.open=true;makeRoom(a)}
 s.panel=true;s.page='setup';pick(id);draw();fit(true);save();
}
function selectField(label,k,options,value,by='k'){
 return '<label>'+label+'<select data-'+by+'="'+k+'">'+Object.entries(options).map(([v,name])=>'<option value="'+esc(v)+'" '+(value===v?'selected':'')+'>'+esc(name)+'</option>').join('')+'</select></label>'
}
const choices=list=>Object.fromEntries(list.map(x=>[x,x]));
function connection(){
 const [i,j]=edge.split('-').map(Number),a=node(i),b=node(j),r=rule(edge),limited=contextOnly(i,j);
 const point=n=>'<div class="target">'+ico(types[n.t][0])+'<b>'+esc(n.title)+'</b><small>'+esc(node(n.p)?.title||types[n.t][2])+'</small></div>';
 const why=limited?(b.host||b.profile||b.planIndex!=null?'Связь · Только привязка':isNative(b)?'Штатным запуском управляет Windows. Для запуска по связи выбери Pulse или ручной режим службы.':[1,11].includes(j)?'Вход в Windows задаёт начало маршрута. Обратная связь служит только для привязки.':'Автозапуск по этой связи замкнул бы цикл. Сохранена только привязка.'):'Привязка показывает зависимость без запуска.';
 return '<div class="tag">'+ico('cable')+'Свойства связи</div>'+point(a)+'<div class="tag">'+ico('arrow-down')+'Куда</div>'+point(b)+'<div class="rule"></div>'+
  '<label class="row">Связь включена<input type="checkbox" data-link="on" '+(r.on===false?'':'checked')+'></label>'+
  (limited?'<b>Только привязка</b>':selectField('Когда срабатывает','when',kinds,r.when,'link'))+
  (r.when==='ref'?'<small>'+why+'</small>':'<label>Задержка, с<input type="number" min="0" max="3600" data-link="delay" value="'+r.delay+'"></label>')+
  '<label>Зачем нужна связь<input maxlength="60" data-link="note" placeholder="Например, дождаться сети" value="'+esc(r.note||'')+'"></label>'+
  '<div class="tagline">'+esc(r.on===false?'Связь выключена':r.when==='ref'?'Без запуска':kinds[r.when]+' → '+(r.delay?'через '+r.delay+' с':'сразу')+' → '+b.title)+'</div>'+
  (r.when!=='ref'?'<button class="choice" data-a="between">'+ico('plus')+'Вставить блок</button>':'')+'<button class="danger" data-a="cut">'+ico('unlink')+'Разорвать связь</button>';
}
function winSettings(n){
 const service=n.t==='ws',options=choices([...new Set([n.title,...catalogs[n.t]])]);
 return selectField(service?'Служба Windows':'Приложение','title',options,n.title)+
 (service?selectField('Тип запуска','mode',choices(['Вручную','Автоматически','Отложенный','Отключена']),n.mode):selectField('Кто запускает','mode',choices(['Pulse','Windows']),n.mode))+
 (service&&n.mode==='Вручную'?selectField('Действие Pulse','detail',choices(['Запустить','Перезапустить','Остановить']),n.detail):'')+
 (!service?'<label>Аргументы запуска<input data-k="args" maxlength="60" placeholder="Необязательно" value="'+esc(n.args||'')+'"></label>':'')+
 (isNative(n)?'<small>Входящие связи сохраняются как привязки. Pulse не дублирует штатный запуск.</small>':'');
}
const families=[
 ['События','#75dbb7','zap'],
 ['Действия','#77cfff','play'],
 ['Условия','#ffb77f','git-branch'],
 ['Логика','#c9a1ff','workflow'],
 ['Организация','#efcd70','layers']
];
const entries=[
 ['signin',0,'Вход в Windows','Пользователь вошёл','Сеанс','Текущий пользователь','log-in'],
 ['bootpulse',0,'Запуск Pulse','Монитор готов','Режим','Один раз'],
 ['wslevent',0,'Состояние WSL','Старт или остановка','Событие',['Запуск','Остановка'],'terminal'],
 ['clock',0,'Расписание','Время и периодичность','Время','09:00','calendar-clock'],
 ['manual',0,'Вручную','Кнопка запуска','Подпись','Запустить','mouse-pointer-2'],
 ['procEvent',0,'Процесс','Появился или завершился','Имя процесса','Code.exe','monitor'],
 ['svcEvent',0,'Смена статуса','Служба Windows или WSL','Служба','WSLService','server-cog'],
 ['loadEvent',0,'Порог нагрузки','CPU, RAM или GPU','Метрика',['CPU','RAM','GPU'],'activity'],
 ['connected',0,'Подключение сети','Сеть стала доступна','Сеть',['Любая','Ethernet','Wi-Fi'],'wifi'],
 ['wake',0,'Пробуждение','Выход из сна','Пауза, с','3','sun'],
 ['app',1,'Приложение','Запуск или автозагрузка',null,null,'app-window'],
 ['service',1,'Служба','Windows или systemd',null,null,'server-cog'],
 ['distro',1,'Дистрибутив WSL','Запуск или остановка','Действие',['Запустить','Остановить','Перезапустить'],'terminal'],
 ['container',1,'Контейнер Docker','Действие над контейнером','Имя контейнера','web','container'],
 ['cmd',1,'Команда','PowerShell или Bash',null,null,'square-terminal'],
 ['file',1,'Файл или папка','Действие с путём','Путь','~/projects','folder-open'],
 ['backup',1,'Копия WSL','Экспорт дистрибутива','Формат',['TAR','VHDX'],'archive'],
 ['power',1,'Питание','Сон и состояние экрана','Режим',['Не засыпать','Не гасить экран','Обычный режим'],'battery-charging'],
 ['http',1,'HTTP-запрос','Вызов API или вебхука','Адрес','http://localhost/status','globe'],
 ['note',1,'Уведомление','Сообщение с результатом',null,null,'bell'],
 ['state',2,'Статус','Процесс или служба','Объект','WSLService'],
 ['network',2,'Сеть доступна','Доступ к узлу','Узел','localhost','wifi'],
 ['usage',2,'Нагрузка','Сравнение с порогом','Ресурс',['CPU','RAM','GPU'],'activity'],
 ['exists',2,'Файл существует','Проверка пути','Путь','~/projects','file-check'],
 ['previous',2,'Результат шага','Код или статус','Сравнить с',['Успех','Ошибка','Тайм-аут']],
 ['compare',2,'Значение переменной','Сравнение данных','Переменная','result'],
 ['time',2,'Время и дата','Интервал часов','Период','09:00–18:00','clock'],
 ['customTest',2,'Своя проверка','Команда и код выхода','Команда','echo ready','square-terminal'],
 ['gate',3,'AND / OR','Все или любой вход',null,null,'git-merge'],
 ['ifelse',3,'IF / ELSE','Да или нет','Выражение','result == 0','git-fork'],
 ['wait',3,'Пауза','Интервал в секундах',null,null,'timer'],
 ['probe',3,'Готовность','TCP, HTTP, процесс',null,null,'radio'],
 ['repeat',3,'Повтор','Число итераций','Повторений','2','repeat'],
 ['parallel',3,'Параллельно','Запустить вместе','Лимит веток','3','split'],
 ['sequence',3,'По очереди','Выполнить по порядку','При ошибке',['Остановить','Продолжить'],'list-ordered'],
 ['catcher',3,'Обработка ошибки','Запасная ветка','Событие',['Любая ошибка','Тайм-аут','Ошибка запуска'],'shield-alert'],
 ['stopFlow',3,'Остановка','Закончить ветку','Завершить',['Ветку','Весь граф'],'circle-stop'],
 ['frame',4,'Группа','С режимом сценария',null,null,'layers'],
 ['comment',4,'Комментарий','Заметка на холсте','Текст','Комментарий','message-square'],
 ['variable',4,'Переменная','Данные для шагов','Имя','result','braces'],
 ['inputPort',4,'Вход группы','Параметр на входе','Имя входа','input','log-in'],
 ['outputPort',4,'Выход группы','Результат на выходе','Имя выхода','result','log-out'],
 ['reference',4,'Ссылка на группу','Повторное использование','Группа','Очередь Pulse','link'],
 ['custom',4,'Свой компонент','Шаблон действия','Название','Мой компонент','puzzle']
];
const defs=Object.fromEntries(entries.map(([id,cat,title,desc,field,def,icon])=>{
 const [family,color,glyph]=families[cat];
 if(!types[id])types[id]=[icon||glyph,color,family,title,desc];
 return [id,{id,cat,title,desc,field,def,icon:icon||glyph,color}]
}));
types.task=['calendar-clock','#87caff','Задача Windows','Планировщик','По запросу'];
let category='all',pageIndex=0,searchTerm='',libDrag=null;
function palette(){
 const groups=s.nodes.filter(group),all=Object.fromEntries([[0,'Общая доска'],...groups.map(n=>[n.id,n.title])]);
 const who=Object.fromEntries([[0,'Без связи'],...s.nodes.filter(n=>n.t!=='frame').map(n=>[n.id,(n.p?node(n.p).title+' / ':'')+n.title])]);
 aside.innerHTML='<div class="libtop"><b>Компоненты</b><small>'+entries.length+'</small><span class="spacer"></span><button data-a="back" aria-label="Закрыть библиотеку">'+ico('x')+'</button></div>'+
 '<details><summary>'+tr2('Шаблоны и скрипты','Templates and scripts')+'</summary><div class="presets">'+io.templates().map((t,i)=>'<button data-template="'+i+'">'+ico('plus')+esc(t)+'</button>').join('')+'</div></details>'+
 '<input type="search" data-find aria-label="Поиск компонентов" placeholder="Поиск по библиотеке…" value="'+esc(searchTerm)+'">'+
 '<div class="dirs">'+[['all','Все'],...families.map((a,i)=>[String(i),a[0]]),['local','Из профиля']].map(([k,t])=>'<button data-family="'+k+'" aria-pressed="'+(k===category)+'">'+t+'</button>').join('')+'</div>'+
 '<div class="targetLabel">Добавить в '+selectField('','p',all,String(adding.p),'place')+'</div>'+
 (adding.between?'<small>'+esc(node(adding.after).title+' → блок → '+node(adding.between).title)+'</small>':
 '<details '+(adding.after?'open':'')+'><summary>Связь · '+esc(node(adding.after)?.title||'без связи')+'</summary>'+selectField('Выход блока','after',who,String(adding.after||0),'place')+'</details>')+
 '<div class="items"></div><div class="pagination"></div><div class="endnote">Нажми или перетащи блок на холст</div>';
 filterPalette(searchTerm)
}
function filterPalette(query){
 searchTerm=query;
 const term=query.trim().toLowerCase(),linux=envName(adding.p)!=='Windows';
 const preferred=linux?['service','cmd','probe','backup','note','distro']:adding.p===1?['app','service','signin','clock','cmd','note']:['frame','service','app','clock','probe','gate'];
 let list=Object.values(defs).filter(o=>(category==='all'||category===String(o.cat))&&(!adding.between||!['frame','comment'].includes(o.id)));
 if(category==='all')list.sort((a,b)=>(preferred.includes(a.id)?preferred.indexOf(a.id):88)-(preferred.includes(b.id)?preferred.indexOf(b.id):88));
 if(category==='local'||category==='all'&&term){
  for(const src of (linux?['linux','services','startup']:['services','startup','linux']))records[src].forEach((r,i)=>{
   list.push({id:src==='linux'?'svc':src==='services'?'ws':r[4]==='task'?'task':'auto',title:r[0],desc:src==='linux'?r[4]+' · '+r[1]:src==='services'?'Windows · '+r[1]:'Автозагрузка · '+r[1],icon:src==='startup'?'app-window':'server-cog',color:src==='linux'?'#ffb18a':'#77cfff',record:src+'-'+i})
  })
 }
 list=list.filter(o=>(o.title+' '+o.desc+' '+io.translate(o.title)+' '+o.id+' '+(o.id==='service'?'службы systemd linux wsl nginx':'')+(o.id==='cmd'?' скрипт':'')+(o.id==='app'?' автозапуск exe':'')).toLowerCase().includes(term));
 const pages=Math.max(1,Math.ceil(list.length/6));pageIndex=Math.min(pageIndex,pages-1);
 q('.items').innerHTML=list.slice(pageIndex*6,pageIndex*6+6).map(o=>'<button draggable="true" data-type="'+o.id+'" data-recordname="'+(o.record||'')+'" style="--ink:'+o.color+'"><span class="symbol">'+ico(o.icon)+'</span><span class="copy"><b>'+esc(o.title)+'</b><small>'+esc(o.desc)+'</small></span>'+ico('grip-vertical')+'</button>').join('')||'<small>Совпадений нет</small>';
 q('.pagination').innerHTML=pagesHtml(pageIndex,pages,'lp');icons()
}
function chooseType(t,rec){
 if(!adding)return;
 if(rec)adding.record=rec;
 if(t==='service')t=envName(adding.p)==='Windows'?'ws':'svc';
 if(t==='frame'&&adding.after)t='folder';
 if(t==='comment')adding.after=0;
 insert(t)
}
function clearDrop(){
 view.classList.remove('drop');q('.dropHint')?.remove();stage.querySelectorAll('.accept').forEach(el=>el.classList.remove('accept'));libDrag=null
}
aside.addEventListener('dragstart',e=>{
 const btn=e.target.closest('[data-type]');if(!btn)return;
 libDrag={t:btn.dataset.type,rec:btn.dataset.recordname};e.dataTransfer.effectAllowed='copy';e.dataTransfer.setData('text/plain',btn.dataset.type);view.classList.add('drop')
});
root.addEventListener('dragend',clearDrop);
view.addEventListener('dragover',e=>{
 if(!libDrag)return;e.preventDefault();e.dataTransfer.dropEffect='copy';
 const pt=local(e.clientX,e.clientY),host=e.target.closest('[data-node]'),n=node(+host?.dataset.node);
 const p=n?(group(n)?n.id:n.p):0;
 stage.querySelectorAll('.accept').forEach(el=>el.classList.remove('accept'));
 if(p)stage.querySelector('[data-node="'+p+'"]')?.classList.add('accept');
 libDrag.p=p;libDrag.pt=pt;
 let hint=q('.dropHint');if(!hint){hint=document.createElement('span');hint.className='dropHint';stage.append(hint)}
 hint.style.left=pt.x+8+'px';hint.style.top=pt.y+10+'px';hint.textContent='+ '+(node(p)?.title||'На доску')
});
view.addEventListener('drop',e=>{
 if(!libDrag||!adding)return;e.preventDefault();
 const {p,pt,t,rec}=libDrag;clearDrop();adding.p=p||0;adding.pt=pt;chooseType(t,rec)
})
const checks={running:'Служба работает',stopped:'Служба остановлена',active:'Юнит active',process:'Процесс работает',exit:'Код выхода',tcp:'Порт TCP доступен',http:'HTTP ответил 2xx',created:'Процесс создан',sent:'Принято системой',elapsed:'Пауза закончилась',online:'Дистрибутив готов',archive:'Архив проверен',event:'Получено событие',all:'Все обязательные шаги',any:'Хотя бы один шаг'};
function options(n){
 if(n.lib)return ['event'];
 if(group(n))return ['all','any'];
 if(n.detail==='Остановить'||n.mode==='Отключена')return ['stopped'];
 return ({ws:['running','tcp','http','process'],svc:['active','tcp','http','exit'],app:['process','created','tcp','http','exit'],auto:['process','created','tcp','http','exit'],probe:['tcp','http','process'],cmd:['exit','http','tcp'],login:['event'],start:['online','exit'],note:['sent'],wait:['elapsed'],backup:['archive']})[n.t]||['event']
}
const criterion=n=>options(n).includes(n.criterion)?n.criterion:options(n)[0];
const endpoint=n=>n.endpoint||({tcp:'127.0.0.1:8080',http:'http://localhost/health',process:n.t==='probe'?'server.exe':n.title,exit:'0'})[criterion(n)]||'';
const inbound=n=>s.links.filter(l=>l[1]===n.id&&rule(key(l)).on!==false&&rule(key(l)).when!=='ref');
function explain(n){
 if(n.lib)return 'В модели результат задаётся для проверки веток. Внешние операции не выполняются.';
 const c=criterion(n),v=endpoint(n);
 const lines={
 running:'Дождаться состояния Running в Windows.',stopped:'Дождаться остановки службы.',active:'Проверить состояние active через systemd.',
 process:'Найти процесс «'+v+'» и убедиться, что он работает 3 с.',created:'Достаточно подтверждения создания процесса.',exit:'Дождаться завершения с кодом '+v+'.',
 tcp:'Дождаться TCP-соединения с '+v+'.',http:'Получить ответ 200–299 от '+v+'.',sent:'Система приняла уведомление. Прочтение не проверяется.',
 elapsed:'Подождать '+n.delay+' с.',online:'Выполнить проверочную команду внутри WSL с кодом 0.',archive:'Команда завершилась с кодом 0, архив читается.',event:'Пользователь вошёл в систему.',
 all:'Дождаться всех выбранных веток. Обязательные шаги должны завершиться успешно.',any:'Завершить группу при первом успехе. Остальные шаги продолжаются.'
 };
 return lines[c]
}
function entry(name,k,v,attr='type="text" maxlength="64"'){return '<label>'+name+'<input '+attr+' data-k="'+k+'" value="'+esc(v??'')+'"></label>'}
const number=(name,k,v,max=3600,min=0)=>entry(name,k,v,'type="number" min="'+min+'" max="'+max+'" step="1"');
const toggle=(label,k,on)=>'<label class="row">'+label+'<input type="checkbox" data-k="'+k+'" '+(on?'checked':'')+'></label>';
function evidence(n){
 const r=report[n.id];if(!r)return '';
 return '<div class="proof '+(r.ok?'':'bad')+'"><div class="tag">'+ico(r.ok?'circle-check':'circle-alert')+esc(r.ok?'Успех':r.reason||'Ошибка')+' · '+r.duration+' с</div><span>'+esc(r.proof)+'</span>'+(r.tries>1?'<small>Попыток: '+r.tries+'</small>':'')+'</div>'
}
function conditions(n){
 const c=criterion(n),opts=options(n),label={exit:'Ожидаемый код',tcp:'Хост и порт',http:'Адрес проверки',process:'Имя процесса'}[c];
 const simple=['event','elapsed','all','any'].includes(c)&&!n.lib;
 return '<div class="prop"><small class="warning">Модель · без запуска команд</small>'+(opts.length>1?selectField('Критерий успеха','criterion',Object.fromEntries(opts.map(k=>[k,checks[k]])),c):'<b>'+(n.lib?'Пробный результат':checks[c])+'</b>')+
 (label?entry(label,'endpoint',endpoint(n)):'')+'<div class="helper" data-explain>'+esc(explain(n))+'</div>'+
 (!simple?'<div class="duo three">'+number('Тайм-аут, с','timeout',n.timeout??15,3600,1)+number('Повторы','retry',n.retry??0,5)+number('Пауза, с','interval',n.interval??3,300)+'</div>':'')+
 (n.p&&n.t!=='login'?toggle('Обязателен для группы','required',n.required!==false):'')+
 '</div><div class="prop"><div class="rule"></div>'+
 (!simple?selectField('Событие в модели','test',{ok:'Готово с первой попытки',second:'Готово со второй попытки',error:'Ошибка',timeout:'Нет ответа'},n.test||'ok'):'')+
 toggle('Точка останова','pause',n.pause)+
 '<button class="choice tint" data-a="trial">'+ico('play')+(group(n)?'Проверить группу':'Проверить блок')+'</button>'+(s.links.some(l=>l[0]===n.id)&&!group(n)?'<button data-a="branch">'+ico('workflow')+'Проверить ветку</button>':'')+'<div class="result">'+evidence(n)+'</div></div>'
}
const flexible=n=>!n.profile&&['frame','folder'].includes(n.t);
// Runtime controls are anchored to their owner. Only explicit commands run immediately.
const tr2=(ru,en)=>io.lang?ru:en
const pickList=(ru,en)=>io.lang?ru:en
const nativeButton=(key,caption)=>'<button class="choice" data-native="'+key+'">'+esc(caption)+'</button>'
const hostPlan=h=>s.nodes.filter(a=>under(a,h.id)&&a.t==='svc'&&(node(a.p)?.profile||a.p===h.id||a.planIndex!=null)&&!inbound(a).length)
 .sort((a,b)=>(a.planIndex??1e6)-(b.planIndex??1e6))
function loginNodes(){
 const subs=s.nodes.filter(n=>!n.dry&&!n.profile&&(
    n.t==='folder'&&n.trigger==='При входе'||!n.p&&n.t==='signin'||n.binding&&!group(n)&&base.rules[n.index]?.t===0))
 const rank=n=>n.loginRank??n.index??1e5
 subs.sort((a,b)=>rank(a)-rank(b))
 return [...subs.filter(n=>n.beforeQueue),node(6),...subs.filter(n=>!n.beforeQueue)]
}
function ordered(scope){
 if(scope==='login')return loginNodes()
 if(scope==='queue')return membersOf(6).filter(n=>n.t!=='comment').sort((a,b)=>(a.queueRank??a.step??1e5)-(b.queueRank??b.step??1e5))
 return hostPlan(node(+scope))
}
function sequence(scope,title){
 const rows=ordered(scope)
 const linked=scope==='queue'&&s.links.some(l=>l.every(id=>rows.some(n=>n.id===id))&&rule(key(l)).when!=='ref'&&rule(key(l)).on!==false)
 return '<section class="launchList"><b>'+title+'</b>'+
 (linked?'<small>'+tr2('Порядок определяют связи. Измените их на холсте.','Connections define the order. Edit them on the canvas.')+'</small>':'')+
 rows.map((n,i)=>'<div class="launchRow '+(n.id===6?'queueBoundary':'')+'" data-lane="'+scope+'" data-orderid="'+n.id+'" '+(linked?'':'draggable="true"')+'>'+
 (linked?'':ico('grip-vertical'))+'<button data-visit="'+n.id+'" title="'+esc(n.title)+'"><span>'+esc(n.title)+'</span><small>'+
 esc(!n.on?tr2('Отключено','Disabled'):scope==='login'?n.id===6?tr2('Очередь','Queue'):n.beforeQueue?tr2('До очереди','Before queue'):tr2('После очереди','After queue'):scope==='queue'?(n.delay||0)+' s · '+gateLabels()[n.gate||'time']:n.required===false?'Eco':tr2('Основная','Required'))+'</small></button>'+
 (rows.length<2||linked?'':'<select aria-label="'+tr2('Позиция','Position')+'" data-position="'+n.id+'">'+rows.map((_,j)=>'<option value="'+j+'" '+(i===j?'selected':'')+'>'+(j+1)+'</option>').join('')+'</select>')+'</div>').join('')+
 (!rows.length?'<small>'+tr2('Добавьте действие кнопкой + на карточке.','Use + on the card to add a step.')+'</small>':'')+'</section>'
}
function reorder(scope,id,to){
 const list=ordered(scope),from=list.findIndex(a=>a.id===id)
 if(from===to||from<0||to<0||to>=list.length)return
 remember();list.splice(to,0,list.splice(from,1)[0])
 const boundary=list.findIndex(a=>a.id===6)
 list.forEach((a,i)=>{
   if(scope==='login'){if(a.id!==6){a.loginRank=i;a.beforeQueue=i<boundary}}
   else if(scope==='queue')a.queueRank=i
   else a.planIndex=i
 })
 const top=aside.scrollTop;finish(tr2('Порядок изменён в черновике','Draft order updated'));aside.scrollTop=top
}
let laneDrag=null
aside.addEventListener('dragstart',e=>{
 const row=e.target.closest('[data-lane]')
 if(!row||!row.draggable)return
 laneDrag=[row.dataset.lane,+row.dataset.orderid];e.dataTransfer.effectAllowed='move';e.dataTransfer.setData('text/plain',row.dataset.orderid)
})
aside.addEventListener('dragover',e=>{
 const row=e.target.closest('[data-lane]')
 if(!row||laneDrag?.[0]!==row.dataset.lane)return
 e.preventDefault();row.classList.add('landing')
})
aside.addEventListener('dragleave',e=>e.target.closest('[data-lane]')?.classList.remove('landing'))
aside.addEventListener('dragend',()=>{laneDrag=null;aside.querySelectorAll('.landing').forEach(el=>el.classList.remove('landing'))})
aside.addEventListener('drop',e=>{
 const row=e.target.closest('[data-lane]')
 if(!row||laneDrag?.[0]!==row.dataset.lane)return
 e.preventDefault();const [lane,id]=laneDrag;laneDrag=null;row.classList.remove('landing')
 reorder(lane,id,ordered(lane).findIndex(a=>a.id===+row.dataset.orderid))
})
function distributionTools(n){
 const m=io.current(n.host),live=io.live()
 return sequence(n.id,tr2('Службы и таймеры','Services and timers'))+
 '<button class="choice tint" data-unitadd="'+n.id+'">'+ico('plus')+tr2('Служба или таймер','Service or timer')+'</button>'+
 '<details><summary>'+tr2('До входа в Windows','Before Windows sign-in')+'</summary><div class="prop"><small>'+tr2('Системная задача · применяется отдельно с подтверждением','System task · separate confirmation')+'</small>'+
 (m?.boot?nativeButton('unboot',tr2('Удалить задачу','Remove task')):'')+
 '<select data-boot>'+[0,15,30,60,120].map(v=>'<option value="'+v+'">'+v+' s</option>').join('')+'</select>'+
 nativeButton('boot',m?.boot?tr2('Изменить задержку','Update delay'):tr2('Включить до входа','Enable before sign-in'))+'</div></details>'+
 nativeButton('check',tr2('Проверить сохранённый план','Check saved plan'))+
 (live.hasProfile&&live.profileName===n.host?'<details><summary>'+tr2('Управление профилем','Profile controls')+'</summary><div class="prop">'+
 pickList(['Запуск','Eco','Перезапуск','Остановить','Состояние'],['Start','Eco','Restart','Stop','Status']).map((v,i)=>nativeButton('profile'+i,v)).join('')+
 '<small data-report>'+esc((live.report||[]).join(' · '))+'</small></div></details>':'')
}
function liveTools(){
 const f=io.live().flow
 return (f.running?'<b>'+esc(f.workflow||tr2('Очередь Pulse','Pulse queue'))+' · #'+esc(f.current||String(f.index+1))+'</b>'+
 (f.workflow?nativeButton(f.paused?'resume':'pause',f.paused?tr2('Продолжить','Resume'):tr2('Пауза','Pause'))+(f.paused?nativeButton('step',tr2('Шаг','Step')):''):'')+
 nativeButton('stop',tr2('Остановить','Stop')):'')+
 (f.result?'<small>'+esc(f.result)+'</small>':'')+
 (f.workflow?'<small>'+esc(Object.entries(f.vars||{}).map(([k,v])=>k+' = '+v).join(' · '))+'</small>'+
 (f.trace||[]).slice(-5).reverse().map(([path,value])=>'<small>#'+esc(path)+' · '+esc(value)+'</small>').join(''):'')
}
function launchTools(n){
 const login=sequence('login',tr2('При входе в Windows','At Windows sign-in'))
 if(n.id!==6)return login
 const queue=ordered('queue')
 return sequence('queue',tr2('Шаги очереди','Queue steps'))+
 '<small>'+queue.length+' / 64 · ≥ '+queue.reduce((t,x)=>t+(x.on?x.delay||0:0),0)+' s</small>'+
 (queue.length?nativeButton('runQueue',tr2('Запустить очередь','Run queue')):'')+login
}
const gateLabels=()=>({time:tr2('Задержка','Delay'),ready:tr2('Готовность предыдущего','Previous ready'),cpu:'CPU ≤ %',ram:tr2('Свободно ≥ MiB','Free ≥ MiB'),net:tr2('Есть сеть','Network online'),port:tr2('Локальный TCP','Local TCP')})
function execution(n){
 const queue=under(n,6)
 const gate=n.gate||'time'
 return '<section class="prop runtime"><b>'+tr2('Выполнение','Execution')+'</b>'+
 (n.t==='wait'?'':number(tr2('Задержка, с','Delay, s'),'delay',n.delay||0))+
 selectField(tr2('Условие старта','Start gate'),'gate',gateLabels(),gate)+
 (['cpu','ram','port'].includes(gate)?number(gateLabels()[gate],'limit',n.limit??50,gate==='cpu'?100:65535,gate==='port'?1:0):'')+
 number(tr2('Таймаут, с','Timeout, s'),'timeout',n.timeout||90,3600,1)+
 (queue?toggle(tr2('Пропустить при ошибке','Skip on failure'),'skip',!!n.skip):'')+
 (n.t==='note'?selectField(tr2('Доставка','Delivery'),'delivery',{windows:'Windows',silent:tr2('Без звука','Silent'),tray:tr2('Трей','Tray')},n.delivery||'windows')+
 (queue?'':toggle(tr2('Подставлять переменные','Expand variables'),'format',!!n.format)):'')+
 (n.origin?'<small>'+tr2('Перенесено из автозагрузки. Восстановление — в исходной записи.','Transferred from Startup. Restore in the original entry.')+'</small>':'')+'</section>'
}
function triggerFields(n){
 const t=[0,1,2,3,4,5,6,7].find(i=>triggerName(i)===n.trigger)
 const env=n.sourceHost||''
 let html=''
 if(t===6||t===2||n.legacy){
    html+=selectField(tr2('Источник','Source'),'sourceHost',Object.fromEntries([...(t===6?[]:[['','Windows']]),...[...new Set([...distros,env].filter(Boolean))].map(x=>[x,x])]),env)
 }
 if(t===4)html+=entry(tr2('Процесс при запуске','Process to watch'),'watchApp',n.watchApp,'maxlength="1024"')
 if(t===3||n.condition===2)html+=number(tr2('Занято ОЗУ выше, %','Memory above, %'),'pressure',n.pressure??85,100,1)
 if(t===2||n.legacy&&[n.condition===3,n.op1===1,n.op2===1].some(Boolean)){
   const labels=env?listUnits(env).map(x=>[x,x]):records.services.map(a=>[a[1],a[0]])
   html+=selectField(tr2('Служба','Service'),'watchUnit',Object.fromEntries([[n.watchUnit||'',n.watchUnit||'—'],...labels]),n.watchUnit||'')
 }
 if(!n.legacy&&[0,1,4,5].includes(t))html+=toggle(tr2('Условие по ОЗУ','Memory condition'),'memoryCondition',n.condition===2)
 return html
}
function simpleRule(n){
 const all=pickList(['Запустить WSL','Запустить службу','Уведомить','Приложение','Скрипт','Проверить','Остановить WSL'],['Start WSL','Start service','Notify','Launch app','Script','Check','Stop WSL'])
 const actions=Object.fromEntries(all.map((v,i)=>[i,v]).filter(([i])=>n.sourceHost||[1,2,3].includes(i)))
 const cond=pickList(['Всегда','WSL выключена','Порог ОЗУ','Служба выключена','WSL работает'],['Always','WSL stopped','Memory threshold','Service stopped','WSL running'])
 return '<div class="prop">'+entry(tr2('Название','Name'),'title',n.title,'maxlength="100"')+toggle('Включено','on',n.on)+
 selectField('Запуск','trigger',choices([0,1,2,3,4,5,6].map(triggerName)),n.trigger)+(n.trigger===triggerName(1)?entry('Ежедневно','atTime',n.atTime,'type="time"'):'')+
 selectField(tr2('Условие','Condition'),'condition',Object.fromEntries(cond.map((v,i)=>[i,v]).filter(([i])=>n.sourceHost||[0,2,3].includes(i))),String(n.condition))+
 triggerFields(n)+selectField(tr2('Действие','Action'),'op1',actions,String(n.op1))+
 selectField(tr2('Затем','Then'),'op2',{'-1':'—',...actions},String(n.op2))+
 ([n.op1,n.op2].includes(3)?entry('EXE','path',n.path,'maxlength="1024"')+nativeButton('browse',tr2('Выбрать EXE','Choose EXE')):'')+
 ([n.op1,n.op2].includes(4)?selectField(tr2('Скрипт','Script'),'builtin',io.templates().slice(-3),String(n.builtin)):'')+
 '<button data-condition-check="1">'+tr2('Проверить условие','Test condition')+'</button><small data-condition-result></small>'+
 removeRule(n)+'</div>'
}
function removeRule(n){
 return '<button class="danger" data-delete-rule="'+n.id+'">'+ico('trash-2')+tr2('Удалить сценарий','Delete workflow')+'</button>'
}
function loadMeta(n,r){
 Object.assign(n,{condition:r.c,pressure:r.limit,watchApp:r.triggerApp||r.app||'',watchUnit:r.unit||'',sourceHost:r.windows?'':r.machine||''})
 if(!r.graph)Object.assign(n,{op1:r.a,op2:r.next,builtin:r.script,path:r.app||''})
}
function hydrateStep(n,x){
 if(!x)return
 for(const field of ['gate','limit','skip','delivery','format','origin'])if(x[field]!==undefined)n[field]=x[field]
 if(n.t==='custom')n.raw=structuredClone(x)
}
const timingFields=['gate','limit','skip','delivery','format']
function copyTiming(n,x){
 for(const prop of timingFields)if(n[prop]!==undefined)x[prop]=n[prop]
 return x
}
const kindsAdvanced=['probe','compare','logic','branch','log','builtin','repeat','parallel','sub']
const advancedNames=()=>pickList(['Датчик','Сравнение','Логика','Развилка','Запись в журнал','Встроенный скрипт','Повтор','Параллельные ветви','Подграф'],['Sensor','Comparison','Logic','Branch','Log entry','Built-in script','Repeat','Parallel branches','Subgraph'])
const proOptions=()=>Object.fromEntries(kindsAdvanced.map((k,i)=>[k,advancedNames()[i]]))
function technical(x,path='',len=0){
 const type=x.kind,prefix=path?'raw.'+path+'.':'raw.'
 const field=(k,label,opts)=>opts?selectField(label,prefix+k,opts,String(x[k]??''),'tech'):
  '<label>'+label+'<input data-tech="'+prefix+k+'" '+(typeof x[k]==='number'?'type="number" step="1"':'type="text"')+' value="'+esc(x[k]??'')+'"></label>'
 const options=Object.fromEntries([[-1,tr2('Конец','End')],...Array.from({length:len},(_,i)=>[i,'#'+(i+1)])])
 let out=field('name',tr2('Название','Name'))
 if(path)out+=field('delay',tr2('Задержка, с','Delay, s'))+field('timeout',tr2('Таймаут','Timeout'))+field('gate',tr2('Условие','Gate'),gateLabels())+field('limit',tr2('Порог','Threshold'))+
 field('okTo',tr2('Успех','Success'),options)+field('failTo',tr2('Ошибка','Failure'),{'':'—',...Object.fromEntries(Object.entries(options).filter(([k])=>k!=='-1'))})
 if(type==='probe')out+=field('sensor',tr2('Датчик','Sensor'),io.sensors())+(['appUp','unitUp','serviceUp'].includes(x.sensor)?field('subject',tr2('Объект','Subject')):'')
 if(type==='probe'&&['number','tcp','bool'].includes(x.sensor)||type==='compare')out+=field('value',tr2('Значение','Value'),x.sensor==='bool'?{'true':'True','false':'False'}:null)
 if(['builtin','distro','unit','script'].includes(type)||['unitUp','distroUp','wslFree','uptime'].includes(x.sensor))out+=field('machine','WSL',choices([...new Set([x.machine,...distros].filter(Boolean))]))
 if(type==='builtin')out+=field('script',tr2('Скрипт','Script'),io.templates().slice(-3))
 if(['compare','branch','logic'].includes(type))out+=field('arg',tr2('Вход','Input'))
 if(type==='compare')out+=field('op',tr2('Сравнение','Comparison'),{gt:'>',ge:'≥',lt:'<',le:'≤',eq:'=',ne:'≠'})
 if(type==='logic')out+=field('op',tr2('Логика','Logic'),{and:'AND',or:'OR',not:'NOT'})+(x.op==='not'?'':field('arg2',tr2('Второй вход','Second input')))
 if(['probe','compare','logic'].includes(type))out+=field('out',tr2('Результат','Output'))
 if(type==='repeat')out+=field('loops',tr2('Повторы','Repeats'))+field('interval',tr2('Интервал, с','Interval, s'))
 if(type==='app')out+=field('args',tr2('Аргументы','Arguments'))
 if(type==='note')out+=field('delivery',tr2('Канал','Channel'),{windows:'Windows',silent:'Silent',tray:'Tray'})
 for(const [j,g] of (x.parts||[]).entries()){
   const sub=(path?path+'.':'')+'parts.'+j
   out+='<section class="launchList"><b>'+esc(g.name)+'</b>'+field('parts.'+j+'.startAt',tr2('Начало','Start'),Object.fromEntries(g.graph.map((_,i)=>[i,'#'+(i+1)])))+
    g.graph.map((r,i)=>'<details><summary>#'+(i+1)+' · '+esc(r.name)+'</summary>'+technical(r,sub+'.graph.'+i,g.graph.length)+'</details>').join('')+
    (g.graph.length<20?'<div class="row"><select data-kind>'+['probe','compare','logic','branch','log','note','wait'].map(k=>'<option value="'+k+'">'+esc(proOptions()[k]||k)+'</option>').join('')+'</select><button data-append="'+sub+'">'+ico('plus')+'</button></div>':'')+'</section>'
 }
 return '<div class="prop">'+out+'</div>'
}
function changeTechnical(el){
 const n=node(s.sel),parts=el.dataset.tech.split('.'),key=parts.pop()
 let dest=n;for(const k of parts)dest=dest[k]
 const v=el.value
 remember()
 if(key==='failTo'&&v==='')delete dest[key]
 else dest[key]=['okTo','startAt','failTo','timeout','delay','script','loops','interval','limit','value'].includes(key)?(key==='value'&&dest.sensor==='bool'?v==='true':Math.trunc(+v)):v
 if(key==='sensor'){
    const host=['unitUp','distroUp','wslFree','uptime'].includes(v)
    dest.machine=host?dest.machine||distros[0]||'':''
    if(v==='bool')dest.value=false
    if(v==='number'||v==='tcp')dest.value=v==='tcp'?8080:0
 }
 if(key==='script'&&dest.kind==='builtin'){dest.name=io.templates().slice(-3)[+v];dest.timeout=+v===1?950:90;if(dest===n.raw)n.timeout=dest.timeout}
 if(key==='machine'&&dest.kind==='distro')dest.name=v
 if(dest===n.raw)n.title=dest.name
 if(['sensor','script','op','name'].includes(key)){
    const pos=aside.scrollTop;finish(tr2('Черновик изменён','Draft updated'));aside.scrollTop=pos
 }else{save();status(tr2('Черновик изменён','Draft updated'))}
}
function newRaw(kind){
 const row={kind,on:true,machine:'',name:proOptions()[kind]||kind,delay:0,gate:'time',limit:50,skip:false,timeout:90,args:'',origin:''}
 if(kind==='probe')Object.assign(row,{sensor:'cpu',out:'cpu'+s.next})
 if(kind==='compare')Object.assign(row,{op:'ge',arg:'load',value:80,out:'high'+s.next})
 if(kind==='logic')Object.assign(row,{op:'and',arg:'a',arg2:'b',out:'both'+s.next})
 if(kind==='branch')row.arg='high'
 if(kind==='builtin')Object.assign(row,{script:0,machine:distros[0]||'',name:io.templates().at(-3)})
 if(kind==='log')row.format=true
 if(['sub','parallel','repeat'].includes(kind)){
    row.parts=Array.from({length:kind==='parallel'?2:1},(_,i)=>({name:row.name+' '+(i+1),on:true,v:2,startAt:0,graph:[{...newRaw('log'),okTo:-1}]}))
    if(kind==='repeat')Object.assign(row,{loops:2,interval:1})
 }
 return row
}
function importWorkflow(r,index){
 const previous=index>=0?s.nodes.find(a=>a.binding&&a.index===index):null
 if(index>=0&&!previous)return status(tr2('Сценарий изменился','Workflow changed'))
 if(previous&&!flexible(previous))return status(tr2('Выберите отдельный сценарий','Select a standalone workflow'))
 if(s.nodes.length+(r.graph?.length||0)>=2048)return
 remember()
 const g=previous||make(s.next++,'folder',20,30,0,r.name)
 if(previous){
   erase(s.nodes.filter(n=>under(n,g.id)).map(n=>n.id))
   s.links=s.links.filter(l=>{if(l[1]!==g.id)return true;delete s.rules[key(l)];return false})
 }else{
   const first=children(0)
   g.y=Math.max(40,...first.map(a=>a.y+size(a).h+44));s.nodes.push(g)
 }
 Object.assign(g,{title:r.name,on:false,open:true,trigger:triggerName(r.t),atTime:r.time,beforeQueue:!!r.beforeQueue,legacy:!r.graph,template:structuredClone(r)})
 loadMeta(g,r)
 if(r.t===0){s.links.push([1,g.id]);s.rules['1-'+g.id]={when:'start',delay:0}}
 if(r.graph)loadSteps(g.id,r.graph,r)
 s.sel=g.id;s.page='setup';s.panel=true;makeRoom(g);finish(tr2('Добавлен выключенный черновик','Disabled draft added'));focusCard(g)
}
function focusCard(n){
 if(!n)return
 reveal(n.id)
 const pos=at(n),d=size(n)
 zoom=Math.max(.44,Math.min(1, (view.clientWidth-48)/d.w,(view.clientHeight-48)/d.h))
 tx=24-pos.x*zoom;ty=24-pos.y*zoom;camera()
 aside.scrollTop=0
}
function focus(intent){
 if(!intent||pending)return
 if(intent.value)return importWorkflow(intent.value,intent.index??-1)
 const n=intent.queue?node(6):intent.host?s.nodes.find(x=>x.host===intent.host):intent.index!=null?s.nodes.find(x=>x.binding&&x.index===intent.index):node(intent.id||1)
 if(intent.script&&n){adding={p:n.id};insert('cmd');const a=node(s.sel);a.env=intent.script;a.detail='';a.title=tr2('Скрипт WSL','WSL script');a.gate='ready';finish(tr2('Укажите путь','Enter a path'));return focusCard(a)}
 focusCard(n||node(1))
}
function runNative(k,n){
 const machine=n.host
 if(k==='boot'||k==='unboot')return io.exec('boot',{machine,delay:k==='unboot'?-1:Number(q('[data-boot]').value)})
 if(k==='check')return io.exec('check',{machine})
 if(k.startsWith('profile'))return io.exec('control',{index:Number(k.slice(7)),machine})
 if(['resume','pause','step','stop'].includes(k))return io.exec('flow',{op:k})
 if(k==='manual'||k==='runQueue'){
   if(identity()!==savedKey||stale||changeBase(io.read()))return status(tr2('Сначала примените изменения','Apply changes first'))
   if(io.live().flow.running)return status(tr2('Идёт выполнение','Already running'))
   if(k==='runQueue')return io.exec('flow',{op:'start',old:base.steps})
   const r=base.rules[n.index]
   if(!r?.on||r.t!==7)return status(tr2('Включите ручной сценарий','Enable manual workflow'))
   return io.exec('runManual',{index:n.index,rule:r,breaks:membersOf(n.id).filter(a=>a.pause&&a.step!=null).map(a=>String(a.step+1))})
 }
 return io.action(k,n,base,answerFile)
}

function componentBox(row){
 const step=row||newRaw('note')
 if(!row)step.name=tr2('Готово','Ready')
 return '<details class="component"><summary>'+tr2('Компонент JSON','JSON component')+'</summary><small>'+
 tr2('Версия 1 · добавляется выключенный черновик','Version 1 · adds a disabled draft')+'</small>'+
 '<textarea spellcheck="false" maxlength="16000">'+esc(JSON.stringify({version:1,step},null,2))+'</textarea>'+
 '<button data-json-add="1">'+tr2('Добавить копию','Add copy')+'</button></details>'
}
function compiledGroup(n){
 const {layout,rules}=compileBoard()
 return rules[layout.nodes.find(x=>x.id===n.id)?.index]
}
function testForm(){
 return '<details class="testRoute"><summary>'+tr2('Проверка маршрута','Test route')+'</summary><div class="prop">'+
 '<label>CPU %<input type="number" min="0" max="100" value="35" data-sample-cpu></label>'+
 '<label>RAM %<input type="number" min="0" max="100" value="70" data-sample-ram></label>'+
 selectField(tr2('Результат шага','Step outcome'),'event',{ok:tr2('Успех','Success'),fail:tr2('Сбой','Failure'),timeout:tr2('Таймаут','Timeout'),cancel:tr2('Отмена','Cancel')},'ok','sandbox')+
 '<label>'+tr2('Номер шага','Step number')+'<input data-sample-index type="number" min="1" max="20" value="1"></label>'+
 '<button data-preview-route="1">'+tr2('Рассчитать без запуска','Preview without running')+'</button><small role="status"></small></div></details>'
}
function testRoute(n,b){
 const box=b.closest('details'),out=box.querySelector('small')
 try{
   const r=compiledGroup(n)
   if(!r?.graph)throw Error(tr2('Добавьте шаги в исполняемый сценарий','Add steps to an executable workflow'))
   const mode=box.querySelector('select').value,i=+q('[data-sample-index]').value-1
   if(mode!=='ok'&&!r.graph[i])throw Error(tr2('Укажите номер шага','Check the step number'))
   const clamp=v=>Math.min(100,Math.max(0,+v))
   const args={failed:new Set(mode==='fail'?[i]:[]),timeoutAt:mode==='timeout'?i:-1,cancelAt:mode==='cancel'?i:-1,sample:{cpu:clamp(q('[data-sample-cpu]').value),memory:clamp(q('[data-sample-ram]').value)}}
   const sim=io.simulate(r,args)
   out.textContent=[sim.result.map(x=>'#'+(x.i+1)+' '+r.graph[x.i].name+(x.bad?' ×':x.no?' · 0':' ✓')+(x.warning?' · '+x.warning:'')).join(' → '),
    sim.delay+' s',...Object.entries(sim.vars).map(([k,v])=>k+' = '+v),...sim.messages.map(x=>x[1])].join('\n')
 }catch(e){out.textContent=e.message}
}
function jsonCopy(b){
 const n=node(s.sel),parent=flexible(n)&&!n.legacy?n:node(n.p)
 try{
   const x=io.parseComponent(b.parentElement.querySelector('textarea').value,parent?membersOf(parent.id).length:0)
   if(!parent||parent.t!=='folder'||parent.profile||parent.legacy)return importWorkflow({name:x.name,t:7,a:2,c:0,next:-1,windows:true,machine:'',on:false,v:1,graph:[x]},-1)
   if(s.nodes.length>=2048)return
   remember()
   const list=membersOf(parent.id),last=list.at(-1),top=Math.max(65,...children(parent.id).map(a=>a.y+size(a).h+20))
   loadSteps(parent.id,[x])
   const a=s.nodes.at(-1);delete a.step;a.y=top;parent.on=false;parent.open=true
   if(last&&!s.links.some(l=>l[0]===last.id)){
     s.links.push([last.id,a.id]);s.rules[last.id+'-'+a.id]={when:'success',delay:0}
   }
   s.sel=a.id;makeRoom(parent);finish(tr2('Добавлена копия · сценарий отключён','Copy added · workflow disabled'));focusCard(a)
 }catch{status(tr2('Проверьте JSON компонента и число шагов','Check component JSON and step count'))}
}
function groupForm(n){
 const exec=n.t==='folder',ls=links(n.id),has=ls.length>0;
 return '<div class="prop">'+entry('Название группы','title',n.title,'maxlength="24"')+
 '<div class="deploy">'+toggle('Режим сценария','scenario',exec)+(exec?toggle('Включено','on',n.on):'')+
 (n.binding&&!exec?'<small class="warning">Сценарий будет отключён. Шаги сохранятся.</small>':'')+
 (exec&&!n.binding?toggle('Только моделирование','dry',!!n.dry):'')+
 (exec?selectField('Запуск','trigger',choices([...new Set([...Array.from({length:8},(_,i)=>triggerName(i)),'По связи',n.trigger].filter(Boolean))]),n.trigger||'Вручную')+
 triggerFields(n)+(n.trigger==='При входе'?toggle('Перед очередью Pulse','beforeQueue',n.beforeQueue):'')+
 (n.trigger==='По расписанию'?entry('Ежедневно','atTime',n.atTime||'09:00','type="time"'):'')+
 (n.trigger==='По связи'&&!inbound(n).length?'<small>Подключи выход другого блока к левому порту группы.</small>':'')+
 selectField('Группа готова','criterion',{all:'Все обязательные шаги',any:'Хотя бы один шаг'},criterion(n))+
 '<button class="choice tint" data-a="trial">'+ico('play')+'Проверить сценарий</button><div class="result">'+evidence(n)+'</div>':
 '<div class="groupNote">Для порядка на холсте. Включи режим сценария, чтобы задать триггер и общий результат.</div>')+
 (has&&exec?'<small>При выключении режима внешние связи группы станут привязками.</small>':'')+
 '</div><button class="choice" data-a="inside">'+ico('plus')+'Добавить в группу</button>'+
 '<button class="choice" data-fold="'+n.id+'">'+ico('layers')+(n.open?'Свернуть':'Раскрыть')+'</button>'+
 (!exec&&!n.binding?'<button class="choice" data-a="ungroup">'+ico('ungroup')+'Разгруппировать</button>':'')+
 (!children(n.id).length?'<button class="danger" data-a="remove">'+ico('trash-2')+'Удалить пустую группу</button>':'')+
 (exec?testForm()+componentBox()+'<div data-live-run>'+liveTools()+'</div><details><summary>'+tr2('Действия и условия','Actions and conditions')+'</summary><div class="presets">'+kindsAdvanced.map((k,i)=>'<button data-technical="'+k+'">'+ico('plus')+advancedNames()[i]+'</button>').join('')+'</div></details>':'')+
 (n.binding||n.template?removeRule(n)+(n.binding&&n.trigger==='Вручную'?'<button data-native="manual">Выполнить</button>':''):'')+'</div>'+childList(n)+(has?'<div class="connected">'+ls.map(line).join('')+'</div>':'')
}
function extra(n){
 const t=n.t,d=defs[t],parts=[];
 const one=(label,key,array)=>selectField(label,key,choices(array),n[key]||array[0]);
 if(d?.field)parts.push(Array.isArray(d.def)?one(d.field,'value',d.def):entry(d.field,'value',n.value,String(t)==='clock'?'type="time"':'maxlength="64"'));
 if(t==='clock')parts.push(one('Повторять','period',['Каждый день','По будням','По выходным']));
 if(t==='procEvent')parts.push(one('Событие','state',['Запуск','Завершение']));
 if(t==='svcEvent')parts.push(one('Событие','state',['Работает','Остановлена','Ошибка']));
 if(t==='loadEvent')parts.push(number('Порог, %','threshold',n.threshold??80,100,1),number('Длительность, с · Модель','duration',n.duration??30));
 if(t==='usage')parts.push(n.value==='RAM'?number('Свободно, MiB ≥','free',n.free??1024,65535,1):number('Порог, % ≤','threshold',n.threshold??80,100));
 if(t==='network')parts.push('<small>Windows · Сеть доступна. Узел · Только моделирование</small>');
 if(t==='container')parts.push(one('Действие','action',['Запустить','Остановить','Перезапустить']));
 if(t==='file')parts.push(one('Действие','action',['Создать папку','Копировать','Переместить']),entry('Назначение','destination',n.destination||'~/archive'));
 if(t==='power')parts.push(number('Длительность, мин','minutes',n.minutes??30,1440));
 if(t==='http')parts.push(one('Метод','method',['GET','POST','PUT']),entry('Тело запроса','body',n.body||'{}'));
 if(t==='variable'||t==='compare')parts.push(entry('Значение','data',n.data||'0'));
 if(t==='custom')parts.push(entry('Входной параметр','param',n.param||'input'),entry('Выход','output',n.output||'result'));
 if(['wslevent','distro','backup'].includes(t))parts.push(one('Дистрибутив','machine',distros));
 if(t==='gate')parts.push(selectField('Объединение','join',{and:'AND · все входы',or:'OR · любой вход'},n.join||'and'));
 if(t==='reference')parts[0]=one('Группа','value',s.nodes.filter(group).map(a=>a.title));
 if(t==='cmd')parts.push(one('Среда','env',['Windows',...distros]),'<small class="warning">'+(n.env==='Windows'?'PowerShell · только моделирование':'WSL · /path/to/script')+'</small>');
 if(t==='task')parts.push(one('Действие','action',['Запустить','Включить','Отключить']));
 if(!executable.has(t)&&!group(n))parts.push('<small class="warning">Только моделирование · без выполнения</small>');
 return parts.join('')
}
function serviceForm(n){
 const linux=n.t==='svc',list=linux?listUnits(n.machine):catalogs.ws;
 if(linux&&(node(n.p)?.host||node(n.p)?.profile||n.planIndex!=null)){
   return '<div class="prop">'+entry(tr2('Юнит systemd','systemd unit'),'unit',n.unit,'list="planUnits" maxlength="255"')+
    '<datalist id="planUnits">'+list.map(x=>'<option value="'+esc(x)+'"></option>').join('')+'</datalist>'+
    '<small>'+tr2('Служба или таймер · system/имя.service или user/имя.timer','Service or timer · system/name.service or user/name.timer')+'</small></div>'
 }
 return '<div class="prop">'+selectField('Среда службы','serviceEnv',choices(['Windows',...distros]),linux?n.machine:'Windows')+
 (linux?selectField('Юнит systemd','unit',choices([...new Set([n.unit||units[0],...list])]),n.unit||units[0])+
 '<small>'+esc(n.unit||units[0])+' · '+(n.scope==='system'?'система':'пользователь')+'</small>'+
 selectField('Действие','detail',choices(['Запустить','Перезапустить','Остановить']),n.detail):
 winSettings(n))+'</div>'
}
function appForm(n){
 return '<div class="prop">'+entry('Приложение','title',n.title,'maxlength="36"')+
 entry('Путь к EXE','path',n.path||'','maxlength="1024"')+'<button data-native="browse">Выбрать EXE</button>'+selectField('Способ запуска','mode',choices([...(n.p?['В составе группы']:[]),'По связи','Вручную','Windows','Pulse']),n.mode||'По связи')+
 entry('Аргументы','args',n.args||'')+
 '<small>'+esc(({Windows:'Штатная автозагрузка Windows. Pulse не запускает повторно.',Pulse:'Запуск через Pulse при входе.',Вручную:'Отдельный запуск из редактора.','В составе группы':'Запуск в рамках родительской группы.'})[n.mode]||'Действие запускается входящим сигналом.')+'</small></div>'
}
function params(n){
 if(n.id===11)return launchTools(n)+'<div class="sign"><b>Automatic sign-in · '+esc(base.login)+'</b><button data-native="login">Управление</button></div><div class="prop">'+links(n.id).map(line).join('')+'<button class="choice" data-a="next">'+ico('plus')+'Добавить действие</button></div>';
 if(n.host&&!n.managed)return '<div class="proof"><b>'+esc(n.host)+'</b>'+statusOf(n)+' · Внешнее управление</div>';
 if(n.profile)return '<div class="prop">'+childList(n)+'<button data-a="inside">Добавить блок</button></div>';
 if(n.raw)return '<div class="prop">'+toggle('Включено','on',n.on)+technical(n.raw)+execution(n)+toggle('Точка останова','pause',n.pause)+'<button class="danger" data-a="remove">'+ico('trash-2')+'Удалить блок</button></div>'
 if(n.legacy)return simpleRule(n)
 if(flexible(n))return groupForm(n);
 const lock=n.fixed,ls=links(n.id);
 return '<div class="prop">'+(lock?'':toggle('Включено','on',n.on))+
 (n.host?toggle('При входе','login',n.login)+toggle('Поддерживать работу','keep',n.keep)+toggle('Восстанавливать','recover',n.recover)+number('Задержка, с','seconds',n.seconds,300)+distributionTools(n):'')+
 (n.id===1?launchTools(n)+'<div class="proof"><b>WSL Pulse · '+(base.pulse?'вкл.':'выкл.')+'</b><button data-native="pulse">Запуск при входе</button></div>':'')+
 (n.id===6?'<div data-live-run>'+liveTools()+'</div>'+launchTools(n):'')+
 (n.profile||n.id===1?childList(n):'')+
 (['queue','folder','cmd','note','probe','backup'].includes(n.t)||n.lib?entry('Название','title',n.title,'maxlength="24"'):'')+
 (['cmd','note'].includes(n.t)?entry(n.t==='cmd'?'Команда':'Текст','detail',n.detail):'')+extra(n)+
 (n.binding&&!group(n)?removeRule(n)+(base.rules[n.index]?.t===7?'<button data-native="manual">Выполнить</button>':''):'')+
 (!group(n)&&!n.fixed&&!n.origin&&!node(n.p)?.profile&&!(n.t==='svc'&&node(n.p)?.host)&&defs[n.t]?.cat!==0||n.origin?execution(n):'')+
 (n.t==='svc'&&(node(n.p)?.profile||node(n.p)?.host)?toggle('Обязательный шаг','required',n.required!==false):'')+
 (n.t==='note'?'<button class="choice" data-a="var">'+ico('braces')+'Вставить результат</button><small>{{result}} — результат входящего шага</small>':'')+
 (['ws','svc'].includes(n.t)?serviceForm(n):['app','auto'].includes(n.t)?appForm(n):'')+(n.t==='wait'?number('Длительность, с','delay',n.delay):'')+
 (group(n)?'<button class="choice" data-a="inside">'+ico('plus')+'Добавить в группу</button>':'')+
 '</div><div class="prop"><div class="connected"><small>Связи · '+ls.length+'</small>'+ls.map(line).join('')+'</div>'+
 '<label>Добавить связь<select data-to="yes"><option value="">Выбери получателя…</option>'+s.nodes.filter(o=>!conflict(n.id,o.id)).map(o=>'<option value="'+o.id+'">'+esc((o.p?node(o.p).title+' / ':'')+o.title)+'</option>').join('')+'</select></label>'+
 '<button class="choice" data-a="next">'+ico('corner-down-right')+'Следующий шаг</button>'+
 (!lock&&!n.origin&&(!group(n)||n.t==='folder'&&!children(n.id).length)&&n.t!=='start'?'<button class="danger" data-a="remove">'+ico('trash-2')+'Удалить блок</button>':'')+'</div>'
}
function childList(n){return '<div class="list">'+children(n.id).map(a=>'<button data-visit="'+a.id+'">'+ico(types[a.t][0])+esc(a.title)+'</button>').join('')+'</div>'}
let samples={};
function gate(n,cls){
 const active=n.join==='and';
 return '<div class="'+cls+'">'+['and','or'].map((m,i)=>'<button data-gate="'+m+'" data-join="'+n.id+'" aria-pressed="'+(i?!active:active)+'" aria-label="'+(i?'OR · Любая':'AND · Все')+'">'+m.toUpperCase()+(cls==='gate'?(i?' · любая':' · все'):'')+'</button>').join('')+'</div>'
}
function gatePanel(n){
 const list=inbound(n);if(list.length<2)return '';
 const and=n.join==='and',hit=l=>samples[key(l)]??(list.indexOf(l)===0),num=list.filter(hit).length,ok=and?num===list.length:num>0;
 return '<div class="linked"><b>Входящие связи · '+list.length+'</b>'+gate(n,'gate')+
 '<small>Пример сигналов · нажми для смены</small>'+list.map(l=>'<div class="toggleMap"><span>'+esc(node(l[0]).title)+'</span><button data-sample="'+key(l)+'" class="'+(hit(l)?'sub':'')+'">'+(hit(l)?'Пришёл':'Ждём')+'</button></div>').join('')+
 '<div class="example"><b>'+(ok?'Запуск':'Ожидание')+' · '+num+' из '+list.length+'</b><br>'+(and?'Нужны все сигналы.':'Достаточно первого сигнала.')+' Блок сработает один раз за проход.</div></div>'
}
function multiple(){
 const members=multi.map(node),canGroup=members.every(n=>n.p===members[0].p);
 return '<div class="intro"><h2>Выбрано · '+members.length+'</h2></div><div class="list">'+members.map(a=>'<button data-visit="'+a.id+'">'+ico(types[a.t][0])+esc(a.title)+'</button>').join('')+'</div><div class="prop">'+
 '<button class="choice tint" data-a="group" '+(canGroup?'':'disabled')+'>'+ico('group')+'Группа · Ctrl+G</button>'+(canGroup?'':'<small>Для объединения выбери соседние блоки одного уровня.</small>')+
 '<button class="choice" data-a="duplicate">'+ico('copy')+'Дублировать</button><button class="danger" data-a="remove">'+ico('trash-2')+'Удалить выбранное</button><small class="keys">Ctrl + ЛКМ · изменить выбор<br>Esc · снять выделение</small></div>'
}
function inspector(){
 aside.classList.toggle('library',!!adding);
 q('[data-a=add]').setAttribute('aria-pressed',!!adding);
 q('[data-a=panel] span').textContent=adding?'Панель':'Свойства';
 aside.hidden=!s.panel;q('[data-a=panel]').setAttribute('aria-expanded',s.panel);
 const n=node(s.sel),t=types[n.t];
 if(multi.length>1)aside.innerHTML=multiple();
 else if(adding)palette();
 else if(edge)aside.innerHTML=connection();
 else aside.innerHTML='<div class="intro"><div class="tag">'+ico(t[0])+esc((n.p?node(n.p).title+' / ':'')+t[2])+'</div><h2>'+esc(n.title)+'</h2></div>'+
 '<div class="mode"><button data-page="setup" aria-pressed="'+(s.page==='setup')+'">Параметры</button><button data-page="check" aria-pressed="'+(s.page==='check')+'">Готовность</button></div>'+
 gatePanel(n)+(s.page==='check'?conditions(n):params(n));
 if(!edge&&!adding&&!multi.length&&(n.t==='frame'||n.t==='docker'||n.legacy))aside.innerHTML='<h2>'+esc(n.title)+'</h2>'+params(n);
 else if(!edge&&!adding&&!multi.length&&s.page==='setup'&&n.id!==11)aside.insertAdjacentHTML('beforeend','<details><summary>Описание и данные</summary><div class="smallFields">'+entry('Описание','description',n.description||'')+entry('Входные данные','argsIn',n.argsIn||'{{result}}')+entry('Имя результата','resultName',n.resultName||'result')+'<small>Поля для будущих сценариев и MCP.</small></div></details>');
 if(!edge&&!adding&&!multi.length&&!n.fixed&&s.page==='setup'){
  if(!group(n)&&!n.binding&&!n.p&&!inbound(n).length&&executable.has(n.t)&&defs[n.t]?.cat!==0){
   aside.insertAdjacentHTML('beforeend','<button class="choice" data-wrap="yes">'+ico('layers')+'Режим сценария</button>')
  }
  if(n.t==='ws'&&n.mode!=='Вручную'||n.mode==='Windows')aside.insertAdjacentHTML('beforeend','<small class="warning">Только привязка</small><button data-nav="'+(n.t==='ws'?'services':'startup')+'">'+(n.t==='ws'?'Службы':'Автозагрузка')+'</button>');
  if(!n.p&&!inbound(n).length&&!group(n)&&!n.binding&&n.mode!=='Pulse'&&defs[n.t]?.cat!==0)
   aside.insertAdjacentHTML('afterbegin','<small class="warning">Без связи · без выполнения</small>')
 }
 if(!edge&&!adding&&!multi.length&&s.page==='setup'&&n.step!=null&&!n.origin){
   const owner=node(n.p),row=under(n,6)?base.steps[n.step]:(owner?.template||base.rules[owner?.index])?.graph?.[n.step]
   if(row&&!row.parts)aside.insertAdjacentHTML('beforeend',componentBox(row))
 }
 icons()
}
let loginRanks=new Map();
function draw(){loginRanks=new Map(loginNodes().map((n,i)=>[n.id,i]));stage.innerHTML=layer(0);inspector();buttons();wires();camera();badges();changes()}
function finish(t){reset();draw();save();status(t,'check')}
function conflict(i,j){
 if(node(i).t==='frame'||node(j).t==='frame')return 'Для связи раскрой группу и выбери шаг';
 if(i===j)return 'Выбери другую карточку';
 if(s.links.some(l=>l[0]===i&&l[1]===j))return 'Эта связь уже есть';
 if(s.links.length>=4096)return 'Достигнут лимит связей';
 return '';
}
function contextOnly(i,j){
 if([1,11].includes(j)||isNative(node(j))||node(j).host&&(!node(j).managed||i!==1)||node(j).planIndex!=null||node(j).profile)return true;
 const seen=new Set([j]);
 for(const _ of s.nodes){
  for(const l of s.links)if(seen.has(l[0])&&rule(key(l)).when!=='ref')seen.add(l[1]);
  for(const n of children(0))if(seen.has(n.id)&&group(n)&&children(n.id).length)seen.add(children(n.id)[0].id);
 }
 return seen.has(i);
}
function clearPins(){armed=null;stage.querySelectorAll('.port').forEach(p=>p.classList.remove('available','snap','mark'));wires()}
const parsePin=el=>({id:+el.dataset.id,out:el.dataset.port==='out'});
function arm(btn){
 clearPins();stop();armed=parsePin(btn);btn.classList.add('mark');
 stage.querySelectorAll('.port').forEach(p=>{const a=parsePin(p);if(a.out!==armed.out&&!(a.out?conflict(a.id,armed.id):conflict(armed.id,a.id)))p.classList.add('available')});
 status(armed.out?'Выбери вход слева у любой карточки · Esc для отмены':'Выбери выход справа · Esc для отмены','cable');
}
function join(p){
 const t=parsePin(p),a=armed;if(!a)return;
 if(t.out===a.out){if(t.id===a.id){clearPins();status('Соединение отменено')}else arm(p);return}
 connect(a.out?a.id:t.id,a.out?t.id:a.id);
}
function connect(i,j){
 const why=conflict(i,j);clearPins();
 if(why){status(why,'circle-alert');return}
 remember();const l=[i,j],k=key(l),ref=contextOnly(i,j);s.links.push(l);s.sel=j;reset();edge=k;s.panel=true;s.rules[k]={when:ref?'ref':'success',delay:0};
 if(!ref&&i===1&&node(j).host){node(j).login=true;s.rules[k]={when:'start',delay:node(j).seconds||0}}
 draw();save();status(node(i).title+' → '+node(j).title+' · '+kinds[rule(k).when],'cable');
}
function target(x,y){
 let best=null,dist=30;
 stage.querySelectorAll('.port').forEach(p=>{
  if((p.dataset.port==='out')===armed.out)return;
  const b=p.getBoundingClientRect(),d=Math.hypot(x-b.left-b.width/2,y-b.top-b.height/2);
  if(d<dist){best=p;dist=d}
 });return best;
}
let userPicked=false;
function pick(id){
 clearPins();reset();s.sel=id;userPicked=true;if(node(id)?.fixed||node(id)?.t==='frame')s.page='setup';sync();inspector();save();
 const n=node(id);status(n.open?'Перемещай группу за заголовок, её шаги — за карточки.':'Двигай блок за заголовок · правый порт — выход, левый — вход.');
}
function pickEdge(k){clearPins();reset();edge=k;s.panel=true;sync();inspector();save();status('Измени условие или задержку справа · Delete разрывает связь','cable')}
function move(n,x,y){
 n.x=Math.round(n.p?Math.max(19,x):x);n.y=Math.round(n.p?Math.max(56,y):y);sync();
}
function selectSet(ids){
 const result=[...new Set(ids)].filter(i=>node(i)&&!ids.some(j=>under(node(i),j)));
 if(!result.length){multi=[];userPicked=false;sync();inspector();status('Групповое выделение снято');return}
 if(result.length===1){pick(result[0]);return}
 reset();multi=result;s.sel=result[0];userPicked=true;sync();inspector();save();status('Выбрано: '+result.length+' · перетащи вместе или нажми Ctrl+G','layers')
}
function gesture(e){
 if(drag||e.button>1||e.target.closest('[data-fold],[data-inside],[data-line],[data-gate],.shortcuts'))return;
 if(aside.contains(shadow.activeElement))shadow.activeElement.blur();
 if(!shadow.activeElement)q('[data-a=panel]').focus({preventScroll:true});
 const pin=e.target.closest('.port'),m=e.target.closest('[data-move]'),line=e.target.closest('[data-edge]');
 if(line&&e.button===0){pickEdge(line.dataset.edge);return}
 const pt=local(e.clientX,e.clientY);
 const d={pointer:e.pointerId,x:e.clientX,y:e.clientY,pt,kind:'pan',tx,ty,prev:clone()};
 if(e.shiftKey&&e.button===0){
  d.kind='box';d.parent=+(e.target.closest('[data-node]')?.dataset.node||0);if(d.parent&&!node(d.parent).open)d.parent=node(d.parent).p;
  d.box=document.createElement('div');d.box.className='marquee';stage.append(d.box)
 }else if(pin&&e.button===0){
  if(armed){join(pin);return}
  arm(pin);d.kind='wire';
 }else if(m&&e.button===0){
  const n=node(+m.dataset.move);
  if(e.ctrlKey||e.metaKey){
   const ids=userPicked&&!edge&&!adding?selected():[];
   selectSet(ids.includes(n.id)?ids.filter(i=>i!==n.id):ids.concat(n.id));e.preventDefault();return
  }
  if(!multi.includes(n.id))pick(n.id);
  Object.assign(d,{kind:'node',n,members:selected().map(i=>({n:node(i),x:node(i).x,y:node(i).y}))});
  const el=stage.querySelector('[data-node="'+n.id+'"]');el.parentElement.append(el);
 }else{clearPins();userPicked=false;if(edge||adding||multi.length){reset();inspector();sync()}}
 drag=d;view.setPointerCapture(e.pointerId);e.preventDefault();
}
view.addEventListener('pointerdown',gesture);
view.addEventListener('pointermove',e=>{
 const d=drag;if(!d||e.pointerId!==d.pointer)return;
 const dx=e.clientX-d.x,dy=e.clientY-d.y;
 if(!d.moved&&Math.hypot(dx,dy)<3)return;d.moved=true;
 if(d.kind==='box'){
  const end=local(e.clientX,e.clientY);d.x1=Math.min(d.pt.x,end.x);d.x2=Math.max(d.pt.x,end.x);d.y1=Math.min(d.pt.y,end.y);d.y2=Math.max(d.pt.y,end.y);
  d.box.style.cssText='left:'+d.x1+'px;top:'+d.y1+'px;width:'+(d.x2-d.x1)+'px;height:'+(d.y2-d.y1)+'px'
 }else if(d.kind==='wire'){
  const snap=target(e.clientX,e.clientY);
  stage.querySelector('.snap')?.classList.remove('snap');snap?.classList.add('snap');
  armed.point=snap?port(node(+snap.dataset.id),snap.dataset.port==='out'):local(e.clientX,e.clientY);wires();
 }else{
  view.classList.add('dragging');
  if(d.kind==='pan'){tx=d.tx+dx;ty=d.ty+dy;camera()}
  else{for(const t of d.members){t.n.x=Math.round(Math.max(t.n.p?19:-9999,t.x+dx/zoom));t.n.y=Math.round(Math.max(t.n.p?56:-9999,t.y+dy/zoom))}sync()}
 }
});
function release(e){
 const d=drag;if(!d||d.pointer!==e.pointerId)return;drag=null;view.classList.remove('dragging');
 if(view.hasPointerCapture(d.pointer))view.releasePointerCapture(d.pointer);
 if(e.type==='pointercancel'){clearPins();s=JSON.parse(d.prev);draw();center();return}
 if(d.kind==='box'){
  d.box.remove();if(d.moved)selectSet(children(d.parent).filter(n=>{const a=at(n),z=size(n);return a.x<d.x2&&a.x+z.w>d.x1&&a.y<d.y2&&a.y+z.h>d.y1}).map(n=>n.id));return
 }
 if(!d.moved)return;
 if(d.kind==='node'){
  const end=local(e.clientX,e.clientY);
 const frame=s.nodes.find(a=>flexible(a)&&visible(a)&&d.members.every(t=>a!==t.n&&a.p===t.n.p)&&end.x>=at(a).x&&end.x<=at(a).x+size(a).w&&end.y>=at(a).y&&end.y<=at(a).y+size(a).h);
  if(frame&&d.members.every(x=>!x.n.fixed)){
   remember(d.prev);
   for(const {n} of d.members){
    n.x=22;n.y=Math.max(60,...children(frame.id).map(a=>a.y+size(a).h+34));n.p=frame.id;
   }
   s.sel=frame.id;frame.open=true;for(let a=frame;a;a=node(a.p))makeRoom(a);
   finish('Добавлено в группу «'+frame.title+'» · связи сохранены');fit(true);save();return
  }
 }
 if(d.kind==='wire'){
  const p=target(e.clientX,e.clientY);
  if(p)join(p);
  else if(armed?.out){
   const pt=local(e.clientX,e.clientY),parent=children(0).find(a=>a.open&&pt.x>=a.x&&pt.y>=a.y&&pt.x<=a.x+size(a).w&&pt.y<=a.y+size(a).h);
   library(parent?.id||0,pt,armed.id)
  }else{clearPins();status('Для нового шага потяни от правой точки в пустое место.','cable')}
 }else{if(d.kind==='node'){remember(d.prev);status('Позиция изменена · порядок определяют связи.','move')}snapshot();save()}
}
view.addEventListener('pointerup',release);view.addEventListener('pointercancel',release);
view.addEventListener('wheel',e=>{
 if(drag)return;e.preventDefault();const b=view.getBoundingClientRect();scale(Math.exp(-Math.sign(e.deltaY)*.11),e.clientX-b.left,e.clientY-b.top)
},{passive:false});
function library(p=0,pt,after,between){
 clearPins();reset();category='all';pageIndex=0;searchTerm='';adding={p,pt,between,after:after??0};s.panel=true;inspector();sync();status('Выбери блок или перетащи его в группу. Enter добавляет первый результат.','blocks');
 q('[data-find]').focus({preventScroll:true})
}
view.addEventListener('contextmenu',e=>{
 e.preventDefault();const l=e.target.closest('[data-edge]'),block=e.target.closest('[data-node]');
 const t=(en,ru)=>io.lang?ru:en,pt=local(e.clientX,e.clientY)
 const items=[],add=(icon,en,ru,fn,danger=false)=>items.push([icon,t(en,ru),fn,danger])
 let title=t('Canvas','Полотно')
 if(l){
    const k=l.dataset.edge,[a,b]=k.split('-').map(Number)
    title=node(a).title+' → '+node(b).title
    add('settings','Condition and delay','Условие и задержка',()=>pickEdge(k))
    add('plus','Insert a step','Вставить шаг',()=>library(node(a).p===node(b).p?node(a).p:0,undefined,a,b))
    if(!contextOnly(a,b)&&!s.links.some(x=>x[0]===b&&x[1]===a)&&!node(b).host&&!node(a).host){
      add('refresh','Reverse direction','Сменить направление',()=>{
        remember()
        const before=rule(k)
        s.links=s.links.filter(x=>key(x)!==k);delete s.rules[k]
        const reverse=b+'-'+a
        s.rules[reverse]={...before,when:contextOnly(b,a)?'ref':before.when}
        s.links.push([b,a]);finish(t('Reversed','Направление изменено'));pickEdge(reverse)
      })
    }
    add('trash','Disconnect','Разорвать связь',()=>{edge=k;cut()},true)
 }else if(block){
    const id=+block.dataset.node,n=node(id)
    if(!isSelected(id))pick(id)
    title=n.title
    if(multi.length>1){
       title=t('Selected','Выбрано')+' · '+multi.length
       add('tree','Group selection','Объединить в группу',pack)
    }else{
       add('panel','Properties','Свойства',()=>{s.panel=true;pick(id)})
       if(group(n)){
          add(n.open?'up':'down',n.open?'Collapse':'Expand',n.open?'Свернуть':'Развернуть',()=>fold(id))
          if(!n.host||n.managed)add('plus','Add inside','Добавить внутрь',()=>library(id,pt))
          if(n.t==='frame'&&!n.binding)add('tree','Ungroup','Разгруппировать',unpack)
       }else if(!n.fixed)add('plus','Add next step','Добавить следующий шаг',()=>library(n.p,undefined,id))
       add('play','Simulate from here','Проверить отсюда',()=>simulate(id))
       if(!n.fixed&&!n.host&&!n.profile&&!n.legacy&&(!flexible(n)||n.binding))add('pause',n.on?'Disable':'Enable',n.on?'Отключить':'Включить',()=>{remember();n.on=!n.on;finish(t('Changed','Изменено'))})
    }
    if(selected().some(i=>!protectedIds.has(i)&&!group(node(i))))add('copies','Duplicate','Дублировать',duplicate)
    if(selected().some(i=>!protectedIds.has(i)&&!children(i).length))add('trash','Remove','Удалить',remove,true)
 }else{
    add('plus','Component library','Библиотека компонентов',()=>library(0,pt))
    add('tree','New group','Новая группа',()=>{reset();pack()})
    add('target','Fit to view','Показать всю доску',()=>{fit(true);save()})
    if(history.length)add('back','Undo','Отменить',()=>undo(false))
    if(future.length)add('restart','Redo','Повторить',()=>undo(true))
 }
 io.menu(e,title,items)
});
function overlap(x,y,w,h,n){const d=size(n);return x<n.x+d.w+22&&x+w+22>n.x&&y<n.y+d.h+16&&y+h+16>n.y}
function insert(t){
 if(!adding)return;
 if(s.nodes.length>=2048){status('Достигнут лимит блоков');return}
 const p=adding.p,parent=node(p),pt=adding.pt,all=children(p),from=adding.after||0;
 if(from&&s.links.length>=4096){status('Достигнут лимит связей');return}
 let x=pt?.x??20,y=pt?.y??(p?60:393);
 if(p){const a=at(parent);x=pt?Math.max(20,pt.x-a.x):25;y=pt?Math.max(parent.host?103:60,pt.y-a.y-57):Math.max(parent.host?103:60,...all.map(a=>a.y+size(a).h+32))}
 else if(!pt){
  const r=view.getBoundingClientRect(),a=local(r.left+24,r.top+24),w=r.width/zoom,h=r.height/zoom;
  x=Math.round(a.x);y=Math.round(a.y);
  outer:for(let j=y;j<a.y+h+140;j+=32)for(let i=x;i<=a.x+Math.max(0,w-213);i+=36)if(!all.some(n=>overlap(i,j,169,102,n))){x=i;y=j;break outer}
 }
 if(!p&&pt)y-=68;
 if(!pt&&from&&!p){const a=node(from),host=node(a.p)||a;x=host.x+size(host).w+88;y=host.y+24}
 while(all.some(a=>overlap(x,y,p?154:174,p?85:99,a)))y+=32;
 remember();for(let a=parent;a;a=node(a.p))a.open=true;
 const n=make(s.next++,t,Math.round(x),Math.round(y),p,types[t][3],t==='wait'?5:0);
 if(catalogs[t]){n.mode=t==='ws'?'Вручную':'Pulse';n.args='';n.title=catalogs[t].find(name=>!all.some(b=>b.title===name))||types[t][3]}
 if(t==='probe')n.criterion='tcp';
 if(t==='folder'||t==='frame'){n.title=io.translate('Группа')+' '+(1+s.nodes.filter(flexible).length);n.trigger=from?'По связи':'Вручную';n.open=true}
 if(t==='app')n.mode=from?'По связи':p?'В составе группы':'Вручную';
 if(t==='svc'){
  n.machine=envName(p)==='Windows'?distros[0]:envName(p);n.unit=listUnits(n.machine).find(u=>!s.nodes.some(a=>a.machine===n.machine&&a.unit===u))||''
  n.title=n.unit?unitName(n.unit):tr2('Выберите юнит','Choose a unit');n.scope=n.unit.split('/')[0]
 }
 if(['wslevent','distro','backup'].includes(t))n.machine=distros[0]||'';
 if(t==='svc'&&parent?.profile)n.required=parent.required!==false;
 if(t==='gate')n.join='and';
 if(t==='cmd')n.env=envName(p);
 const def=defs[t];
 if(def?.field){n.value=Array.isArray(def.def)?def.def[0]:def.def;n.lib=true}
 if(def&&['gate','parallel','sequence','stopFlow'].includes(t))n.lib=true;
 if(adding.record){
  const [src,ix]=adding.record.split('-'),row=records[src][+ix];n.title=row[0];n.record=adding.record;
  if(t==='ws')n.service=row[1];if(t==='auto'){n.path=row[1];n.args=row[5]||''}if(t==='svc'){n.machine=row[4];n.unit=row[1];n.scope=row[2]==='Система'?'system':'user'}
  if(t==='auto')n.mode=from?'По связи':p&&p!==1?'В составе группы':'Вручную';
  if(t==='task')n.lib=true
 }
 s.nodes.push(n);s.sel=n.id;s.page=t==='probe'?'check':'setup';
 if(adding.between){
  const to=adding.between,old=from+'-'+to;
  s.links=s.links.filter(l=>key(l)!==old);
  s.links.push([from,n.id],[n.id,to]);s.rules[from+'-'+n.id]={...rule(old)};delete s.rules[old];
  if(p===node(to).p&&node(to).x>node(from).x&&node(from).p===p){
   n.x=node(to).x;n.y=node(to).y;node(to).x+=p?195:245;
   while(all.some(a=>a.id!==to&&overlap(node(to).x,node(to).y,size(node(to)).w,size(node(to)).h,a)))node(to).x+=60;
  }
 }else if(from){s.links.push([from,n.id]);s.rules[from+'-'+n.id]={when:from===11?'start':'success',delay:0}}
 if(parent)for(let a=parent;a;a=node(a.p))makeRoom(a);
 finish((from?node(from).title+' → ':'')+n.title+(adding.between?' → '+node(adding.between).title:flexible(n)?' · группа создана':from?' · связь добавлена':' · без связи'));
 if(parent||from)fit(true);save();
 const a=at(n),b=size(n);if(a.x*zoom+tx<10||a.y*zoom+ty<10||(a.x+b.w)*zoom+tx>view.clientWidth-10||(a.y+b.h)*zoom+ty>view.clientHeight-10){fit(true);save()}
}
function cut(){
 if(!edge)return;remember();const dst=node(+edge.split('-')[1]);if(dst.host&&edge==='1-'+dst.id)dst.login=false;delete s.rules[edge];s.links=s.links.filter(l=>key(l)!==edge);finish('Связь разорвана. Блоки на месте.');
}
function erase(ids){
 const gone=new Set(ids);for(const l of s.links)if(l.some(i=>gone.has(i)))delete s.rules[key(l)];
 s.links=s.links.filter(l=>!l.some(i=>gone.has(i)));s.nodes=s.nodes.filter(n=>!gone.has(n.id));
}
function remove(){
 const ids=selected().filter(id=>!protectedIds.has(id)&&!children(id).length);
 if(!ids.length){status('Системные карточки и непустые группы защищены. Можно удалить отдельные шаги или разгруппировать.','shield');return}
 remember();const skipped=selected().length-ids.length;
 s.sel=node(ids[0]).p||1;erase(ids);userPicked=false;finish('Удалено: '+ids.length+(skipped?' · защищено: '+skipped:'')+' · Ctrl+Z отменяет удаление')
}
function pack(){
 const list=multi.map(node),p=list.length?list[0].p:0;
 if(list.some(n=>n.fixed))return status('Закреплённые карточки уже входят в системную группу');
 if(list.some(n=>n.p!==p)){status('Выбери карточки одного уровня.','layers');return}
 if(s.nodes.length>=2048){status('Достигнут лимит блоков');return}
 remember();const id=s.next++,number=s.nodes.filter(n=>n.t==='frame').length+1;
 let x=list.length?Math.max(p?20:-9999,Math.min(...list.map(a=>a.x))-22):20,y=list.length?Math.max(p?55:-9999,Math.min(...list.map(a=>a.y))-58):24;
 if(!list.length){x=Math.max(...children(0).map(n=>n.x+size(n).w))+65;y=35}
 const f=make(id,'frame',x,y,p,'Группа '+(1+s.nodes.filter(flexible).length));f.open=!list.length;s.nodes.push(f);
 for(const a of list){a.x=Math.max(22,a.x-x);a.y=Math.max(58,a.y-y);a.p=id}
 s.sel=id;s.page='setup';userPicked=true;finish(list.length?'Группа свёрнута. Ctrl+Shift+G разгруппирует её.':'Пустая группа · перетащи сюда соседние блоки или добавь новые.');if(!list.length)fit(true);save()
}
function unpack(){
 const f=node(s.sel);if(f.t!=='frame'||f.binding){status('Выбери пользовательскую группу.');return}
 remember();const items=children(f.id);
 if(!f.open){f.open=true;makeRoom(f)}
 for(const a of items){a.x+=f.x;a.y+=f.y;a.p=f.p}
 erase([f.id]);s.sel=items[0]?.id||f.p||1;finish('Группа разобрана · связи сохранены');if(items.length>1)selectSet(items.map(a=>a.id));fit(true);save()
}
function duplicate(){
 const items=selected().map(node).filter(a=>!protectedIds.has(a.id)&&!group(a));
 if(!items.length||s.nodes.length+items.length>2048){status('Можно дублировать отдельные действия. Проверь выделение.');return}
 remember();const ids=new Map();
 for(const a of items){
  const b={...a,id:s.next++,x:a.x+36,y:a.y+110,title:a.title+' · 2'};delete b.step;delete b.planIndex;
  while(children(b.p).some(c=>overlap(b.x,b.y,size(b).w,size(b).h,c)))b.y+=35;
  ids.set(a.id,b.id);s.nodes.push(b)
 }
 for(const l of [...s.links])if(l.every(i=>ids.has(i))){const copy=l.map(i=>ids.get(i));s.links.push(copy);s.rules[key(copy)]={...rule(key(l))}}
 s.sel=ids.get(items[0].id);finish('Скопированы блоки и внутренние связи');selectSet([...ids.values()]);fit(true);save()
}
function makeRoom(n){
 const d=size(n);
 const items=children(n.p).filter(a=>a!==n&&overlap(n.x,n.y,d.w,d.h,a)).sort((a,b)=>a.y-b.y);
 for(const a of items){
  const oldX=a.x,oldY=a.y;
  if(d.h>260||oldY>n.y+110)a.y=n.y+d.h+36;
  else a.x=n.x+d.w+55;
  while(children(n.p).some(b=>b!==a&&overlap(a.x,a.y,size(a).w,size(a).h,b)))a.y+=34;
  (n.shifts??=[]).push([a.id,oldX,oldY,a.x,a.y]);
 }
}
function fold(id){
 const n=node(id);clearPins();reset();n.open=!n.open;s.sel=id;
 if(n.open){for(let a=n;a;a=node(a.p))makeRoom(a)}
 else for(let parent=n;parent;parent=node(parent.p)){
  const keep=[];
  for(const item of [...parent.shifts||[]].reverse()){
   const [id,x,y,xx,yy]=item,a=node(id);
   if(!a||a.x!==xx||a.y!==yy)continue;
   if(!children(a.p).some(b=>a!==b&&overlap(x,y,size(a).w,size(a).h,b)))Object.assign(a,{x,y});
   else keep.unshift(item)
  }
  if(keep.length)parent.shifts=keep;else delete parent.shifts
 }
 draw();if(children(0).some(a=>(a.x+size(a).w)*zoom+tx>view.clientWidth||(a.y+size(a).h)*zoom+ty>view.clientHeight)||!n.open&&zoom<.8)fit(true);save();status(n.open?'Группа раскрыта · внутренние блоки можно двигать и соединять.':'Группа свёрнута · внутренние связи сохранены.','layers')
}
function badges(){
 stage.querySelectorAll('[data-node]').forEach(box=>{
  const id=+box.dataset.node,r=report[id];box.classList.toggle('failed',!!r&&!r.ok);box.classList.toggle('passed',!!r&&r.ok);
  box.querySelector(':scope > .outcome')?.remove();
  if(r){const mark=document.createElement('span');mark.className='outcome';mark.textContent=(r.ok?'✓ ':'× ')+r.duration+' с';box.append(mark)}
 });
 if(q('.result'))q('.result').innerHTML=evidence(node(s.sel));icons()
}
function result(n,prev){
 const c=criterion(n),v=endpoint(n),limit=n.timeout??15,retries=n.retry??0,gap=n.interval??3;
 const readyTime=c==='elapsed'?n.delay:c==='process'?3:c==='event'?0:2;
 const noReply=n.test==='timeout'||readyTime>limit&&c!=='elapsed',fails=n.test==='error',slow=n.test==='second';
 const tries=fails||noReply?retries+1:slow?Math.min(2,retries+1):1;
 const timeout=noReply||slow&&tries<2,ok=!timeout&&!fails;
 const duration=(tries-1)*((fails?1:limit)+gap)+(timeout?limit:fails?1:readyTime);
 const observed={tcp:'TCP · '+v+' доступен',http:'HTTP 200 · '+v,exit:'Код выхода '+v,active:'Состояние active',running:'Состояние Running',stopped:'Служба остановлена',process:v+' работает 3 с',sent:'Принято: '+n.detail.replaceAll('{{result}}',prev||'нет данных'),online:'Ответ WSL · код 0',created:'Процесс создан',archive:'Архив читается',elapsed:'Пауза закончилась',event:'Вход выполнен'};
 return {ok,duration,tries,reason:timeout?'Тайм-аут':'Ошибка',proof:ok?(tries>1?'Сначала тайм-аут, затем ':'')+(n.lib?'Демонстрация · '+n.title:observed[c]):timeout?'Критерий не выполнен за '+limit+' с на попытку.':'Проверка вернула ошибку.'}
}
const membersOf=id=>children(id).flatMap(n=>n.t==='frame'?membersOf(n.id):[n]);
function buildTrial(origin,solo){
 const log=[],pending=[{id:origin,time:0,kind:'begin',direct:true}],begun=new Map(),done=new Map(),arrivals=new Map(),active=new Map();
 const available=n=>n&&n.on&&n.t!=='comment'&&n.mode!=='Отключена'&&(!n.p||available(node(n.p)))&&
  (solo||origin!==1||([1,11].includes(n.id)||base.pulse)&&io.allowed(n));
 const signIn=n=>n.on&&(n.id===6&&children(6).length||flexible(n)&&n.t==='folder'&&n.trigger==='При входе'||['app','auto'].includes(n.t)&&['Windows','Pulse'].includes(n.mode)||n.t==='signin'||n.t==='bootpulse');
 if(origin===1&&!solo)for(const n of s.nodes.filter(signIn))pending.push({id:n.id,time:0,kind:'begin',direct:true});
 const waiting=new Set();
 function schedule(n,time,phase,r){
  if(solo&&!group(node(origin)))return;
  for(const l of s.links){
   if(l[0]!==n.id)continue;
   const k=key(l),cfg=rule(k),b=node(l[1]);
   if(!available(b)||cfg.on===false||cfg.when==='ref'||solo&&!under(b,origin))continue;
   if(!solo&&origin===1&&flexible(b)&&b.t==='folder'&&b.trigger!=='По связи'&&b.trigger!=='При входе')continue;
   if(cfg.when!==phase&&!(r&&cfg.when==='end'))continue;
   pending.push({id:l[1],time:time+cfg.delay,kind:'begin',via:k,prev:r?.proof||n.title})
  }
 }
 function finishGroup(g,time,forced=false){
  const members=membersOf(g.id).filter(available),completed=members.filter(n=>done.has(n.id));
  const any=criterion(g)==='any',won=completed.some(n=>done.get(n.id).ok);
  if(!(any&&won)&&!forced){
   if(members.some(n=>begun.has(n.id)&&!done.has(n.id)||waiting.has(n.id))||pending.some(e=>node(e.id)?.p===g.id))return false;
  }
  const missing=members.filter(n=>waiting.has(n.id)&&n.required!==false);
  const req=completed.filter(n=>n.required!==false),failed=req.filter(n=>!done.get(n.id).ok);
  const ok=any?won:completed.length>0&&!missing.length&&!failed.length;
  const proof=ok?(any?'Первым выполнен шаг «'+completed.find(n=>done.get(n.id).ok).title+'»':'Успешных обязательных шагов: '+req.length+'. Пропущено: '+(members.length-completed.length)):(missing.length?'Не получены все входы: '+missing.map(n=>n.title).join(', '):failed.length?'Ошибка шага: '+failed.map(n=>n.title).join(', '):'Нет успешных шагов.');
  active.delete(g.id);pending.push({id:g.id,time,kind:'end',r:{ok,proof,duration:time-begun.get(g.id),tries:1}});return true
 }
 let time=0;
 while(pending.length||active.size){
  if(!pending.length){for(const g of [...active.values()])finishGroup(g,time,true);continue}
  pending.sort((a,b)=>a.time-b.time);const e=pending.shift(),n=node(e.id);time=e.time;
  if(!available(n))continue;
  if(e.kind==='begin'){
   if(begun.has(n.id))continue;
   if(e.via){
    const set=arrivals.get(n.id)||new Set();set.add(e.via);arrivals.set(n.id,set);
    if(inbound(n).length>1)log.push({kind:'signal',id:n.id,via:e.via,time});
    if(n.join==='and'&&inbound(n).some(l=>!set.has(key(l)))){waiting.add(n.id);continue}
   }
   waiting.delete(n.id);begun.set(n.id,time);log.push({...e,viaList:[...(arrivals.get(n.id)||[])]});
   schedule(n,time,'start');
   if(group(n)){
    active.set(n.id,n);
    const members=membersOf(n.id);
    for(const a of members)if(available(a)&&!(flexible(a)&&a.trigger!=='При входе')&&!(a.mode==='Вручную'&&['app','auto'].includes(a.t))&&!(defs[a.t]?.cat===0&&!signIn(a))&&(isNative(a)||!inbound(a).length||a.id===11))pending.push({kind:'begin',id:a.id,time});
   }else{
    const r=result(n,e.prev);pending.push({id:n.id,time:time+r.duration,kind:'end',r})
   }
  }else{
   done.set(n.id,e.r);log.push(e);schedule(n,time,e.r.ok?'success':'fail',e.r)
  }
  for(const g of [...active.values()])finishGroup(g,time);
 }
 return {log,waiting}
}
function resume(){
 if(!run?.paused)return;run.paused=false;q('[data-a=run]').innerHTML=ico('square')+'Стоп';icons();run.tick(true);
}
function simulate(origin=1,solo=false){
 if(run){stop();status('Просмотр остановлен');return}
 clearPins();reset();clearReport();sync();
 if(solo){s.page='check';s.sel=origin}
 if(!solo)for(const l of s.links)if(inbound(node(l[1])).length>1)samples[key(l)]=false;
 inspector();
 const {log,waiting}=buildTrial(origin,solo);
 if(!log.length){status('Блок выключен. Проверка пропущена.','circle-alert');return}
 run={live:new Set(),fired:new Set(),tick,paused:false};
 q('[data-a=run]').innerHTML=ico('square')+'Стоп';icons();
 function tick(step=false){
  if(!run||run.paused)return;
  while(log.length&&log[0].kind==='signal'){
   const incoming=log.shift();samples[incoming.via]=true;run.fired.add(incoming.via);
   if(incoming.id===s.sel)inspector()
  }
  const e=log[0];
  if(!e){
   const total=Object.keys(report).length,failed=Object.values(report).filter(r=>!r.ok).length;
   stop();status('Модель · проверено: '+total+' · ошибок: '+failed+(waiting.size?' · ждут входов: '+waiting.size:'')+' · без запуска команд',failed?'circle-alert':'check');return
  }
  const n=node(e.id),box=stage.querySelector('[data-node="'+shown(n).id+'"]');
  if(e.kind==='begin'&&n.pause&&!step){
   run.paused=true;box?.classList.add('pending');q('[data-a=run]').innerHTML=ico('play')+'Продолжить';q('[data-a=stop]').hidden=false;
   status('Точка останова перед «'+n.title+'»','pause');return
  }
  log.shift();
  if(e.kind==='begin'){
   run.live.add(e.id);for(const k of e.viaList)run.fired.add(k);box?.classList.add('pending');
  }else{
   report[e.id]=e.r;box?.classList.remove('pending');badges()
  }
  wires();status('Модель · +'+e.time+' с · '+n.title+' · '+(e.r?e.r.ok?'Успех':e.r.reason||'Ошибка':'Начало'),'play')
 }
 run.timer=setInterval(()=>tick(false),log.length>24?135:310);tick()
}
root.addEventListener('click',e=>{
 const b=e.target.closest('button');if(!b)return;
 const d=b.dataset;
 if(d.nav)return go(d.nav);
 if(d.wrap){
  const n=node(s.sel);if(n.fixed||n.binding||group(n))return;
  remember();const g=make(s.next++,'folder',n.x,n.y,n.p,n.title);g.trigger='Вручную';g.open=true;
  s.nodes.push(g);n.p=g.id;n.x=24;n.y=60;if(n.t==='app'||n.t==='auto')n.mode='В составе группы';
  s.sel=g.id;s.page='setup';makeRoom(g);finish('Группа запускается как сценарий. Состав и положение сохранены.');fit(true);return
 }
 if(d.conditionCheck){
    const n=node(s.sel)
    q('[data-condition-result]').textContent=io.condition(n)?tr2('Условие выполнено · без запуска','Condition met · no commands run'):tr2('Условие не выполнено','Condition not met')
    return
 }
 if(d.previewRoute)return testRoute(node(s.sel),b)
 if(d.jsonAdd)return jsonCopy(b)
 if(d.native)return runNative(d.native,node(s.sel))
 if(d.template!=null)return importWorkflow(io.template(+d.template),-1)
 if(d.unitadd){
    adding={p:+d.unitadd};insert('svc');return
 }
 if(d.technical){
    const parent=node(s.sel)
    if(!flexible(parent))return
    const row=newRaw(d.technical)
    const tails=membersOf(parent.id).filter(a=>!s.links.some(l=>l[0]===a.id))
    adding={p:parent.id,after:tails.length===1?tails[0].id:0};insert('custom')
    const n=node(s.sel);if(n===parent)return
    Object.assign(n,{raw:row,title:row.name,legacy:true})
    finish(tr2('Добавлен шаг','Step added'));return
 }
 if(d.append){
   const n=node(s.sel)
   let g=n.raw;for(const k of d.append.split('.'))g=g[k]
   if(g.graph.length>=20)return
   remember();const last=g.graph.at(-1)
   if(last.okTo===-1)last.okTo=g.graph.length
   g.graph.push({...newRaw(b.parentElement.querySelector('select').value),okTo:-1})
   finish(tr2('Добавлен шаг','Step added'));return
 }
 if(d.deleteRule){
   const n=node(+d.deleteRule)
   if(!n?.binding&&!n?.template)return
   const ids=s.nodes.filter(x=>x===n||under(x,n.id))
   if(ids.some(x=>x.fixed||x!==n&&x.binding))return status(tr2('Сначала перенесите вложенные сценарии','Move nested workflows first'))
   remember();if(n.binding)(s.deleted??=[]).push(n.index);erase(ids.map(x=>x.id));s.sel=1
   finish(tr2('Сценарий удалён из черновика · Ctrl+Z отменяет','Removed from draft · Ctrl+Z to undo'));return
 }
 if(d.reveal)return reveal(+d.reveal);
 if(d.family){category=d.family;pageIndex=0;searchTerm='';palette();return}
 if(d.lp){pageIndex+=+d.lp;filterPalette(searchTerm);return}
 if(d.gate){
  const n=node(+d.join);reset();s.sel=n.id;s.page='setup';s.panel=true;
  if(n.join!==d.gate){remember();n.join=d.gate}
  draw();save();status(n.join==='and'?'AND · после всех входящих сигналов':'OR · после первого сигнала, без повторного запуска','git-merge');return
 }
 if(d.sample){stop();clearReport();samples[d.sample]=b.textContent!==io.translate('Пришёл');inspector();status('Сигналы для примера · черновик не изменён','info');return}
 if(d.visit)return focusCard(node(+d.visit));
 if(d.page){s.page=d.page;inspector();save();return}
 if(d.port&&e.detail===0){if(armed)join(b);else arm(b);return}
 if(d.move&&e.detail===0){pick(+d.move);return}
 if(d.fold)return fold(+d.fold);
 if(d.inside)return library(+d.inside);
 if(d.win){adding={p:1};return insert(d.win)}
 if(d.line)return pickEdge(d.line);
 if(d.type)return chooseType(d.type,d.recordname);
 switch(d.a){
  case 'group':pack();break;
  case 'ungroup':unpack();break;
  case 'duplicate':duplicate();break;
  case 'apply':commit(true);break;
  case 'revert':commit(false);break;
  case 'undo':undo(false);break;
  case 'redo':undo(true);break;
  case 'run':if(run?.paused)resume();else simulate();break;
  case 'stop':stop();status('Просмотр остановлен');break;
  case 'trial':simulate(s.sel,true);break;
  case 'branch':simulate(s.sel);break;
  case 'between':{const [a,b]=edge.split('-').map(Number);library(node(a).p===node(b).p?node(a).p:0,undefined,a,b);break}
  case 'next':library(node(s.sel).p,undefined,s.sel);break;
  case 'var':{const n=node(s.sel);if(!n.detail.includes('{{result}}')){remember();n.detail+=' {{result}}';draw();save()}break}
  case 'add':if(adding)pick(s.sel);else library(userPicked?(group(node(s.sel))?s.sel:node(s.sel).p):0);break;
  case 'inside':library(s.sel);break;
  case 'back':pick(s.sel);break;
  case 'cut':cut();break;
  case 'remove':remove();break;
  case 'panel':s.panel=!s.panel;adding=null;inspector();save();break;
  case 'in':scale(1.17);break;
  case 'out':scale(1/1.17);break;
  case 'fit':fit(true);save();break;
 }
});
aside.addEventListener('input',e=>{if(e.target.hasAttribute('data-find')){pageIndex=0;filterPalette(e.target.value)}});
aside.addEventListener('change',e=>{
 if(e.target.dataset.position)return reorder(e.target.closest('[data-lane]').dataset.lane,+e.target.dataset.position,+e.target.value)
 if(e.target.dataset.tech)return changeTechnical(e.target)
 if(e.target.dataset.place){
  const k=e.target.dataset.place;adding[k]=+e.target.value;
  if(k==='p'){adding.pt=null;pageIndex=0;filterPalette(searchTerm)}
  else if(k==='after')q('.library details:last-of-type summary').textContent='Связь · '+(node(adding.after)?.title||'без связи');
  return
 }
 if(e.target.dataset.to&&e.target.value){connect(s.sel,+e.target.value);return}
 const linkKey=e.target.dataset.link;
 if(linkKey&&edge){
  const el=e.target,r={...rule(edge)},v=linkKey==='on'?el.checked:linkKey==='delay'?Math.min(3600,Math.max(0,Math.round(el.valueAsNumber||0))):el.value;
  if(linkKey==='delay'&&el.valueAsNumber!==v)el.value=v;
  if(r[linkKey]===v)return;
  remember();r[linkKey]=v;s.rules[edge]=r;
  const dest=node(+edge.split('-')[1]);
  if(dest.host&&edge==='1-'+dest.id){dest.login=r.on!==false&&r.when!=='ref';dest.seconds=r.delay||0}
  if(linkKey==='when')inspector();
  else{const tmp=document.createElement('div');tmp.innerHTML=connection();q('.tagline').textContent=tmp.querySelector('.tagline').textContent}
  const dst=node(+edge.split('-')[1]),desc=stage.querySelector('[data-node="'+dst.id+'"] > .summary');if(desc)desc.innerHTML=text(dst);
  wires();save();status('Связь обновлена · '+(r.on===false?'выключена':kinds[r.when])+(r.when!=='ref'&&r.delay?' · '+r.delay+' с':''),'cable');return
 }
 const el=e.target,k=el.dataset.k,n=node(s.sel);if(!k)return;
 let v=el.type==='checkbox'?el.checked:el.type==='number'?Math.min(+el.max,Math.max(+el.min,Math.round(el.valueAsNumber||0))):el.value.trim();
 if(['condition','op1','op2','builtin'].includes(k))v=Number(v)
 if(v===''&&!['sourceHost','args','description','argsIn','resultName'].includes(k)){el.value=n[k];return}
 if(el.type==='number'&&el.valueAsNumber!==v)el.value=v;
 if(v===n[k])return;
 remember();n[k]=v;
 if(k==='memoryCondition'){n.condition=v?2:0;delete n.memoryCondition}
 if(k==='sourceHost'&&n.legacy&&!v){
    if(![0,2,3].includes(n.condition))n.condition=0
    if(![1,2,3].includes(n.op1))n.op1=2
    if(![1,2,3].includes(n.op2))n.op2=-1
 }
 if(k==='sourceHost')n.watchUnit=''
 if(k==='gate'&&v==='cpu')n.limit=Math.min(100,n.limit??50)
 if(k==='gate'&&v==='port')n.limit=n.limit||8080
 if(k==='trigger'){
    if(v===triggerName(6))n.sourceHost=n.sourceHost||distros[0]||''
    if(!n.legacy&&![2,6].map(triggerName).includes(v))n.sourceHost=''
    if(!n.legacy&&[2,6,7].map(triggerName).includes(v))n.condition=0
    if(v===triggerName(3)&&!n.legacy)n.condition=2
    const id='1-'+n.id
    if(v===triggerName(0)&&!s.links.some(l=>key(l)===id)){s.links.push([1,n.id]);s.rules[id]={when:'start',delay:0}}
    if(v!==triggerName(0)&&v!=='По связи'&&s.rules[id]?.when==='start'){delete s.rules[id];s.links=s.links.filter(l=>key(l)!==id)}
 }
 if(['gate','sourceHost','memoryCondition','condition','op1','op2','beforeQueue','on'].includes(k)){
    const pos=aside.scrollTop;finish(tr2('Черновик изменён','Draft updated'));aside.scrollTop=pos;return
 }
 if(n.host&&['seconds','login'].includes(k)){
  const id='1-'+n.id;s.links=s.links.filter(l=>key(l)!==id);delete s.rules[id];
  if(n.login){s.links.push([1,n.id]);s.rules[id]={when:'start',delay:n.seconds}}
  finish('Черновик изменён');return
 }
 if(k==='dry'){finish('Черновик изменён');return}
 if(k==='scenario'){
  n.t=v?'folder':'frame';n.trigger=n.trigger||'Вручную';delete n.scenario;
  for(const l of links(n.id)){
   const k=key(l),r={...rule(k)};
   if(!v&&r.when!=='ref'){r.beforeMode=r.when;r.when='ref'}
   else if(v&&r.beforeMode&&!contextOnly(...l)&&l.every(i=>node(i).t!=='frame')){r.when=r.beforeMode;delete r.beforeMode}
   s.rules[k]=r
  }
  finish(v?'Группа запускается как сценарий. Состав и положение сохранены.':'Обычная группа. Внешние связи оставлены как привязки.');return
 }
 if(k==='serviceEnv'){
  n.t=v==='Windows'?'ws':'svc';delete n.serviceEnv;delete n.record;n.detail='Запустить';n.mode='Вручную';
  if(n.t==='svc'){n.machine=v;n.unit=listUnits(v)[0]||'user/example.service';n.title=unitName(n.unit);n.scope=n.unit.split('/')[0]}else{delete n.unit;delete n.machine;n.title=catalogs.ws[0]||'Служба Windows'}
 }
 if(k==='unit'){n.title=unitName(v);n.scope=v.split('/')[0];delete n.record}
 if(k==='title'){delete n.record;if(n.t==='ws')delete n.service}
 if(['trigger','serviceEnv','unit','join','env'].includes(k)||k==='value'&&n.t==='usage'){finish('Параметры изменены в черновике');return}
 if(k==='keep'&&!v)n.recover=false;
 if(k==='recover'&&v)n.keep=true;
 if(['automatic','keep','recover'].includes(k)){draw();save();status('Изменено в черновике. Настройки компьютера не затронуты.','pencil');return}
 if(k==='criterion'){delete n.endpoint;if(n.t==='probe'){n.title='Проверка '+({tcp:'TCP',http:'HTTP',process:'процесса'})[v];n.detail=endpoint(n)}}
 if(k==='endpoint'&&n.t==='probe')n.detail=v;
 if(k==='mode'){
  for(const l of s.links.filter(l=>l[1]===n.id)){
   const h=key(l),r={...rule(h)};
   if(isNative(n)&&r.when!=='ref'){r.previous=r.when;r.when='ref'}
   else if(!isNative(n)&&r.previous&&!contextOnly(...l)){r.when=r.previous;delete r.previous}
   s.rules[h]=r;
  }
 }
 if(['criterion','mode','pause'].includes(k)||k==='title'&&catalogs[n.t]){draw();save();status('Черновик изменён','check');return}
 const box=stage.querySelector('[data-node="'+n.id+'"]');
 if(box){box.querySelector('.move b').textContent=n.title;box.querySelector('.move').setAttribute('aria-label',n.title);const desc=box.querySelector(':scope > .summary');if(desc)desc.innerHTML=text(n)}
 if(q('[data-explain]'))q('[data-explain]').textContent=explain(n);
 q('aside h2').textContent=n.title;sync();save();status('Черновик изменён','check')
});
root.addEventListener('keydown',e=>{
 if(!root.contains(e.target)&&!root.matches(':hover'))return;
 e.stopPropagation();
 if(adding&&e.key==='Escape'){pick(s.sel);return}
 if(e.target.hasAttribute('data-find')&&e.key==='Enter'){e.preventDefault();q('[data-type]')?.click();return}
 if(e.target.closest('input,select,textarea'))return;
 if(e.code==='KeyA'&&!e.ctrlKey&&!e.metaKey&&!e.altKey){e.preventDefault();library();return}
 if((e.ctrlKey||e.metaKey)&&!drag){
  if(e.code==='KeyG'){e.preventDefault();e.shiftKey?unpack():pack();return}
  if(e.code==='KeyD'){e.preventDefault();duplicate();return}
  if(e.code==='KeyA'){e.preventDefault();selectSet(children(node(s.sel).p).map(n=>n.id));return}
  if(e.code==='KeyS'){e.preventDefault();commit(true);return}
 }
 const k=e.key;if(k==='Escape'){if(drag)release({pointerId:drag.pointer,type:'pointercancel'});clearPins();reset();sync();inspector();status('Выбор отменён');return}
 if(drag)return;
 if(e.ctrlKey&&['KeyZ','KeyY'].includes(e.code)){e.preventDefault();undo(e.code==='KeyY'||e.shiftKey);return}
 if(k==='Delete'||k==='Backspace'){e.preventDefault();if(edge)cut();else remove();return}
 if(k.startsWith('Arrow')){
  e.preventDefault();const n=node(s.sel),step=e.shiftKey?24:6;remember();
  for(const a of selected().map(node))move(a,a.x+step*((k==='ArrowRight')-(k==='ArrowLeft')),a.y+step*((k==='ArrowDown')-(k==='ArrowUp')));save()
 }
});
// Layout and execution are separate. A no-op round trip must preserve even unknown fields.
const executable=new Set(['app','auto','ws','svc','distro','note','wait','cmd','probe','frame','manual','signin','clock','wake','procEvent','svcEvent','loadEvent','wslevent','variable','network','state','usage','compare','ifelse','stopFlow','sequence','gate','comment']);
function answerFile(id,path){
 const n=node(id);if(!n||!path||pending)return;
 remember();n.path=path;if(!n.legacy)n.title=path.split('\\').pop();finish('Черновик изменён')
}
function compileBoard(){
 const layout=structuredClone(s),copy=n=>layout.nodes.find(x=>x.id===n.id);
 const plans=[],rules=structuredClone(base.rules),before=JSON.parse(baseline);
 const old=n=>before.nodes.find(x=>x.id===n.id);
 const active=l=>rule(key(l)).on!==false&&rule(key(l)).when!=='ref';
 const error=(n,msg)=>{throw Error(n.title+' · '+msg)};
 const sorted=list=>list.sort((a,b)=>(a.planIndex??1e6)-(b.planIndex??1e6));
 for(const m of base.machines){
  const n=s.nodes.find(a=>a.host===m.name);if(!n?.managed)continue;
  const edge=s.links.find(l=>l[0]===1&&l[1]===n.id);
  const login=!!edge&&active(edge),delay=login?rule(key(edge)).delay:n.seconds;
  if(delay>300)error(n,'Задержка WSL до 300 с');
  if(login&&!m.start&&!base.pulse)error(n,'Сначала включите запуск Pulse при входе');
  if(s.nodes.some(a=>under(a,n.id)&&a.planIndex!=null&&inbound(a).length))error(n,'План WSL · Только привязка');
  const units=sorted(s.nodes.filter(a=>under(a,n.id)&&a.t==='svc'&&(node(a.p)?.profile||a.p===n.id||a.planIndex!==undefined)&&a.on&&!inbound(a).length));
  const plan=units.map((a,i)=>{
   if(!a.unit||a.machine!==n.host||a.detail!=='Запустить')error(a,'План WSL поддерживает запуск служб этого дистрибутива');
   copy(a).planIndex=i;
   return {id:a.unit,optional:a.required===undefined?node(a.p)?.required===false:!a.required}
  });
  if(new Set(plan.map(x=>x.id)).size!==plan.length)error(n,'Повтор юнита в плане');
  const profile={login,delay,keep:n.keep,recover:n.recover,plan};
  if(!same(profile,{login:!!m.start,delay:m.delay??15,keep:!!m.keep,recover:!!m.recover,plan:m.plan||[]})){
   plans.push({...profile,name:m.name,revision:m.revision});copy(n).revisionKey=fingerprint([login,n.keep,n.recover,delay,plan])
  }
 }
 const leaf=(n,original,extraDelay=0)=>{
  const prior=old(n);
  if(original&&prior&&same(fields(prior),fields(n))&&!extraDelay)return structuredClone(original);
  const m=n.machine||distros[0]||'';
  const x={name:n.title,machine:'',kind:n.t,origin:'',args:'',gate:'time',limit:50,skip:false,...original,on:!!n.on,delay:(n.delay||0)+extraDelay,timeout:n.timeout||original?.timeout||90};
  if(n.raw)return copyTiming(n,{...structuredClone(n.raw),on:!!n.on,delay:x.delay,timeout:x.timeout});
  copyTiming(n,x);
  switch(n.t){
   case 'auto':case 'app':
    if(n.mode==='Windows')error(n,'Штатный запуск настраивается в Автозагрузке');
    if(!n.path)error(n,'Выберите EXE');
    Object.assign(x,{kind:'app',name:n.path,args:n.args||''});break;
   case 'ws':
    if(n.mode!=='Вручную'||n.detail!=='Запустить')error(n,'Измените системный режим в Службах');
    Object.assign(x,{kind:'service',name:n.service||records.services.find(a=>a[0]===n.title)?.[1]||n.title});break;
   case 'svc':
    if(n.detail!=='Запустить'||!n.unit||!m)error(n,'Выберите юнит для запуска');
    Object.assign(x,{kind:'unit',name:n.unit,machine:m});break;
   case 'cmd':
    if(!distros.includes(n.env)||!/^\/[a-zA-Z0-9_./-]+$/.test(n.detail))error(n,'Для запуска выберите WSL и абсолютный путь к скрипту');
    Object.assign(x,{kind:'script',machine:n.env,name:n.detail});break;
   case 'distro':
    if(!m||n.value!=='Запустить')error(n,'Выберите дистрибутив для запуска');
    Object.assign(x,{name:m,machine:m});break;
   case 'wait':x.name=n.title;break;
   case 'note':x.name=n.detail;break;
   case 'probe':{
    const v=endpoint(n).match(/^(?:127\.0\.0\.1|localhost):(\d+)$/);
    if(criterion(n)!=='tcp'||!v||+v[1]>65535||!+v[1])error(n,'Укажите локальный TCP-порт');
    Object.assign(x,{kind:'wait',gate:'port',limit:+v[1]});break
   }
   case 'network':Object.assign(x,{kind:'wait',gate:'net'});break;
   case 'usage':if(n.value==='GPU')error(n,'GPU · только моделирование');
    Object.assign(x,{kind:'wait',gate:n.value==='CPU'?'cpu':'ram',limit:n.value==='CPU'?(n.threshold??80):(n.free??1024)});break;
   case 'variable':Object.assign(x,{kind:'probe',out:n.value,sensor:'number',value:Number(n.data||0)});break;
   case 'compare':Object.assign(x,{kind:'compare',out:n.resultName||'test'+n.id,arg:n.value,op:'eq',value:Number(n.data||0)});break;
   case 'ifelse':Object.assign(x,{kind:'branch',arg:n.value});break;
   case 'state':Object.assign(x,{kind:'probe',out:n.resultName||'state'+n.id,sensor:'serviceUp',subject:n.value});break;
   default:error(n,'Доступно только моделирование. Вынесите блок из исполняемой ветки.')
  }
  return x
 };
 function fields({id,t,on,delay,title,unit,machine,detail,path,args,timeout,mode,env,value,endpoint,threshold,free,criterion,data,resultName,gate,limit,skip,delivery,format,raw,condition,pressure,watchApp,watchUnit,sourceHost,op1,op2,builtin,service}){
  return [id,t,on,delay,title,unit,machine,detail,path,args,timeout,mode,env,value,endpoint,threshold,free,criterion,data,resultName,gate,limit,skip,delivery,format,raw,condition,pressure,watchApp,watchUnit,sourceHost,op1,op2,builtin,service]
 }
 const items=ordered('queue');
 // Queue steps use their own sequential engine. Explicit links can reorder a linear chain.
 const queueEdges=s.links.filter(l=>active(l)&&l.every(i=>items.some(n=>n.id===i)));
 if(queueEdges.length){
  const chain=[],remaining=new Set(items);
  while(remaining.size){
   const roots=[...remaining].filter(n=>!queueEdges.some(([a,b])=>b===n.id&&remaining.has(node(a))));
   if(roots.length!==1||queueEdges.filter(l=>l[0]===roots[0].id).length>1)error(node(6),'Соедините шаги в один маршрут');
   chain.push(roots[0]);remaining.delete(roots[0])
  }
  items.splice(0,items.length,...chain)
 }
 const steps=items.map((n,i)=>{copy(n).step=i;delete copy(n).queueRank;const x=leaf(n,base.steps[n.step]);const l=queueEdges.find(l=>l[1]===n.id);
  if(l){if(rule(key(l)).when!=='success')error(n,'Очередь поддерживает только связи по успеху');x.delay=(n.delay||0)+rule(key(l)).delay}
  return x});
 copy(node(6)).hash=fingerprint(steps);

 const bound=new Set(),owned=new Set();
 for(const n of s.nodes.filter(a=>a.binding&&a.t==='frame')){
  // Keep the original workflow disabled. Switching back reuses that slot.
  const r=rules[n.index];r.on=false;copy(n).binding=fingerprint(r);
  bound.add(n.index)
 }
 const events={signin:0,manual:7,clock:1,wake:5,procEvent:4,svcEvent:2,loadEvent:3,wslevent:6};
 const tasks=s.nodes.filter(n=>flexible(n)&&n.t==='folder'||Object.hasOwn(events,n.t)&&!n.p);
 function sourceFor(n){
  const wires=inbound(n);
  if(wires.length>1)error(n,'AND / OR · только моделирование');
  const src=node(wires[0]?.[0]);
  if(src?.host&&src.managed)return {t:6,machine:src.host};
  if(src&&[1,11].includes(src.id))return {t:0};
  return null
 }
 function graph(root,list,prior){
  const ids=list.map(n=>n.id),edges=s.links.filter(l=>active(l)&&l.every(i=>ids.includes(i)));
  if(!list.length||list.length>20)error(root,'Сценарий должен содержать от 1 до 20 действий');
  const graph=list.map((n,i)=>{
   const ins=edges.filter(l=>l[1]===n.id),outs=edges.filter(l=>l[0]===n.id);
   if(ins.length>1&&n.join==='and')error(n,'AND доступен для моделирования');
   if(ins.length>1&&new Set(ins.map(l=>rule(key(l)).delay)).size>1)error(n,'Разные задержки входов');
   const delay=ins.length?rule(key(ins[0])).delay:i===0?(inbound(n).find(l=>l[0]===root.id)?rule(root.id+'-'+n.id).delay:inbound(root).map(l=>rule(key(l)).delay)[0]||0):0;
   const source=prior?.graph?.[n.step],x=leaf(n,source);
   x.delay=(n.delay||0)+delay;
   if(x.delay>3600)error(n,'Задержка превышает 3600 с');
   copy(n).step=i;
   x.skip=false;delete x.finish;delete x.failTo;x.okTo=edges.length?-1:i+1<list.length?i+1:-1;
   for(const l of outs){
    const type=rule(key(l)).when,to=ids.indexOf(l[1]);
    if(type==='start')error(n,'Одновременный запуск доступен для моделирования');
    if(type!=='fail'){if(x.okTo>=0)error(n,'Несколько ветвей успеха');x.okTo=to}
    if(type!=='success'){if(x.failTo!=null)error(n,'Несколько ветвей ошибки');x.failTo=to}
   }
   return x
  });
  const starts=ids.filter(id=>!edges.some(l=>l[1]===id));
  if(edges.length&&starts.length!==1)error(root,'Соедините шаги в один маршрут');
  return {graph,startAt:edges.length?ids.indexOf(starts[0]):0,v:2}
 }
 function compile(n,list,t,event){
  const prior=n.binding?base.rules[n.index]:null;
  if(prior)bound.add(n.index);
  const ids=list.map(a=>a.id);
  const spec=(tree,root,arr)=>[fields(root),root.trigger,root.atTime,root.beforeQueue,root.state,root.period,arr.map(fields),tree.links.filter(l=>l.every(i=>ids.includes(i))||l[1]===root.id).map(l=>[l,tree.rules[key(l)]])];
  if(prior&&!n.template&&old(n)&&list.every(a=>old(a))&&same(spec(s,n,list),spec(before,old(n),list.map(old)))&&
    (!prior.graph||list.length===prior.graph.length)&&t===prior.t&&n.on===prior.on)return;
  if(t==null||t===-1)error(n,'Выберите способ запуска сценария');
  const src=n.template||prior;
  const r={a:2,c:0,next:-1,script:0,limit:85,unit:'',windows:true,machine:'',...src,
    on:!!n.on,name:n.title,t};
  if(n.legacy){
    if(list.length)error(n,tr2('Добавляйте действия в сценарий с графом','Add actions to a graph workflow'));
    Object.assign(r,{a:n.op1,next:n.op2,script:n.builtin,unit:n.watchUnit||''});
    if(n.path||r.app)r.app=n.path||''
  }else{
    // Do not rewrite an existing graph when editing its trigger or place in the login sequence.
    const wiring=tree=>tree.links.filter(l=>l.every(i=>ids.includes(i))||l[1]===n.id&&tree.rules[key(l)]?.delay).map(l=>[l,tree.rules[key(l)]]);
    if(n.template||!prior?.graph||prior.graph.length!==list.length||
       list.some((a,i)=>a.step!==i||!old(a)||!same(fields(a),fields(old(a))))||!same(wiring(s),wiring(before)))
      Object.assign(r,graph(n,list,src));
  }
  r.c=n.condition??r.c;
  if(t===1)r.time=event?.value||n.atTime||'09:00';
  if(t===4)r.triggerApp=event?.value||n.watchApp||'';
  if(t===2)r.unit=event?.value||n.watchUnit||'';
  if(t===3||r.c===2)r.limit=event?.threshold||n.pressure||85;
  if(t===6||t===2||n.legacy){
    r.machine=event?.machine||n.sourceHost||'';r.windows=!r.machine;
    if(t===6&&!r.machine)error(n,tr2('Выберите дистрибутив','Choose a distribution'))
  }else if(src?.t!==t){r.machine='';r.windows=true}
  if(t===0&&(n.beforeQueue||r.beforeQueue!=null))r.beforeQueue=!!n.beforeQueue;
  if(t!==0)delete r.beforeQueue;
  const i=prior?n.index:rules.length;rules[i]=r;
  Object.assign(copy(n),{index:i,binding:fingerprint(r)})
 }
 function branch(start){
  const seen=new Set(),list=[];
  function walk(id){
   if(seen.has(id))return;seen.add(id);
   for(const l of s.links.filter(l=>l[0]===id&&active(l))){
    const a=node(l[1]);if(a.fixed||a.binding||group(a)||seen.has(a.id))continue;
    if(under(a,6)||a.planIndex!=null||a.p&&tasks.some(g=>under(a,g.id)))error(a,'Шаг принадлежит нескольким маршрутам');
    if(owned.has(a.id))error(a,'Шаг принадлежит нескольким маршрутам');
    owned.add(a.id);list.push(a);walk(a.id)
   }
  }
  walk(start);return list
 }
 for(const n of tasks){
  if(n.dry&&!n.binding)continue;
  const event=Object.hasOwn(events,n.t)?n:null;
  const list=event?branch(n.id):membersOf(n.id).filter(a=>!flexible(a)&&a.t!=='comment'&&!a.binding);
  if(!event&&list.some(a=>a.planIndex!=null))error(n,'План WSL · Только привязка');
  if(!list.length&&!n.binding&&!n.legacy)continue;
  let t=event?events[n.t]:n.trigger==='По связи'?(inbound(n).some(l=>[1,11].includes(l[0]))?0:-1):[0,1,2,3,4,5,6,7].find(t=>triggerName(t)===n.trigger);
  if(event&&((t===3&&n.value!=='RAM')||(t===1&&n.period&&n.period!=='Каждый день')||([4,6].includes(t)&&n.state==='Завершение')||(t===6&&n.value==='Остановка')||(t===2&&n.state!=='Остановлена')))error(n,'Этот триггер доступен для моделирования');
  if(event&&list.length&&inbound(list[0]).some(l=>rule(key(l)).when==='fail'))error(n,'Этот триггер доступен для моделирования');
  if(!event&&n.trigger==='По связи'){
   const src=sourceFor(n);if(!src)error(n,'Выберите способ запуска сценария');
   compile(n,list,src.t,src)
  }else compile(n,list,t,event);
 }
 for(const n of s.nodes){
  if(n.fixed||group(n)||n.legacy||n.planIndex!=null||node(n.p)?.profile||under(n,6)||owned.has(n.id)||Object.hasOwn(events,n.t)||n.t==='comment')continue;
  if(tasks.some(a=>under(n,a.id))||s.nodes.some(a=>a.t==='frame'&&a.binding&&under(n,a.id)))continue;
  const src=sourceFor(n);
  const direct=src||(!inbound(n).length&&(n.mode==='Pulse'||n.p===1&&n.mode!=='Вручную')?{t:0}:null);
  if(!direct&&!n.binding)continue;
  if(!direct&&n.binding){const r=rules[n.index];r.on=false;copy(n).binding=fingerprint(r);copy(n).on=false;bound.add(n.index);continue}
  if(!n.on&&n.unbound)continue;
  if(!n.on&&!n.binding)continue;
  if(n.t==='svc'&&node(n.p)?.host&&!src)continue;
  if(n.t==='auto'&&n.mode==='Windows')continue;
  compile(n,[n,...branch(n.id)],direct.t,direct)
 }
 const removed=base.rules.map((_,i)=>i).filter(i=>!bound.has(i));
 if(removed.some(i=>!s.deleted?.includes(i)))throw Error('Сценарии изменены. Обновите доску');
 delete layout.deleted;
 const ids=rules.map((_,i)=>i).filter(i=>!removed.includes(i));
 if(s.nodes.some(n=>n.loginRank!=null)){
   const order=loginNodes().filter(n=>n.id!==6).map(n=>copy(n).index).filter(i=>Number.isInteger(i)&&rules[i]?.t===0);
   const slots=ids.filter(i=>order.includes(i));
   if(slots.length!==order.length)throw Error(tr2('Проверьте порядок входа','Check sign-in order'));
   let j=0;ids.forEach((v,i)=>{if(slots.includes(v))ids[i]=order[j++]})
 }
 const next=ids.map(i=>rules[i]);
 for(const n of layout.nodes){
   delete n.loginRank;delete n.template;
   if(!n.binding)continue;
   n.index=ids.indexOf(n.index);
   if(n.index<0)error(n,'Обновите доску');
   n.binding=fingerprint(next[n.index])
 }
 return {token:base.token,base:base.rules,rules:next,old:base.steps,steps,plans,layout}
}

function mount(){
 inventory();project();baseline=clone();savedKey=identity();
 if(host.clientWidth>=840)adding={p:0,after:0};
 draw();center();status('Перетащи компонент на холст · Ctrl+G объединяет выбранное · A открывает библиотеку','blocks');
 const observer=new ResizeObserver(()=>{if(!drag)center()});observer.observe(view);
 const locale=io.localize(root);
 return {refresh,answer,focus,dirty:()=>identity()!==savedKey,pending:()=>pending,destroy(){stop();observer.disconnect();locale?.disconnect()}}
}
return mount()
}

// The persisted graph uses stable keys. Translate presentation only, never command or form values.
const studioLabels=new Map([
 ["Свободно","Free"],
 ["Сценарий будет отключён","Workflow will be disabled"],
 ["Шаги сохранятся","Steps will be retained"],
 ["Свободный холст","Free canvas"],
 ["Библиотека компонентов","Component library"],
 ["Библиотека","Library"],
 ["объединить выбранные блоки или создать группу","group selection or create a group"],
 ["Группа","Group"],
 ["Отменить","Undo"],
 ["Повторить","Redo"],
 ["Проверить","Simulate"],
 ["Остановить просмотр","Stop simulation"],
 ["Свойства","Properties"],
 ["Холст","Canvas"],
 ["Перемещайте блоки за заголовок","Move blocks by their titles"],
 ["соединяйте точки справа и слева","connect the left and right sockets"],
 ["Стрелки сдвигают выбранный блок","Use arrows to move selection"],
 ["Уменьшить","Zoom out"],
 ["Увеличить","Zoom in"],
 ["Показать всю доску","Show board"],
 ["Вместить все блоки","Fit all"],
 ["Параметры блока","Block properties"],
 ["Откатить","Revert"],
 ["Применить","Apply"],
 ["Система","System"],
 ["Вход в систему","Sign-in"],
 ["Событие","Event"],
 ["Вход в ОС","Sign-in"],
 ["Профиль","Profile"],
 ["Служба","Service"],
 ["Запустить","Start"],
 ["Автозагрузка","Startup"],
 ["Приложение","Application"],
 ["Автозапуск","Startup"],
 ["Вручную","Manual"],
 ["Копия проекта","Project backup"],
 ["Архив","Archive"],
 ["Дистрибутив","Distribution"],
 ["Запуск","Start"],
 ["Очередь","Queue"],
 ["После входа","After sign-in"],
 ["До готовности","Until ready"],
 ["Таймер","Timer"],
 ["Пауза","Delay"],
 ["Подождать","Wait"],
 ["Уведомление","Notification"],
 ["Уведомить","Notify"],
 ["Всё готово","Ready"],
 ["Команда","Command"],
 ["Готовность","Readiness"],
 ["Проверка","Check"],
 ["Раскладка","Layout"],
 ["Под управлением","Managed by"],
 ["Права","Permissions"],
 ["Постоянный режим","Persistent access"],
 ["При старте","On start"],
 ["После успеха","On success"],
 ["При ошибке","On failure"],
 ["При завершении","On completion"],
 ["Только привязка","Reference only"],
 ["Недоступно","Unavailable"],
 ["Приостановлено","Paused"],
 ["Работает","Running"],
 ["Остановлен","Stopped"],
 ["Дополнительные","Optional"],
 ["Основные","Required"],
 ["В составе группы","Inside group"],
 ["Профиль изменился","Profile changed"],
 ["Откати черновик для загрузки новой версии","Revert to reload the latest version"],
 ["Изменения применены","Applied"],
 ["Изменения отклонены","Changes declined"],
 ["Черновик сохранён","Draft retained"],
 ["Черновик отменён","Draft discarded"],
 ["Восстановлено последнее применённое состояние","Restored the last saved state"],
 ["Изменения в профиле","Profile changed"],
 ["Откати черновик и повтори","Revert and try again"],
 ["Доска слишком большая для сохранения","Board too large to save"],
 ["Проверка и сохранение","Validating and saving"],
 ["При входе","At sign-in"],
 ["По расписанию","Scheduled"],
 ["Остановка службы","Service stopped"],
 ["Порог памяти","Memory pressure"],
 ["Запуск приложения","App started"],
 ["Пробуждение","Resume"],
 ["Профиль изменён","Profile changed"],
 ["откатите черновик","revert draft"],
 ["Черновик","Draft"],
 ["есть изменения","unsaved changes"],
 ["Текущий профиль","Current profile"],
 ["ЛКМ","left click"],
 ["несколько блоков","multi-select"],
 ["группа","group"],
 ["протяжка","drag"],
 ["рамка","marquee"],
 ["шаг","step"],
 ["шага","steps"],
 ["шагов","steps"],
 ["Блоки","Blocks"],
 ["Связи","Links"],
 ["Правка повторена","Redone"],
 ["Правка отменена","Undone"],
 ["Выход","Output"],
 ["Вход","Input"],
 ["Через","After"],
 ["Отключено","Disabled"],
 ["По связи","Linked"],
 ["Автовход","Auto sign-in"],
 ["вкл","on"],
 ["выкл","off"],
 ["Внешнее управление","Externally managed"],
 ["Удержание","Keep alive"],
 ["Пользовательская очередь","Custom queue"],
 ["Без своего запуска","No trigger"],
 ["Локально","Local"],
 ["Пример","Example"],
 ["входов","inputs"],
 ["По выбору","Optional"],
 ["Обязательные","Required"],
 ["система","system"],
 ["пользователь","user"],
 ["Закреплённые разделы","Pinned sections"],
 ["Службы","Services"],
 ["Приложения и задачи","Apps and tasks"],
 ["Без удержания","No keep-alive"],
 ["Восстановление","Recovery"],
 ["Добавить блок","Add block"],
 ["Шаг","Step"],
 ["Свернуть","Collapse"],
 ["Раскрыть","Expand"],
 ["Старт","Start"],
 ["Успех","Success"],
 ["Ошибка","Failure"],
 ["Финиш","End"],
 ["Привязка","Reference"],
 ["Выкл","Off"],
 ["Назад","Back"],
 ["Далее","Next"],
 ["Штатным запуском управляет","Startup managed by"],
 ["Для запуска по связи выбери","To run on a link select"],
 ["или ручной режим службы","or manual service mode"],
 ["Вход в","Sign in to"],
 ["задаёт начало маршрута","starts the workflow"],
 ["Обратная связь служит только для привязки","Reverse links are references only"],
 ["Автозапуск по этой связи замкнул бы цикл","This would cause a cycle"],
 ["Сохранена только привязка","Saved as reference"],
 ["Привязка показывает зависимость без запуска","References do not trigger actions"],
 ["Свойства связи","Link properties"],
 ["Куда","Target"],
 ["Связь включена","Link enabled"],
 ["Когда срабатывает","Trigger"],
 ["Задержка","Delay"],
 ["Зачем нужна связь","Reason"],
 ["Например","Example"],
 ["дождаться сети","wait for network"],
 ["Связь выключена","Link disabled"],
 ["Без запуска","No trigger"],
 ["через","after"],
 ["сразу","immediately"],
 ["Вставить блок","Insert block"],
 ["Разорвать связь","Disconnect"],
 ["Тип запуска","Startup type"],
 ["Автоматически","Automatic"],
 ["Отложенный","Delayed"],
 ["Отключена","Disabled"],
 ["Кто запускает","Launch with"],
 ["Действие","Action"],
 ["Перезапустить","Restart"],
 ["Остановить","Stop"],
 ["Аргументы запуска","Arguments"],
 ["Необязательно","Optional"],
 ["Входящие связи сохраняются как привязки","Incoming links become references"],
 ["не дублирует штатный запуск","does not duplicate native startup"],
 ["События","Events"],
 ["Действия","Actions"],
 ["Условия","Conditions"],
 ["Логика","Logic"],
 ["Организация","Organize"],
 ["Пользователь вошёл","User signed in"],
 ["Сеанс","Session"],
 ["Текущий пользователь","Current user"],
 ["Монитор готов","Monitor ready"],
 ["Режим","Mode"],
 ["Один раз","Once"],
 ["Состояние","State"],
 ["Старт или остановка","Start or stop"],
 ["Остановка","Stop"],
 ["Расписание","Schedule"],
 ["Время и периодичность","Time and recurrence"],
 ["Время","Time"],
 ["Кнопка запуска","Run button"],
 ["Подпись","Label"],
 ["Процесс","Process"],
 ["Появился или завершился","Started or exited"],
 ["Имя процесса","Process name"],
 ["Смена статуса","Status change"],
 ["или","or"],
 ["Порог нагрузки","Load threshold"],
 ["Метрика","Metric"],
 ["Подключение сети","Network connection"],
 ["Сеть стала доступна","Network available"],
 ["Сеть","Network"],
 ["Любая","Any"],
 ["Выход из сна","Wake"],
 ["Запуск или автозагрузка","Launch or startup"],
 ["Запуск или остановка","Start or stop"],
 ["Контейнер","Container"],
 ["Действие над контейнером","Container action"],
 ["Имя контейнера","Container name"],
 ["Файл или папка","File or folder"],
 ["Действие с путём","Path action"],
 ["Путь","Path"],
 ["Копия","Backup"],
 ["Экспорт дистрибутива","Export distribution"],
 ["Формат","Format"],
 ["Питание","Power"],
 ["Сон и состояние экрана","Sleep and display"],
 ["Не засыпать","Keep awake"],
 ["Не гасить экран","Keep screen on"],
 ["Обычный режим","Normal"],
 ["запрос","request"],
 ["Вызов","Call"],
 ["или вебхука","or webhook"],
 ["Адрес","Address"],
 ["Сообщение с результатом","Result message"],
 ["Статус","Status"],
 ["Процесс или служба","Process or service"],
 ["Объект","Target"],
 ["Сеть доступна","Network available"],
 ["Доступ к узлу","Host connectivity"],
 ["Узел","Host"],
 ["Нагрузка","Load"],
 ["Сравнение с порогом","Threshold check"],
 ["Ресурс","Resource"],
 ["Файл существует","File exists"],
 ["Проверка пути","Check path"],
 ["Результат шага","Step result"],
 ["Код или статус","Code or status"],
 ["Сравнить с","Compare with"],
 ["Тайм-аут","Timeout"],
 ["Значение переменной","Variable value"],
 ["Сравнение данных","Compare data"],
 ["Переменная","Variable"],
 ["Время и дата","Time and date"],
 ["Интервал часов","Time range"],
 ["Период","Period"],
 ["Своя проверка","Custom test"],
 ["Команда и код выхода","Command and exit code"],
 ["Все или любой вход","All or any input"],
 ["Да или нет","Yes or no"],
 ["Выражение","Expression"],
 ["Интервал в секундах","Seconds"],
 ["процесс","process"],
 ["Повтор","Repeat"],
 ["Число итераций","Iteration count"],
 ["Повторений","Iterations"],
 ["Параллельно","Parallel"],
 ["Запустить вместе","Run together"],
 ["Лимит веток","Branch limit"],
 ["По очереди","Sequence"],
 ["Выполнить по порядку","Run in order"],
 ["Продолжить","Continue"],
 ["Обработка ошибки","Error handler"],
 ["Запасная ветка","Fallback branch"],
 ["Любая ошибка","Any error"],
 ["Ошибка запуска","Launch error"],
 ["Закончить ветку","End branch"],
 ["Завершить","Stop"],
 ["Ветку","Branch"],
 ["Весь граф","Entire graph"],
 ["С режимом сценария","Workflow mode available"],
 ["Комментарий","Comment"],
 ["Заметка на холсте","Canvas note"],
 ["Текст","Text"],
 ["Данные для шагов","Step data"],
 ["Имя","Name"],
 ["Вход группы","Group input"],
 ["Параметр на входе","Parameter"],
 ["Имя входа","Input name"],
 ["Выход группы","Group output"],
 ["Результат на выходе","Result"],
 ["Имя выхода","Output name"],
 ["Ссылка на группу","Group reference"],
 ["Повторное использование","Reuse"],
 ["Свой компонент","Custom block"],
 ["Шаблон действия","Action template"],
 ["Название","Title"],
 ["Мой компонент","My component"],
 ["Задача","Task"],
 ["Планировщик","Scheduler"],
 ["По запросу","On demand"],
 ["Общая доска","Main canvas"],
 ["Без связи","No link"],
 ["Компоненты","Components"],
 ["Закрыть библиотеку","Close library"],
 ["Поиск компонентов","Find components"],
 ["Поиск по библиотеке","Search library"],
 ["Все","All"],
 ["Из профиля","From profile"],
 ["Добавить в","Add to"],
 ["блок","block"],
 ["Связь","Link"],
 ["без связи","no link"],
 ["Выход блока","Source block"],
 ["Нажми или перетащи блок на холст","Click or drag a block to the canvas"],
 ["службы","services"],
 ["скрипт","script"],
 ["автозапуск","startup"],
 ["Совпадений нет","No matches"],
 ["На доску","On board"],
 ["Служба работает","Service running"],
 ["Служба остановлена","Service stopped"],
 ["Юнит","Unit"],
 ["Процесс работает","Process running"],
 ["Код выхода","Exit code"],
 ["Порт","Port"],
 ["доступен","available"],
 ["ответил","responded"],
 ["Процесс создан","Process created"],
 ["Принято системой","System accepted"],
 ["Пауза закончилась","Wait complete"],
 ["Дистрибутив готов","Distribution ready"],
 ["Архив проверен","Archive verified"],
 ["Получено событие","Event received"],
 ["Все обязательные шаги","All required steps"],
 ["Хотя бы один шаг","Any step"],
 ["В модели результат задаётся для проверки веток","Select a sample result to test branches"],
 ["Внешние операции не выполняются","No external operations"],
 ["Дождаться состояния","Wait for status"],
 ["Дождаться остановки службы","Wait until stopped"],
 ["Проверить состояние","Check state"],
 ["Найти процесс","Find process"],
 ["и убедиться","and check"],
 ["что он работает","that it runs for"],
 ["Достаточно подтверждения создания процесса","Process creation is sufficient"],
 ["Дождаться завершения с кодом","Wait for exit code"],
 ["Дождаться","Wait for"],
 ["соединения с","connection to"],
 ["Получить ответ","Get response"],
 ["от","from"],
 ["Система приняла уведомление","Notification accepted"],
 ["Прочтение не проверяется","Read receipts are unavailable"],
 ["Выполнить проверочную команду внутри","Run a test inside"],
 ["с кодом","with code"],
 ["Команда завершилась с кодом","Command returned"],
 ["архив читается","archive readable"],
 ["Пользователь вошёл в систему","User signed in"],
 ["Дождаться всех выбранных веток","Wait for selected branches"],
 ["Обязательные шаги должны завершиться успешно","Required steps must succeed"],
 ["Завершить группу при первом успехе","Complete on first success"],
 ["Остальные шаги продолжаются","Other steps continue"],
 ["Попыток","Attempts"],
 ["Ожидаемый код","Expected code"],
 ["Хост и порт","Host and port"],
 ["Адрес проверки","Probe URL"],
 ["Критерий успеха","Success criterion"],
 ["Пробный результат","Simulated result"],
 ["Повторы","Retries"],
 ["Обязателен для группы","Required in group"],
 ["Событие в модели","Simulation result"],
 ["Готово с первой попытки","First attempt succeeds"],
 ["Готово со второй попытки","Second attempt succeeds"],
 ["Нет ответа","No response"],
 ["Точка останова","Breakpoint"],
 ["Проверить группу","Test group"],
 ["Проверить блок","Test block"],
 ["Проверить ветку","Test branch"],
 ["Название группы","Group name"],
 ["Включено","Enabled"],
 ["Режим сценария","Workflow mode"],
 ["Перед очередью","Before queue"],
 ["Ежедневно","Daily"],
 ["Подключи выход другого блока к левому порту группы","Connect an output to the group input"],
 ["Группа готова","Group ready"],
 ["Проверить сценарий","Test workflow"],
 ["Для порядка на холсте","Organize the canvas"],
 ["Включи режим сценария","Enable workflow mode"],
 ["чтобы задать триггер и общий результат","to set a trigger and result"],
 ["При выключении режима внешние связи группы станут привязками","Disabling converts external links to references"],
 ["Добавить в группу","Add to group"],
 ["Разгруппировать","Ungroup"],
 ["Удалить пустую группу","Delete empty group"],
 ["Подробный редактор","Advanced editor"],
 ["Выполнить","Run"],
 ["Повторять","Repeat"],
 ["Каждый день","Every day"],
 ["По будням","Weekdays"],
 ["По выходным","Weekends"],
 ["Завершение","Exit"],
 ["Остановлена","Stopped"],
 ["Порог","Threshold"],
 ["Длительность","Duration"],
 ["Создать папку","Create folder"],
 ["Копировать","Copy"],
 ["Переместить","Move"],
 ["Назначение","Destination"],
 ["мин","min"],
 ["Метод","Method"],
 ["Тело запроса","Request body"],
 ["Значение","Value"],
 ["Входной параметр","Input"],
 ["Объединение","Join"],
 ["все входы","all inputs"],
 ["любой вход","any input"],
 ["Среда","Environment"],
 ["Включить","Enable"],
 ["Отключить","Disable"],
 ["Только моделирование","Simulation only"],
 ["без выполнения","no execution"],
 ["Среда службы","Service host"],
 ["Путь к","Path to"],
 ["Выбрать","Select"],
 ["Способ запуска","Startup mode"],
 ["Аргументы","Arguments"],
 ["Штатная автозагрузка","Native startup"],
 ["не запускает повторно","will not run twice"],
 ["Запуск через","Launch via"],
 ["при входе","at sign-in"],
 ["Отдельный запуск из редактора","Run from editor"],
 ["Запуск в рамках родительской группы","Run with parent group"],
 ["Действие запускается входящим сигналом","Triggered by incoming link"],
 ["Управление","Manage"],
 ["Добавить действие","Add action"],
 ["Показаны настройки входа и запуска","Sign-in and startup settings for"],
 ["Поддерживать работу","Keep alive"],
 ["Восстанавливать","Recover"],
 ["Дополнительно","Advanced"],
 ["Запуск при входе","Run at sign-in"],
 ["Порядок и условия запуска","Order and conditions"],
 ["Обязательный шаг","Required step"],
 ["Вставить результат","Insert result"],
 ["результат входящего шага","previous step result"],
 ["Добавить связь","Add link"],
 ["Выбери получателя","Select target"],
 ["Следующий шаг","Next step"],
 ["Удалить блок","Delete block"],
 ["любая","any"],
 ["все","all"],
 ["Входящие связи","Incoming links"],
 ["Пример сигналов","Sample signals"],
 ["нажми для смены","click to change"],
 ["Пришёл","Received"],
 ["Ждём","Waiting"],
 ["Ожидание","Waiting"],
 ["из","of"],
 ["Нужны все сигналы","All signals required"],
 ["Достаточно первого сигнала","First signal is enough"],
 ["Блок сработает один раз за проход","Runs once per pass"],
 ["Выбрано","Selected"],
 ["Для объединения выбери соседние блоки одного уровня","Select siblings to group"],
 ["Дублировать","Duplicate"],
 ["Удалить выбранное","Delete selection"],
 ["изменить выбор","change selection"],
 ["снять выделение","clear selection"],
 ["Панель","Panel"],
 ["Параметры","Settings"],
 ["Описание и данные","Description and data"],
 ["Описание","Description"],
 ["Входные данные","Input data"],
 ["Имя результата","Output name"],
 ["Поля для будущих сценариев и","For workflows and"],
 ["Для связи раскрой группу и выбери шаг","Expand group to connect a step"],
 ["Выбери другую карточку","Select a different card"],
 ["Эта связь уже есть","Already connected"],
 ["Достигнут лимит связей","Link limit reached"],
 ["Выбери вход слева у любой карточки","Select a left input"],
 ["для отмены","to cancel"],
 ["Выбери выход справа","Select a right output"],
 ["Соединение отменено","Link cancelled"],
 ["Перемещай группу за заголовок","Drag group by title"],
 ["её шаги","steps"],
 ["за карточки","by their cards"],
 ["Двигай блок за заголовок","Drag by title"],
 ["правый порт","right socket"],
 ["выход","output"],
 ["левый","left"],
 ["вход","input"],
 ["Измени условие или задержку справа","Edit condition or delay on the right"],
 ["разрывает связь","removes link"],
 ["Групповое выделение снято","Selection cleared"],
 ["перетащи вместе или нажми","drag together or press"],
 ["Добавлено в группу","Added to group"],
 ["связи сохранены","links retained"],
 ["Для нового шага потяни от правой точки в пустое место","Drag from the right socket to empty space to add a step"],
 ["Позиция изменена","Moved"],
 ["порядок определяют связи","links determine order"],
 ["Выбери блок или перетащи его в группу","Select or drag a block into a group"],
 ["добавляет первый результат","adds first result"],
 ["Достигнут лимит блоков","Block limit reached"],
 ["группа создана","group created"],
 ["связь добавлена","link added"],
 ["Связь разорвана","Disconnected"],
 ["Блоки на месте","Blocks retained"],
 ["Системные карточки и непустые группы защищены","System cards and nonempty groups are protected"],
 ["Можно удалить отдельные шаги или разгруппировать","Remove steps or ungroup"],
 ["Удалено","Removed"],
 ["защищено","protected"],
 ["отменяет удаление","undoes removal"],
 ["Закреплённые карточки уже входят в системную группу","Pinned cards belong to a system group"],
 ["Выбери карточки одного уровня","Select cards on one level"],
 ["Группа свёрнута","Group collapsed"],
 ["разгруппирует её","to ungroup"],
 ["Пустая группа","Empty group"],
 ["перетащи сюда соседние блоки или добавь новые","drag blocks here or add new ones"],
 ["Выбери пользовательскую группу","Select a custom group"],
 ["Группа разобрана","Ungrouped"],
 ["Можно дублировать отдельные действия","Only individual actions can be duplicated"],
 ["Проверь выделение","Check selection"],
 ["Скопированы блоки и внутренние связи","Blocks and links copied"],
 ["Группа раскрыта","Group expanded"],
 ["внутренние блоки можно двигать и соединять","move and connect blocks inside"],
 ["внутренние связи сохранены","internal links retained"],
 ["работает","running"],
 ["Принято","Accepted"],
 ["нет данных","no data"],
 ["Ответ","Response"],
 ["код","code"],
 ["Архив читается","Archive readable"],
 ["Вход выполнен","Signed in"],
 ["Сначала тайм-аут","First timeout"],
 ["затем","then"],
 ["Демонстрация","Demo"],
 ["Критерий не выполнен за","Criterion not met after"],
 ["с на попытку","s per attempt"],
 ["Проверка вернула ошибку","Test failed"],
 ["Первым выполнен шаг","First success"],
 ["Успешных обязательных шагов","Successful required steps"],
 ["Пропущено","Skipped"],
 ["Не получены все входы","Missing inputs"],
 ["Ошибка шага","Step failed"],
 ["Нет успешных шагов","No successes"],
 ["Стоп","Stop"],
 ["Просмотр остановлен","Simulation stopped"],
 ["Блок выключен","Block disabled"],
 ["Проверка пропущена","Test skipped"],
 ["Модель","Simulation"],
 ["проверено","checked"],
 ["ошибок","errors"],
 ["ждут входов","waiting"],
 ["без запуска команд","no commands executed"],
 ["Точка останова перед","Breakpoint before"],
 ["Начало","Start"],
 ["Сначала примените изменения","Apply changes first"],
 ["после всех входящих сигналов","after all signals"],
 ["после первого сигнала","after first signal"],
 ["без повторного запуска","only once"],
 ["Сигналы для примера","Sample signals"],
 ["черновик не изменён","draft unchanged"],
 ["Связь обновлена","Link updated"],
 ["выключена","off"],
 ["Черновик изменён","Draft changed"],
 ["Группа запускается как сценарий","Workflow mode enabled"],
 ["Состав и положение сохранены","Layout preserved"],
 ["Обычная группа","Group"],
 ["Внешние связи оставлены как привязки","External references retained"],
 ["Параметры изменены в черновике","Draft updated"],
 ["Изменено в черновике","Draft updated"],
 ["Настройки компьютера не затронуты","No system changes"],
 ["процесса","process"],
 ["Выбор отменён","Selection cleared"],
 ["до","up to"],
 ["Сначала включите запуск","First enable"],
 ["План","Plan"],
 ["поддерживает запуск служб этого дистрибутива","supports service start for this distribution"],
 ["Повтор юнита в плане","Duplicate unit"],
 ["Штатный запуск настраивается в Автозагрузке","Configure native startup in Startup"],
 ["Выберите","Choose"],
 ["Измените системный режим в Службах","Change startup type in Services"],
 ["Выберите юнит для запуска","Choose a unit to start"],
 ["Для запуска выберите","To launch choose"],
 ["и абсолютный путь к скрипту","and an absolute script path"],
 ["Выберите дистрибутив для запуска","Choose a distribution"],
 ["Укажите локальный","Enter a local"],
 ["порт","port"],
 ["только моделирование","simulation only"],
 ["Доступно только моделирование","Simulation only"],
 ["Вынесите блок из исполняемой ветки","Move this outside the executable branch"],
 ["Сценарий должен содержать от","A workflow must have"],
 ["действий","actions"],
 ["доступен для моделирования","simulation only"],
 ["Разные задержки входов","Different input delays"],
 ["Задержка превышает","Delay exceeds"],
 ["Одновременный запуск доступен для моделирования","Parallel start is simulation only"],
 ["Несколько ветвей успеха","Multiple success links"],
 ["Несколько ветвей ошибки","Multiple failure links"],
 ["Соедините шаги в один маршрут","Connect steps in a single route"],
 ["Используйте подробный редактор","Use the advanced editor"],
 ["Выберите способ запуска сценария","Choose a workflow trigger"],
 ["Шаг принадлежит нескольким маршрутам","Step shared between routes"],
 ["Этот триггер доступен для моделирования","Simulation trigger only"],
 ["Сценарии изменены","Workflows changed"],
 ["Обновите доску","Reload the board"],
 ["Перетащи компонент на холст","Drag components to the canvas"],
 ["объединяет выбранное","groups selection"],
 ["открывает библиотеку","opens library"],
 ["с","s"],
 ["а","and"],
 ["Режим службы","Service mode"],
 ["Скопировать","Copy"],
 ["По умолчанию","Default"],
 ["Проверка TCP","TCP check"]
])
function studioEnglish(t){
 return t.replace(/[А-Яа-яёЁ][А-Яа-яёЁ -]*/gu,part=>{
  const k=part.trimEnd()
  return (studioLabels.get(k)||k.split(' ').map(w=>studioLabels.get(w)||w).join(' '))+part.slice(k.length)
 })
}
function studioLocale(root){
 function paint(el){
  if(el.nodeType===3){
   if(el.parentElement?.closest('[data-literal]'))return
   const next=studioEnglish(el.data);if(el.data!==next)el.data=next
  }else if(el.nodeType===1){
   for(const k of ['aria-label','title','placeholder'])if(el.hasAttribute(k)){
    const old=el.getAttribute(k),next=studioEnglish(old);if(next!==old)el.setAttribute(k,next)
   }
   for(const child of el.childNodes)paint(child)
  }
 }
 paint(root)
 const observer=new MutationObserver(changes=>{for(const r of changes){if(r.type==='childList')r.addedNodes.forEach(paint);else paint(r.target)}})
 observer.observe(root,{childList:true,subtree:true,characterData:true})
 return observer
}
