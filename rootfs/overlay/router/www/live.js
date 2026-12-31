/* SPDX-License-Identifier: MIT — live data and bounded settings forms. */
(function(){
"use strict";
var dash="—", page=location.pathname.split("/").pop(), previous=null, pending=false;
function one(s,r){return (r||document).querySelector(s);}
function all(s,r){return Array.prototype.slice.call((r||document).querySelectorAll(s));}
function val(v){return v===null||v===undefined||v===""?dash:String(v);}
function present(v){return typeof v==="number"&&isFinite(v)&&v>=0;}
function str(v){return typeof v==="string"?v:"";}
function arr(v){return Array.isArray(v)?v:[];}
function text(el,v){if(el){var value=val(v);if(el.textContent!==value)el.textContent=value;}}
function id(n,v){text(document.getElementById(n),v);}
function note(n,v){var e=document.getElementById(n);if(e)e.textContent=v||"";}
function req(name,done){
 var x=new XMLHttpRequest(),called=false;
 function finish(v){if(!called){called=true;done(v);}}
 try{x.open("GET","/cgi-bin/"+name+".cgi",true);x.timeout=9000;
 x.onreadystatechange=function(){if(x.readyState!==4)return;
 if(x.status===401){window.top.location.replace("/");return;}
 var o=null;try{o=JSON.parse(x.responseText);}catch(ignore){}
 finish(x.status===200&&o&&o.schema===1?o:null);};
 x.onerror=x.ontimeout=function(){finish(null);};x.send(null);}catch(e){finish(null);}
}
function radio(name,v){all('input[name="'+name+'"]').forEach(function(e){e.checked=e.defaultChecked=typeof v==="string"&&e.value===v;});}
function prefix(ip){return str(ip).split(".").slice(0,3).join(".")+".";}
function number4(ip){return str(ip).split(".").reduce(function(v,n){return v*256+Number(n);},0);}
function dotted(ip){
 var a=str(ip).split(".");
 return a.length===4&&a.every(function(x){return /^(0|[1-9][0-9]{0,2})$/.test(x)&&Number(x)<=255;});
}
function fields4(k){
 var a=[];
 for(var i=1;i<=4;i++)a.push(one("input[name="+k+i+"]").value.trim());
 return a.join(".");
}
function clientAddress(gw,mask,ip){
 if(!dotted(ip)||!dotted(gw)||!dotted(mask))return false;
 var n=number4(ip),a=number4(gw),m=number4(mask),h=(~m)>>>0;
 return n!==a&&((a^n)&m)===0&&(n&h)!==0&&(n&h)!==h;
}
function lanFields(s,editable){
 var group=["sysLANIPAddr","sysLANSubnetMask"];
 window.wndrLAN=editable?s:null;
 group.forEach(function(k,index){
  octets(k,editable?(index?s.lan_mask:s.lan_ip):null);
  for(var i=1;i<=4;i++){
   var e=one("input[name="+k+i+"]");
   if(!e)continue;
   e.disabled=!editable;
  }
 });
}
window.wndrPlan=function(p){
 var c=window.wndrLAN;
 p.ip=fields4("sysLANIPAddr");p.netmask=fields4("sysLANSubnetMask");
 p.first=fields4("sysPoolStartingAddr");p.last=fields4("sysPoolFinishAddr");
 if(!c||![p.ip,p.netmask,p.first,p.last].every(dotted))return "Enter four numbers from 0 to 255 for each LAN field.";
 var a=number4(p.ip),m=number4(p.netmask),h=(~m)>>>0,lo=(a&m)>>>0,hi=lo+h;
 if(h<3||h>16777215||(h&(h+1)))return "Use a continuous subnet mask with at least two usable addresses.";
 if(!((lo>=0x0a000000&&hi<=0x0affffff)||(lo>=0xac100000&&hi<=0xac1fffff)||(lo>=0xc0a80000&&hi<=0xc0a8ffff)))
  return "Keep the whole network within 10.0.0.0/8, 172.16.0.0/12 or 192.168.0.0/16.";
 if(a===lo||a===hi)return "Use a host address for the router.";
 if(c.isp&&!((a^number4(c.isp.gateway))&m&number4(c.isp.netmask)))return "Choose a LAN that does not overlap the virtual ISP.";
 var start=number4(p.first),end=number4(p.last);
 if(!clientAddress(p.ip,p.netmask,p.first)||!clientAddress(p.ip,p.netmask,p.last)||
    start>end||(a>=start&&a<=end))
  return "Set both ends of the pool in order within this subnet. Exclude the router, network and broadcast addresses.";
 return "";
};
function config(s){
 if(page==="FW_log.htm"){
  var mask=s&&s.log_filter,known=present(mask)&&Math.floor(mask)===mask&&mask<=4294967295;
  [1,2,3,4,5,6,8].forEach(function(n){var e=one('input[name="log_cat_'+n+'"]');if(e){e.disabled=!known;e.indeterminate=!known;e.checked=e.defaultChecked=known&&!!(mask&(1<<(n-1)));}});
  var apply=one("button[name=action_apply]");if(apply)apply.disabled=!known;
  note("log-filter-note",known?"":"Filter unavailable.");
 }else if(page==="BAS_ether.htm"){
  radio("WANAssign",s&&s.wan_proto);
  radio("DNSAssign",s&&s.wan_dns_sel);
  radio("MACAssign",s&&s.wan_hwaddr_sel);
  note("wan-config-note",s&&s.wan_proto&&typeof s.wan_dns_sel==="string"&&typeof s.wan_hwaddr_sel==="string"?"":"Some settings unavailable.");
  internetConfig=s;setupDNS();
  // The indicator needs only the validated WAN mode. The attribute also covers a late child.
  var child=one("#topframe");
  if(child){
   child.setAttribute("data-wired-mode",s&&(s.wan_proto==="dhcp"||s.wan_proto==="static")?s.wan_proto:"");
   try{child.contentWindow.dispatchEvent(new child.contentWindow.Event("wired-mode"));}catch(ignore){}
  }
 }else if(page==="BAS_basictop1.htm"){
  var v=s&&s.wan_proto;
  radio("loginreq",v==="dhcp"||v==="static"?"dhcp":null);
  note("login-source",v==="dhcp"||v==="static"?"":"(Unknown)");
 }else if(page==="LAN_lan.htm"){
  all("select").forEach(function(q){q.selectedIndex=-1;});
  var c=one('input[name=dhcp_server]'),known=s&&typeof s.lan_dhcp_configured==="boolean";
  var p=s&&s.lan_pool,editable=known&&p&&typeof p.enabled==="boolean"&&p.enabled===s.lan_dhcp_configured&&
      clientAddress(s.lan_ip,s.lan_mask,s.lan_start)&&clientAddress(s.lan_ip,s.lan_mask,s.lan_end)&&
      number4(s.lan_start)<=number4(s.lan_end);
  lanFields(s,editable);
  if(c){c.indeterminate=!known;c.checked=c.defaultChecked=known&&s.lan_dhcp_configured;c.disabled=!editable;}
  octets("sysPoolStartingAddr",editable?s.lan_start:null);
  octets("sysPoolFinishAddr",editable?s.lan_end:null);
  ["sysPoolStartingAddr","sysPoolFinishAddr"].forEach(function(k){
   for(var i=1;i<=4;i++)one("input[name="+k+i+"]").disabled=!editable;
  });
  var device=one('input[name=device_name]');
  if(device&&s&&s.managed){
   field("device_name",s.device_name);device.disabled=!editable;
   note("lan-limits","Choose a private LAN. Address or mask changes restart the router. Enter both full DHCP addresses for the chosen subnet. Reservations may be outside the pool. Larger networks support up to 1,024 active leases. RIP is unavailable.");
  }
  var apply=one("button[name=action]");if(apply)apply.disabled=!editable;
  note("lan-config-note",known?(editable?"":"(Pool unavailable)"):"Configuration unavailable.");
 }
}
function field(name,v){all('input[name="'+name+'"]').forEach(function(e){e.value=e.defaultValue=str(v);if(!v)e.placeholder="";});}
function octets(prefix,v){
 var a=str(v).split(".");
 if(a.length!==4||!a.every(function(x){return /^\d{1,3}$/.test(x)&&Number(x)<=255;}))a=[];
 for(var i=1;i<=4;i++)field(prefix+i,a[i-1]||"");
}
function tableRows(t){return t?Array.prototype.slice.call(t.rows):[];}
function readoutCell(el,v){
 if(!el)return;
 var value=val(v),span=el.querySelector?el.querySelector(".ttext"):null;
 text(span||el,value);
 if(el.title!==value)el.title=value;
}
function tableValue(t,label,v){tableRows(t).forEach(function(r){if(r.cells.length===2&&r.cells[0].textContent.trim().toLowerCase()===label.toLowerCase()){if(page==="RST_st_dhcp.htm")readoutCell(r.cells[1],v);else text(r.cells[1],v);}});}
function interfaces(s){var p={};arr(s&&s.interfaces).forEach(function(i){p[i.name]=i;});return p;}
function wan(s){return s&&s.wan||{};}
function lease(s){var w=wan(s),now=s&&s.uptime_seconds;return !!(interfaces(s).eth1||{}).ipv4&&present(now)&&present(w.wan_connection_start_uptime_s)&&present(w.lease_expiry_uptime_s)&&w.wan_connection_start_uptime_s<=now&&now<w.lease_expiry_uptime_s;}
function dns(s){return wan(s).dns_error?[]:arr(wan(s).dns);}
function clientList(s){return arr(s&&s.clients).filter(function(c){return c.evidence==="fdb_and_arp"||c.evidence==="fdb_only"||c.evidence==="arp_only";});}
function clientInfo(c,reservations){
 var ips=[],names=[],leases=[];function add(a,v){if(v&&a.indexOf(v)===-1)a.push(v);}
 arr(c.arp_ipv4).forEach(function(v){add(ips,v);});
 var arp=ips.slice();
 arr(c.leases).forEach(function(l){if(!arp.length||arp.indexOf(l.ipv4)>=0){add(ips,l.ipv4);add(names,l.hostname);if(l.lease_label)add(leases,l.ipv4+" lease remaining "+l.lease_label);}});
 if(!names.length)arr(reservations).forEach(function(r){if(r.mac===c.mac)add(names,r.name);});
 return {ips:ips.join(", "),names:names.join(", "),evidence:({"fdb_and_arp":"Bridge and ARP cache","fdb_only":"Bridge cache","arp_only":"ARP cache"}[c.evidence]||"Lease record only")+(leases.length?"\n"+leases.join("\n"):"")};
}
function clientNote(s){return clientProblem(s)||"Bridge/ARP device list.";}
function clientProblem(s){if(!s||!Array.isArray(s.clients)||!s.client_sources)return "Device list unavailable.";var e=s.client_sources;return e.fdb_error||e.arp_error||e.leases_error?"Device list incomplete.":"";}
function bodyRows(t,rows,empty,cols){
 if(!t)return;
 while(t.rows.length>1)t.deleteRow(1);
 if(!rows.length)rows=[[empty]];
 rows.forEach(function(a){var r=t.insertRow(-1);a.forEach(function(v){var c=r.insertCell(-1);text(c,v);if(a.length===1)c.colSpan=cols;});});
}
function status(s){
 var d=one("#Internet-status"),p=one("#Internet_bottom"),warn=one("#Internet_head"),label="UNKNOWN",why="No fresh IPv4 reachability sample.",tone="warning";
 if(s&&s.interface==="eth1"){
  if(s.state==="down"){label="NOT CONNECTED";tone="down";why=({interface_missing:"WAN interface absent.",admin_down:"WAN interface administratively down.",no_carrier:"WAN interface reports no carrier.",no_ipv4:"WAN IPv4 address missing.",no_default_route:"Usable WAN IPv4 default route missing."})[s.reason]||"WAN link, IPv4 address or usable default route missing.";}
  if(s.state==="reachable"&&present(s.age_ms)&&s.age_ms<=75000&&["1.1.1.1","8.8.8.8"].indexOf(s.target)>=0){label="GOOD";why="IPv4 reply from "+s.target+".";tone="normal";}
  if(s.state==="unverified"&&present(s.age_ms)&&s.age_ms<=75000){label="UNVERIFIED";why="No IPv4 probe reply. ICMP may be blocked.";}
 }
 if(d){text(d,label);d.title=why;}
 if(p){p.title=why;["normal","warning","down"].forEach(function(t){p.classList.toggle("wndr-tile-"+t,t===tone);});}
 if(warn)warn.style.display=tone==="warning"?"":"none";
 id("wan-result",label+" — "+why);
 var result=one("#wan-result");if(result)result.className="wndr-wan-"+tone;
}
// A hidden router pane can still belong to a visible browser document.
var home=page==="DashBoard.htm", pane=null;
if((home||page==="ADV_home2.htm")&&window.MutationObserver){
 for(var node=window.frameElement;node;node=node.parentElement){
  if(node.classList&&node.classList.contains("pane")){pane=node;break;}
 }
}
function inView(){return !document.hidden&&!(pane&&pane.hidden);}
var needWan=false,needState=false,needServices=false,lastPhase=null;
// One timer per Home page. Start the gap after the reply, even on failure.
// A hidden page remembers only that a read is due.
function refreshServices(){
 if(!inView()){needServices=true;return;}
 needServices=false;
 req("services",function(s){
  var delay=15000;
  if(!s||s.tor_error)delay=10000;
  else if(s.tor_state==="starting"||s.tor_state==="stopping")delay=5000;
  else if(s.tor_state==="connecting"){
   var unchanged=lastPhase&&s.tor_pid===lastPhase.tor_pid&&s.bootstrap===lastPhase.bootstrap;
   delay=unchanged?10000:5000;
  }
  service(s);
  window.setTimeout(refreshServices,delay);
 });
}
function onReturn(){
 if(!inView())return;
 // Coalesce missed ticks. Keep at most one outstanding read per endpoint.
 if(needWan){needWan=false;refreshWan();}
 if(needState){needState=false;refresh();}
 if(needServices)refreshServices();
}
function requestWan(){needWan=true;onReturn();}
function requestState(){needState=true;onReturn();}
var wanPending=false,fastReads=0,wanTimer=null;
function refreshWan(){
 if(wanPending)return;
 if(wanTimer!==null){window.clearTimeout(wanTimer);wanTimer=null;}
 wanPending=true;
 req("wan-status",function(s){
  wanPending=false;status(s);
  // Only re-read the local cache during acquisition. Never issue probes from a CGI.
  if(s&&s.interface==="eth1"&&s.state==="unknown"){
   if(fastReads<5){
    fastReads++;
    wanTimer=window.setTimeout(function(){wanTimer=null;if(home)requestWan();else if(!document.hidden)refreshWan();},800);
   }
  }else if(s)fastReads=0;
 });
}
function service(s){
 var error=!s?"Service request failed":str(s.tor_error);
 var msg="Tor read failed",tone="";
 if(!error&&s.scan_incomplete===false&&s.listener_ok===true){
  var local=s.tor===true&&s.privoxy===true&&s.listener_mask===7;
  switch(s.tor_state){
   case "ready":
    if(local&&s.bootstrap===100&&s.tor_circuit===1){msg="Tor circuit ready";tone=" wndr-tor-running";}
    break;
   case "connecting":
    if(local&&Number.isInteger(s.bootstrap)&&s.bootstrap>=0&&s.bootstrap<100)msg="Tor connecting "+s.bootstrap+"%";
    break;
   case "stopped":
    if(s.tor===false&&s.privoxy===false&&s.listener_mask===0){msg="Tor services stopped";tone=" wndr-tor-stopped";}
    break;
   case "starting":msg="Tor starting";break;
   case "stopping":msg="Tor stopping";break;
   case "disconnected":msg="Tor disconnected";break;
   case "failed":msg="Tor startup failed";break;
   case "conflict":msg="Tor service conflict";break;
   case "partial":msg="Tor incomplete";break;
  }
 }
 if(error==="Control timeout")msg="Tor reply delayed";
 var panel=one("#tor-bootstrap");
 if(s&&(!s.tor||!lastPhase||lastPhase.tor_pid!==s.tor_pid))lastPhase=null;
 if(!error)lastPhase=Number.isInteger(s.bootstrap)&&s.bootstrap>=0&&s.bootstrap<=100?s:null;
 // A previous report can explain a delay, but only a fresh reply earns green.
 panel.hidden=!!tone;
 if(!panel.hidden){
  var sample=error?lastPhase:s,progress=sample&&sample.bootstrap;
  var known=Number.isInteger(progress)&&progress>=0&&progress<=100;
  var title=error&&known?"Last Tor report":known?"Tor bootstrap":"Tor status";
  id("tor-heading",title+(known?" · "+progress+"%":""));
  id("tor-phase",known&&(progress<100||error)&&sample.tor_summary||error||msg);
  var meter=one("#tor-meter");
  meter.hidden=!known;
  if(known)meter.value=progress;
  var fields=[];
  if(sample&&sample.tor_tag)fields.push("TAG="+sample.tor_tag);
  if(sample&&Number.isInteger(sample.tor_circuit))fields.push("CIRCUIT="+sample.tor_circuit);
  note("tor-fields",fields.join("  "));
  var warning=sample&&sample.tor_reason?"REASON="+sample.tor_reason:"";
  if(warning&&Number.isInteger(sample.tor_count))warning+="  COUNT="+sample.tor_count;
  if(known&&error)warning=error+(warning?" · "+warning:"");
  note("tor-diagnostic",warning);
 }
 var e=document.getElementById("tor-observation");
 if(e){
  text(e,msg);e.className="wndr-tor-observation"+tone;
  e.title=error||msg;
 }
 if(one("#Tor-buttons"))one("#Tor-buttons").title=msg;
}
function adv(s){
 var p=interfaces(s),a=all(".wndr-info-table"),l=p.br0||{},w=p.eth1||{};
 tableValue(a[0],"MAC Address",l.mac);tableValue(a[0],"IP Address",l.ipv4);
 tableValue(a[0],"DHCP",s&&s.dhcp_config&&!s.dhcp_config.error?"Pool configured":dash);
 tableValue(a[1],"MAC Address",w.mac);tableValue(a[1],"IP Address",w.ipv4);tableValue(a[1],"Connection",lease(s)?"DHCP":dash);tableValue(a[1],"Subnet Mask",w.netmask);tableValue(a[1],"DNS Server",dns(s).join(", "));
 req("dhcp",function(d){
  if(d&&d.managed)tableValue(a[1],"Connection",d.wan_proto==="static"?"Static IP":d.wan_proto==="dhcp"?"DHCP":dash);
 });
 req("services",function(v){if(v&&v.lan_dhcp===true)tableValue(a[0],"DHCP","On");else if(v&&!v.scan_incomplete&&v.lan_dhcp===false)tableValue(a[0],"DHCP","Stopped");});
}
var internetConfig=null,internetState=null;
function setupDNS(){
 var apply=one("button[name=apply]"),radios=all('input[name="DNSAssign"]'),s=internetState,c=internetConfig;
 if(!apply||!s||!c||radios.length!==2)return;
 var w=interfaces(s).eth1||{},active=dns(s).slice(0,2);
 if(c.managed){
  if(c.dns_editable&&["dhcp","static"].indexOf(c.wan_proto)>=0)setupInternet(c,w,apply,radios,address);
  else note("wan-config-note","Cannot verify the active network settings. Refresh Internet Setup.");
  return;
 }
 if(!c.dns_editable||c.wan_proto!=="dhcp"||!w.ipv4||!active.length||["0","1"].indexOf(c.wan_dns_sel)<0){
  note("wan-config-note","Use Connection Status to renew the DHCP lease. DNS settings are read-only.");
  return;
 }
 note("wan-config-note","The WAN uses DHCP and the router’s MAC address. DNS changes also apply to LAN DHCP clients.");
 function item(prefix,n){return one('input[name="'+prefix+n+'"]');}
 function fields(busy){
  apply.disabled=busy;
  radios.forEach(function(el){el.disabled=busy;});
  ["DAddr","PDAddr"].forEach(function(prefix){
   for(var i=1;i<=4;i++)item(prefix,i).disabled=busy||!radios[1].checked;
  });
 }
 function address(prefix,optional,isMask){
  var a=[];
  for(var i=1;i<=4;i++)a.push(item(prefix,i).value.trim());
  if(optional&&a.join("")==="")return "";
  if(!a.every(function(x){return /^(0|[1-9]\d{0,2})$/.test(x)&&Number(x)<=255;})||(!isMask&&(Number(a[0])===0||Number(a[0])===127||Number(a[0])>=224)))return null;
  return a.join(".");
 }
 radios.forEach(function(el){el.addEventListener("change",function(){fields(false);});});
 one("button[name=Cancel]").addEventListener("click",function(){fields(false);note("settings-source","");});
 fields(false);
 apply.addEventListener("click",function(){
  if(apply.disabled)return;
  var requested=[],manual=radios[1].checked;
  if(manual){
   var a=address("DAddr",false),b=address("PDAddr",true);
   if(!a||b===null||a===b){note("settings-source","Enter a valid primary DNS address and leave the secondary blank or use a different address.");return;}
   requested.push(a);if(b)requested.push(b);
  }
  if(!window.confirm("Apply DNS settings? This restarts LAN DHCP if enabled. Existing clients may need to renew."))return;
  var x=new XMLHttpRequest(),done=false;
  fields(true);one("button[name=Cancel]").disabled=true;
  note("settings-source","Applying DNS settings…");
  function finish(){
   if(done)return;done=true;
   if(x.status===401){window.top.location.replace("/");return;}
   var ok=false;try{ok=x.status===200&&JSON.parse(x.responseText).accepted===true;}catch(ignore){}
   req("config",function(updated){req("state",function(fresh){
    var used=dns(fresh),confirmed=ok&&updated&&updated.wan_dns_sel===(manual?"1":"0")&&used.length&&
        (!manual||used.join(" ")===requested.join(" "));
    if(confirmed){
     radio("DNSAssign",updated.wan_dns_sel);
     octets("DAddr",used[0]);octets("PDAddr",used[1]);
     note("settings-source","DNS saved. The router is using "+used.join(" and ")+".");
    }else note("settings-source","DNS change could not be confirmed. Refresh Internet Setup to check the current addresses.");
    fields(false);one("button[name=Cancel]").disabled=false;
   });});
  }
  x.open("POST","/action/dns",true);x.timeout=90000;
  x.setRequestHeader("X-WNDR-Action","1");x.setRequestHeader("Content-Type","application/json");
  x.onload=x.onerror=x.ontimeout=finish;x.send(JSON.stringify({servers:requested}));
 });
}

function setupInternet(c,w,apply,ns,address){
 var modes=all('input[name="WANAssign"]'),macs=all('input[name="MACAssign"]'),cancel=one('button[name=Cancel]');
 function box(k){return one('input[name="'+k+'"]');}
 var host=box("system_name"),domain=box("domain_name"),mac=box("Spoofmac");
 field("system_name",c.account_name);field("domain_name",c.domain_name);
 // The upstream profile is a constraint, never a source of field values.
 var isp=c.isp||{};
 host.title="Account name sets the DHCP hostname.";
 domain.title="The router supplies this domain name to LAN clients.";
 function number(v){return v.split(".").reduce(function(n,x){return n*256+Number(x);},0);}
 function invalid(ip,mask,gw){
  if(!ip||!mask||!gw)return "Enter four octets for each address and the subnet mask.";
  var a=number(ip),m=number(mask),g=number(gw),h=(~m)>>>0;
  if(!m||h<3||(h&(h+1)))return "Use a contiguous subnet mask with room for at least two hosts.";
  if(a===g||((a^g)&m))return "Choose a different gateway in the same subnet as the WAN address.";
  if(!(a&h)||(a&h)===h||!(g&h)||(g&h)===h)return "Enter host addresses. Network and broadcast addresses cannot be used.";
  if(!((a^number(c.lan_ip))&m&number(c.lan_mask)))
   return "This WAN subnet overlaps the LAN.";
  if(ip===isp.gateway||ip===isp.dns)return "This address is reserved for the ISP gateway or DNS server.";
  return "";
 }
 function enable(busy){
  var fixed=modes[1].checked;
  if(fixed){
   ns[0].checked=false;ns[1].checked=true;
  }
  modes.forEach(function(el){el.disabled=busy;});
  host.disabled=busy||fixed;domain.disabled=busy;
  macs[0].disabled=macs[2].disabled=busy;mac.disabled=busy||!macs[2].checked;
  ns[0].disabled=busy||fixed;ns[1].disabled=busy;
  for(var i=1;i<=4;i++){
   box("WPethr"+i).disabled=box("WMask"+i).disabled=box("WGateway"+i).disabled=busy||!fixed;
   box("DAddr"+i).disabled=box("PDAddr"+i).disabled=busy||!ns[1].checked;
  }
  cancel.disabled=apply.disabled=busy;
 }
 function fill(cfg,fresh){
  w=interfaces(fresh).eth1||{};
  radio("WANAssign",cfg.wan_proto);radio("DNSAssign",cfg.wan_dns_sel);radio("MACAssign",cfg.wan_hwaddr_sel);
  octets("WPethr",w.ipv4);octets("WMask",w.netmask);octets("WGateway",wan(fresh).route_error?null:wan(fresh).main_table_gateway);
  octets("DAddr",dns(fresh)[0]);octets("PDAddr",dns(fresh)[1]);field("Spoofmac",w.mac);
  field("system_name",cfg.account_name);field("domain_name",cfg.domain_name);
 }
 var automatic=ns[0].checked;
 modes.concat(ns,macs).forEach(function(e){e.addEventListener("change",function(){
  if(e===modes[1]&&e.checked){
   automatic=ns[0].checked;
   // Keep the live fields or the user's entries. An empty field stays empty.
  }else if(e===modes[0]&&automatic){ns[0].checked=true;ns[1].checked=false;}
  enable(false);
 });});
 cancel.addEventListener("click",function(){enable(false);note("settings-source","");});
 enable(false);
 apply.addEventListener("click",function(){
  if(apply.disabled)return;
  var fixed=modes[1].checked,ip=fixed?address("WPethr",false):"",servers=[];
  function tell(msg){note("settings-source",msg);}
  var mask=fixed?address("WMask",false,true):null,gw=fixed?address("WGateway",false):null;
  var error=fixed?invalid(ip,mask,gw):"";
  if(error){tell(error);return;}
  if(ns[1].checked){
   var a=address("DAddr",false),b=address("PDAddr",true);
   if(!a||b===null||a===b){tell("Enter a primary DNS address and leave the secondary blank or choose a different address.");return;}
   servers.push(a);if(b)servers.push(b);
  }
  var name=host.value.trim(),suffix=domain.value.trim();
  var label=/^[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?$/;
  if((name&&!label.test(name))||(suffix&&!suffix.split(".").every(function(v){return label.test(v);}))){
   tell("Check the account and domain names. Use letters, numbers and internal hyphens.");return;
  }
  var addr=macs[2].checked?mac.value.trim().toLowerCase().replace(/-/g,":"):"";
  if(macs[2].checked&&(!/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/.test(addr)||addr==="00:00:00:00:00:00"||(parseInt(addr,16)&1))){
   tell("Enter a unicast MAC address.");return;
  }
  var outside=fixed&&((isp.netmask&&mask!==isp.netmask)||(isp.gateway&&gw!==isp.gateway));
  var caution=outside?"The gateway or subnet mask differs from your ISP settings. Internet access may be lost. You can still return to DHCP here.\n\n":"";
  if(!window.confirm(caution+"Apply Internet settings? This briefly disconnects the WAN. LAN clients may need to renew their leases."))return;
  var form={mode:fixed?"static":"dhcp",ip:ip,servers:servers,hostname:name,domain:suffix,mac:addr};
  if(fixed){form.netmask=mask;form.gateway=gw;}
  enable(true);tell("Applying Internet settings…");
  var x=new XMLHttpRequest(),done=false;
  function finish(){
   if(done)return;done=true;
   if(x.status===401){window.top.location.replace("/");return;}
   var result={},ok=false;
   try{result=JSON.parse(x.responseText)||{};ok=x.status===200&&result.accepted===true;}catch(ignore){}
   var deadline=Date.now()+8000;
   function readback(){
    req("config",function(cfg){req("state",function(fresh){req("dhcp",function(d){
     var current=interfaces(fresh).eth1,used=dns(fresh),a=wan(fresh);
     var readable=!!(cfg&&cfg.managed&&fresh&&current);
     var expected=cfg&&cfg.isp;
     var routeOK=readable&&current.netmask&&a.main_table_gateway&&!a.route_error&&
       (fixed?current.netmask===mask&&a.main_table_gateway===gw:
        expected&&current.netmask===expected.netmask&&a.main_table_gateway===expected.gateway);
     var verified=ok&&routeOK&&d&&d.managed&&d.wan_proto===form.mode&&cfg.wan_proto===form.mode&&
       cfg.account_name===name&&cfg.domain_name===suffix&&cfg.wan_hwaddr_sel===(addr?"2":"0")&&
       str(current.mac).toLowerCase()===(addr||"52:54:00:12:34:57")&&
       a.ipv4_forwarding===1&&
       (fixed?current.ipv4===ip&&a.lease_expiry_uptime_s===null&&d.wan_ipv4===null&&d.lease_expiry_uptime_s===null:
        validLease(fresh,d)&&d.dhcp_server)&&cfg.wan_dns_sel===(servers.length?"1":"0")&&
       used.length&&(!servers.length||used.join(" ")===servers.join(" "));
     if(ok&&!verified&&Date.now()<deadline){
      tell("Checking the WAN connection…");window.setTimeout(readback,600);return;
     }
     if(!readable){
      tell("Could not read the WAN. Refresh Internet Setup before retrying.");cancel.disabled=false;return;
     }
     fill(cfg,fresh);enable(false);
     if(verified)tell("Internet settings saved."+(outside?" Check the gateway and subnet mask with your ISP.":""));
     else if(x.status===503&&result.restore==="restored")tell("Change failed. The previous Internet settings were restored.");
     else if(x.status===503&&(result.restore==="incomplete"||result.restore==="unconfirmed"))tell("Change failed. Check Connection Status before retrying. The previous settings could not be confirmed.");
     else if(ok&&a.ipv4_forwarding!==1)tell("WAN forwarding is unavailable. Check Connection Status.");
     else if(ok&&!fixed&&!validLease(fresh,d))tell("No matching DHCP lease. Check Connection Status.");
     else tell(x.status===400?"Invalid settings. Check the IP, DNS, names and MAC address.":"Change unconfirmed. The fields show the current WAN settings.");
    });});});
   }
   readback();
  }
  x.open("POST","/action/internet",true);x.timeout=120000;
  x.setRequestHeader("X-WNDR-Action","1");x.setRequestHeader("Content-Type","application/json");
  x.onload=x.onerror=x.ontimeout=finish;x.send(JSON.stringify(form));
 });
}
function settings(s){
 var p=interfaces(s),w=p.eth1||{},l=p.br0||{},d=s&&s.dhcp_config||{};
 if(page==="BAS_ether.htm"){
  octets("WPethr",w.ipv4);octets("WMask",w.netmask);octets("WGateway",wan(s).route_error?null:wan(s).main_table_gateway);octets("DAddr",dns(s)[0]);octets("PDAddr",dns(s)[1]);field("Spoofmac",w.mac);
  note("settings-source",s?"":"WAN state unavailable.");
  internetState=s;setupDNS();
 }else if(page==="LAN_lan.htm"){
  // Only the config callback initializes editable LAN fields.
  req("services",function(v){note("lan-dhcp-process",v&&v.lan_dhcp===true?"Running":v&&!v.scan_incomplete?"Stopped":"Status unknown.");});
  all("select").forEach(function(q){q.selectedIndex=-1;});
  reservationList(s);
 }else if(page==="LAN_reserv_add.htm"||page==="LAN_reserv_edit.htm")reservationForm(s);
}
// Confirm a saved pool independently against both the running service
// and its generated br0 configuration. A stopped service may leave a file.
function poolMessage(want,cfg,s,v,accepted){
 var p=cfg&&cfg.lan_pool,d=s&&s.dhcp_config;
 if(!p||!v||v.scan_incomplete||typeof v.lan_dhcp!=="boolean")return "Could not verify DHCP. Refresh LAN Setup before retrying.";
 if(!accepted||p.enabled!==want.enabled||cfg.lan_start!==want.first||cfg.lan_end!==want.last)
  return "Apply was not confirmed. Saved range is "+cfg.lan_start+" – "+cfg.lan_end+".";
 if(p.enabled!==v.lan_dhcp)return "Settings saved, but the DHCP service state differs. Refresh LAN Setup.";
 if(!p.enabled)return "Saved. The LAN DHCP server is stopped.";
 if(!d||d.error||d.interface!=="br0"||d.start!==cfg.lan_start||d.end!==cfg.lan_end||d.max_leases!==(number4(cfg.lan_mask)>=0xffffff00?253:cfg.lan_mask==="255.255.254.0"?509:1024))
  return "Settings saved, but the active DHCP range could not be verified.";
 return "Saved. DHCP is running on "+d.start+" – "+d.end+" (pool size "+(number4(d.end)-number4(d.start)+1)+"). Existing clients may retain their leases.";
}
window.wndrCheckPool=function(enabled,first,last,accepted,done){
 req("config",function(cfg){
  req("state",function(s){
   req("services",function(v){
    config(cfg);
    note("lan-dhcp-process",v&&!v.scan_incomplete?(v.lan_dhcp?"Running":"Stopped"):"Status unknown.");
    var msg=poolMessage({enabled:enabled,first:first,last:last},cfg,s,v,accepted);
    done(msg,!!(cfg&&cfg.lan_pool&&cfg.lan_pool.enabled===cfg.lan_dhcp_configured));
   });
  });
 });
};
function goLan(msg){
 try{sessionStorage.removeItem("wndr.edit");sessionStorage.setItem("wndr.lanMessage",msg);}catch(ignore){}
 location.href="LAN_lan.htm";
}
function chooseRows(t,rows,fn){
 if(!t)return;
 rows.forEach(function(r,i){
  var cell=t.rows[i+1].cells[0],input=document.createElement("input");
  cell.textContent="";input.type="radio";input.name="reservationChoice";
  input.setAttribute("aria-label","Select "+r.mac);
  input.addEventListener("change",function(){if(input.checked)fn(r);});
  cell.appendChild(input);
 });
}
function sameRow(a,b){
 return !!(a&&b&&a.ipv4===b.ipv4&&a.mac.toLowerCase()===b.mac.toLowerCase()&&a.name===b.name);
}
function changeReservation(button,op,old,next){
 if(button.disabled)return;
 var x=new XMLHttpRequest(),done=false;
 button.disabled=true;note("settings-source","Saving reservation…");
 function failure(msg){button.disabled=false;note("settings-source",msg);}
 function finish(){
  if(done)return;done=true;
  if(x.status===401){window.top.location.replace("/");return;}
  if(x.status===400){failure("Check the IP address, MAC address and device name.");return;}
  var ok=false;try{ok=x.status===200&&JSON.parse(x.responseText).accepted===true;}catch(ignore){}
  req("state",function(s){
   var matches=s&&s.reservations_editable&&Array.isArray(s.reservations)&&
     (next?s.reservations.some(function(r){return sameRow(r,next);}):!s.reservations.some(function(r){return sameRow(r,old);}));
   if(ok&&matches){
    var msg=next?"Reservation saved.":"Reservation deleted.";
    if(next){
     var prior=arr(s.clients).some(function(c){return c.mac===next.mac&&arr(c.leases).some(function(l){return l.ipv4!==next.ipv4;});});
     if(prior)msg+=" A different lease is still on file for this device.";
    }
    goLan(msg+" Existing clients may need to release their old lease and reconnect.");
   }
   else failure("Change unconfirmed. Refresh LAN Setup and check for a duplicate IP, MAC or device name before retrying.");
  });
 }
 x.open("POST","/action/reservation",true);x.timeout=75000;
 x.setRequestHeader("X-WNDR-Action","1");x.setRequestHeader("Content-Type","application/json");
 x.onload=x.onerror=x.ontimeout=finish;x.send(JSON.stringify({op:op,old:old,new:next}));
}
function reservationList(s){
 var t=one("#live-reservations"),rs=arr(s&&s.reservations),clients=arr(s&&s.clients);
 if(!t)return;
 bodyRows(t,rs.map(function(r,i){
  var c=clients.filter(function(x){return x.mac===r.mac;})[0];
  return ["",i+1,r.ipv4,r.name||(c?clientInfo(c).names:dash),r.mac];
 }),s&&!s.reservation_source_error?"No reservations":"Reservations unavailable",5);
 if(!s||!s.reservations_editable){note("settings-source","Could not verify the reservation file. Existing entries are protected.");return;}
 var add=one("button[name=Add]"),edit=one("button[name=Edit]"),del=one("button[name=Delete]"),selected=null;
 add.disabled=rs.length>=64;
 chooseRows(t,rs,function(r){selected=r;edit.disabled=del.disabled=false;});
 edit.addEventListener("click",function(){
  if(!selected)return;
  try{sessionStorage.setItem("wndr.edit",JSON.stringify(selected));location.href="LAN_reserv_edit.htm";}
  catch(ignore){note("settings-source","Enable session storage to edit a reservation.");}
 });
 del.addEventListener("click",function(){
  if(selected&&window.confirm("Delete the reservation for "+selected.name+" ("+selected.ipv4+")?"))changeReservation(del,"delete",selected,null);
 });
 try{var msg=sessionStorage.getItem("wndr.lanMessage");if(msg){note("settings-source",msg);sessionStorage.removeItem("wndr.lanMessage");}}catch(ignore){}
}
function reservationForm(s){
 var editing=page==="LAN_reserv_edit.htm",t=one("#live-reservation-devices"),save=one("button[name=apply]");
 var clients=clientList(s),old=null,rs=arr(s&&s.reservations);
 var bridge=interfaces(s).br0||{},block=prefix(bridge.ipv4);
 function fill(ip,mac,name){
  var ok=clientAddress(bridge.ipv4,bridge.netmask,ip);
  octets("rsv_ip",ok?ip:block+"1");
  if(!ok)field("rsv_ip4","");
  field("rsv_mac",mac);field("dv_name",name);
 }
 if(!editing)bodyRows(t,clients.map(function(c,i){var x=clientInfo(c,rs);return ["",i+1,x.ips,x.names,c.mac];}),s?"No devices found":"Device list unavailable",5);
 if(!save||!s||!bridge.ipv4||!bridge.netmask||!s.reservations_editable){note("settings-source","Cannot verify existing reservations. Return to LAN Setup.");return;}
 if(editing){
  var stored=null;try{stored=JSON.parse(sessionStorage.getItem("wndr.edit"));}catch(ignore){}
  old=rs.filter(function(r){return sameRow(r,stored);})[0];
  if(!old){note("settings-source","This entry changed. Select it again in LAN Setup.");return;}
  fill(old.ipv4,old.mac,old.name);
 }else{
  fill("","","");
  chooseRows(t,clients,function(c){
   var info=clientInfo(c,rs);
   note("settings-source",!arr(c.leases).length&&info.ips?"The router has seen this address. There is no matching DHCP lease on file.":"");
   fill(info.ips.split(", ")[0],c.mac,info.names.split(", ")[0].slice(0,20));
  });
 }
 function input(k){return one('input[name="'+k+'"]');}
 ["rsv_ip1","rsv_ip2","rsv_ip3","rsv_ip4","rsv_mac","dv_name"].forEach(function(k){input(k).disabled=false;});
 save.disabled=false;
 save.addEventListener("click",function(){
  var ip=fields4("rsv_ip"),mac=input("rsv_mac").value.trim().toLowerCase().replace(/-/g,":"),name=input("dv_name").value.trim();
  if(/^[0-9a-f]{12}$/.test(mac))mac=mac.match(/../g).join(":");
  if(!clientAddress(bridge.ipv4,bridge.netmask,ip)){note("settings-source","Choose an available host address in the LAN subnet.");return;}
  if(!/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/.test(mac)||mac==="00:00:00:00:00:00"||(parseInt(mac,16)&1)){note("settings-source","Enter a unicast MAC address.");return;}
  if(!/^[a-zA-Z0-9._ -]{1,20}$/.test(name)){note("settings-source","Enter 1–20 letters, digits, spaces, dots, underscores or hyphens.");return;}
  var next={ipv4:ip,mac:mac,name:name};
  if(rs.some(function(r){return r!==old&&(r.ipv4===next.ipv4||r.mac.toLowerCase()===mac||r.name.toLowerCase()===name.toLowerCase());})){
   note("settings-source","This IP address, MAC address or name is already reserved.");return;
  }
  changeReservation(save,editing?"edit":"add",old,next);
 });
}
function validLease(s,d){
 var w=interfaces(s).eth1||{},a=wan(s);
 var expiry=d&&d.lease_expiry_uptime_s,duration=d&&d.lease_duration_s,now=s&&s.uptime_seconds;
 return !!(s&&d&&w.ipv4&&w.ipv4===d.wan_ipv4&&a.ipv4_forwarding===1&&present(expiry)&&present(duration)&&duration>0&&expiry===a.lease_expiry_uptime_s&&present(now)&&expiry-duration>=0&&expiry-duration<=now&&now<expiry);
}
function connection(s,d){
 var t=one("#live-connection"),w=interfaces(s).eth1||{},a=wan(s);
 var valid=validLease(s,d);
 tableValue(t,"IP Address",w.ipv4);tableValue(t,"Subnet Mask",w.netmask);tableValue(t,"Default Gateway",a.route_error?null:a.main_table_gateway);tableValue(t,"Gateway",a.route_error?null:a.main_table_gateway);tableValue(t,"DNS Server",dns(s).join(", "));tableValue(t,"DHCP Server",valid&&d.dhcp_server?d.dhcp_server:dash);
 tableValue(t,"Connection",lease(s)?"DHCP":dash);
 tableValue(t,"Lease Obtained",valid&&d.lease_age_clock?d.lease_age_clock+" ago":dash);
 tableValue(t,"Lease Expires",valid&&d.lease_left_clock?d.lease_left_clock:dash);
 var left=one("#lease-left");
 if(left)left.title=valid&&d.lease_label?d.lease_label:"";
 var release=one("#wan-release"),renew=one("#wan-renew");
 window.wndrManaged=!!(d&&d.managed);
 if(release)release.disabled=!!window.wndrLeaseBusy||!valid||!d.managed||d.wan_proto!=="dhcp";
 if(renew)renew.disabled=!!window.wndrLeaseBusy||!s||!d||(d.managed&&d.wan_proto!=="dhcp");
 if(d&&d.managed&&d.wan_proto==="static"){id("live-connection-note","Static IP. DHCP lease controls are off.");return;}
 if(d&&d.managed&&s&&!w.ipv4&&d.wan_proto==="dhcp"){id("live-connection-note","No current lease. Choose Renew to connect.");return;}
 id("live-connection-note",!s?"Live state unavailable.":!valid?"Current DHCP lease details unavailable.":!d.dhcp_server?"DHCP server identifier unavailable.":"Updated just now.");
}
function decimalDiff(a,b){
 if(typeof a!=="string"||typeof b!=="string"||!/^(0|[1-9]\d{0,19})$/.test(a)||!/^(0|[1-9]\d{0,19})$/.test(b)||a.length<b.length||(a.length===b.length&&a<b))return null;
 var result="",borrow=0,j=b.length-1;
 for(var i=a.length-1;i>=0;i--,j--){var n=Number(a.charAt(i))-borrow-(j>=0?Number(b.charAt(j)):0);borrow=n<0?1:0;result=String((n+10)%10)+result;}
 var v=Number(result);return v<=9007199254740991?v:null;
}
function stats(s){
 var p=interfaces(s),now=s&&s.uptime_seconds,wall=Date.now(),dt=previous&&present(now)&&present(previous.now)?now-previous.now:0;
 // Refuse reset or stale intervals and counter rollback; do not convert uint64 totals to Number.
 var deltaWall=previous?(wall-previous.wall)/1000:0,valid=dt>0&&dt<=86410&&deltaWall>=0&&Math.abs(dt-deltaWall)<15;
 id("live-uptime",s&&s.uptime_clock);
 var up=one("#live-uptime");
 if(up)up.title=s&&s.uptime_label?s.uptime_label+(s.kernel_series?" (Linux "+s.kernel_series+")":""):"";
 var names=["eth1","eth0","eth2","eth3","eth4","br0"],t=one("#live-ports");
 tableRows(t).slice(1,7).forEach(function(r,i){
  var k=names[i],a=p[k]||{},c=a.counters||{},b=previous&&previous.ports[k]||{},old=b.counters||{},carrier=a.carrier;
  var link=carrier===0?"Down":carrier===1?(a.speed_mbps>0?String(a.speed_mbps)+"M/"+(a.duplex||"?"):"Up"):dash;
  var tx=valid&&a.mac&&a.mac===b.mac&&carrier===b.carrier?decimalDiff(c.tx_bytes,old.tx_bytes):null,rx=valid&&a.mac&&a.mac===b.mac&&carrier===b.carrier?decimalDiff(c.rx_bytes,old.rx_bytes):null;
  [link,c.tx_packets,c.rx_packets,c.tx_collisions,tx===null?dash:Math.round(tx/dt),rx===null?dash:Math.round(rx/dt),dash].forEach(function(v,j){readoutCell(r.cells[j+1],v);});
 });
 previous=s&&present(now)?{now:now,ports:p,wall:wall}:null;
}
function state(s){
 if(s&&(!Array.isArray(s.interfaces)||!Array.isArray(s.clients)||!s.wan))s=null;
 if(page==="DashBoard.htm"){var a=one("#AttachedDevices-condition");text(a,s&&s.client_sources&&!(s.client_sources.fdb_error&&s.client_sources.arp_error)?clientList(s).length:dash);a.title=clientNote(s);}
 else if(page==="ADV_home2.htm")adv(s);
 else if(page==="DEV_device2.htm"){
  var clients=clientList(s),t=one("#live-clients");
  bodyRows(t,clients.map(function(c,i){var x=clientInfo(c,s.reservations);return [i+1,x.ips,c.mac,x.names||dash];}),s&&s.client_sources&&!(s.client_sources.fdb_error||s.client_sources.arp_error)?"No devices found":"Device list unavailable",4);
  clients.forEach(function(c,i){if(t&&t.rows[i+1])t.rows[i+1].title=clientInfo(c).evidence;});note("client-source-note",clientProblem(s));
 }else if(page==="RST_stattbl.htm")stats(s);
 else if(page==="RST_st_dhcp.htm"||page==="BAS_wtest_l.htm")connection(s,null);
 else settings(s);
}
function refresh(manual){
 if(pending)return;pending=true;
 var b=one("#live-connection-refresh");
 if(b&&manual===true){b.disabled=true;id("live-connection-note","Refreshing…");}
 req("state",function(s){
  if(page==="RST_st_dhcp.htm"){
   if(s&&(!Array.isArray(s.interfaces)||!s.wan))s=null;
   req("dhcp",function(d){pending=false;if(b)b.disabled=false;connection(s,d);});
  }else{pending=false;state(s);}
 });
}
function init(){
 if(page==="ADV_home2.htm"){
  var boot=new XMLHttpRequest(),reboot=one("#reboot");
  boot.open("GET","/boot",true);boot.timeout=5000;
  boot.onload=function(){
   var n=0;try{n=JSON.parse(boot.responseText).generation;}catch(ignore){}
   if(reboot&&boot.status===200&&Number.isInteger(n)&&n>0){window.wndrGeneration=n;reboot.disabled=false;}
   else if(reboot)reboot.title="Unable to confirm the current boot.";
  };
  boot.send(null);
 }
 if(page==="FW_log.htm"){config(null);req("config",config);req("logs",function(o){var out=one('textarea[name=log_detail]');out.value=out.defaultValue=o&&typeof o.text==="string"?o.text:"Live journal unavailable.";id("journal-time",o&&present(o.time_epoch)?o.time_label:dash);});return;}
 if(page==="DashBoard.htm"||page==="BAS_wtest_d.htm"||page==="BAS_wtest_l.htm"){refreshWan();if(home)refreshServices();}
 if(page==="BAS_basictop1.htm"&&window.frameElement&&window.frameElement.id==="topframe"&&
    window.parent.location.pathname==="/BAS_ether.htm"){
  var frame=window.frameElement;
  var mode=function(){config({wan_proto:frame.getAttribute("data-wired-mode")});};
  window.addEventListener("wired-mode",mode);
  mode();
  return;
 }
 if(["BAS_ether.htm","BAS_basictop1.htm","LAN_lan.htm"].indexOf(page)>=0){config(null);req("config",config);}
 if(page==="BAS_wtest_d.htm"||page==="BAS_basictop1.htm")return;
 if(page==="RST_stattbl.htm")window.wndrRefreshStatistics=refresh;
 if(page==="RST_st_dhcp.htm"){
  window.wndrRefreshConnection=function(){
   refresh(true);
   try{window.localStorage.setItem("wndr-wan-change",String(Date.now()));}catch(ignore){}
   try{if(window.opener&&window.opener.wndrRefreshWAN)window.opener.wndrRefreshWAN();}catch(ignore){}
  };
  one("#live-connection-refresh").addEventListener("click",function(){refresh(true);},false);
  window.setInterval(function(){if(!document.hidden)refresh();},5000);
 }
 refresh();
 if(page==="ADV_home2.htm")window.wndrRefreshWAN=refresh;
 if(page==="BAS_ether.htm")window.wndrRefreshWAN=function(){location.reload();};
 // Only status pages auto-refresh; keep forms stable. Stats interval frame owns timer.
 if(page==="DashBoard.htm"&&window.addEventListener){
  window.addEventListener("storage",function(e){
   if(e.key==="wndr-wan-change"){fastReads=0;requestWan();}
  });
  document.addEventListener("visibilitychange",function(){if(!document.hidden)requestWan();});
  if(pane)new MutationObserver(onReturn).observe(pane,{attributes:true,attributeFilter:["hidden"]});
 }
 if(home){
  window.setInterval(requestState,15000);
  window.setInterval(requestWan,5000);
 }
}
function ready(){
 if(!pane||inView()){init();return;}
 // Initialize a preloaded home frame only on its first visible selection.
 var observer=new MutationObserver(start),started=false;
 function start(){
  if(started||!inView())return;
  started=true;
  observer.disconnect();
  document.removeEventListener("visibilitychange",start);
  init();
 }
 observer.observe(pane,{attributes:true,attributeFilter:["hidden"]});
 document.addEventListener("visibilitychange",start);
}
if(document.readyState==="loading")document.addEventListener("DOMContentLoaded",ready,false);else ready();
}());
