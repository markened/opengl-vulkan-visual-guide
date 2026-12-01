const stages = {
  setup: {
    gl: ['Create a context', 'Create a window and OpenGL context. The driver owns much of the device-facing setup and current state.'],
    vk: ['Build the device path', 'Create an instance, select a physical device, create a logical device and queues, then set up a surface and swapchain.']
  },
  resources: {
    gl: ['Bind resources', 'Create buffers and textures, then bind them to targets. The driver chooses many allocation and residency details.'],
    vk: ['Allocate and describe', 'Create resources, choose memory types, allocate and bind memory, and make shader inputs available through descriptors.']
  },
  pipeline: {
    gl: ['Configure mutable state', 'Compile and link shader programs; set vertex format, blending, depth tests and other state through API calls.'],
    vk: ['Create pipeline objects', 'Prepare shaders and pipeline state up front. Pipelines and layouts make much of the draw configuration explicit.']
  },
  commands: {
    gl: ['Issue immediate calls', 'Draw calls use the current context state. The driver validates, translates and schedules the work.'],
    vk: ['Record and submit work', 'Record commands into command buffers, then submit them to a queue. The app coordinates safe reuse and synchronization.']
  },
  present: {
    gl: ['Swap window buffers', 'The window system integration handles presentation; the driver hides many ordering details.'],
    vk: ['Acquire, render, present', 'Acquire a swapchain image, render with explicit synchronization, then present it through a queue.']
  }
};

const comparisons = [
  ['API philosophy', 'workflow', 'High level, stateful API with substantial driver work.', 'Explicit API that moves resource and execution decisions into the application.'],
  ['First triangle', 'workflow', 'Shorter path after creating a context; fewer objects to coordinate.', 'More setup: instance, device, queues, surface, swapchain, pipeline and sync.'],
  ['State model', 'control', 'Global state belongs to the current context; calls mutate that state.', 'Most draw state is captured in objects or recorded in command buffers.'],
  ['Command submission', 'workflow', 'Calls describe work through the context as they are issued.', 'Record command buffers and submit them to queues explicitly.'],
  ['CPU overhead', 'control', 'Driver validation and state translation can add CPU cost.', 'Can reduce driver work when used well; application bookkeeping costs more.'],
  ['Memory management', 'control', 'Driver generally chooses and manages GPU allocations.', 'Application selects memory types and allocates/binds device memory.'],
  ['Synchronization', 'control', 'Much ordering is implicit; fences and barriers still exist.', 'Application coordinates dependencies, barriers, semaphores and fences.'],
  ['Multithreading', 'control', 'A context is current on one thread at a time; sharing and threading need care.', 'Designed for parallel command recording, subject to object-specific rules.'],
  ['Shaders', 'workflow', 'Traditionally GLSL source is compiled and linked by the driver; extensions add options.', 'Shaders are provided as SPIR-V modules in core Vulkan; toolchains often compile GLSL/HLSL ahead of time.'],
  ['Pipeline state', 'control', 'Many settings are changed dynamically with separate calls.', 'Much state is specified when creating a graphics pipeline; some state can be dynamic.'],
  ['Resource binding', 'control', 'Bind objects to targets and texture units; uniform mechanisms vary.', 'Use descriptor sets and pipeline layouts to describe shader-visible resources.'],
  ['Validation / debugging', 'workflow', 'Driver reports GL errors and optional debug messages.', 'Opt-in validation layers catch many mistakes during development.'],
  ['Portability', 'ecosystem', 'Broad historical desktop support; versions and profiles differ. Modern macOS OpenGL is deprecated.', 'Support depends on devices and drivers; portability layers can target other native APIs. No direct browser access.'],
  ['Learning curve', 'workflow', 'Smaller initial API surface; hidden state can be tricky later.', 'Steeper initial learning curve; explicit work makes behavior easier to inspect.'],
  ['Performance result', 'control', 'Can be excellent for many scenes; bottlenecks depend on workload and driver.', 'May improve CPU scaling and control; does not automatically improve GPU speed or FPS.'],
  ['Driver responsibility', 'control', 'More implicit tracking, validation, memory policy and scheduling.', 'Less implicit work; application takes responsibility for correctness and policy.'],
  ['Best project fit', 'ecosystem', 'Learning, research tools, prototypes and established GL applications.', 'Large engines, custom renderers and workloads needing explicit GPU control.'],
  ['Browser / mobile', 'ecosystem', 'WebGL is browser-facing and OpenGL ES targets supported mobile devices; neither is desktop GL.', 'Native Vulkan is available on supported mobile devices; WebGPU is a separate browser API.']
];

const tbody = document.querySelector('#comparison-body');
function renderComparison(filter) {
  const rows = comparisons.filter(row => filter === 'all' || row[1] === filter);
  tbody.replaceChildren(...rows.map(([topic, , gl, vk]) => {
    const tr = document.createElement('tr');
    for (const text of [topic, gl, vk]) {
      const td = document.createElement('td');
      td.textContent = text;
      tr.append(td);
    }
    return tr;
  }));
}
renderComparison('all');
document.querySelectorAll('[data-filter]').forEach(button => button.addEventListener('click', () => {
  document.querySelectorAll('[data-filter]').forEach(item => { item.classList.toggle('active', item === button); item.setAttribute('aria-pressed', String(item === button)); });
  renderComparison(button.dataset.filter);
}));

let activeStage = 'setup';
function showStage(key) {
  activeStage = key;
  const item = stages[key];
  document.querySelector('#gl-stage-title').textContent = item.gl[0];
  document.querySelector('#gl-stage-copy').textContent = item.gl[1];
  document.querySelector('#vk-stage-title').textContent = item.vk[0];
  document.querySelector('#vk-stage-copy').textContent = item.vk[1];
  document.querySelectorAll('[data-stage]').forEach(button => { const selected = button.dataset.stage === key; button.classList.toggle('selected', selected); button.setAttribute('aria-pressed', String(selected)); });
}
document.querySelectorAll('[data-stage]').forEach(button => button.addEventListener('click', () => showStage(button.dataset.stage)));
showStage(activeStage);

let mode = '2d';
document.querySelectorAll('[data-mode]').forEach(button => button.addEventListener('click', () => {
  mode = button.dataset.mode;
  document.querySelectorAll('[data-mode]').forEach(item => { const selected = item === button; item.classList.toggle('active', selected); item.setAttribute('aria-pressed', String(selected)); });
  document.querySelector('#gl-scene-note').textContent = mode === '2d' ? 'Set state, then draw.' : 'Set state, draw the rotating mesh.';
  document.querySelector('#vk-scene-note').textContent = mode === '2d' ? 'Record work, then submit it.' : 'Record mesh commands, then submit.';
  drawAll();
}));
const speedInput = document.querySelector('#speed');
speedInput.addEventListener('input', () => document.querySelector('#speed-value').textContent = `${speedInput.value}%`);

const glCanvas = document.querySelector('#gl-canvas');
const vkCanvas = document.querySelector('#vk-canvas');
const cubes = [
  [-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],
  [-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]
];
const faces = [[0,1,2,3],[4,5,6,7],[0,1,5,4],[2,3,7,6],[1,2,6,5],[0,3,7,4]];
let angle = .35;
function roundedRect(ctx, x, y, w, h, r, fill) { ctx.beginPath(); ctx.roundRect(x,y,w,h,r); ctx.fillStyle = fill; ctx.fill(); }
function drawScene(canvas, isVulkan) {
  const ctx = canvas.getContext('2d');
  const w = canvas.width, h = canvas.height;
  ctx.clearRect(0,0,w,h);
  ctx.strokeStyle = '#3b587455'; ctx.lineWidth = 1;
  for (let x=0; x<w; x+=35) { ctx.beginPath(); ctx.moveTo(x,0); ctx.lineTo(x,h); ctx.stroke(); }
  for (let y=0; y<h; y+=35) { ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(w,y); ctx.stroke(); }
  ctx.fillStyle = '#6c829b'; ctx.font = '12px monospace'; ctx.fillText(mode === '2d' ? 'SCENE: TRIANGLES' : 'SCENE: ROTATING CUBE', 23, 30);
  const base = isVulkan ? [255,173,120] : [108,226,193];
  const rgb = alpha => `rgba(${base[0]},${base[1]},${base[2]},${alpha})`;
  if (mode === '2d') {
    const tri = [[w*.27,h*.72],[w*.5,h*.2],[w*.73,h*.72]];
    ctx.shadowBlur = 35; ctx.shadowColor = rgb(.55); ctx.beginPath(); ctx.moveTo(...tri[0]); tri.slice(1).forEach(p=>ctx.lineTo(...p)); ctx.closePath();
    const grad=ctx.createLinearGradient(140,90,380,280); grad.addColorStop(0,rgb(.87));grad.addColorStop(1,rgb(.24));ctx.fillStyle=grad;ctx.fill();ctx.shadowBlur=0;ctx.strokeStyle=rgb(1);ctx.lineWidth=2;ctx.stroke();
    tri.forEach(([x,y])=>{ctx.beginPath();ctx.arc(x,y,5,0,Math.PI*2);ctx.fillStyle='#e8fff8';ctx.fill();});
  } else {
    const rotated = cubes.map(([x,y,z]) => { const cy=Math.cos(angle),sy=Math.sin(angle),cx=Math.cos(-.32),sx=Math.sin(-.32); const xx=x*cy+z*sy, zz=-x*sy+z*cy; const yy=y*cx-zz*sx, z2=y*sx+zz*cx; const s=104/(1+z2*.16); return [w/2+xx*s,h/2+yy*s,z2]; });
    const ordered=faces.map(face=>({face,depth:face.reduce((sum,i)=>sum+rotated[i][2],0)/4})).sort((a,b)=>a.depth-b.depth);
    ordered.forEach(({face},i)=>{ctx.beginPath();face.forEach((v,j)=>j?ctx.lineTo(rotated[v][0],rotated[v][1]):ctx.moveTo(rotated[v][0],rotated[v][1]));ctx.closePath();ctx.fillStyle=rgb(.08+i*.07);ctx.fill();ctx.strokeStyle=rgb(.52+i*.08);ctx.lineWidth=2;ctx.stroke();});
    rotated.forEach(([x,y])=>{ctx.beginPath();ctx.arc(x,y,2.7,0,Math.PI*2);ctx.fillStyle=rgb(.9);ctx.fill();});
  }
  roundedRect(ctx, 19, h-49, isVulkan ? 202 : 183, 30, 5, '#0b1421dd');
  ctx.font='11px monospace';ctx.fillStyle=rgb(.95);ctx.fillText(isVulkan ? 'RECORD → SUBMIT → PRESENT' : 'SET STATE → DRAW → SWAP',30,h-29);
}
function drawAll(){drawScene(glCanvas,false);drawScene(vkCanvas,true);}
const reduceMotion = window.matchMedia('(prefers-reduced-motion: reduce)');
let lastFrame = 0;
function tick(now) {
  if (!reduceMotion.matches && mode === '3d') angle += (Math.min(now-lastFrame,50) || 16) * Number(speedInput.value) * .000025;
  lastFrame = now;
  if (mode === '3d') drawAll();
  requestAnimationFrame(tick);
}
drawAll();requestAnimationFrame(tick);
