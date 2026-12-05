#pragma once


static const char SETUP_PAGE[] =
    "<!doctype html><html lang='uk'><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Wi-Fi Setup</title>"
    "<style>body{font:18px sans-serif;max-width:420px;margin:40px auto;padding:16px}"
    "input,button{display:block;width:100%;box-sizing:border-box;padding:12px;"
    "margin:8px 0 20px;font:inherit}button{cursor:pointer}</style>"
    "<h1>Wi-Fi Setup</h1><form id='form'>"
    "<label for='ssid'>SSID</label><input id='ssid' required maxlength='32'>"
    "<label for='pass'>Password</label><input id='pass' type='password' maxlength='63'>"
    "<button type='submit'>Save &amp; restart</button></form><p id='status'></p>"
    "<script>document.getElementById('form').onsubmit=async(e)=>{"
    "e.preventDefault();const s=document.getElementById('status');"
    "try{const r=await fetch('/save',{method:'POST',headers:{'Content-Type':'text/plain'},"
    "body:document.getElementById('ssid').value+'\\n'+document.getElementById('pass').value});"
    "s.textContent=await r.text();}catch(e){s.textContent='Connection lost; reconnect to ESP32.';}};</script>"
    "</html>";