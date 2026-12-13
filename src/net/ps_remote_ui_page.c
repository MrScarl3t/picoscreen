/*
 * Purpose: Self-contained HTML/JS remote-control page for the PicoScreen HTTP bridge.
 * Ownership: Returns a static string owned by this module.
 * Threading: Read-only after startup.
 * Lifetime: Process lifetime.
 * Related: net/ps_remote_ui.h, net/ps_remote_ui.c
 */
#include "net/ps_remote_ui.h"

#include <string.h>

/* Mobile-first, no external fonts/scripts, >=48 px touch targets, safe-area aware. */
static const char k_head[] =
    "<!doctype html><html lang=en><head><meta charset=utf-8>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1,viewport-fit=cover\">"
    "<meta name=theme-color content=\"#101014\"><title>PicoScreen</title><style>"
    ":root{--bg:#101014;--card:#1c1b1f;--fg:#e6e1e5;--muted:#a8a2b0;--accent:#cfbcff;"
    "--track:#332d41;--ok:#7ad4a0;--bad:#ffb4ab}"
    "*{box-sizing:border-box}"
    "html,body{margin:0;background:var(--bg);color:var(--fg);"
    "font-family:system-ui,-apple-system,Roboto,Helvetica,Arial,sans-serif}"
    "body{max-width:520px;margin:0 auto;padding:calc(16px + env(safe-area-inset-top)) "
    "calc(16px + env(safe-area-inset-right)) calc(16px + env(safe-area-inset-bottom)) "
    "calc(16px + env(safe-area-inset-left))}"
    "header{display:flex;justify-content:space-between;align-items:center;margin-bottom:14px}"
    "h1{font-size:1.2rem;font-weight:600;margin:0}"
    "#link{font-size:.85rem;color:var(--muted)}"
    ".card{background:var(--card);border-radius:20px;padding:16px;margin-bottom:12px}"
    "#fname{color:var(--muted);font-size:.9rem;word-break:break-all}"
    "#state{font-size:1.5rem;font-weight:600;margin:4px 0 12px;text-transform:capitalize}"
    ".bar{height:12px;border-radius:999px;background:var(--track);overflow:hidden}"
    ".bar i{display:block;height:100%;width:0;background:var(--accent);"
    "transition:width .4s ease}"
    "#pmeta{color:var(--muted);font-size:.85rem;margin-top:8px}"
    ".grid{display:grid;grid-template-columns:1fr 1fr;gap:10px}"
    ".temp{background:#26232a;border-radius:14px;padding:10px 12px;font-size:1.05rem;"
    "font-weight:600}"
    ".temp span{display:block;color:var(--muted);font-size:.75rem;font-weight:500;"
    "margin-bottom:2px;text-transform:uppercase;letter-spacing:.06em}"
    ".row{display:flex;gap:10px}.row+.row{margin-top:10px}"
    "button{flex:1;min-height:56px;border:0;border-radius:18px;background:var(--track);"
    "color:var(--fg);font-size:1rem;font-weight:600;padding:0 14px;"
    "touch-action:manipulation;cursor:pointer}"
    "button:active{transform:scale(.98)}button:disabled{opacity:.5}"
    "button.primary{background:var(--accent);color:#1c1b1f}"
    "button.danger{background:#93000a;color:#ffdad6}"
    "#toast{min-height:20px;color:var(--muted);font-size:.85rem;text-align:center;"
    "margin-top:4px}"
    "</style></head><body>";

static const char k_tail[] =
    "<header><h1>PicoScreen</h1><span id=link>connecting</span></header>"
    "<section class=card><div id=fname>No active print</div>"
    "<div id=state>-</div><div class=bar><i id=pbar></i></div>"
    "<div id=pmeta>-</div></section>"
    "<section class=\"card grid\">"
    "<div class=temp><span>Nozzle</span><b id=noz>-</b></div>"
    "<div class=temp><span>Bed</span><b id=bed>-</b></div>"
    "<div class=temp><span>Host</span><b id=host>-</b></div>"
    "<div class=temp><span>MCU</span><b id=mcu>-</b></div></section>"
    "<section class=card>"
    "<div class=row><button class=primary onclick=\"send('pause')\">Pause</button>"
    "<button onclick=\"send('resume')\">Resume</button></div>"
    "<div class=row><button onclick=\"send('cancel',1)\">Cancel</button>"
    "<button id=light onclick=\"toggleLight()\">Light</button></div>"
    "<div class=row><button class=danger onclick=\"send('emergency_stop',1)\">"
    "Emergency stop</button></div></section>"
    "<div id=toast></div><script>"
    "var light=false,busy=false,toastTimer=0;"
    "function el(id){return document.getElementById(id)}"
    "function fmt(v){return (typeof v!=='number'||!isFinite(v))?'-':v.toFixed(0)+"
    "String.fromCharCode(176)+'C'}"
    "function dur(s){s=Math.max(0,s|0);if(s>=3600){return ((s/3600)|0)+'h '+"
    "(((s%3600)/60)|0)+'m'}if(s>=60){return ((s/60)|0)+'m'}return s+'s'}"
    "function toast(t){var e=el('toast');e.textContent=t;clearTimeout(toastTimer);"
    "toastTimer=setTimeout(function(){e.textContent=''},2600)}"
    "function refresh(){fetch('/api/state',{cache:'no-store'}).then(function(r){"
    "if(!r.ok)throw 0;return r.json()}).then(function(s){"
    "el('link').textContent='live';el('link').style.color='var(--ok)';"
    "el('state').textContent=s.state||'-';"
    "el('fname').textContent=s.filename||'No active print';"
    "var p=Math.max(0,Math.min(100,Math.round((s.progress||0)*100)));"
    "el('pbar').style.width=p+'%';"
    "el('pmeta').textContent=p+'% - '+dur(s.elapsed)+' elapsed - '+dur(s.remaining)+' left';"
    "el('noz').textContent=fmt(s.nozzle_actual)+' / '+fmt(s.nozzle_target);"
    "el('bed').textContent=fmt(s.bed_actual)+' / '+fmt(s.bed_target);"
    "el('host').textContent=s.host_valid?fmt(s.host_temp):'-';"
    "el('mcu').textContent=s.mcu_valid?fmt(s.mcu_temp):'-';"
    "light=!!s.light_on;el('light').textContent=light?'Light off':'Light on';"
    "}).catch(function(){el('link').textContent='offline';"
    "el('link').style.color='var(--bad)'})}"
    "function toggleLight(){send(light?'light_off':'light_on')}"
    "function send(c,danger){if(busy)return;"
    "if(danger&&!confirm(c.replace(/_/g,' ')+'?\\nThis action cannot be undone.'))return;"
    "busy=true;fetch('/api/cmd',{method:'POST',"
    "headers:{'Content-Type':'application/json'},"
    "body:JSON.stringify({cmd:c})}).then(function(r){"
    "toast(r.ok?'Command sent':'Rejected ('+r.status+')');"
    "setTimeout(refresh,350)}).catch(function(){toast('Network error')})"
    ".then(function(){busy=false})}"
    "refresh();setInterval(refresh,1000);"
    "</script></body></html>";

const char *ps_remote_ui_page(void) {
    static char page[8192];
    if (page[0] == '\0') {
        strcpy(page, k_head);
        strcat(page, k_tail);
    }
    return page;
}
