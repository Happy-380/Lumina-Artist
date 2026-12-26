#ifndef SD_WEBUI_INDEX_H
#define SD_WEBUI_INDEX_H

// Self-contained web UI for the Lumina-Artist server. Served at "/" when no frontend build and
// no --serve-html-path is provided. It talks to the native sdcpp API and picks a
// generation route from the loaded model / available LoRAs, mirroring the
// recommendation table in 使用指南.md. All automatic choices can be overridden
// through the advanced panel.
static const char WEBUI_INDEX_HTML[] = R"SDCPPWEBUI(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Lumina-Artist WebUI</title>
<style>
:root {
  color-scheme: dark;
  --bg:#0b0e14;
  --bg-1:#0d1220;
  --bg-2:#0a0d15;
  --panel:rgba(22,27,38,.94);
  --panel-2:#0e1320;
  --input:#0a0e17;
  --line:#252d3d;
  --line-strong:#37455f;
  --fg:#e8ecf4;
  --muted:#93a0b8;
  --accent:#5b8cff;
  --accent-2:#7c5cff;
  --ok:#3fb950;
  --err:#f85149;
  --radius:12px;
  --font-cn:"Microsoft YaHei","微软雅黑";
  --font:var(--font-cn),"Segoe UI",system-ui,-apple-system,"PingFang SC","Hiragino Sans GB","Noto Sans CJK SC",sans-serif;
  --mono:ui-monospace,"Cascadia Mono",Consolas,var(--font-cn),monospace;
}
* { box-sizing: border-box; }
html { height:100%; }
body {
  margin:0;
  min-height:100%;
  color:var(--fg);
  font:14px/1.6 var(--font);
  background:
    radial-gradient(1200px 620px at 100% -10%, rgba(91,140,255,.16), transparent 60%),
    radial-gradient(900px 520px at -10% 110%, rgba(124,92,255,.13), transparent 55%),
    linear-gradient(180deg, var(--bg-1), var(--bg-2));
  background-attachment: fixed;
  -webkit-font-smoothing: antialiased;
  text-rendering: optimizeLegibility;
}
/* Form controls do not inherit the parent font in every browser, so list the
   Chinese font explicitly everywhere to avoid the SimSun fallback. */
button, input, select, textarea { font-family: var(--font); }
header {
  position: sticky;
  top: 0;
  z-index: 20;
  padding: 14px 22px;
  display:flex;
  gap:14px;
  align-items:center;
  flex-wrap:wrap;
  background: linear-gradient(180deg, rgba(11,14,20,.94), rgba(11,14,20,.72));
  backdrop-filter: blur(10px);
  border-bottom:1px solid var(--line);
}
header h1 {
  font-size:16px;
  margin:0;
  font-weight:700;
  letter-spacing:.01em;
  display:flex;
  align-items:center;
  gap:9px;
  background: linear-gradient(90deg,#d3e1ff,#8fb2ff);
  -webkit-background-clip:text;
  background-clip:text;
  color:transparent;
}
header h1::before {
  content:"";
  width:11px;
  height:11px;
  border-radius:4px;
  background:linear-gradient(135deg,var(--accent),var(--accent-2));
  box-shadow:0 0 12px rgba(91,140,255,.7);
  -webkit-background-clip:border-box;
  background-clip:border-box;
}
header .meta { color:var(--muted); font-size:12px; display:flex; gap:8px; flex-wrap:wrap; align-items:center; }
main {
  width:100%;
  max-width:1400px;
  margin:0 auto;
  display:grid;
  grid-template-columns: minmax(360px, 520px) 1fr;
  gap:16px;
  padding:16px;
  align-items:start;
}
@media (max-width: 980px) { main { grid-template-columns: 1fr; } }
.panel {
  background:var(--panel);
  border:1px solid var(--line);
  border-radius:var(--radius);
  padding:16px;
  box-shadow:0 12px 32px rgba(0,0,0,.38), inset 0 1px 0 rgba(255,255,255,.03);
}
h2 {
  font-size:12px;
  text-transform:uppercase;
  letter-spacing:.12em;
  color:var(--muted);
  margin:0 0 12px;
  display:flex;
  align-items:center;
  gap:9px;
  font-weight:700;
}
h2::before {
  content:"";
  width:3px;
  height:14px;
  border-radius:2px;
  background:linear-gradient(180deg,var(--accent),var(--accent-2));
}
label { display:block; font-size:12px; color:var(--muted); margin:12px 0 5px; font-weight:600; }
textarea, input[type=text], input[type=number], select {
  width:100%;
  background:var(--input);
  color:var(--fg);
  border:1px solid var(--line);
  border-radius:9px;
  padding:8px 10px;
  font:inherit;
  transition:border-color .15s, box-shadow .15s, background .15s;
}
textarea { resize:vertical; min-height:58px; }
textarea:focus, input:focus, select:focus {
  outline:none;
  border-color:var(--accent);
  box-shadow:0 0 0 3px rgba(91,140,255,.18);
  background:#0b1020;
}
option { font-family: var(--font); }
select {
  appearance:none;
  -webkit-appearance:none;
  padding-right:30px;
  background-image:linear-gradient(45deg, transparent 50%, var(--muted) 50%), linear-gradient(135deg, var(--muted) 50%, transparent 50%);
  background-position:calc(100% - 16px) 52%, calc(100% - 11px) 52%;
  background-size:5px 5px, 5px 5px;
  background-repeat:no-repeat;
  cursor:pointer;
}
input[type=checkbox] { accent-color:var(--accent); width:15px; height:15px; cursor:pointer; }
.row { display:flex; gap:8px; align-items:flex-end; flex-wrap:wrap; }
.row > * { flex:1 1 auto; }
.row.tight > * { flex:0 0 auto; }
button {
  background:linear-gradient(180deg,#232c3c,#1b2331);
  color:var(--fg);
  border:1px solid var(--line);
  border-radius:9px;
  padding:8px 12px;
  cursor:pointer;
  font:inherit;
  font-weight:600;
  transition:transform .08s, border-color .15s, background .15s, box-shadow .15s, filter .15s;
}
button:hover { border-color:var(--line-strong); background:linear-gradient(180deg,#2a3547,#202a3b); }
button:active { transform:translateY(1px); }
button.primary {
  background:linear-gradient(135deg,var(--accent),var(--accent-2));
  border-color:transparent;
  color:#fff;
  box-shadow:0 6px 18px rgba(91,140,255,.35);
}
button.primary:hover { filter:brightness(1.08); box-shadow:0 8px 24px rgba(91,140,255,.45); }
button:disabled { opacity:.45; cursor:not-allowed; box-shadow:none; filter:none; }
.hint { color:var(--muted); font-size:12px; margin:6px 0; line-height:1.55; }
details { margin-top:14px; border-top:1px solid var(--line); padding-top:12px; }
summary {
  cursor:pointer;
  color:var(--muted);
  font-size:12px;
  text-transform:uppercase;
  letter-spacing:.08em;
  user-select:none;
  list-style:none;
  display:flex;
  align-items:center;
  gap:8px;
  font-weight:700;
}
summary::-webkit-details-marker { display:none; }
summary::before { content:"▸"; color:var(--accent); transition:transform .15s; }
details[open] summary::before { transform:rotate(90deg); }
.grid3 { display:grid; grid-template-columns:repeat(3,1fr); gap:8px; }
.lora-item { display:flex; gap:8px; align-items:center; margin:5px 0; font-size:12px; color:var(--fg); }
.lora-item input[type=number] { width:74px; }
.status {
  font-family:var(--mono);
  font-size:12px;
  white-space:pre-wrap;
  color:var(--muted);
  min-height:20px;
  background:var(--input);
  border:1px solid var(--line);
  border-radius:9px;
  padding:8px 10px;
}
.progress { height:8px; background:var(--input); border:1px solid var(--line); border-radius:999px; overflow:hidden; margin:10px 0; }
.progress > div { height:100%; width:0; background:linear-gradient(90deg,var(--accent),var(--accent-2)); transition:width .3s ease; }
.gallery { display:grid; grid-template-columns:repeat(auto-fill,minmax(240px,1fr)); gap:12px; }
.card {
  background:var(--panel-2);
  border:1px solid var(--line);
  border-radius:10px;
  overflow:hidden;
  transition:transform .12s, border-color .15s, box-shadow .15s;
}
.card:hover { transform:translateY(-2px); border-color:var(--line-strong); box-shadow:0 10px 26px rgba(0,0,0,.42); }
.card img { width:100%; display:block; background:#05070c; }
.card .cap { padding:8px 10px; font-size:11px; color:var(--muted); display:flex; justify-content:space-between; gap:8px; align-items:center; }
.card a { color:var(--accent); text-decoration:none; font-weight:600; }
.card a:hover { text-decoration:underline; }
.tabs {
  display:flex;
  gap:4px;
  margin-bottom:10px;
  background:var(--input);
  border:1px solid var(--line);
  border-radius:10px;
  padding:4px;
  width:fit-content;
}
.tabs button { border:none; background:transparent; border-radius:7px; padding:6px 14px; color:var(--muted); box-shadow:none; }
.tabs button:hover { color:var(--fg); background:rgba(255,255,255,.05); }
.tabs button.active {
  background:linear-gradient(135deg, rgba(91,140,255,.24), rgba(124,92,255,.24));
  color:var(--fg);
  box-shadow:inset 0 0 0 1px rgba(91,140,255,.4);
}
.badge {
  display:inline-flex;
  align-items:center;
  gap:5px;
  padding:2px 8px;
  border-radius:999px;
  background:var(--input);
  border:1px solid var(--line);
  font-size:11px;
  color:var(--muted);
}
.badge.ok { color:var(--ok); border-color:rgba(63,185,80,.42); background:rgba(63,185,80,.08); }
.err { color:var(--err); }
.ok { color:var(--ok); }
::-webkit-scrollbar { width:10px; height:10px; }
::-webkit-scrollbar-track { background:transparent; }
::-webkit-scrollbar-thumb { background:#28313f; border-radius:999px; border:2px solid transparent; background-clip:padding-box; }
::-webkit-scrollbar-thumb:hover { background:#36445b; background-clip:padding-box; }
</style>
</head>
<body>
<header>
  <h1>Lumina-Artist WebUI</h1>
  <span class="meta" id="modelInfo">正在读取服务能力…</span>
</header>
<main>
  <section class="panel">
    <h2>生成参数</h2>

    <label for="prompt">提示词 Prompt</label>
    <textarea id="prompt" rows="4" placeholder="输入正向提示词"></textarea>

    <label for="negative">负向提示词 Negative prompt</label>
    <textarea id="negative" rows="2" placeholder="输入负向提示词（可留空）"></textarea>

    <details>
      <summary>图生图 / img2img（可选）</summary>
      <div class="row" style="margin-top:8px">
        <div style="flex:1 1 200px"><label for="initImage">初始图像 Init image</label><input type="file" id="initImage" accept="image/*"></div>
        <div style="flex:1 1 200px"><label for="maskImage">蒙版 Mask（白色 = 重绘）</label><input type="file" id="maskImage" accept="image/*"></div>
      </div>
      <div class="row tight">
        <div style="flex:1 1 200px"><label for="strength">重绘强度 Strength: <span id="strengthVal">0.75</span></label><input id="strength" type="range" min="0" max="1" step="0.05" value="0.75" style="width:100%"></div>
      </div>
      <div class="hint" id="img2imgHint">选择初始图像后从该图开始生成（img2img）；强度越小越接近原图，指定蒙版可局部重绘。</div>
    </details>

    <label for="modelSelect">模型 Model</label>
    <select id="modelSelect" style="width:100%"></select>
    <div class="hint" id="modelHint">首次生成时会按需加载所选模型；RAM 不足时自动卸载其它模型。</div>

    <label for="route">生成路线 Route</label>
    <div class="row tight">
      <select id="route" style="flex:1 1 200px">
        <option value="auto">自动（推荐，按模型/分辨率选择）</option>
        <option value="sd15">SD1.5 · 512 直接出图</option>
        <option value="sdxl">SDXL base · 1024 直接出图</option>
        <option value="sdxl_lightning">SDXL + Lightning · 4 步</option>
        <option value="custom">自定义（不改动我的设置）</option>
      </select>
    </div>
    <div class="hint" id="routeHint"></div>

    <label>输出尺寸（会自动对齐到 64 的倍数）</label>
    <div class="row tight">
      <input id="width" type="number" min="64" max="4096" step="64" value="512" style="flex:1 1 90px">
      <span style="flex:0 0 auto">×</span>
      <input id="height" type="number" min="64" max="4096" step="64" value="512" style="flex:1 1 90px">
    </div>
    <div class="row tight" style="margin-top:6px">
      <button type="button" data-size="512x512">512²</button>
      <button type="button" data-size="768x768">768²</button>
      <button type="button" data-size="1024x1024">1024²</button>
      <button type="button" data-size="1024x576">1024×576</button>
      <button type="button" data-size="1920x1080">1920×1080</button>
    </div>
    <div class="row tight" style="margin-top:6px" title="预设画幅比例（保持像素总量，自动对齐到 64）">
      <button type="button" data-aspect="1:1">1:1</button>
      <button type="button" data-aspect="4:3">4:3</button>
      <button type="button" data-aspect="3:4">3:4</button>
      <button type="button" data-aspect="3:2">3:2</button>
      <button type="button" data-aspect="2:3">2:3</button>
      <button type="button" data-aspect="16:9">16:9</button>
      <button type="button" data-aspect="9:16">9:16</button>
      <button type="button" data-aspect="2:1">2:1</button>
      <button type="button" data-aspect="1:2">1:2</button>
      <button type="button" data-aspect="5:4">5:4</button>
      <button type="button" data-aspect="4:5">4:5</button>
    </div>

    <div class="grid3">
      <div><label for="steps">步数 Steps</label><input id="steps" type="number" min="1" max="200" value="20"></div>
      <div><label for="cfg">CFG</label><input id="cfg" type="number" min="0" max="30" step="0.1" value="7"></div>
      <div><label for="seed">种子 Seed</label><input id="seed" type="number" value="-1"></div>
    </div>

    <div class="row" style="margin-top:8px">
      <div style="flex:1 1 160px"><label for="sampler">采样器</label><select id="sampler"></select></div>
      <div style="flex:1 1 160px"><label for="scheduler">调度器</label><select id="scheduler"></select></div>
      <div style="flex:1 1 80px"><label for="batch">张数</label><input id="batch" type="number" min="1" max="8" value="1"></div>
    </div>

    <div style="margin-top:10px">
      <label class="lora-item" style="margin:0"><input type="checkbox" id="largeCanvas"> 大画布：低分生成 + ESRGAN ×4 超分（推荐）</label>
      <div class="hint" id="largeHint"></div>
    </div>

    <details open>
      <summary>高级设置 Advanced</summary>

      <label>适配器 Adapter / LoRA（名称后显示用途；可多选并调权重）</label>
      <div id="loraList" class="hint">（无可用适配器）</div>

      <div class="row" style="margin-top:8px">
        <div style="flex:1 1 160px"><label for="cacheMode">缓存 cache-mode</label>
          <select id="cacheMode">
            <option value="disabled">disabled（默认，画质稳定）</option>
            <option value="ucache">ucache（会改变画面）</option>
            <option value="spectrum">spectrum（会改变画面）</option>
            <option value="easycache">easycache</option>
            <option value="dbcache">dbcache</option>
            <option value="taylorseer">taylorseer</option>
            <option value="cache-dit">cache-dit</option>
          </select></div>
        <div style="flex:0 0 90px"><label for="clipSkip">Clip skip</label><input id="clipSkip" type="number" min="0" max="12" value="0"></div>
      </div>

      <label class="lora-item" style="margin-top:8px"><input type="checkbox" id="vaeTiling"> 启用 VAE 分块（仅内存不足时开启）</label>
      <div class="row tight">
        <div style="flex:1 1 90px"><label for="vaeRelW">分块 W</label><input id="vaeRelW" type="number" min="0" step="0.1" value="2"></div>
        <div style="flex:1 1 90px"><label for="vaeRelH">分块 H</label><input id="vaeRelH" type="number" min="0" step="0.1" value="2"></div>
      </div>
      <div class="hint">&gt;1 为目标分块数，≤1 为尺寸比例；留 0 用默认。必须开 VAE 分块时，建议 2 以降低过采样。</div>

      <label class="lora-item" style="margin-top:8px"><input type="checkbox" id="hiresEnabled"> 内置 hires-fix 第二遍重绘</label>
      <div class="row tight">
        <div style="flex:1 1 80px"><label for="hiresScale">放大倍率</label><input id="hiresScale" type="number" step="0.1" value="2"></div>
        <div style="flex:1 1 80px"><label for="hiresSteps">第二遍步数</label><input id="hiresSteps" type="number" value="10"></div>
        <div style="flex:1 1 80px"><label for="hiresDenoise">重绘强度</label><input id="hiresDenoise" type="number" step="0.05" value="0.6"></div>
      </div>

      <div class="row tight" style="margin-top:8px">
        <div style="flex:1 1 90px"><label for="upscaleTile">超分分块</label><input id="upscaleTile" type="number" value="0" min="0"></div>
        <div style="flex:1 1 90px"><label for="upscaleRepeats">超分次数</label><input id="upscaleRepeats" type="number" value="1" min="1" max="4"></div>
        <div style="flex:1 1 120px"><label for="upscalerName">超分模型</label><select id="upscalerName"></select></div>
      </div>
      <div class="hint">超分分块留 0 使用服务端自适应（输入 &gt;512 时为 256，最快）。</div>
    </details>

    <details>
      <summary>模型工具：合并适配器 Merge adapter</summary>
      <div class="row" style="margin-top:8px">
        <div style="flex:1 1 200px"><label for="mergeModel">基座模型</label><select id="mergeModel"></select></div>
      </div>
      <div id="mergeLoraList" class="hint">（无可用适配器）</div>
      <div class="row" style="margin-top:8px">
        <div style="flex:1 1 200px"><label for="mergeOutput">输出文件名（留空自动生成）</label><input id="mergeOutput" placeholder="base_merged.safetensors"></div>
        <label class="lora-item" style="flex:0 0 auto; margin:0"><input type="checkbox" id="mergeCompress"> 同时生成 .lumina</label>
      </div>
      <button id="mergeRun" style="margin-top:8px">合并并导出 Merge</button>
      <div class="hint" id="mergeHint">将所选适配器烘焙进基座模型，写出一个独立权重文件。</div>
    </details>

    <div class="row" style="margin-top:12px">
      <button id="generate" class="primary" style="flex:1 1 140px">生成 Generate</button>
      <button id="cancel" disabled style="flex:0 0 100px">取消队列</button>
    </div>
    <div class="hint" id="runHint"></div>
  </section>

  <section class="panel">
    <div class="tabs">
      <button type="button" id="tabResult" class="active">结果</button>
      <button type="button" id="tabInfo">API / 日志</button>
    </div>
    <div class="progress"><div id="bar"></div></div>
    <div class="status" id="status">就绪。</div>
    <img id="livePreview" alt="生成预览" style="display:none;max-width:100%;border-radius:8px;margin-top:8px;border:1px solid var(--line)">
    <div class="gallery" id="gallery" style="margin-top:10px"></div>
    <pre class="status" id="apiLog" style="display:none; max-height:70vh; overflow:auto"></pre>
  </section>
</main>
<script>
const $ = id => document.getElementById(id);
const state = { cap:null, jobId:null, polling:false, lastPrompt:"" };
const PRESETS = {
  sd15:           { steps:24, cfg:7,   sampler:"dpm++2m", scheduler:"discrete", w:512,  h:512,  native:512,  lightning:false },
  sdxl:           { steps:25, cfg:7,   sampler:"dpm++2m", scheduler:"discrete", w:1024, h:1024, native:1024, lightning:false },
  sdxl_lightning: { steps:4,  cfg:1.0, sampler:"euler",   scheduler:"discrete", w:1024, h:1024, native:1024, lightning:true  }
};
const toast = msg => { $("runHint").textContent = msg || ""; };
const logApi = (label, data) => {
  const t = new Date().toLocaleTimeString();
  $("apiLog").textContent += "[" + t + "] " + label + "\n" + (typeof data === "string" ? data : JSON.stringify(data, null, 2)) + "\n\n";
  $("apiLog").scrollTop = $("apiLog").scrollHeight;
};
const align64 = v => Math.max(64, Math.round(v / 64) * 64);

function textLooksXL(text) {
  const p = (text || "").toLowerCase();
  return /sdxl/.test(p) || /(^|[^a-z])xl([^a-z]|$)/.test(p);
}

function modelIsXL(m) {
  return textLooksXL((m.name || "") + " " + (m.path || "") + " " + (m.fullpath || ""));
}

function detectFamily() {
  const sel = $("modelSelect");
  const selected = (sel && sel.value) || "";
  const p = selected || (state.cap && state.cap.model && (state.cap.model.path || state.cap.model.stem)) || "";
  const isXL = textLooksXL(p);
  const lora = (state.cap && state.cap.loras || []).find(l => /lightning/i.test((l.name||"") + " " + (l.path||"")));
  return { isXL, lightningLora: lora || null };
}

function currentPreset() {
  let name = $("route").value;
  if (name === "auto") {
    const d = detectFamily();
    if (d.isXL && d.lightningLora) name = "sdxl_lightning";
    else if (d.isXL) name = "sdxl";
    else name = "sd15";
  }
  return { name, preset: PRESETS[name] || null };
}

function hasLightningLora() {
  return (state.cap && state.cap.loras || []).some(l => /lightning/i.test((l.name || "") + " " + (l.path || "")));
}

function routeAvailable(route) {
  if (route === "auto" || route === "custom") return true;
  const models = (state.cap && state.cap.models) || [];
  if (!models.length) return false;
  const hasXL = models.some(modelIsXL);
  const hasSD15 = models.some(m => !modelIsXL(m));
  if (route === "sd15") return hasSD15;
  if (route === "sdxl") return hasXL;
  if (route === "sdxl_lightning") return hasXL && hasLightningLora();
  return true;
}

function updateRouteAvailability() {
  const sel = $("route");
  if (!sel) return;
  [...sel.options].forEach(o => { o.disabled = !routeAvailable(o.value); });
  const current = sel.options[sel.selectedIndex];
  if (current && current.disabled) sel.value = "auto";
}

function selectModelForRoute() {
  const route = $("route").value;
  if (route === "auto" || route === "custom") return;
  const models = (state.cap && state.cap.models) || [];
  const wantXL = route !== "sd15";
  const match = models.find(m => modelIsXL(m) === wantXL);
  if (!match) {
    toast("当前没有匹配该路线的模型，已保留当前模型。");
    return;
  }
  const sel = $("modelSelect");
  const value = match.fullpath || match.path || match.name;
  if (sel.value !== value) {
    sel.value = value;
    toast("路线已切换模型：" + match.name);
  }
}

function ensureOption(select, value) {
  if (!value) return;
  if (![...select.options].some(o => o.value === value)) {
    const o = document.createElement("option"); o.value = value; o.textContent = value; select.appendChild(o);
  }
}

function applyPreset(reapplySize) {
  const { preset } = currentPreset();
  if (!preset) return;
  if (reapplySize) { $("width").value = preset.w; $("height").value = preset.h; }
  $("steps").value = preset.steps;
  $("cfg").value = preset.cfg;
  ensureOption($("sampler"), preset.sampler);   $("sampler").value = preset.sampler;
  ensureOption($("scheduler"), preset.scheduler); $("scheduler").value = preset.scheduler;
}

function updateRouteHint() {
  const { name, preset } = currentPreset();
  const d = detectFamily();
  const w = +$("width").value || 512, h = +$("height").value || 512;
  const native = preset ? preset.native : (d.isXL ? 1024 : 512);
  const long = Math.max(w, h);
  const canUpscale = !!(state.cap && state.cap.upscale);
  const useUpscale = long > native && canUpscale;
  let text = "当前路线：" + (name === "custom" ? "自定义" : name) + "；";
  if (useUpscale) {
    const scale = native / long;
    const gw = align64(w * scale), gh = align64(h * scale);
    text += "生成 " + gw + "×" + gh + " → ESRGAN ×4 → " + (gw * 4) + "×" + (gh * 4) + "，再按需缩放到 " + w + "×" + h;
  } else {
    text += "直接生成 " + align64(w) + "×" + align64(h);
  }
  if (long > native && !canUpscale) text += "（注意：分辨率高于模型原生尺寸，且服务端未配置超分模型，可能出现重复伪影）";
  $("routeHint").textContent = text;
  $("largeCanvas").disabled = !canUpscale;
  if (!canUpscale) { $("largeCanvas").checked = false; $("largeHint").textContent = "服务端未配置 ESRGAN 超分模型（启动时加 --hires-upscalers-dir），大画布不可用。"; }
  else if (useUpscale && !$("largeCanvas").checked) { $("largeCanvas").checked = true; $("largeHint").textContent = "已根据分辨率自动开启大画布。"; }
  else $("largeHint").textContent = canUpscale ? "勾选后：先低分生成，再用 ESRGAN ×4 放大，最后按需缩小到目标尺寸。" : "";
}

function isLikelyLora(l) {
  const n = (l.name || "").toLowerCase();
  const stem = ((state.cap && state.cap.model && state.cap.model.stem) || "").toLowerCase();
  if (n === stem) return false;
  if (/(taesd|taesd_decoder|taesd_encoder|esrgan|^vae$)/.test(n)) return false;
  return true;
}

function renderModels() {
  const sel = $("modelSelect");
  const models = (state.cap && state.cap.models) || [];
  sel.innerHTML = "";
  if (!models.length) {
    const o = document.createElement("option");
    o.value = ""; o.textContent = "（未发现模型，请用 --models-dir 配置）";
    sel.appendChild(o);
    sel.disabled = true;
    $("modelHint").textContent = "服务端未发现可加载的模型；请在启动时设置 -m 或 --models-dir。";
    return;
  }
  sel.disabled = false;
  models.forEach(m => {
    const o = document.createElement("option");
    o.value = m.fullpath || m.path || m.name;
    o.textContent = m.name + (m.size ? "  (" + (m.size / 1073741824).toFixed(2) + " GB)" : "");
    sel.appendChild(o);
  });
  const active = state.cap.active_model || "";
  const def = (state.cap.model && (state.cap.model.path || state.cap.model.stem)) || "";
  const match = models.find(m => m.fullpath === active || m.fullpath === def || m.path === def || m.name === def);
  if (match) sel.value = match.fullpath || match.path || match.name;
  $("modelHint").textContent = "首次生成时按需加载；RAM 足够时多个模型可同时驻留，否则自动卸载最久未用的。";
}

function renderLoras() {
  const box = $("loraList");
  const loras = ((state.cap && state.cap.loras) || []).filter(isLikelyLora);
  if (!loras.length) { box.innerHTML = "<span>（无可用 LoRA；可在 models/adapters.txt 中补充用途说明）</span>"; return; }
  box.innerHTML = "";
  const d = detectFamily();
  loras.forEach(l => {
    const auto = d.lightningLora && d.lightningLora.path === l.path && currentPreset().name === "sdxl_lightning";
    const row = document.createElement("div");
    row.className = "lora-item";
    const note = l.note ? l.note : "未标注用途 / No description";
    const label = l.name + " · " + note;
    const title = (l.trigger ? l.trigger : note).replace(/"/g,'&quot;');
    row.innerHTML = '<input type="checkbox" data-path="' + l.path.replace(/"/g,'&quot;') + '"' + (auto ? " checked" : "") + '>'
      + '<span style="flex:1 1 auto" title="' + title + '">' + label + '</span>'
      + '<input type="number" step="0.05" value="1" title="multiplier">';
    const cb = row.querySelector("input[type=checkbox]");
    cb.addEventListener("change", () => applyAdapterTemplate(l, cb.checked));
    box.appendChild(row);
  });
}

function applyAdapterTemplate(l, on) {
  if (!on || !l) return;
  if (l.trigger) {
    const p = $("prompt");
    if (p.value.indexOf(l.trigger) === -1) {
      p.value = l.trigger + (p.value.trim() ? ", " + p.value : "");
    }
  }
  if (l.steps) $("steps").value = l.steps;
  if (l.cfg) $("cfg").value = l.cfg;
  if (l.sampler) { ensureOption($("sampler"), l.sampler); $("sampler").value = l.sampler; }
}

function fileToDataUrl(file) {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(reader.result);
    reader.onerror = () => reject(new Error("读取文件失败"));
    reader.readAsDataURL(file);
  });
}

function selectedLoras() {
  return [...$("loraList").querySelectorAll("input[type=checkbox]:checked")].map(cb => ({
    path: cb.dataset.path,
    multiplier: parseFloat(cb.parentElement.querySelector("input[type=number]").value) || 1.0,
    is_high_noise: false
  }));
}

function renderMergeUI() {
  const sel = $("mergeModel");
  if (!sel) return;
  sel.innerHTML = "";
  const models = (state.cap && state.cap.models) || [];
  models.forEach(m => {
    const o = document.createElement("option");
    o.value = m.fullpath || m.path || m.name;
    o.textContent = m.name + (m.size ? "  (" + (m.size / 1073741824).toFixed(2) + " GB)" : "");
    sel.appendChild(o);
  });
  const active = (state.cap && state.cap.active_model) || "";
  const match = models.find(m => m.fullpath === active || m.path === active);
  if (match) sel.value = match.fullpath || match.path || match.name;

  const box = $("mergeLoraList");
  const loras = ((state.cap && state.cap.loras) || []).filter(isLikelyLora);
  if (!loras.length) { box.innerHTML = "<span>（无可用适配器）</span>"; return; }
  box.innerHTML = "";
  loras.forEach(l => {
    const row = document.createElement("div");
    row.className = "lora-item";
    const note = l.note ? l.note : "未标注用途 / No description";
    row.innerHTML = '<input type="checkbox" data-path="' + l.path.replace(/"/g,'&quot;') + '">'
      + '<span style="flex:1 1 auto">' + l.name + ' · ' + note + '</span>'
      + '<input type="number" step="0.05" value="1" title="multiplier">';
    box.appendChild(row);
  });
}

async function mergeAdapters() {
  const loras = [...$("mergeLoraList").querySelectorAll("input[type=checkbox]:checked")].map(cb => ({
    path: cb.dataset.path,
    multiplier: parseFloat(cb.parentElement.querySelector("input[type=number]").value) || 1.0
  }));
  if (!loras.length) { $("mergeHint").textContent = "请至少选择一个适配器。"; return; }
  if (!$("mergeModel").value) { $("mergeHint").textContent = "请选择基座模型。"; return; }
  const body = {
    model: $("mergeModel").value,
    lora: loras,
    compress: $("mergeCompress").checked
  };
  const output = $("mergeOutput").value.trim();
  if (output) body.output = output;
  $("mergeHint").textContent = "合并中…大模型可能需要数分钟，请勿关闭页面。";
  try {
    const r = await postJson("/sdcpp/v1/merge_lora", body);
    logApi("POST /sdcpp/v1/merge_lora", r);
    $("mergeHint").textContent = "已导出：" + r.output + (r.lumina ? "（及 " + r.lumina + "）" : "");
  } catch (e) {
    $("mergeHint").textContent = "合并失败：" + e.message;
  }
}

function renderUpscalers() {
  const sel = $("upscalerName");
  sel.innerHTML = '<option value="">（自动选择）</option>';
  ((state.cap && state.cap.upscalers) || []).filter(u => u.image_upscale).forEach(u => {
    const o = document.createElement("option"); o.value = u.name; o.textContent = u.name; sel.appendChild(o);
  });
}

function buildBody(gw, gh) {
  const { preset } = currentPreset();
  const body = {
    prompt: $("prompt").value,
    negative_prompt: $("negative").value,
    width: gw, height: gh,
    seed: parseInt($("seed").value, 10),
    batch_count: Math.max(1, parseInt($("batch").value, 10) || 1),
    clip_skip: parseInt($("clipSkip").value, 10) || 0,
    sample_params: {
      sample_method: $("sampler").value,
      scheduler: $("scheduler").value,
      sample_steps: Math.max(1, parseInt($("steps").value, 10) || 20),
      guidance: { txt_cfg: parseFloat($("cfg").value) }
    },
    cache_mode: $("cacheMode").value,
    output_format: "png",
    output_compression: 100,
    preview: "proj",
    preview_interval: 1
  };
  const selectedModel = $("modelSelect") ? $("modelSelect").value : "";
  if (selectedModel) body.model = selectedModel;
  if (parseInt($("seed").value, 10) < 0) delete body.seed;
  const loras = selectedLoras();
  if (loras.length) body.lora = loras;
  if ($("vaeTiling").checked) {
    body.vae_tiling_params = { enabled: true, rel_size_w: parseFloat($("vaeRelW").value) || 0, rel_size_h: parseFloat($("vaeRelH").value) || 0 };
  }
  if ($("hiresEnabled").checked) {
    body.hires = {
      enabled: true, upscaler: "Latent",
      scale: parseFloat($("hiresScale").value) || 2,
      steps: parseInt($("hiresSteps").value, 10) || 0,
      denoising_strength: parseFloat($("hiresDenoise").value) || 0.6
    };
  }
  return body;
}

async function postJson(url, body) {
  const res = await fetch(url, { method:"POST", headers:{"Content-Type":"application/json"}, body: JSON.stringify(body) });
  const text = await res.text();
  let data; try { data = JSON.parse(text); } catch (e) { data = { raw: text }; }
  if (!res.ok) throw new Error((data && (data.error || data.message)) || ("HTTP " + res.status));
  return data;
}

function setBusy(busy) {
  $("generate").disabled = busy;
  $("cancel").disabled = !busy || !state.jobId;
}

function setStatus(s) { $("status").textContent = s; }
function setProgress(p) { $("bar").style.width = Math.max(0, Math.min(100, p)) + "%"; }

async function pollJob(id) {
  state.jobId = id;
  state.polling = true;
  $("cancel").disabled = false;
  const started = Date.now();
  while (state.polling) {
    await new Promise(r => setTimeout(r, 1500));
    let job;
    try { job = await (await fetch("/sdcpp/v1/jobs/" + id)).json(); }
    catch (e) { setStatus("轮询失败，重试中… " + e.message); continue; }
    const elapsed = Math.round((Date.now() - started) / 1000);
    if (job.status === "queued") {
      setStatus("排队中（第 " + (job.queue_position || 1) + " 位，已等待 " + elapsed + "s）");
      setProgress(3);
    } else if (job.status === "generating") {
      const pr = job.progress || {};
      const step = Number(pr.step) || 0;
      const total = Number(pr.total_steps) || 0;
      if (total > 0) {
        setStatus("生成中… " + step + "/" + total + " 步 · 已用 " + elapsed + "s");
        setProgress(5 + 90 * Math.min(1, step / total));
      } else {
        setStatus("生成中… 已用 " + elapsed + "s");
        setProgress(40);
      }
      if (job.preview && job.preview.b64_json) {
        const lp = $("livePreview");
        lp.src = "data:image/png;base64," + job.preview.b64_json;
        lp.style.display = "block";
      }
    } else if (job.status === "completed") {
      setProgress(100);
      return job;
    } else if (job.status === "failed" || job.status === "cancelled") {
      $("livePreview").style.display = "none";
      throw new Error((job.error && job.error.message) || job.status);
    }
  }
  throw new Error("已取消");
}

function addImageCard(src, label, w, h) {
  const card = document.createElement("div");
  card.className = "card";
  card.innerHTML = '<img src="' + src + '" alt="result">'
    + '<div class="cap"><span>' + label + ' · ' + w + '×' + h + '</span><a download="' + label + '.png" href="' + src + '">下载</a></div>';
  $("gallery").prepend(card);
}

function downscaleTo(b64, targetW, targetH) {
  return new Promise((resolve, reject) => {
    const img = new Image();
    img.onload = () => {
      const c = document.createElement("canvas");
      c.width = align64(targetW); c.height = align64(targetH);
      const ctx = c.getContext("2d");
      ctx.imageSmoothingEnabled = true; ctx.imageSmoothingQuality = "high";
      ctx.drawImage(img, 0, 0, c.width, c.height);
      resolve(c.toDataURL("image/png"));
    };
    img.onerror = reject;
    img.src = "data:image/png;base64," + b64;
  });
}

async function generate() {
  if (!state.cap) { toast("服务能力尚未就绪"); return; }
  try {
    const { preset } = currentPreset();
    const w = +$("width").value || 512, h = +$("height").value || 512;
    const native = preset ? preset.native : (detectFamily().isXL ? 1024 : 512);
    const canUpscale = !!(state.cap && state.cap.upscale);
    const useUpscale = $("largeCanvas").checked && canUpscale;
    let gw = align64(w), gh = align64(h);
    if (useUpscale && Math.max(w, h) > native) {
      const s = native / Math.max(w, h);
      gw = align64(w * s); gh = align64(h * s);
    }
    setBusy(true); setProgress(1);
    $("gallery").innerHTML = "";
    $("livePreview").style.display = "none";
    $("livePreview").removeAttribute("src");
    $("apiLog").textContent = "";
    setStatus("提交任务…");
    const body = buildBody(gw, gh);
    const initFile = $("initImage").files[0];
    if (initFile) {
      body.init_image = await fileToDataUrl(initFile);
      body.strength = parseFloat($("strength").value);
      if (!isFinite(body.strength)) body.strength = 0.75;
      const maskFile = $("maskImage").files[0];
      if (maskFile) body.mask_image = await fileToDataUrl(maskFile);
      logApi("img2img", { strength: body.strength, mask: !!body.mask_image });
    }
    logApi("POST /sdcpp/v1/img_gen", body);
    const sub = await postJson("/sdcpp/v1/img_gen", body);
    logApi("202", sub);
    const job = await pollJob(sub.id);
    logApi("job completed", { status: job.status, images: (job.result && job.result.images || []).length });
    $("cancel").disabled = true;
    $("livePreview").style.display = "none";

    let images = (job.result && job.result.images) || [];
    setProgress(80);
    for (const im of images) {
      let src = "data:image/png;base64," + im.b64_json;
      let outW = gw, outH = gh;
      if (useUpscale) {
        setStatus("执行 ESRGAN 超分…");
        const up = await postJson("/sdcpp/v1/upscale", {
          image: im.b64_json,
          upscaler: $("upscalerName").value || "",
          tile_size: parseInt($("upscaleTile").value, 10) || 0,
          repeats: parseInt($("upscaleRepeats").value, 10) || 1,
          output_format: "png"
        });
        logApi("POST /sdcpp/v1/upscale", { upscaler: up.upscaler, scale: up.scale, width: up.width, height: up.height });
        const upB64 = up.images[0].b64_json;
        outW = up.width; outH = up.height;
        src = "data:image/png;base64," + upB64;
        if (Math.max(w, h) < Math.max(outW, outH)) {
          setStatus("缩放到目标尺寸…");
          const resized = await downscaleTo(upB64, w, h);
          addImageCard(resized, "最终", align64(w), align64(h));
        }
        addImageCard(src, "超分原图 x" + (up.scale || 4), outW, outH);
      } else {
        addImageCard(src, "生成", outW, outH);
      }
    }
    setProgress(100);
    setStatus("完成。");
    toast("");
  } catch (e) {
    setStatus("失败：" + e.message);
    toast("生成失败，详见右侧 API / 日志。");
  } finally {
    state.polling = false;
    state.jobId = null;
    setBusy(false);
  }
}

async function cancel() {
  if (!state.jobId) return;
  try {
    await postJson("/sdcpp/v1/jobs/" + state.jobId + "/cancel", {});
    setStatus("已请求取消。");
  } catch (e) { setStatus("取消失败：" + e.message); }
}

async function loadCapabilities() {
  try {
    const cap = await (await fetch("/sdcpp/v1/capabilities")).json();
    state.cap = cap;
    const m = cap.model || {};
    $("modelInfo").innerHTML = '<span class="badge">' + (m.name || "unknown") + '</span> '
      + '<span class="badge">mode: ' + (cap.current_mode || "-") + '</span> '
      + '<span class="badge">Adapter: ' + ((cap.loras || []).length) + '</span> '
      + '<span class="badge ' + (cap.upscale ? "ok" : "") + '">ESRGAN: ' + (cap.upscale ? "可用" : "不可用") + '</span>';
    const fps = (cap.defaults && cap.defaults.sample_params) || {};
    if (fps.sample_method) ensureOption($("sampler"), fps.sample_method);
    (cap.samplers || []).forEach(s => ensureOption($("sampler"), s));
    (cap.schedulers || []).forEach(s => ensureOption($("scheduler"), s));
    if (fps.sample_method) $("sampler").value = fps.sample_method;
    if (fps.scheduler) $("scheduler").value = fps.scheduler;
    if (fps.sample_steps) $("steps").value = fps.sample_steps;
    if (fps.guidance && typeof fps.guidance.txt_cfg === "number") $("cfg").value = fps.guidance.txt_cfg;
    if (cap.defaults && cap.defaults.width) { $("width").value = cap.defaults.width; $("height").value = cap.defaults.height; }
    renderModels();
    renderLoras(); renderMergeUI(); renderUpscalers();
    updateRouteAvailability();
    applyPreset(true);
    updateRouteHint();
    $("generate").disabled = false;
    setStatus("就绪。已读取服务能力。");
  } catch (e) {
    $("modelInfo").innerHTML = '<span class="err">读取能力失败：' + e.message + '</span>';
    $("generate").disabled = true;
  }
}

$("route").addEventListener("change", () => {
  selectModelForRoute();
  applyPreset(true);
  updateRouteHint();
  renderLoras();
});
$("modelSelect").addEventListener("change", () => {
  const route = $("route").value;
  if (route !== "auto" && route !== "custom") {
    const selected = (state.cap && state.cap.models || []).find(m =>
      (m.fullpath || m.path || m.name) === $("modelSelect").value);
    if (selected && modelIsXL(selected) !== (route !== "sd15")) {
      $("route").value = "auto";
      applyPreset(false);
      renderLoras();
    }
  }
  updateRouteHint();
});
$("mergeRun").addEventListener("click", mergeAdapters);
$("strength").addEventListener("input", () => { $("strengthVal").textContent = $("strength").value; });
["width","height"].forEach(id => $(id).addEventListener("change", updateRouteHint));
$("largeCanvas").addEventListener("change", updateRouteHint);
$("sampler").addEventListener("change", updateRouteHint);
document.querySelectorAll("[data-size]").forEach(b => b.addEventListener("click", () => {
  const [w, h] = b.dataset.size.split("x").map(Number);
  $("width").value = w; $("height").value = h; updateRouteHint();
}));
// Aspect-ratio presets: keep the current pixel area, reshape, align to 64.
document.querySelectorAll("[data-aspect]").forEach(b => b.addEventListener("click", () => {
  const [rw, rh] = b.dataset.aspect.split(":").map(Number);
  if (!rw || !rh) return;
  const w = +$("width").value || 512, h = +$("height").value || 512;
  const area = w * h;
  $("width").value  = align64(Math.round(Math.sqrt(area * rw / rh)));
  $("height").value = align64(Math.round(Math.sqrt(area * rh / rw)));
  updateRouteHint();
}));
$("generate").addEventListener("click", generate);
$("cancel").addEventListener("click", cancel);
$("tabResult").addEventListener("click", () => { $("gallery").style.display="grid"; $("apiLog").style.display="none"; $("tabResult").classList.add("active"); $("tabInfo").classList.remove("active"); });
$("tabInfo").addEventListener("click", () => { $("gallery").style.display="none"; $("apiLog").style.display="block"; $("tabInfo").classList.add("active"); $("tabResult").classList.remove("active"); });
loadCapabilities();
</script>
</body>
</html>
)SDCPPWEBUI";

#endif  // SD_WEBUI_INDEX_H
