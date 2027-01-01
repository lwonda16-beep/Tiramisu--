// tiramisu/src/host/web_upload_page.h
// Embedded LAN dashboard SPA served by webxfer.cpp at GET /.
#ifndef TIRAMISU_WEB_UPLOAD_PAGE_H
#define TIRAMISU_WEB_UPLOAD_PAGE_H

#include "web_dashboard_style.h"

static const char* k_upload_page =
  "<!doctype html><html lang=zh-CN><head><meta charset=utf-8>"
  "<meta name=viewport content='width=device-width,initial-scale=1'>"
  "<meta name=theme-color content='#141713'><title>Tiramisu — 主机助手</title><style>"
  TRT_WEB_STYLE
  R"CSS(
body { max-width: 1120px; padding: 22px 32px 48px; min-height: 100vh; }
header { display: flex; justify-content: space-between; align-items: center; flex-wrap: wrap; gap: 14px; padding: 4px 0 17px; }
header h1 { margin: 0 0 5px; }
nav { display: flex; gap: 18px; flex-wrap: wrap; margin: 0 0 26px; padding-block: 6px; border-block: 1px solid var(--line); }
nav a { color: var(--muted); display: inline-flex; align-items: center; min-height: 36px; text-decoration: none; }
nav a:hover { color: var(--accent); text-decoration: underline; }
.card { background: var(--panel); border: 1px solid var(--line); border-radius: var(--radius); padding: clamp(16px, 3vw, 28px); margin-bottom: 14px; }
.card > h2 { margin-bottom: 17px; }
.row, .game-top { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; }
.game-top { justify-content: space-between; }
.btn { display: inline-block; padding: 8px 14px; min-height: 40px; border: 1px solid transparent; background: var(--accent); color: var(--on-accent); font-weight: 650; text-decoration: none; }
.btn:hover { filter: brightness(1.12); }
.btn-sec { background: var(--raised); color: var(--ink); border-color: var(--line); }
.btn-danger { background: transparent; border-color: #8a5048; color: var(--danger); }
input,select { min-height: 40px; background: var(--canvas); color: var(--ink); border: 1px solid var(--line); padding: 8px 10px; max-width: 100%; min-width: 0; }
.drop { border: 1px dashed #69755c; border-radius: 7px; padding: 21px 14px; text-align: center; color: var(--muted); background: var(--canvas); margin-bottom: 12px; }
.drop.over { border-color: var(--accent); background: var(--raised); }
#bar { height: 5px; background: var(--line); overflow: hidden; margin: 14px 0; border-radius: 2px; }
#fill { height: 100%; width: 0; background: var(--accent); transition: width .15s; }
.game, .steam-row { padding: 12px 0; border-bottom: 1px solid var(--line); }
.game-head, .steam-main { display: flex; align-items: center; gap: 12px; min-width: 0; }
.cover-thumb, .steam-art { width: 88px; aspect-ratio: 16/9; border-radius: 5px; object-fit: cover; background: var(--canvas); border: 1px solid var(--line); flex-shrink: 0; }
.game-cfg { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; margin-top: 10px; }
pre { background: var(--canvas); border: 1px solid var(--line); border-radius: 6px; padding: 12px; max-height: 260px; overflow: auto; color: var(--muted); white-space: pre-wrap; overflow-wrap: anywhere; }
.pill { display: inline-block; font-size: 12px; color: var(--muted); }
.connect { display: flex; gap: 24px; align-items: center; flex-wrap: wrap; }
#qrx { order: 2; }
#qrx img { width: 100px; height: 100px; border-radius: 6px; background: white; padding: 6px; display: block; }
.conn-info { flex: 1; min-width: min(220px, 100%); }
.conn-url { font: 500 17px ui-monospace, Consolas, monospace; color: var(--accent); overflow-wrap: anywhere; }
.conn-sub, .steam-meta { color: var(--muted); margin-top: 6px; font-size: 13px; overflow-wrap: anywhere; }
.setrow { display: grid; grid-template-columns: minmax(100px, 1fr) minmax(120px, 230px); gap: 10px; align-items: center; padding: 10px 0; border-bottom: 1px solid var(--line); }
.setrow input,.setrow select { width: 100%; }
.steam-head { padding: 12px 0; border-block: 1px solid var(--line); margin-bottom: 14px; }
.steam-head-sub { margin-top: 6px; font-size: 14px; color: var(--muted); }
.steam-search-row { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; margin: 10px 0 14px; }
.steam-search-row input { flex: 1; }
.steam-row { display: flex; align-items: center; justify-content: space-between; gap: 14px; }
.steam-art { width: 155px; height: 72px; }
.steam-info, .steam-main { min-width: 0; flex: 1; }
.steam-title { font-size: 15px; font-weight: 650; overflow-wrap: anywhere; }
.steam-act { flex-shrink: 0; }
dialog { color: var(--ink); max-height: min(85vh, 760px); overflow: auto; }
dialog::backdrop { background: #080b08d9; }
@media(max-width: 560px) {
  body { padding: 16px 14px 36px; }
  nav { gap: 8px 14px; margin-bottom: 16px; }
  .card { margin-bottom: 10px; }
  .setrow,.game-cfg { grid-template-columns: 1fr; }
  .steam-row { flex-direction: column; align-items: stretch; }
  .steam-art { width: 106px; height: 50px; }
  .steam-act { display: flex; justify-content: flex-end; }
  input,select { font-size: 16px; }
}
)CSS"
  "</style></head><body>"
  "<header><div><h1>主机助手</h1><span class=pill id=runpill role=status>正在连接…</span><span class=pill id=lastlaunch role=status></span></div>"
  "<div class=row><button class='btn btn-sec' onclick=rescan()>重新扫描</button>"
  "<button class='btn btn-danger' onclick=stopGame()>停止游戏</button></div></header>"
  "<nav aria-label=主机助手><a href='#transfer'>传输</a><a href='#games'>游戏</a>"
  "<a href='#steam'>Steam</a><a href='#support'>存档与支持</a><a href='#settings'>设置</a><a href='#console-logs'>日志</a></nav>"
  "<div class=card><h2>连接其他设备</h2>"
  "<div class=connect><div id=qrx><img src='/api/qr.svg' alt='扫码打开主机助手' onerror=\"this.style.display='none'\"></div>"
  "<div class=conn-info><div class=conn-url id=connurl>—</div>"
  "<div class=conn-sub>手机扫码，或在同一局域网的电脑上打开此地址。</div>"
  "<div class=conn-sub>远程键鼠：<a id=ctrlLink href='/controls' style='font-weight:650'>打开键盘和鼠标控制页</a></div>"
  "</div></div></div>"
  "<div class=card id=transfer><h2>传输游戏</h2>"
  "<div class=drop id=dz>将 <b>游戏文件夹</b>, <b>ZIP 压缩包</b> 或 <b>文件</b> 拖到这里</div>"
  "<div class=row style='margin-bottom:10px'>"
  "<input id=gname aria-label='游戏名称' placeholder='游戏名称（自动读取文件夹或压缩包名称）' style='flex:1;min-width:180px'>"
  "<button class=btn onclick=\"E('fzip').click()\">上传 ZIP</button>"
  "<button class='btn btn-sec' onclick=openDirPicker()>上传文件夹</button>"
  "<button class='btn btn-sec' onclick=\"E('ffiles').click()\">选择文件（手机）</button>"
  "<input type=file id=fdir webkitdirectory directory multiple style='display:none'>"
  "<input type=file id=fzip accept='.zip,application/zip' style='display:none'>"
  "<input type=file id=ffiles multiple style='display:none'></div>"
  "<div id=dirhint style='font-size:12px;color:#9e9699;margin:-2px 0 10px'>部分手机浏览器不能直接上传文件夹。请先压缩再选择（<b>上传 ZIP</b>），也可以使用 Xbox 的 USB 存储设备。</div>"
  "<div class=row style='margin-bottom:6px'>"
  "<input id=dlurl placeholder='由 Xbox 直接下载的 ZIP 链接 (https://...)' style='flex:1;min-width:200px'>"
  "<button class='btn btn-sec' onclick=downloadFromUrl()>在 Xbox 上下载</button></div>"
  "<div id=externalStorage class=conn-sub style='margin:10px 0 8px'>正在检查外部存储（NTFS / exFAT）…</div>"
  "<div id=usbWrap style='display:none;margin:8px 0 12px;padding:12px;border:1px solid rgba(255,255,255,.10);border-radius:14px;background:rgba(255,255,255,.03)'>"
  "<div class=game-top style='margin-bottom:8px'><b style='font-size:14px;color:#fff'>USB 和外接存储设备（NTFS / exFAT）</b>"
  "<button class='btn btn-sec' style='padding:7px 12px;font-size:12px' onclick=rescanUsb()>重新扫描 USB 设备</button></div>"
  "<div id=usbList></div></div>"
  "<div id=bar><div id=fill></div></div>"
  "<div id=log role=status style='font-size:13px;color:#d5cecc;min-height:18px'>局域网传输已就绪</div></div>"
  "<dialog id=profileEdit class=card><form method=dialog><h2 id=profileTitle>游戏设置</h2>"
  "<p>此文件中的设置将在下次启动该游戏时生效。</p>"
  "<textarea id=profileText rows=12 cols=46 aria-label='单个游戏的设置'></textarea>"
  "<div class=row><button type=button class=btn onclick=saveGameProfile()>保存</button>"
  "<button class='btn btn-sec'>关闭</button></div><p id=profileResult role=status></p></form></dialog>"
  "<dialog id=modsEdit class=card style='max-width:680px;width:92vw'><form method=dialog>"
  "<div class=game-top><h2 id=modsTitle style='margin:0'>游戏模组</h2>"
  "<button class='btn btn-sec' style='padding:6px 12px'>关闭</button></div>"
  "<p style='font-size:13px;color:#d5cecc;margin:8px 0'>支持 ZIP 或散装文件，包括 BepInEx、MelonLoader、虚幻引擎 .pak/~mods、.asi/DLL 代理、Bethesda Data、独立资源及 ISO 覆盖文件。高优先级模组会覆盖低优先级模组，不会修改原始文件。</p>"
  "<div class=row style='margin-bottom:10px'>"
  "<label style='font-size:13px'>配置：<select id=modProfile onchange=switchModProfile(this.value)></select></label>"
  "<input id=newModProfile placeholder='新配置名称' style='width:140px'>"
  "<button type=button class='btn btn-sec' onclick=addModProfile()>添加配置</button>"
  "<button type=button id=modMasterBtn class='btn btn-sec' onclick=toggleModMaster()>模组已开启</button>"
  "</div>"
  "<div class=drop id=modDrop style='padding:14px;margin-bottom:10px;text-align:left'>"
  "<div style='font-size:13px;color:#f3ebe8;text-align:center;margin-bottom:8px'>将 <b>.zip</b>, <b>模组文件夹</b> 或 <b>单独的模组文件</b> 拖到这里</div>"
  "<div class=row style='margin-bottom:8px'>"
  "<input id=newModName placeholder='模组名称（ZIP 可不填）' style='flex:1;min-width:160px'>"
  "<button type=button class=btn onclick=\"E('fmodzip').click()\">安装模组 ZIP</button>"
  "<button type=button class='btn btn-sec' onclick=\"E('fmodfiles').click()\">上传模组文件</button>"
  "<input type=file id=fmodzip accept='.zip,application/zip' style='display:none'>"
  "<input type=file id=fmodfiles multiple style='display:none'>"
  "</div>"
  "<div id=modsStatus style='font-size:12px;color:#cbbab5'>就绪</div>"
  "</div>"
  "<div id=usbModsWrap style='display:none;margin-bottom:8px;padding:8px;border:1px solid rgba(255,255,255,.12);border-radius:10px'></div>"
  "<div id=modsList style='max-height:260px;overflow:auto;margin-bottom:8px'></div>"
  "<div id=modsConflicts style='font-size:12px;color:#f3dbc4'></div>"
  "</form></dialog>"
  "<div class=card id=games><h2>Xbox 已安装游戏</h2><div id=list><span style='color:#9e9699'>正在加载…</span></div></div>"
  "<div class=card id=steam><div class=steam-head><div class=game-top><h2 style='margin:0;color:#f6f3f2'>Steam 账户与直接下载</h2>"
  "<div class=row><button class=btn onclick=startSteamQr()>扫码登录 Steam</button>"
  "<button class='btn btn-sec' onclick=refreshSteam()>刷新 Steam</button>"
  "<button class='btn btn-danger' onclick=steamSignOut()>退出登录</button></div></div>"
  "<div id=steaminfo class=steam-head-sub>正在检查 Steam 账户…</div></div>"
  "<div id=steamqrwrap style='display:none;margin:10px 0'><img id=steamqrimg style='width:180px;height:180px;background:#fff;padding:8px;border-radius:14px' alt='Steam 二维码'></div>"
  "<div class=steam-search-row><label for=steamsearch>查找 Steam 游戏</label>"
  "<input id=steamsearch type=search placeholder=\"搜索游戏库或 Steam 商店（名称或应用 ID）\" oninput=\"onSteamSearch()\"></div>"
  "<div id=steamlist></div></div>"
  "<div class=card id=support><h2>存档备份与诊断包</h2>"
  "<div style='font-size:13px;color:#d5cecc;margin-bottom:10px'>在开发者模式下卸载应用会清空 <code>LocalState</code>。更新 Tiramisu 前请备份存档。需要反馈问题时可下载诊断包。</div>"
  "<div class=row>"
  "<a class=btn href='/api/backup-saves' download='tiramisu-saves-backup.zip' style='text-decoration:none;display:inline-flex;align-items:center'>备份存档 (.zip)</a>"
  "<button class='btn btn-sec' onclick=\"E('frestore').click()\">恢复存档 (.zip)</button>"
  "<a class='btn btn-sec' href='/api/debug-bundle' download='tiramisu-debug-bundle.zip' style='text-decoration:none;display:inline-flex;align-items:center'>下载诊断包 (.zip)</a>"
  "<input type=file id=frestore accept='.zip,application/zip' style='display:none'></div>"
  "<div id=supstat style='margin-top:8px;font-size:13px;color:#cbbab5'></div></div>"
  "<div class=card id=settings><h2>主机设置</h2>"
  "<p><label>自定义壁纸（JPEG，最大 2048 × 1200）<input type=file accept=image/jpeg onchange=uploadWallpaper(this)></label></p>"
  "<div id=setwrap><span style='color:#9e9699'>正在加载设置…</span></div>"
  "<div class=row style='margin-top:12px'><button class=btn onclick=saveSettings()>保存设置</button>"
  "<span id=setstat style='color:#cbbab5;font-size:13px'></span></div></div>"
  "<div class=card id=console-logs><div class=game-top><h2 style='margin:0'>实时主机日志</h2>"
  "<div class=row><a class='btn btn-sec' href='/api/debug-bundle' download='tiramisu-debug-bundle.zip' style='text-decoration:none;display:inline-flex;align-items:center'>诊断包 (.zip)</a>"
  "<button class='btn btn-sec' onclick=loadLogs()>刷新日志</button></div></div>"
  "<pre id=logs style='margin-top:10px'>正在加载日志…</pre></div>"
  "<script>"
  "const zhOption=v=>({\"started\": \"已启动\", \"not found\": \"未找到\", \"install no longer available\": \"安装项已失效\", \"Internal storage\": \"内部存储\", \"Internal D: (Dev Drive)\": \"内部 D:（开发者驱动器）\", \"Internal U:\": \"内部 U:\", \"USB Direct Play Ready\": \"可直接从 USB 运行\", \"USB broker — download to Xbox to play\": \"需先下载到 Xbox 再运行\", \"full\": \"完全支持\", \"partial\": \"部分支持\", \"none\": \"不支持\", \"exe unreadable\": \"无法读取可执行文件\", \"not a Windows PE\": \"不是 Windows PE 程序\", \"invalid PE header\": \"无效的 PE 文件头\", \"x86 32-bit (JIT)\": \"x86 32 位 (JIT)\", \"ARM64 (Unsupported)\": \"ARM64（不支持）\", \"Unsupported Arch\": \"不支持的架构\", \"Anti-Cheat Detected (Blocked)\": \"检测到反作弊组件（已阻止）\", \"Xbox GDK / GameOS build (Unsupported)\": \"Xbox GDK / GameOS 版本（不支持）\", \"x64 D3D12 (Experimental)\": \"x64 D3D12（实验性）\", \"x64 Vulkan Ready\": \"x64 Vulkan 已就绪\", \"x64 Unity Ready\": \"x64 Unity 已就绪\", \"x64 D3D11 Ready\": \"x64 D3D11 已就绪\", \"x64 OpenGL (Experimental)\": \"x64 OpenGL（实验性）\", \"x64 D3D9 Ready\": \"x64 D3D9 已就绪\", \"x64 Windows Ready\": \"x64 Windows 已就绪\",\"auto\":\"自动\",\"controller\":\"手柄\",\"kbm\":\"键盘和鼠标\",\"pad2kbm\":\"手柄模拟键鼠\",\"integer\":\"整数缩放\",\"fsr1\":\"FSR 1\",\"rcas\":\"RCAS\",\"on\":\"开启\",\"off\":\"关闭\",\"default\":\"默认\",\"vanilla\":\"原版\",\"folder\":\"文件夹\",\"Champagne\":\"香槟金\",\"Azure\":\"蔚蓝\",\"Crimson\":\"绯红\",\"Emerald\":\"翡翠绿\",\"Ultraviolet\":\"紫罗兰\",\"Sunset\":\"落日\",\"Sakura\":\"樱花\",\"Ghost\":\"幽灵白\",\"Graphite\":\"石墨灰\",\"Christmas\":\"圣诞节\",\"Halloween\":\"万圣节\",\"Midnight\":\"午夜\",\"Northern Lights\":\"北极光\",\"Waves\":\"波浪\",\"Gradient\":\"渐变\",\"Solid\":\"纯色\",\"Aurora\":\"极光\",\"Starfield\":\"星空\",\"Particles\":\"粒子\",\"Plasma\":\"等离子\",\"Neon Grid\":\"霓虹网格\",\"Custom wallpaper\":\"自定义壁纸\",\"Off\":\"关闭\",\"Banner\":\"横幅\",\"Full screen\":\"全屏\"})[v]||v;"
  R"ZH(const replyText=new Map([
["file not available", "文件不可用"],
["设置中已关闭实时串流", "设置中已关闭实时串流"],
["malformed request", "请求格式不正确"],
["qr unavailable", "无法获取二维码"],
["no cover", "暂无封面"],
["Choose a JPEG under 4 MB.", "请选择小于 4 MB 的 JPEG 图片。"],
["Choose a JPEG up to 2048 × 1200.", "JPEG 图片尺寸不能超过 2048 × 1200。"],
["This JPEG could not be read.", "无法读取此 JPEG 图片。"],
["Could not save wallpaper.", "无法保存壁纸。"],
["bad cover request", "封面请求格式错误"],
["invalid cover image", "封面图片无效"],
["invalid game", "游戏无效"],
["Use the Tiramisu dashboard to start downloads", "请从 Tiramisu 管理页发起下载"],
["Invalid download request", "下载请求无效"],
["Provide an HTTP or HTTPS URL", "请输入 HTTP 或 HTTPS 地址"],
["Invalid download URL", "下载地址无效"],
["Enter a valid game name", "请输入有效的游戏名称"],
["Another URL download is active", "已有链接下载任务正在进行"],
["Could not start download", "无法开始下载"],
["Downloading ", "正在下载"],
["URL download requires Xbox UWP host", "通过链接下载需要 Xbox UWP 客户端"],
["no active steam qr", "没有可用的 Steam 二维码"],
["qr encode error", "二维码编码失败"],
["Invalid Steam App ID", "Steam 应用 ID 无效"],
["live streaming needs the console host", "实时串流需要主机客户端"],
["Invalid USB install request", "USB 安装请求无效"],
["Missing USB item id", "缺少 USB 项目编号"],
["USB item not found; rescan drives", "未找到 USB 项目，请重新扫描设备"],
["Enter a valid target game name", "请输入有效的目标游戏名称"],
["Another USB install is already running", "已有 USB 安装任务正在进行"],
["update not downloaded yet", "尚未下载更新"],
["no certificate downloaded", "尚未下载证书"],
["cannot create backup zip", "无法创建备份压缩包"],
["backup finalize failed", "无法完成备份"],
["incomplete backup upload", "备份上传不完整"],
["cannot create debug zip", "无法创建诊断包"],
["debug finalize failed", "无法完成诊断包打包"],
["invalid game name", "游戏名称无效"],
["game not found", "未找到游戏"],
["not found", "未找到"],
["delete failed", "删除失败"],
["Invalid game name", "游戏名称无效"],
["Game not found", "未找到游戏"],
["Invalid or oversized settings file", "设置文件无效或超过大小限制"],
["missing or invalid mod zip upload", "缺少模组压缩包或压缩包无效"],
["incomplete zip upload", "ZIP 上传不完整"],
["invalid mod or rel path", "模组或相对路径无效"],
["could not create mod directory", "无法创建模组目录"],
["incomplete mod file", "模组文件不完整"],
["bad body", "请求内容有误"],
["invalid profile name", "配置名称无效"],
["invalid usb mod install request", "USB 模组安装请求无效"],
["missing USB item id", "缺少 USB 项目编号"],
["USB item not directly readable", "无法直接读取 USB 项目"],
["invalid mod name", "模组名称无效"],
["unknown mod route", "未知的模组操作"],
["invalid exe path", "程序路径无效"],
["invalid batch upload request", "批量上传请求无效"],
["invalid game or mod name", "游戏或模组名称无效"],
["bad zip name", "ZIP 名称无效"],
["bad zip game name", "压缩包内的游戏名称无效"],
["invalid game or rel path", "游戏或相对路径无效"],
["missing name or game+rel", "缺少文件名或游戏名和相对路径"],
["could not preallocate staged file", "无法为临时文件分配空间"],
["unknown upload_id", "上传编号无效"],
["chunk out of bounds", "分块超出文件范围"],
["chunk write failed", "分块写入失败"],
["missing upload chunks", "上传缺少部分分块"],
["staged file size mismatch", "临时文件大小不符"],
["extracted: ", "已解压"],
["extract failed: ", "解压失败"],
["could not commit chunked file", "无法保存分块上传的文件"],
["already uploading", "正在上传，请稍候"],
["incomplete file", "文件不完整"],
["bad name", "名称无效"],
["incomplete", "未完成"],
["extract failed", "解压失败"],
["drop a game folder or upload a .zip", "请拖入游戏文件夹或上传 ZIP"],
["Invalid settings request", "设置请求无效"],
["Invalid settings object", "设置对象无效"],
["Could not save settings", "无法保存设置"],
["Cancellation requested", "已请求取消"],
["Install requested", "已提交安装请求"],
["No cancellable download", "没有可取消的下载任务"],
["Could not queue install", "无法将安装任务加入队列"],
["Saved. Settings apply on the next launch.", "已保存，将在下次启动时生效。"],
["Could not write game settings", "无法保存游戏设置"],
["not a valid zip archive", "无效的 ZIP 压缩包"],
["empty zip archive", "ZIP 压缩包为空"],
["zip contains unsafe path entry", "ZIP 中含有不安全的路径"],
["failed to create mod directory", "无法创建模组目录"],
["source directory not readable", "无法读取源目录"],
["Failed to fetch", "网络连接失败"],
["not a valid zip", "无效的 ZIP 文件"],
["archive does not fit in available storage or contains an unreadable entry", "存储空间不足或压缩包包含无法读取的条目"],
["archive contains an unreadable or unsupported entry", "压缩包包含无法读取或不支持的条目"]
]);
function zhReply(text){
 if(!text)return '';
 if(replyText.has(text))return replyText.get(text);
 return String(text).replace(/^Downloading (.+) on Xbox$/,'正在 Xbox 上下载 $1')
 .replace(/^Downloading (.+) from USB$/,'正在从 USB 下载 $1')
 .replace(/^extracted: (.+) — ([0-9]+) files[.] Hit Launch, then look at the TV[.]$/,'已解压 $1（$2 个文件）。选择启动后请查看电视。')
 .replace(/^installed '(.+)' [(]([0-9]+) file[(]s[)], ([0-9]+) failed[)]$/,'已安装 $1（$2 个文件，$3 个失败）')
 .replace(/^extract failed: /,'解压失败：');
}
)ZH"
  "const E=id=>document.getElementById(id);"
  "function setLog(s){E('log').textContent=s;}"
  "function safeRel(p){return (p||'').replace(/\\\\/g,'/').split('/').filter(Boolean).join('/');}"
  "let uploadBusy=false;"
  "function xhrSend(method,url,blob,onProg){return new Promise((res,rej)=>{const x=new XMLHttpRequest();"
  "x.open(method,url,true);x.timeout=0;"
  "if(x.upload&&onProg)x.upload.onprogress=e=>{if(e.lengthComputable)onProg(e.loaded,e.total);};"
  "x.onload=()=>res({ok:x.status>=200&&x.status<300,status:x.status,text:x.responseText});"
  "x.onerror=()=>rej(new Error('网络错误'));x.ontimeout=()=>rej(new Error('上传超时'));"
  "x.send(blob);});}"
  "async function sendWithRetry(method,url,blob,onProg){let lastErr;"
  "for(let a=0;a<4;a++){try{const r=await xhrSend(method,url,blob,onProg);if(r.ok)return r;lastErr=new Error('HTTP '+r.status+': '+zhReply(r.text));}catch(e){lastErr=e;}"
  "await new Promise(r=>setTimeout(r,350*(a+1)));}throw lastErr;}"
  "function putWithRetry(url,blob,onProg){return sendWithRetry('PUT',url,blob,onProg);}"
  "function fmtEta(remBytes,bps){if(!bps||bps<1024||remBytes<=0)return '';const s=Math.ceil(remBytes/bps);"
  "return s>=60?(' · '+Math.floor(s/60)+' 分 '+(s%60)+'秒后完成'):(' · '+s+'秒后完成');}"
  "const PARALLEL_STREAMS=6,CHUNK_BYTES=16*1024*1024,BATCH_MAX_BYTES=24*1024*1024,BATCH_MAX_FILES=128;"
  "function rangeCovered(doneRanges,off,end){for(const r of (doneRanges||[])){if(r[0]<=off&&r[0]+r[1]>=end)return true;}return false;}"
  "async function uploadChunked(initUrl,file,onChunkProg){"
  "const ir=await sendWithRetry('POST',initUrl,'',null);const init=JSON.parse(ir.text);"
  "const sid=init.upload_id,csz=init.chunk_size||CHUNK_BYTES,comp=init.completed||[];"
  "const chunks=[];let done=0;"
  "for(let off=0;off<file.size;off+=csz){const end=Math.min(file.size,off+csz);"
  "if(rangeCovered(comp,off,end)){done+=(end-off);}else{chunks.push({off,end});}}"
  "let next=0;const inflight=new Map();"
  "const report=()=>{let b=done;inflight.forEach(v=>b+=v);if(onChunkProg)onChunkProg(b,file.size,init.resumed);};"
  "report();"
  "async function cw(){while(next<chunks.length){const ci=next++;const c=chunks[ci];"
  "const slice=file.slice(c.off,c.end);const url='/api/upload-chunk?id='+encodeURIComponent(sid)+'&offset='+c.off;"
  "await sendWithRetry('PUT',url,slice,(ld)=>{inflight.set(ci,ld);report();});"
  "inflight.delete(ci);done+=(c.end-c.off);report();}}"
  "if(chunks.length){const nW=Math.min(PARALLEL_STREAMS,chunks.length);await Promise.all(Array.from({length:nW},()=>cw()));}"
  "return await sendWithRetry('POST','/api/upload-chunk-commit?id='+encodeURIComponent(sid),'',null);}"
  "function packBatchBlob(entries){const enc=new TextEncoder();const parts=[];"
  "for(const e of entries){const pb=enc.encode(e.rel);const h1=new Uint8Array(4);new DataView(h1.buffer).setUint32(0,pb.length,true);"
  "const h2=new Uint8Array(8);const dv=new DataView(h2.buffer);dv.setUint32(0,e.file.size>>>0,true);dv.setUint32(4,Math.floor(e.file.size/4294967296)>>>0,true);"
  "parts.push(h1,pb,h2,e.file);}return new Blob(parts);}"
  "async function uploadFiles(items,forcedRoot){"
  "if(!items.length)return;"
  "let g=(E('gname').value||'').trim();"
  "if(!g){const r0=items[0].rel||'';g=forcedRoot||(r0.includes('/')?r0.split('/')[0]:'UploadedGame');g=g.replace(/\\.zip$/i,'');E('gname').value=g;}"
  "const norm=[];let total=0;"
  "for(const cur of items){let rel=safeRel(cur.rel);const p0=rel.indexOf('/');"
  "if(!forcedRoot&&p0>0&&rel.slice(0,p0)===g)rel=rel.slice(p0+1);"
  "if(cur.stripFirst&&rel.includes('/'))rel=rel.slice(rel.indexOf('/')+1);"
  "if(!rel)continue;norm.push({file:cur.file,rel});total+=cur.file.size;}"
  "if(!norm.length)return;"
  "const existing=new Map();"
  "try{const lr=await fetch('/api/list-files?game='+encodeURIComponent(g));"
  "if(lr.ok){const ls=await lr.json();for(const x of ls)existing.set((x.rel||'').toLowerCase(),x.size);}}catch{}"
  "const batches=[],largeFiles=[];let curB=[],curSz=0,resumedFiles=0,resumedBytes=0;"
  "for(const e of norm){const prevSz=existing.get(e.rel.toLowerCase());"
  "if(prevSz!==undefined&&prevSz===e.file.size){resumedFiles++;resumedBytes+=e.file.size;continue;}"
  "if(e.file.size>=CHUNK_BYTES){largeFiles.push(e);continue;}"
  "if(curB.length&&(curB.length>=BATCH_MAX_FILES||curSz+e.file.size>BATCH_MAX_BYTES)){batches.push({entries:curB,bytes:curSz});curB=[];curSz=0;}"
  "curB.push(e);curSz+=e.file.size;}"
  "if(curB.length)batches.push({entries:curB,bytes:curSz});"
  "let done=resumedBytes,count=resumedFiles,lastPaint=0;const inflight=new Map();const t0=Date.now();"
  "const paint=(force)=>{const now=Date.now();if(!force&&now-lastPaint<100)return;lastPaint=now;"
  "let curBytes=done;inflight.forEach(v=>curBytes+=v);"
  "const sentNow=Math.max(0,curBytes-resumedBytes);"
  "const sec=Math.max(0.25,(now-t0)/1000);const bps=sentNow/sec;const mbps=bps/1048576;"
  "const pct=total?Math.min(99,(curBytes/total)*100):Math.min(99,(count/norm.length)*100);"
  "E('fill').style.width=pct.toFixed(1)+'%';"
  "setLog('局域网高速传输（'+PARALLEL_STREAMS+'x): '+count+'/'+norm.length+' 个文件（'+(curBytes/1048576).toFixed(1)+' / '+(total/1048576).toFixed(1)+' MB @ '+mbps.toFixed(1)+' MB/s'+fmtEta(total-curBytes,bps)+') -> '+g);};"
  "uploadBusy=true;"
  "setLog((resumedFiles?('继续上传（跳过 '+resumedFiles+' 个本机已有的文件）：'):'正在上传 ')+norm.length+' 个文件（'+(total/1048576).toFixed(1)+' MB) -> '+g+'...');"
  "E('fill').style.width=Math.max(1,total?Math.min(99,(resumedBytes/total)*100):1).toFixed(1)+'%';"
  "try{"
  "let bi=0;"
  "async function batchWorker(){while(bi<batches.length){const myId=bi++;const b=batches[myId];"
  "if(b.entries.length===1){const e0=b.entries[0];const url='/api/upload-file?game='+encodeURIComponent(g)+'&rel='+encodeURIComponent(e0.rel)+'&batch=1';"
  "await sendWithRetry('PUT',url,e0.file,(ld)=>{inflight.set('b'+myId,Math.min(ld,b.bytes));paint(false);});}"
  "else{const blob=packBatchBlob(b.entries);const url='/api/upload-batch?game='+encodeURIComponent(g)+'&batch=1';"
  "await sendWithRetry('POST',url,blob,(ld)=>{inflight.set('b'+myId,Math.min(ld,b.bytes));paint(false);});}"
  "inflight.delete('b'+myId);done+=b.bytes;count+=b.entries.length;paint(false);}}"
  "if(batches.length){const nW=Math.min(PARALLEL_STREAMS,batches.length);await Promise.all(Array.from({length:nW},()=>batchWorker()));}"
  "for(let li=0;li<largeFiles.length;li++){const lf=largeFiles[li];"
  "const iurl='/api/upload-chunk-init?game='+encodeURIComponent(g)+'&rel='+encodeURIComponent(lf.rel)+'&size='+lf.file.size+'&batch=1';"
  "await uploadChunked(iurl,lf.file,(ld)=>{inflight.set('l'+li,ld);paint(false);});"
  "inflight.delete('l'+li);done+=lf.file.size;count++;paint(false);}"
  "await sendWithRetry('POST','/api/upload-complete?game='+encodeURIComponent(g),'',null);"
  "const sec=Math.max(0.1,(Date.now()-t0)/1000);"
  "E('fill').style.width='100%';"
  "setLog('已上传 '+norm.length+' 个文件（'+(total/1048576).toFixed(1)+' MB @ '+(total/1048576/sec).toFixed(1)+' MB/s）至 '+g+'，可在 Xbox 上启动');refresh();"
  "}catch(e){setLog('上传错误：'+e.message);}finally{uploadBusy=false;}}"
  "async function uploadZip(f){if(!f)return;"
  "let name=(E('gname').value||'').trim();"
  "let fname=name?(name.replace(/\\.zip$/i,'')+'.zip'):f.name;"
  "uploadBusy=true;const t0=Date.now();let lastPaint=0;"
  "const showProg=(ld,tot,force)=>{const now=Date.now();if(!force&&now-lastPaint<100)return;lastPaint=now;"
  "const sec=Math.max(0.25,(now-t0)/1000);const bps=ld/sec;const mbps=bps/1048576;"
  "const pct=tot?Math.min(95,(ld/tot)*95):50;E('fill').style.width=pct.toFixed(1)+'%';"
  "setLog(pct>=94?('正在解压 '+fname+' 到 Xbox 固态硬盘…'):('局域网高速传输（'+(f.size>=CHUNK_BYTES?PARALLEL_STREAMS+'x':'1x')+'): '+fname+' — '+(ld/1048576).toFixed(1)+' / '+(tot/1048576).toFixed(1)+' MB @ '+mbps.toFixed(1)+' MB/s'+fmtEta(tot-ld,bps)));};"
  "setLog('正在上传 '+fname+' ('+(f.size/1048576).toFixed(1)+' MB)...');E('fill').style.width='2%';"
  "try{let r;if(f.size>=CHUNK_BYTES){"
  "const iurl='/api/upload-chunk-init?name='+encodeURIComponent(fname)+'&size='+f.size;"
  "r=await uploadChunked(iurl,f,(ld,tot)=>showProg(ld,tot,false));"
  "}else{r=await putWithRetry('/upload/'+encodeURIComponent(fname),f,(ld,tot)=>showProg(ld,tot,false));}"
  "const sec=Math.max(0.1,(Date.now()-t0)/1000);"
  "E('fill').style.width='100%';setLog((zhReply(r.text)||'解压完成！')+' ('+(f.size/1048576/sec).toFixed(1)+' MB/s)');refresh();"
  "}catch(e){setLog('上传失败：'+e.message);}finally{uploadBusy=false;}}"
  "async function downloadFromUrl(){const u=(E('dlurl').value||'').trim();if(!u)return;"
  "let g=(E('gname').value||'').trim();"
  "setLog('正在让 Xbox 直接下载…');E('fill').style.width='5%';"
  "try{const r=await fetch('/api/download-url',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({url:u,game:g})});"
  "setLog(zhReply(await r.text()));if(r.ok)hadDownload=true;else E('fill').style.width='0%';}"
  "catch(e){E('fill').style.width='0%';setLog('无法连接 Xbox：'+e.message);}}"
  "async function walkDirHandle(dh,prefix,out){for await(const [nm,h] of dh.entries()){"
  "if(h.kind==='file'){out.push({file:await h.getFile(),rel:prefix+nm,stripFirst:false});}"
  "else if(h.kind==='directory'){await walkDirHandle(h,prefix+nm+'/',out);}}}"
  "async function openDirPicker(){"
  "const inp=E('fdir');"
  "const hasWd=('webkitdirectory' in inp)||('directory' in inp);"
  "if(!hasWd&&typeof window.showDirectoryPicker==='function'){"
  "try{const dh=await window.showDirectoryPicker();const out=[];await walkDirHandle(dh,'',out);"
  "if(!out.length){setLog('所选文件夹为空。');return;}"
  "return uploadFiles(out,dh.name);}catch(e){if(e&&e.name==='AbortError')return;}}"
  "if(!hasWd){"
  "setLog('此浏览器不支持上传文件夹。请先压缩游戏文件夹再上传 ZIP，或选择文件（手机）。');"
  "E('dirhint').style.color='#f3dbc4';return;}"
  "if(/Android|iPhone|iPad|iPod|Mobile/i.test(navigator.userAgent)||(navigator.userAgentData&&navigator.userAgentData.mobile)){"
  "setLog('正在打开文件夹选择器。若浏览器不支持，请使用上传 ZIP 或选择文件（手机）。');}"
  "inp.click();}"
  "if(/Android|iPhone|iPad|iPod|Mobile/i.test(navigator.userAgent)||(navigator.userAgentData&&navigator.userAgentData.mobile)){"
  "E('dirhint').innerHTML='手机浏览器可能不支持上传文件夹。建议选择<b>上传 ZIP</b>或<b>选择文件（手机）</b>。大型游戏可使用 USB 存储设备。';"
  "E('dirhint').style.color='#f3dbc4';}"
  "E('fzip').onchange=async e=>{const f=e.target.files[0];if(f)await uploadZip(f);e.target.value='';};"
  "E('fdir').onchange=async e=>{const fs=[...e.target.files];if(!fs.length){"
  "setLog('所选文件夹中未找到文件，请先压缩后上传 ZIP。');e.target.value='';return;}"
  "const rel0=safeRel(fs[0].webkitRelativePath||'');"
  "const root=rel0.includes('/')?rel0.split('/')[0]:'';"
  "try{await uploadFiles(fs.map(f=>({file:f,rel:f.webkitRelativePath||f.name,stripFirst:Boolean(root)})),root);}finally{e.target.value='';}};"
  "E('ffiles').onchange=async e=>{const fs=[...e.target.files];if(!fs.length)return;"
  "try{if(fs.length===1&&/\\.zip$/i.test(fs[0].name)){await uploadZip(fs[0]);}else{"
  "await uploadFiles(fs.map(f=>({file:f,rel:f.name,stripFirst:false})),'');}}finally{e.target.value='';}};"
  "E('frestore').onchange=async e=>{const f=e.target.files[0];e.target.value='';if(!f)return;"
  "E('supstat').textContent='正在恢复存档，来源为 '+f.name+'...';"
  "try{let r=await xhrSend('PUT','/api/restore-saves',f);"
  "if(r.status===409){let p={};try{p=JSON.parse(r.text).plan||{}}catch{}"
  "const files=(p.conflict_files||[]).slice(0,8).map(c=>c.path).join('\\n');"
  "const more=p.conflicts>8?'\\n另有 '+(p.conflicts-8)+' 项':'';"
  "if(!confirm('此备份将覆盖 '+p.conflicts+' 个较新或内容不同的本机存档文件：\\n'+files+more+'\\n\\n将先为现有存档创建快照（save-snapshots）。确定覆盖吗？'))"
  "{E('supstat').textContent='已取消恢复，保留本机存档。';return;}"
  "E('supstat').textContent='正在创建快照并恢复存档…';"
  "r=await xhrSend('PUT','/api/restore-saves?confirm=1',f);}"
  "if(!r.ok)throw new Error('HTTP '+r.status+': '+zhReply(r.text));"
  "E('supstat').textContent='已恢复 '+JSON.parse(r.text).restored+' 个文件';loadSettings();}"
  "catch(err){E('supstat').textContent='恢复失败：'+err.message;}};"
  "async function walkEntry(ent,prefix,stripTop,out){if(!ent)return;if(ent.isFile){"
  "try{const f=await new Promise((res,rej)=>{ent.file(res,rej);});out.push({file:f,rel:prefix+f.name,stripFirst:stripTop});}catch{}"
  "}else if(ent.isDirectory){try{const rdr=ent.createReader();"
  "const all=[];while(true){const b=await new Promise((res,rej)=>{rdr.readEntries(res,rej);});if(!b||!b.length)break;all.push(...b);}"
  "for(const c of all)await walkEntry(c,prefix+ent.name+'/',stripTop,out);}catch{}}}"
  "const dz=E('dz');"
  "dz.ondragover=e=>{e.preventDefault();dz.classList.add('over');};"
  "dz.ondragleave=()=>dz.classList.remove('over');"
  "dz.ondrop=async e=>{e.preventDefault();dz.classList.remove('over');try{"
  "const items=[...(e.dataTransfer.items||[])];"
  "const ents=items.map(i=>i.webkitGetAsEntry?i.webkitGetAsEntry():null).filter(Boolean);"
  "if(ents.length===1&&ents[0].isFile&&/\\.zip$/i.test(ents[0].name)){const f=await new Promise(r=>ents[0].file(r));return uploadZip(f);}"
  "if(ents.length){const out=[];const dirs=ents.filter(en=>en.isDirectory);"
  "const singleDir=(ents.length===1&&dirs.length===1);"
  "for(const en of ents)await walkEntry(en,'',singleDir&&en.isDirectory,out);"
  "const root=singleDir?dirs[0].name:(dirs.length===1&&out.length?dirs[0].name:'');"
  "await uploadFiles(out,root);}"
  "else if(e.dataTransfer.files.length){const f=e.dataTransfer.files[0];if(/\\.zip$/i.test(f.name))uploadZip(f);else uploadFiles([...e.dataTransfer.files].map(x=>({file:x,rel:x.name,stripFirst:false})),'');}}"
  "catch(err){setLog('拖放上传错误：'+err.message);uploadBusy=false;}};"
  "async function uploadCover(name,inp){const f=inp.files[0];if(!f)return;"
  "setLog('正在上传封面：'+name+'...');"
  "try{const r=await sendWithRetry('PUT','/api/cover/'+encodeURIComponent(name),f,null);"
  "setLog(r.ok?('已更新封面：'+name):('封面上传失败，HTTP '+r.status));refresh();}catch(e){setLog('封面上传错误：'+e.message);}}"
  "async function launch(n,ok,badge){if(ok===false&&!confirm(n+' 的兼容性提示：'+(badge||'不支持')+'\\n仍要尝试启动吗？'))return;setLog('正在启动 '+n+'，请查看电视');try{await sendWithRetry('POST','/launch/'+encodeURIComponent(n),'',null);refreshStatus();}catch(e){setLog('启动请求失败：'+e.message);}}"
  "async function stopGame(){setLog('正在停止当前游戏…');try{await sendWithRetry('POST','/api/stop','',null);refreshStatus();}catch(e){setLog('停止失败：'+e.message);}}"
  "async function rescan(){try{await sendWithRetry('POST','/api/rescan','',null);refresh();}catch(e){setLog('重新扫描失败：'+e.message);}}"
  "async function delGame(n){if(!confirm('确定删除 '+n+'?'))return;try{await sendWithRetry('DELETE','/api/game/'+encodeURIComponent(n),'',null);refresh();}catch(e){setLog('删除失败：'+e.message);}}"
  "let profileGame='';"
  "async function editGameProfile(name){try{const r=await fetch('/api/game-profile/'+encodeURIComponent(name));"
  "if(!r.ok)throw Error(zhReply(await r.text()));profileGame=name;E('profileTitle').textContent=name+' 的设置';"
  "E('profileText').value=await r.text();E('profileResult').textContent='';E('profileEdit').showModal();}catch(e){setLog(e.message);}}"
  "async function saveGameProfile(){try{const r=await fetch('/api/game-profile/'+encodeURIComponent(profileGame),{method:'PUT',body:E('profileText').value});"
  "E('profileResult').textContent=zhReply(await r.text());}catch(e){E('profileResult').textContent=e.message;}}"
  "let modsGame='',modsState=null,usbModCandidates=[];"
  "async function openModsDialog(name){modsGame=name;E('modsTitle').textContent=name+' — 模组管理';"
  "E('modsStatus').textContent='正在加载模组…';E('modsEdit').showModal();await Promise.all([reloadModsState(),loadUsbModsList()]);}"
  "async function loadUsbModsList(){try{const s=await(await fetch('/api/storage')).json();"
  "const items=[];(s.volumes||[]).forEach(v=>(v.items||[]).forEach(it=>{if(it.win32_readable!==false&&(it.kind==='zip'||it.kind==='folder'))items.push(it);}));"
  "usbModCandidates=items;const w=E('usbModsWrap');if(!w)return;"
  "if(!items.length){w.style.display='none';w.innerHTML='';return;}"
  "w.style.display='block';w.innerHTML='<div style=\"font-size:12px;color:#f3dbc4;margin-bottom:4px\"><b>从 USB 设备安装模组</b></div>'"
  "+items.slice(0,8).map(it=>'<div class=setrow style=\"padding:4px 0\"><span>'+esc(it.name)+' <span style=\"color:#9e9699;font-size:11px\">['+esc(zhOption(it.kind).toUpperCase())+']</span></span>'"
  "+'<button type=button class=\"btn btn-sec\" style=\"padding:3px 9px;font-size:12px\" onclick=\"installUsbMod(\\''+esc(it.id)+'\\',\\''+esc(it.name)+'\\')\">安装为模组</button></div>').join('');"
  "}catch{}}"
  "async function installUsbMod(id,label){if(!modsGame)return;const nm=(E('newModName').value||'').trim()||label.replace(/\\.zip$/i,'');"
  "E('modsStatus').textContent='正在安装 '+nm+'，来源为 USB…';"
  "try{const r=await fetch('/api/mods/'+encodeURIComponent(modsGame)+'/install-usb',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({id,mod:nm})});"
  "const j=await r.json();E('modsStatus').textContent=zhReply(j.note||j.error)||('HTTP '+r.status);if(j.state){modsState=j.state;renderModsModal();refresh();}E('newModName').value='';"
  "}catch(e){E('modsStatus').textContent='USB 模组错误：'+e.message;}}"
  "async function reloadModsState(){if(!modsGame)return;try{const r=await fetch('/api/mods/'+encodeURIComponent(modsGame));"
  "if(!r.ok)throw Error('HTTP '+r.status);modsState=await r.json();renderModsModal();}catch(e){E('modsStatus').textContent=e.message;}}"
  "function renderModsModal(){const s=modsState;if(!s)return;"
  "E('modProfile').innerHTML=(s.profiles||['default','vanilla']).map(p=>'<option value=\"'+esc(p)+'\"'+(p===s.active_profile?' selected':'')+' >'+esc(zhOption(p))+'</option>').join('');"
  "E('modMasterBtn').textContent=(s.mods_enabled&&s.active_profile!=='vanilla')?'模组已开启':'模组已关闭（原版）';"
  "const ms=s.mods||[];"
  "if(!ms.length){E('modsList').innerHTML='<div style=\"color:#9e9699;font-size:13px\">此游戏尚未安装模组。</div>';}"
  "else{E('modsList').innerHTML=ms.map((m,idx)=>{const mb=m.size_bytes>=1048576?((m.size_bytes/1048576).toFixed(1)+' MB'):(Math.max(1,Math.round(m.size_bytes/1024))+' KB');"
  "const ctag=m.conflict_count?(' · <span style=\"color:#f3dbc4\">'+m.conflict_count+' 个冲突</span>'):'';"
  "return '<div class=setrow style=\"gap:8px;align-items:center\">'"
  "+'<div style=\"flex:1;min-width:0\"><b>#'+(idx+1)+' '+esc(m.name)+'</b> '"
  "+'<span class=pill style=\"font-size:11px\">'+esc((m.loader||'loose').toUpperCase())+'</span> '"
  "+'<span style=\"font-size:12px;color:#9e9699\">'+m.file_count+' 个文件 · '+mb+ctag+'</span></div>'"
  "+'<div class=row>'"
  "+'<button type=button class=\"btn btn-sec\" style=\"padding:4px 9px\" onclick=\"toggleModItem(\\''+esc(m.name)+'\\','+(!m.enabled)+')\">'+(m.enabled?'开':'关')+'</button>'"
  "+'<button type=button class=\"btn btn-sec\" style=\"padding:4px 8px\" title=\"降低优先级\" onclick=\"moveModItem(\\''+esc(m.name)+'\\',\\'down\\')\">▼</button>'"
  "+'<button type=button class=\"btn btn-sec\" style=\"padding:4px 8px\" title=\"提高优先级（冲突时优先）\" onclick=\"moveModItem(\\''+esc(m.name)+'\\',\\'up\\')\">▲</button>'"
  "+'<button type=button class=\"btn btn-danger\" style=\"padding:4px 8px\" onclick=\"deleteModItem(\\''+esc(m.name)+'\\')\">✕</button>'"
  "+'</div></div>';}).join('');}"
  "const cfs=s.conflicts||[];"
  "E('modsConflicts').innerHTML=cfs.length?('<b>覆盖冲突（'+cfs.length+'):</b> '+cfs.slice(0,5).map(c=>esc(c.path)+' -> <b>'+esc(c.winner)+'</b>').join('; ')+(cfs.length>5?' ...':'')):'';"
  "}"
  "async function toggleModMaster(){if(!modsState)return;const r=await fetch('/api/mods/'+encodeURIComponent(modsGame)+'/toggle',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({enabled:modsState.mods_enabled?'0':'1'})});"
  "if(r.ok){modsState=await r.json();renderModsModal();refresh();}}"
  "async function toggleModItem(m,en){const r=await fetch('/api/mods/'+encodeURIComponent(modsGame)+'/toggle',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({mod:m,enabled:en?'1':'0'})});"
  "if(r.ok){modsState=await r.json();renderModsModal();refresh();}}"
  "async function moveModItem(m,dir){const r=await fetch('/api/mods/'+encodeURIComponent(modsGame)+'/reorder',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({mod:m,dir})});"
  "if(r.ok){modsState=await r.json();renderModsModal();}}"
  "async function switchModProfile(p){const r=await fetch('/api/mods/'+encodeURIComponent(modsGame)+'/profile',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({profile:p})});"
  "if(r.ok){modsState=await r.json();renderModsModal();refresh();}}"
  "async function addModProfile(){const p=(E('newModProfile').value||'').trim();if(!p)return;E('newModProfile').value='';await switchModProfile(p);}"
  "async function deleteModItem(m){if(!confirm('确定删除模组 '+m+'?'))return;const r=await fetch('/api/mods/'+encodeURIComponent(modsGame)+'/'+encodeURIComponent(m),{method:'DELETE'});"
  "if(r.ok){modsState=await r.json();renderModsModal();refresh();}}"
  "const MOD_LOADER_DIRS=/^(bepinex|melonloader|mods|logicmods|plugins|scripts|content|data|assets|textures|bin|x64|x86|saved|mod|dlc)$/i;"
  "async function installModZip(f,forceDirect){if(!f||!modsGame)return;"
  "const nm=(E('newModName').value||'').trim()||f.name.replace(/\\.zip$/i,'');"
  "E('modsStatus').textContent='正在安装 '+nm+' ('+(f.size/1048576).toFixed(1)+' MB)...';"
  "try{let r,j;"
  "if(!forceDirect&&f.size>=CHUNK_BYTES){"
  "const iurl='/api/upload-chunk-init?game='+encodeURIComponent(modsGame)+'&mod='+encodeURIComponent(nm)+'&size='+f.size;"
  "r=await uploadChunked(iurl,f,(ld,tot)=>{const pct=tot?Math.round(ld/tot*100):0;E('modsStatus').textContent='局域网高速传输模组（'+pct+'%): '+(ld/1048576).toFixed(1)+' / '+(tot/1048576).toFixed(1)+' MB';});"
  "j=JSON.parse(r.text||'{}');"
  "}else{const u='/api/mods/'+encodeURIComponent(modsGame)+'/upload-zip?mod='+encodeURIComponent(nm);"
  "const xr=await sendWithRetry('POST',u,f,(ld,tot)=>{const pct=tot?Math.round(ld/tot*100):0;E('modsStatus').textContent='正在上传 '+nm+' ('+pct+'%)...';});"
  "r={ok:xr.ok,status:xr.status};j=JSON.parse(xr.text||'{}');}"
  "E('modsStatus').textContent=zhReply(j.note||j.error)||('HTTP '+r.status);if(j.state){modsState=j.state;renderModsModal();refresh();}else{await reloadModsState();refresh();}E('newModName').value='';"
  "}catch(err){E('modsStatus').textContent='模组 ZIP 安装失败：'+err.message;}}"
  "async function installModLooseEntries(entries,defName){if(!entries.length||!modsGame)return;"
  "let nm=(E('newModName').value||'').trim();"
  "if(!nm){const p=window.prompt('模组名称',defName||'CustomMod');if(p===null){E('modsStatus').textContent='已取消上传';return;}nm=p.trim()||defName||'CustomMod';}"
  "try{let done=0,total=entries.length;"
  "for(const it of entries){let rel=safeRel(it.rel);"
  "if(it.stripFirst&&rel.includes('/'))rel=rel.slice(rel.indexOf('/')+1);"
  "if(!rel)continue;++done;"
  "E('modsStatus').textContent='正在上传 '+rel+' ('+done+'/'+total+')...';"
  "const r=await fetch('/api/mods/'+encodeURIComponent(modsGame)+'/upload?mod='+encodeURIComponent(nm)+'&rel='+encodeURIComponent(rel),{method:'POST',body:it.file});"
  "if(!r.ok)throw new Error(zhReply(await r.text())||('HTTP '+r.status));}"
  "E('modsStatus').textContent='已安装 '+done+' 个文件至 '+nm;E('newModName').value='';await reloadModsState();refresh();"
  "}catch(err){E('modsStatus').textContent='模组上传失败：'+err.message;}}"
  "E('fmodzip').onchange=async e=>{const f=e.target.files[0];e.target.value='';await installModZip(f,false);};"
  "E('fmodfiles').onchange=async e=>{const fs=[...e.target.files];e.target.value='';if(!fs.length||!modsGame)return;"
  "const def=(fs[0].name||'CustomMod').replace(/\\.[^.]+$/,'')||fs[0].name;"
  "await installModLooseEntries(fs.map(f=>({file:f,rel:f.webkitRelativePath||f.name,stripFirst:false})),def);};"
  "const mdz=E('modDrop');"
  "if(mdz){mdz.ondragover=e=>{e.preventDefault();mdz.classList.add('over');};"
  "mdz.ondragleave=()=>mdz.classList.remove('over');"
  "mdz.ondrop=async e=>{e.preventDefault();mdz.classList.remove('over');if(!modsGame)return;try{"
  "const items=[...(e.dataTransfer.items||[])];"
  "const ents=items.map(i=>i.webkitGetAsEntry?i.webkitGetAsEntry():null).filter(Boolean);"
  "if(ents.length===1&&ents[0].isFile&&/\\.zip$/i.test(ents[0].name)){const f=await new Promise(r=>ents[0].file(r));return await installModZip(f,true);}"
  "if(ents.length){const out=[];const dirs=ents.filter(en=>en.isDirectory);"
  "const singleDir=(ents.length===1&&dirs.length===1);"
  "const stripWrap=singleDir&&!MOD_LOADER_DIRS.test(dirs[0].name);"
  "for(const en of ents)await walkEntry(en,'',stripWrap&&en.isDirectory,out);"
  "if(!out.length){E('modsStatus').textContent='未找到拖入的文件';return;}"
  "const def=singleDir?dirs[0].name:((out[0].file.name||'CustomMod').replace(/\\.[^.]+$/,'')||out[0].file.name);"
  "return await installModLooseEntries(out,def);}"
  "if(e.dataTransfer.files.length){const fs=[...e.dataTransfer.files];"
  "if(fs.length===1&&/\\.zip$/i.test(fs[0].name))return await installModZip(fs[0],true);"
  "const def=(fs[0].name||'CustomMod').replace(/\\.[^.]+$/,'')||fs[0].name;"
  "return await installModLooseEntries(fs.map(f=>({file:f,rel:f.webkitRelativePath||f.name,stripFirst:false})),def);}"
  "}catch(err){E('modsStatus').textContent='拖放错误：'+err.message;}};}"
  "async function saveCfg(idx,name){const p={exe:E('exe'+idx).value,input:E('inp'+idx).value,appid:E('app'+idx).value,args:E('arg'+idx).value};"
  "await fetch('/api/config/'+encodeURIComponent(name),{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(p)});"
  "setLog('已保存配置：'+name);refresh();}"
  "function esc(s){return (s||'').replace(/[&<>\"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c]));}"
  "async function refresh(){const g=await(await fetch('/games')).json();const el=E('list');"
  "if(!g.length){el.innerHTML='<span style=\"color:#9e9699\">暂无游戏，请将游戏文件夹或 ZIP 拖到上方</span>';return;}"
  "el.innerHTML=g.map((x,i)=>{const opts=(x.exes||[x.exe]).map(e=>'<option value=\"'+esc(e)+'\"'+(e===x.exe?' selected':'')+'>'+esc(e)+'</option>').join('');"
  "const inps=['auto','controller','kbm','pad2kbm'].map(m=>'<option value=\"'+m+'\"'+(m===x.input?' selected':'')+'>输入：'+zhOption(m)+'</option>').join('');"
  "const ccol=(x.compat_ok===false)?'#ff9aa8':'#b6e3c6';"
  "const cbadge=x.compat?('<span class=pill style=\"color:'+ccol+';border-color:rgba(255,255,255,.16)\">'+esc(zhOption(x.compat))+'</span>'):'';"
  "const vlabel=x.verdict==='supported'?'支持':x.verdict==='probably_supported'?'可能支持':x.verdict==='not_supported'?'不支持':'尚未检查';"
  "const vcol=x.verdict==='supported'?'#b6e3c6':x.verdict==='probably_supported'?'#f2c45a':x.verdict==='not_supported'?'#f3a9a9':'#9e9699';"
  "const vbadge='<span class=pill style=\"color:'+vcol+';border-color:rgba(255,255,255,.16)\" title=\"'+esc(({supported:'此前曾在本机正常启动',probably_supported:'未发现已知障碍，仍需启动验证',not_supported:'当前存在兼容性问题，请查看启动日志'})[x.verdict]||'尚未运行兼容性检查')+'\">'+vlabel+'</span>';"
  "const sbadge=x.location==='usb'?('<span class=pill style=\"border-color:rgba(243,219,196,.35);color:#f3dbc4\">USB '+(x.drive||'')+(x.fs?' · '+esc(x.fs):'')+'</span>'):'';"
  "const mbadge=(x.mod_total_count>0)?('<span class=pill style=\"border-color:rgba(182,227,198,.35);color:#b6e3c6\">'+x.mod_enabled_count+'/'+x.mod_total_count+' 个模组'+(x.mod_profile==='vanilla'?'（原版）':'')+'</span>'):'';"
  "const dlUsb=(x.usb_id&&!x.installed_internal)?('<button class=\"btn btn-sec\" onclick=\"installFromUsb(\\''+esc(x.usb_id)+'\\',\\''+esc(x.name)+'\\')\">复制到 Xbox</button>'):'';"
  "const canDel=x.location!=='usb';"
  "const playLabel=x.location==='usb'?'从 USB 运行 ▶':'启动 ▶';"
  "const playAct=x.win32_readable===false?('<button class=btn onclick=\"installFromUsb(\\''+esc(x.usb_id)+'\\',\\''+esc(x.name)+'\\')\">下载到 Xbox ▶</button>'):('<button class=btn onclick=\"launch(\\''+esc(x.name)+'\\','+(x.compat_ok!==false)+',\\''+esc(zhOption(x.compat||''))+'\\')\">'+playLabel+'</button>');"
  "return '<div class=game><div class=game-top><div class=game-head>'"
  "+'<img class=cover-thumb src=\"/api/cover/'+encodeURIComponent(x.name)+'?t='+Date.now()+'\" onerror=\"this.style.opacity=0.2\">'"
  "+'<b>'+esc(x.name)+'</b> '+sbadge+' '+cbadge+' '+vbadge+' '+mbadge+'</div><div class=row>'"
  "+playAct+dlUsb"
  "+'<button class=\"btn btn-sec\" onclick=\"E(\\'cov'+i+'\\').click()\">封面</button>'"
  "+'<input type=file id=cov'+i+' accept=\"image/*\" style=\"display:none\" onchange=\"uploadCover(\\''+esc(x.name)+'\\',this)\">'"
  "+'<button class=\"btn btn-sec\" data-game=\"'+esc(x.name)+'\" onclick=\"openModsDialog(this.dataset.game)\">模组'+(x.mod_total_count?(' ('+x.mod_enabled_count+')'):'')+'</button>'"
  "+'<button class=\"btn btn-sec\" data-game=\"'+esc(x.name)+'\" onclick=\"editGameProfile(this.dataset.game)\">游戏设置</button>'"
  "+'<button class=\"btn btn-sec\" onclick=\"saveCfg('+i+',\\''+esc(x.name)+'\\')\">保存</button>'"
  "+(canDel?'<button class=\"btn btn-danger\" onclick=\"delGame(\\''+esc(x.name)+'\\')\">删除</button>':'')+'</div></div>'"
  "+'<div class=game-cfg><select id=exe'+i+'>'+opts+'</select><select id=inp'+i+'>'+inps+'</select>'"
  "+'<input id=app'+i+' placeholder=\"Steam 应用 ID（选填）\" value=\"'+esc(x.appid)+'\">'"
  "+'<input id=arg'+i+' placeholder=\"启动参数（如 -windowed）\" value=\"'+esc(x.args)+'\"></div></div>';}).join('');}"
  "function fmtBytes(b){if(!b)return '';if(b>=1073741824)return (b/1073741824).toFixed(1)+' GB';return (b/1048576).toFixed(1)+' MB';}"
  "async function rescanUsb(){setLog('正在重新扫描 NTFS / exFAT 设备…');await fetch('/api/usb/rescan',{method:'POST'});setTimeout(()=>{refreshStorage();refresh();},900);}"
  "async function installFromUsb(id,name){if(!id)return;const custom=(E('gname').value||'').trim();"
  "const tgt=custom||name;setLog('正在安装 '+tgt+'，正在从 USB 复制到 Xbox 固态硬盘…');E('fill').style.width='4%';"
  "try{const r=await fetch('/api/usb/install',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({id:id,name:custom})});"
  "setLog(zhReply(await r.text()));if(r.ok)hadDownload=true;else E('fill').style.width='0%';"
  "}catch(e){E('fill').style.width='0%';setLog('USB 安装错误：'+e.message);}}"
  "async function refreshStorage(){try{const r=await fetch('/api/storage');"
  "if(!r.ok)throw Error(r.status);const s=await r.json(),v=s.volumes||[],ins=s.internal||{};"
  "const intTxt=ins.games_dir?('安装位置：'+(zhOption(ins.label)||'内部存储')+' ('+ins.games_dir+(ins.free_bytes?' · '+fmtBytes(ins.free_bytes)+' 可用':'')+')  '):'';"
  "E('externalStorage').textContent=intTxt+(!v.length?(s.broker_status==='checking'?'正在检查外部存储（NTFS / exFAT）…':"
  "s.broker_status==='unavailable'?'Windows 无法访问移动存储，请插入 NTFS 或 exFAT 设备':"
  "'未检测到 USB 设备（支持 NTFS 和 exFAT）'):"
  "v.map(d=>{const fs=d.fs?(' ['+d.fs+']'):'';const free=d.free_bytes?(' · '+fmtBytes(d.free_bytes)+' 可用'):'';"
  "const cnt=(d.items&&d.items.length)?(' · '+d.items.length+' 项'):(d.game_roots.length?(' · '+d.game_roots.join(', ')):' · 就绪');return d.name+fs+free+cnt;}).join('  |  '));"
  "const wrap=E('usbWrap'),ul=E('usbList');if(!wrap||!ul)return;"
  "const allItems=[];v.forEach(d=>(d.items||[]).forEach(it=>allItems.push({vol:d,it})));"
  "if(!v.length){wrap.style.display='none';ul.innerHTML='';return;}"
  "wrap.style.display='block';"
  "const aclWarn=v.some(d=>d.win32_readable===false)?'<div style=\"color:#f3dbc4;font-size:12px;margin-bottom:8px;padding:8px 10px;border:1px solid rgba(243,219,196,.28);border-radius:8px;background:rgba(243,219,196,.06)\">此 NTFS 设备缺少 ALL APPLICATION PACKAGES 读取权限。选择<b>下载到 Xbox</b>复制游戏。若需直接运行，可在电脑上授予读取权限或使用 exFAT 设备。</div>':'';"
  "if(!allItems.length){ul.innerHTML=aclWarn+'<div style=\"color:#9e9699;font-size:12px\">已检测到 USB 设备（'+v.map(d=>esc(d.name+(d.fs?' '+d.fs:''))).join(', ')+'）。请在根目录或 Games/ 下放入游戏文件夹、ZIP 压缩包或 ISO 映像，再重新扫描。</div>';return;}"
  "ul.innerHTML=aclWarn+allItems.map(({vol,it})=>'<div class=setrow><div><b>'+esc(it.name)+'</b> <span style=\"color:#9e9699;font-size:12px\">['+esc(vol.fs||it.kind)+' · '+esc(zhOption(it.kind).toUpperCase())+(it.size_bytes?' · '+fmtBytes(it.size_bytes):'')+(it.win32_readable===false?' · 需复制':' · 可直接运行')+']</span></div>'"
  "+(it.installed_internal?'<span class=pill>已安装到 Xbox</span>':'<button class=\"btn btn-sec\" onclick=\"installFromUsb(\\''+esc(it.id)+'\\',\\''+esc(it.name)+'\\')\">'+(it.win32_readable===false?'下载到 Xbox':'复制到 Xbox')+'</button>')+'</div>').join('');"
  "}catch{E('externalStorage').textContent='无法获取外部存储状态';}}"
  "let hadDownload=false;"
  "async function refreshStatus(){try{const r=await fetch('/api/status');if(!r.ok)throw Error(r.status);const s=await r.json();"
  "E('runpill').textContent=s.running_game?('运行中：'+s.running_game):'Xbox 已连接';E('lastlaunch').textContent=s.last_launch_name?('上次启动：'+s.last_launch_name+(s.last_launch_result?' — '+s.last_launch_result:'')):'';"
  "if(s.control_code&&E('ctrlLink'))E('ctrlLink').href='/controls?pin='+encodeURIComponent(s.control_code);"
  "if(s.download_phase){const pct=s.download_total?Math.min(99,s.download_done/s.download_total*100):5;"
  "E('fill').style.width=pct+'%';setLog(s.download_phase+' · '+(s.download_done/1048576).toFixed(1)+' MB');}"
  "else if(hadDownload){E('fill').style.width=s.last_error?'0%':'100%';setLog(zhReply(s.last_error||s.last_upload)||'下载完成');refresh();}"
  "else if(s.upload_total>0&&s.upload_done<s.upload_total){E('fill').style.width=Math.min(99,(s.upload_done/s.upload_total)*100)+'%';}"
  "hadDownload=!!s.download_phase;}catch{E('runpill').textContent='Xbox 未连接';E('lastlaunch').textContent='';}}"
  "let steamLibrary=[],steamSignedIn=false,steamStoreItems=[],steamStoreQuery='',steamStoreErr='',steamSearchSeq=0,steamSearchTimer=null,steamSearching=false;"
  "async function loadSteam(){try{const st=await(await fetch('/api/steam/status')).json();"
  "if(st.qr_url){E('steamqrwrap').style.display='block';E('steamqrimg').src='/api/steam/qr.svg?t='+Date.now();}else{E('steamqrwrap').style.display='none';}"
  "steamSignedIn=st.signed_in;steamLibrary=await(await fetch('/api/steam/library')).json();"
  "E('steaminfo').textContent=st.signed_in?((st.persona||st.steamid64)+' · '+steamLibrary.length+' 款库中游戏'):(st.status||'就绪');"
  "renderSteam();"
  "}catch{E('steaminfo').textContent='无法获取 Steam 状态';}}"
  "function onSteamSearch(){clearTimeout(steamSearchTimer);const q=E('steamsearch').value.trim();"
  "if(!q){steamStoreItems=[];steamStoreQuery='';steamStoreErr='';steamSearching=false;renderSteam();return;}"
  "renderSteam();"
  "if(q.length<2&&!/^\\d+$/.test(q))return;"
  "const seq=++steamSearchSeq;steamSearching=true;steamStoreErr='';renderSteam();"
  "steamSearchTimer=setTimeout(async()=>{try{const r=await fetch('/api/steam/search?q='+encodeURIComponent(q));"
  "const d=await r.json();if(seq!==steamSearchSeq)return;"
  "steamSearching=false;steamStoreQuery=q;steamStoreItems=d.items||[];steamStoreErr=d.ok?'':(d.error||'Steam 商店搜索失败');renderSteam();"
  "}catch(e){if(seq!==steamSearchSeq)return;steamSearching=false;steamStoreQuery=q;steamStoreItems=[];steamStoreErr='Steam 商店搜索不可用：'+e.message;renderSteam();}},320);}"
  "function renderSteamRow(x,isStore){"
  "const img='<img class=steam-art src=\"https://cdn.akamai.steamstatic.com/steam/apps/'+x.appid+'/header.jpg\" loading=\"lazy\" alt=\"\" onerror=\"this.style.display=\\'none\\'\">';"
  "if(!isStore||x.owned){"
  "return '<div class=steam-row><div class=steam-main>'+img+'<div class=steam-info><div class=steam-title>'+esc(x.title)+'</div><div class=steam-meta>AppID '+x.appid+' · '+esc(x.status||x.size||(x.owned?'已拥有':''))+'</div></div></div>'"
  "+'<div class=steam-act>'+(x.installed?'<span class=pill>已安装</span>':(x.downloading||x.queued?'<button class=\"btn btn-sec\" onclick=\"cancelSteam('+x.appid+')\">'+(x.queued?'已排队':'取消 '+Math.round((x.pct||0)*100)+'%')+'</button>':'<button class=\"btn btn-sec\" onclick=\"dlSteam('+x.appid+')\">下载到 Xbox</button>'))+'</div></div>';}"
  "const meta=[ 'AppID '+x.appid, x.price||'Steam 商店', x.windows===false?'非 Windows':'Windows', x.controller?('手柄支持：'+x.controller):'' ].filter(Boolean).join(' · ');"
  "return '<div class=steam-row><div class=steam-main>'+img+'<div class=steam-info><div class=steam-title>'+esc(x.title)+'</div><div class=steam-meta>'+esc(meta)+'</div></div></div><div class=steam-act><span class=pill style=\"opacity:.75\">在 Steam 购买</span></div></div>';}"
  "function renderSteam(){const q=E('steamsearch').value.trim();const ql=q.toLowerCase();"
  "const libItems=steamLibrary.filter(x=>!ql||x.title.toLowerCase().includes(ql)||String(x.appid).includes(ql));"
  "const ownedIds=new Set(steamLibrary.map(x=>x.appid));"
  "const storeExtra=(ql&&steamStoreQuery.toLowerCase()===ql)?steamStoreItems.filter(x=>!ownedIds.has(x.appid)):[];"
  "const storeOwned=(ql&&steamStoreQuery.toLowerCase()===ql)?steamStoreItems.filter(x=>ownedIds.has(x.appid)):[];"
  "const libShownIds=new Set(libItems.map(x=>x.appid));"
  "const libMap=new Map(steamLibrary.map(x=>[x.appid,x]));"
  "const merged=libItems.concat(storeOwned.filter(x=>!libShownIds.has(x.appid)).map(x=>libMap.get(x.appid)||x));"
  "let html=merged.map(x=>renderSteamRow(x,false)).join('');"
  "if(storeExtra.length){html+='<div style=\"margin:10px 0 4px;font-size:12px;color:#f3dbc4\">Steam 商店（未入库，可在 Steam 购买）</div>'+storeExtra.map(x=>renderSteamRow(x,true)).join('');}"
  "if(ql&&steamSearching){html+='<div style=\"margin-top:8px;font-size:12px;color:#9e9699\">正在搜索 Steam 商店…</div>';}"
  "if(ql&&steamStoreErr){html+='<div style=\"margin-top:8px;font-size:12px;color:#f3dbc4\">'+esc(steamStoreErr)+'</div>';}"
  "E('steamlist').innerHTML=html||(steamSignedIn?(ql?'库和商店中没有匹配的游戏。':'尚未载入 Steam 游戏。'):(ql?'Steam 商店中没有匹配项。':'扫码登录 Steam 查看游戏库，或在上方搜索 Steam 商店。'));"
  "}"
  "async function startSteamQr(){await fetch('/api/steam/qr',{method:'POST'});setTimeout(loadSteam,1200);}"
  "async function refreshSteam(){await fetch('/api/steam/refresh',{method:'POST'});setTimeout(loadSteam,1200);}"
  "async function steamSignOut(){await fetch('/api/steam/signout',{method:'POST'});loadSteam();}"
  "async function steamJob(id,action){try{const r=await fetch('/api/steam/'+action+'/'+id,{method:'POST'});setLog(zhReply(await r.text()));loadSteam();}catch(e){setLog(e.message);}}"
  "function dlSteam(id){steamJob(id,'download');}"
  "function cancelSteam(id){steamJob(id,'cancel');}"
  "async function loadLogs(){try{E('logs').textContent=await(await fetch('/api/logs')).text();}catch{}}"
  "const SET_DEFS=["
  "['default_input','默认输入模式','choice',['auto','controller','kbm','pad2kbm']],"
  "['mouse_speed','手柄指针速度 (1–100)','int',null],"
  "['wheel_speed','手柄滚动速度 (1–100)','int',null],"
  "['pad_vibration','游戏内手柄振动','bool',null],"
  "['os_major','向游戏报告的系统主版本号','int',null],"
  "['os_minor','系统次版本号','int',null],"
  "['os_build','系统版本号（19045 为 Win10 22H2，22000 以上为 Win11）','int',null],"
  "['win11_personality','模拟 Windows 11','bool',null],"
  "['write_watch','垃圾回收写入跟踪 (GetWriteWatch)','bool',null],"
  "['steam_auth','扫码关联自己的 Steam 账户','bool',null],"
  "['show_qr','在电视上显示二维码和局域网地址','bool',null],"
  "['show_fps','显示帧率','bool',null],"
  "['show_sysinfo','显示系统信息','bool',null],"
  "['quick_menu_enabled','启用游戏内快捷菜单','bool',null],"
  "['fsb_decode','在主机上解码 FSB 音频','bool',null],"
  "['crash_report','匿名崩溃与启动报告','bool',null],"
  "['dev_drive_games','优先将新游戏安装到内部开发者驱动器（重启生效）','bool',null],"
  "['vsync','垂直同步','bool',null],"
  "['frame_rate_cap','帧率上限（0 关闭，可选 30、60、120）','int',null],"
  "['resolution_scale','分辨率比例 % (50–200)','int',null],"
  "['tfx_upscale','TFX 放大（FSR 1 / 整数缩放 / RCAS）','bool',null],"
  "['tfx_frame_gen','TFX 帧生成','choice',['off','auto','on']],"
  "['tfx_mode','TFX 放大模式','choice',['auto','fsr1','integer','rcas']],"
  "['tfx_internal_width','TFX 内部宽度（0 原生，1280 对应 720p）','int',null],"
  "['tfx_internal_height','TFX 内部高度（0 原生，720 对应 720p）','int',null],"
  "['tfx_sharpness','TFX RCAS 锐化强度 (0–100)','int',null],"
  "['record_enabled','向电脑串流音视频','bool',null],"
  "['record_audio','串流音频 (AAC)','bool',null],"
  "['record_bitrate_bps','串流码率 bps (1000000–50000000)','int',null],"
  "['record_width','串流宽度（0 原生）','int',null],"
  "['record_height','串流高度（0 原生）','int',null],"
  "['record_fps','串流帧率（0 跟随游戏，15–60）','int',null],"
  "['memory_budget_mb','游戏内存预算','readonly',null],"
  "['input_deadzone','手柄死区 % (0–50)','int',null],"
  "['pad_remap','按键映射（例如 a=b,b=a,lb=none）','text',null],"
  "['pad_swap_sticks','游戏内交换左右摇杆','bool',null],"
  "['pad_swap_triggers','游戏内交换扳机','bool',null],"
  "['pad_invert_lx','反转左摇杆 X 轴','bool',null],"
  "['pad_invert_ly','反转左摇杆 Y 轴','bool',null],"
  "['pad_invert_rx','反转右摇杆 X 轴','bool',null],"
  "['pad_invert_ry','反转右摇杆 Y 轴','bool',null],"
  "['pad_trigger_threshold','扳机阈值（0 关闭，1–254）','int',null],"
  "['pad_deadzone','摇杆原始死区 %（0 关闭，0–50）','int',null],"
  "['pad_sensitivity','摇杆灵敏度 % (10–200)','int',null],"
  "['audio_buffer_ms','音频缓冲（10–50 毫秒）','int',null],"
  "['shader_cache','着色器编译缓存','bool',null],"
  "['texture_quality','纹理质量（0 低，3 极高）','int',null],"
  "['theme_preset','颜色主题','choice',['Champagne','Azure','Crimson','Emerald','Ultraviolet','Sunset','Sakura','Ghost','Graphite','Christmas','Halloween','Midnight','Northern Lights']],"
  "['bg_style','背景','choice',['Waves','Gradient','Solid','Aurora','Starfield','Particles','Plasma','Neon Grid','Custom wallpaper']],"
  "['bg_brightness','背景亮度 (50–100)','int',null],"
  "['title_background','游戏背景图','choice',['Off','Banner','Full screen']],"
  "['bg_motion','背景动画','bool',null],"
  "['network_games_root','网络游戏文件夹','text',null],"
  "['clock_24h','24 小时制','bool',null],"
  "['idle_seconds','闲置画廊等待时间（5–120 秒）','int',null],"
  "['menu_volume','菜单音量 (0–100)','int',null],"
  "['log_lines','主界面日志行数 (4–40)','int',null]];"
  "async function loadSettings(){"
  "let s;try{s=await(await fetch('/api/settings')).json();}catch{E('setwrap').innerHTML='<span style=\"color:#a66\">设置不可用</span>';return;}"
  "E('setwrap').innerHTML=SET_DEFS.map(d=>{const [k,lab,ty,chs]=d;const v=s[k];"
  "if(ty==='readonly'){const n=Number(s.effective_memory_budget_mb!=null?s.effective_memory_budget_mb:Math.min(Number(v)>0?Number(v):5120,5120));const src=Number(v)>0&&Number(v)<5120&&n===Number(v)?'来自设置':'由 Xbox 限定';let grouped=String(n);const parts=[];while(grouped.length>3){parts.unshift(grouped.slice(-3));grouped=grouped.slice(0,-3);}parts.unshift(grouped);return '<div class=setrow><label>'+lab+'</label><span>'+esc(parts.join(','))+' MB ('+src+')</span></div>';}"
  "if(ty==='bool')return '<div class=setrow><label>'+lab+'</label><select id=set_'+k+'>'"
  "+'<option value=\"1\"'+(v?' selected':'')+'>开启</option><option value=\"0\"'+(!v?' selected':'')+'>关闭</option></select></div>';"
  "if(ty==='choice'){const idx=(typeof v==='number'||(typeof v==='string'&&/^[0-9]+$/.test(v)))?Number(v):-1;return '<div class=setrow><label>'+lab+'</label><select id=set_'+k+'>'"
  "+chs.map((c,i)=>'<option value=\"'+c+'\"'+((idx>=0?i===idx:c===v)?' selected':'')+'>'+zhOption(c)+'</option>').join('')+'</select></div>';}"
  "return '<div class=setrow><label for=set_'+k+'>'+lab+'</label><input id=set_'+k+' type='+(ty==='int'?'number':'text')+' value=\"'+esc(String(v==null?'':v))+'\"></div>';}).join('');}"
  "async function uploadWallpaper(input){const file=input.files[0];if(!file)return;"
  "let message='请在背景中选择自定义壁纸以使用此图片。';"
  "try{const r=await fetch('/api/wallpaper',{method:'PUT',body:file});if(!r.ok)message=zhReply(await r.text());}"
  "catch(e){message=e.message;}E('setstat').textContent=message;input.value='';}"
  "async function saveSettings(){const p={};SET_DEFS.forEach(d=>{const k=d[0],ty=d[2];const el=E('set_'+k);if(!el||ty==='readonly')return;"
  "if(ty==='bool')p[k]=el.value==='1';else if(ty==='int'){if(el.value!=='')p[k]=Number(el.value);}else p[k]=el.value;});"
  "try{const r=await fetch('/api/settings',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(p)});"
  "E('setstat').textContent=r.ok?'已保存。启动设置将在下次启动游戏时生效。':'保存失败（HTTP '+r.status+')';if(r.ok)loadSettings();"
  "}catch(e){E('setstat').textContent='保存失败：'+e.message;}}"
  "E('connurl').textContent=location.href.split('?')[0];"
  "loadSettings();refresh();refreshStorage();setInterval(()=>{if(!uploadBusy)refreshStorage();},7000);refreshStatus();loadSteam();loadLogs();setInterval(()=>{if(!uploadBusy)refreshStatus();},2000);setInterval(()=>{if(!uploadBusy)loadSteam();},4000);setInterval(()=>{if(!uploadBusy)loadLogs();},5000);</script></body></html>";

#endif
