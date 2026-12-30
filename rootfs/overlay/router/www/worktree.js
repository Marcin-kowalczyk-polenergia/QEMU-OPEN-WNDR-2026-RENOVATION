/* Router navigation, status windows and same-origin action requests. */
(function () {
    'use strict';
    function one(s, root) { return (root || document).querySelector(s); }
    function each(s, f, root) {
        var nodes = (root || document).querySelectorAll(s), i;
        for (i=0;i<nodes.length;i++) f(nodes[i],i);
    }
    function bind(el,event,fn) { if(el) el.addEventListener(event,fn,false); }
    function file() { return location.pathname.split('/').pop(); }
    function link(page) { location.href=page; }
    function displayPopup(page,title,width,height) {
        var w=window.open(page,title,'width='+width+',height='+height+',resizable=yes,scrollbars=yes');
        if(!w) link(page);
    }
    function closePopup() {
        if (window.opener) window.close();
        else if(document.referrer && document.referrer.indexOf(location.origin+'/')===0) history.back();
        else link('ADV_home2.htm');
    }
    function shell() {
        var basic=one('#basic-table'),advanced=one('#advance-table'),tab='basic';
        var tabs=[one('#BasicTab'),one('#AdvanceTab')];
        var frames=[one('#page'),one('#page2')];
        var simple=['DashBoard.htm','BAS_ether.htm','DEV_device2.htm','FW_log.htm','TUP.html','TDN.html','BAS_wtest_d.htm'];
        var advancedPages=['ADV_home2.htm','BAS_ether.htm','LAN_lan.htm','DEV_device2.htm','FW_log.htm','LAN_reserv_add.htm','LAN_reserv_edit.htm','BAK_backup.htm','PWD_password.htm','FW_forward.htm','STR_routes.htm'];
        function select(page) {
            var map={'TUP.html':'DashBoard.htm','TDN.html':'DashBoard.htm',
                'LAN_reserv_add.htm':'LAN_lan.htm','LAN_reserv_edit.htm':'LAN_lan.htm','BAS_wtest_d.htm':'BAS_ether.htm'};
            page=map[page]||page;
            var found=false;
            each('.basic-menu a,.advance-menu a',function(a){
                var selected=!found && a.getAttribute('href')===page &&
                    (tab==='basic'?basic.contains(a):advanced.contains(a));
                if(selected) found=true;
                a.classList.toggle('current-link', selected);
                if(selected){a.setAttribute('aria-current','page');}
                else a.removeAttribute('aria-current');
            });
        }
        function show(which,page,save) {
            tab=which;
            var i=which==='basic'?0:1, frame=frames[i];
            basic.parentNode.hidden=i!==0;advanced.parentNode.hidden=i!==1;
            tabs[0].classList.toggle('current',i===0);tabs[1].classList.toggle('current',i===1);
            tabs[0].setAttribute('aria-selected',i===0?'true':'false');tabs[1].setAttribute('aria-selected',i===1?'true':'false');
            var current='';
            try {current=frame.contentWindow.location.pathname.split('/').pop();} catch(ignore) {}
            if(current!==page) frame.setAttribute('src',page);
            select(page);
            if(save && window.history.replaceState) history.replaceState(null,'','#'+which+'/'+page);
        }
        each('.basic-menu a,.advance-menu a',function(a) {
            bind(a,'click',function(e) {
                var page=a.getAttribute('href');
                e.preventDefault();
                if(page==='#') {
                    var item=a.parentNode,next=item.nextElementSibling;
                    if(next && next.classList.contains('subHeader')) {
                        next.hidden=!next.hidden;
                        a.setAttribute('aria-expanded',next.hidden?'false':'true');
                    }
                    return;
                }
                show(basic.contains(a)?'basic':'advanced',page,true);
            });
            if(a.getAttribute('href')==='#') a.setAttribute('aria-expanded','true');
        });
        bind(tabs[0],'click',function(e){e.preventDefault();show('basic','DashBoard.htm',true);});
        bind(tabs[1],'click',function(e){e.preventDefault();show('advanced','ADV_home2.htm',true);});
        frames.forEach(function(frame,i) {
            bind(frame,'load',function() {
                if((tab==='basic'?0:1)!==i) return;
                try {
                    var page=frame.contentWindow.location.pathname.split('/').pop();
                    if((i===0?simple:advancedPages).indexOf(page)===-1) return;
                    select(page);
                    history.replaceState(null,'','#'+tab+'/'+page);
                } catch(ignore) {}
            });
        });
        function showHash() {
            var h=location.hash.slice(1).split('/'), which=h[0]==='advanced'?'advanced':'basic';
            var allowed=which==='advanced'?advancedPages:simple;
            show(which,allowed.indexOf(h[1])>=0?h[1]:(which==='basic'?'DashBoard.htm':'ADV_home2.htm'),false);
        }
        bind(window,'hashchange',showHash);
        showHash();
    }
    function init() {
        if(file()==='start.htm'||file()==='') shell();
        bind(document,'submit',function(e){e.preventDefault();});
        each('[data-wndr-action]',function(el){
            var action=el.getAttribute('data-wndr-action');
            bind(el,'click',function(e) {
                e.preventDefault();
                if(el.disabled) return;
                if(action==='refresh') location.reload();
                else if(action==='reset') {if(el.form) el.form.reset();}
                else if(action==='close') closePopup();
                else if(action==='statistics') displayPopup('RST_statistics.htm','wndrstatistics',815,510);
                else if(action==='connection') displayPopup('RST_st_dhcp.htm','wndrconnection',520,520);
                else if(action==='wan-test') displayPopup('BAS_wtest_d.htm','wndrtest',540,320);
                else if(action.indexOf('page:')===0) link(action.slice(5));
            });
            if(el.tagName==='TD') bind(el,'keydown',function(e){
                if(e.key==='Enter'||e.key===' '){e.preventDefault();el.click();}
            });
        });
        each('[data-router-action]',function(el){
            bind(el,'click',function(e){
                e.preventDefault();
                if(el.disabled)return;
                var op=el.getAttribute('data-router-action');
                if(op==='reboot'&&!window.confirm('Reboot the router? Connections will drop. Sign in again when it returns.'))return;
                if(op==='clear-log'&&!window.confirm('Clear the router log?'))return;
                var lanTarget=null,payload=null,leaseOp=op==='release'||op==='renew';
                if(leaseOp&&window.wndrLeaseBusy)return;
                if(op==='release'&&!window.confirm('Release the WAN DHCP lease? Internet access will stop until you choose Renew.'))return;
                if(leaseOp){
                    window.wndrLeaseBusy=true;
                    each('#wan-release, #wan-renew',function(b){b.disabled=true;});
                }
                if(op==='lan-dhcp'){
                    var dhcp=one('input[name=dhcp_server]'),first=one('input[name="sysPoolStartingAddr4"]'),last=one('input[name="sysPoolFinishAddr4"]');
                    if(!dhcp||!first||!last||dhcp.disabled||first.disabled||last.disabled)return;
                    var device=one('input[name=device_name]');
                    if(device&&device.disabled===false){
                        var name=device.value.trim();
                        if(!/^[A-Za-z0-9](?:[A-Za-z0-9-]{0,10}[A-Za-z0-9])?$/.test(name)){
                            window.alert('Use 1 to 12 letters, numbers or internal hyphens for the device name.');return;
                        }
                        payload={name:name,enabled:dhcp.checked};
                    }
                    if(!payload||!window.wndrPlan)return;
                    var issue=window.wndrPlan(payload);
                    if(issue){window.alert(issue);return;}
                    var moving=payload.ip!==window.wndrLAN.lan_ip||payload.netmask!==window.wndrLAN.lan_mask;
                    var back=payload.enabled?"Renew your LAN lease and sign in at http://"+payload.ip+"/. Restart the optional DHCP client before reconnecting.":"DHCP will be off. Set a compatible static client address and open http://"+payload.ip+"/. The optional DHCP client will be unavailable.";
                    var warn=moving?"The router will restart. Reservations keep their address on overlapping networks or their host number when moving to a new network. Conflicts stop the change. "+back:
                        (payload.enabled?"Apply the LAN DHCP settings? LAN clients may need to renew their leases.":back);
                    if(!window.confirm(warn))return;
                    lanTarget='/action/lan';
                }
                el.disabled=true;
                var isTor=op==='tor-enable'||op==='tor-disable';
                var status;
                if(isTor){
                    one('#tor-confirmation').hidden=true;
                    one('#tor-progress').hidden=false;
                }else if(op==='lan-dhcp'){
                    status=one('#settings-source');
                    status.textContent=moving?'Applying LAN settings. '+back:'Applying settings…';
                    each('input[name^=sysLAN], input[name^=sysPool]',function(e){e.disabled=true;});
                    dhcp.disabled=first.disabled=last.disabled=true;
                    if(payload)device.disabled=true;
                    one('button[name=Cancel]').disabled=true;
                }else{
                    status=leaseOp&&one('#wan-result');
                    if(!status||!status.setAttribute){
                        status=document.createElement('p');status.setAttribute('role','status');
                        if(leaseOp)status.id='wan-result';
                        el.parentNode.appendChild(status);
                    }
                    status.textContent='Working…';
                }
                var xhr=new XMLHttpRequest();
                var target=lanTarget||'/action/'+op;
                if(op==='log-filter'){
                    var mask=0;[1,2,3,4,5,6,8].forEach(function(n){
                        var e=one('input[name=log_cat_'+n+']');if(e&&e.checked)mask|=1<<(n-1);
                    });target+='/'+mask;
                }
                xhr.open('POST',target,true);
                xhr.setRequestHeader('X-WNDR-Action','1');xhr.timeout=120000;
                if(payload)xhr.setRequestHeader('Content-Type','application/json');
                function finish(ok,r){
                    if(xhr.status===401){window.top.location.replace('/');return;}
                    if(isTor){
                        one('#tor-pending').hidden=true;
                        one('#tor-success').hidden=!ok;
                        one('#tor-failure').hidden=ok;
                        one('#tor-back').hidden=false;
                        if(ok){
                            one('#tor-result-title').textContent='CGI EXECUTED!';
                            window.setTimeout(function(){link('DashBoard.htm');},3000);
                        }else{
                            one('#tor-result-title').textContent='Operation Attempt Failed :(';
                            var details=one('#tor-detail'),msg='The router did not return a confirmed result. Check Home before retrying.';
                            if(r&&r.schema===1&&Number.isInteger(r.process_mask)&&Number.isInteger(r.listener_mask)){
                                if(r.reason==='observation')msg='The router could not read the full service status.';
                                else if(op==='tor-enable'&&(r.process_mask&8)){
                                    msg='The Tor restart helper is active. Check Home again when it finishes.';
                                }else {
                                    var missing=[],enable=op==='tor-enable';
                                    function check(mask,names){names.forEach(function(name,i){if(Boolean(mask&(1<<i))!==enable)missing.push(name);});}
                                    check(r.process_mask,enable?['Tor','Polipo','monitor']:['Tor','Polipo','monitor','respawn']);
                                    check(r.listener_mask,['SOCKS 9048','HTTP proxy 9049','Control 9051']);
                                    msg=missing.length?(enable?'Missing at last check — ':'Still active — ')+missing.join(', ')+'.':'The startup or shutdown script reported an error. Check Home.';
                                    if(enable&&(r.process_mask||r.listener_mask))msg+=' Services were left running. Use Disable before a fresh start.';
                                }
                            }
                            if(details)details.textContent=msg;
                        }
                        return;
                    }
                    if(op==='lan-dhcp'){
                        if(ok&&r&&r.restarting){
                            status.textContent='Saved. The router is restarting. '+back;
                            return;
                        }
                        if(moving&&xhr.status===0){
                            status.textContent='Connection closed before confirmation. '+back+' If unchanged, retry the previous address.';
                            return;
                        }
                        window.wndrCheckPool(dhcp.checked,payload.first,payload.last,ok,function(msg,ready){
                            status.textContent=payload&&ok&&device.value!==payload.name?'Could not confirm the device name. '+msg:msg;
                            if(!ok&&r&&r.step==='reservation_conflict')status.textContent='A reservation would conflict with the new LAN. Edit it first. No settings changed.';
                            if(!ok&&r&&r.step==='route_conflict')status.textContent='Review Static Routes before changing this LAN. Edit or disable affected routes first.';
                            if(!ok&&r&&r.step==='wan_overlap')status.textContent='This subnet overlaps the WAN. No settings changed.';
                            if(!ok&&r&&r.restore==='restored')status.textContent='Change failed. The previous LAN settings were restored.';
                            if(!ok&&r&&r.restore==='incomplete')status.textContent='Change failed. Check the device name and DHCP range before retrying.';
                            if(payload)device.disabled=!ready;
                            el.disabled=dhcp.disabled=first.disabled=last.disabled=!ready;
                            one('button[name=Cancel]').disabled=false;
                        });
                        return;
                    }
                    if(leaseOp){
                        window.wndrLeaseBusy=false;
                        status.textContent=ok?(op==='release'?'Lease released. Choose Renew to reconnect.':
                            (window.wndrManaged?'Lease confirmed.':'Renewal requested. Check the refreshed status.')):
                            'Action failed or response lost. Check Connection Status.';
                        if(window.wndrRefreshConnection)window.wndrRefreshConnection();
                        else el.disabled=false;
                        return;
                    }
                    if(op==='reboot'&&((r&&r.generation)||window.wndrGeneration)){
                        var old=(r&&r.generation)||window.wndrGeneration,count=0;
                        status.textContent='Waiting for the router to restart…';
                        function check(){
                            if(++count>90){status.textContent='Restart unconfirmed. Check the router console.';el.disabled=false;return;}
                            var q=new XMLHttpRequest();
                            function again(){window.setTimeout(check,2000);}
                            q.open('GET','/boot',true);q.timeout=4000;
                            q.onerror=q.ontimeout=again;
                            q.onload=function(){
                                var n=0;try{n=JSON.parse(q.responseText).generation;}catch(ignore){}
                                if(q.status===200&&Number.isInteger(n)&&n>0&&n!==old)window.top.location.replace('/');
                                else again();
                            };
                            q.send(null);
                        }
                        window.setTimeout(check,2000);return;
                    }
                    if(!ok){status.textContent='Action failed or response lost. Check current state before retrying.';el.disabled=false;return;}
                    if(op==='reboot'){status.textContent='Restart unconfirmed.';return;}
                    if(op==='clear-log'||op==='log-filter'){location.reload();return;}
                    location.href='DashBoard.htm';
                }
                xhr.onload=function(){var ok=false;try{var r=JSON.parse(xhr.responseText);ok=xhr.status===200&&r.schema===1&&r.accepted===true;}catch(ignore){}finish(ok,r);};
                xhr.onerror=xhr.ontimeout=function(){finish(false);};
                xhr.send(payload?JSON.stringify(payload):null);
            });
        });
        // Live statistics: maintain successive samples inside the table frame.
        if(file()==='RST_interval.htm') {
            var timer=null, interval=one('input[name=interval]'),status=one('#wndr-poll-status');
            function tick(){try{var f=parent.frames.StatTable;if(f&&f.wndrRefreshStatistics)f.wndrRefreshStatistics();}catch(ignore){}}
            timer=setInterval(tick,5000);
            bind(one('button[name=SetIntvl]'),'click',function(){
                var n=Number(interval.value);
                if(!isFinite(n)||Math.floor(n)!==n||n<5||n>86400){status.textContent='Enter 5–86400 seconds.';return;}
                if(timer!==null) clearInterval(timer);
                timer=setInterval(tick,n*1000);
                status.textContent='Polling live counters every '+n+' seconds.';
            });
            bind(one('button[name=stopIntvl]'),'click',function(){
                if(timer!==null) clearInterval(timer);timer=null;status.textContent='Statistics polling stopped.';
            });
        }
    }
    if(document.readyState==='loading') bind(document,'DOMContentLoaded',init);else init();
}());
