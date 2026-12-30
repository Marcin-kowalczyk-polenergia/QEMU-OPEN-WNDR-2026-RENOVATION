/* SPDX-License-Identifier: MIT */
(function () {
    'use strict';
    const id = key => document.getElementById(key);
    const size = 5034;
    let selected, receipt, target, busy = false;
    const message = (text, error) => {
        id('msg').className = error ? 'error' : '';
        id('msg').textContent = text;
    };
    function enable(value) {
        busy = !value;
        for (const key of ['backup','browse','review','cancel','restore','file']) id(key).disabled = busy;
        id('review').disabled = busy || !id('file').files.length;
    }
    function clear() {
        receipt = selected = target = null;
        id('file').value = id('filename').value = '';
        id('rules').textContent = '';
        id('preview').hidden = true;
        id('main').hidden = false;
        id('review').disabled = true;
        message('');
    }
    async function request(name, bytes) {
        const headers = {'X-WNDR-Action':'1'};
        if (bytes) headers['Content-Type'] = 'application/octet-stream';
        const r = await fetch('/action/' + name, {method:'POST', headers, body:bytes || null,
            credentials:'same-origin', cache:'no-store', redirect:'error'});
        if (r.status === 401) throw Error('Your session expired. Sign in again.');
        if (r.status === 409) {
            const result = await r.json();
            const hints = {
                changed:'Settings changed since review. Choose the file again.',
                invalid:'The file is damaged or incompatible, or the current settings could not be read.',
                busy:'The router is busy. Check the settings disk and try again.',
                queue:'The restart request could not be confirmed. Check the router before retrying.'
            };
            throw Error(hints[result.step] || 'Unable to restore settings.');
        }
        if (!r.ok) throw Error('The router could not complete this action. Check its status and try again.');
        return r;
    }
    function action(fn) {
        return async function () {
            if (busy) return;
            enable(false);
            try { await fn(); }
            catch (e) {
                clear();
                message(e instanceof TypeError ? 'Connection lost. Check the router before retrying.' : e.message, true);
            } finally { enable(true); }
        };
    }
    id('backup').onclick = action(async () => {
        message('Reading current settings…');
        const r = await request('backup');
        const blob = await r.blob();
        if (blob.size !== size || blob.type !== 'application/octet-stream') throw Error('Incomplete backup.');
        const link = document.createElement('a');
        link.href = URL.createObjectURL(blob);
        link.download = 'WNDR4500v2-wired-v1.cfg';
        document.body.append(link);
        link.click();
        link.remove();
        setTimeout(() => URL.revokeObjectURL(link.href), 60000);
        message('Download requested. Keep the .cfg file in a private location.');
    });
    id('browse').onclick = () => id('file').click();
    id('file').onchange = () => {
        id('filename').value = (id('file').files[0] || {}).name || '';
        id('review').disabled = !id('filename').value || busy;
        message('');
    };
    function show(v) {
        const b = selected;
        const ip = i => b.slice(i,i+4).join('.');
        const text = (i,n) => String.fromCharCode(...b.slice(i,i+n)).split('\0')[0];
        const port = i => b[i]*256+b[i+1];
        const range = i => port(i)===port(i+2) ? port(i) : port(i)+'–'+port(i+2);
        const mac = i => Array.from(b.slice(i,i+6),x => x.toString(16).padStart(2,'0')).join(':');
        const line = s => {
            const li = document.createElement('li');
            li.textContent = s;
            id('rules').append(li);
        };
        id('name').textContent = v.name;
        id('lan').textContent = v.ip + '  /  ' + v.mask;
        id('dhcp').textContent = v.dhcp ? 'On, '+ip(40)+' – '+ip(44) : 'Off';
        id('wan').textContent = v.wan === 'static' ? 'Static IP '+ip(49) : 'Automatic (DHCP)';
        const count = (n,word) => n+' '+word+(n===1?'':'s');
        id('counts').textContent = [count(v.reservations,'reservation'),count(v.routes,'route'),
            count(v.forwards,'forwarding rule')].join(', ');
        id('rules').textContent = '';
        id('more').open = false;
        if (!v.dhcp) line('Saved DHCP pool '+ip(40)+' – '+ip(44));
        if (b[48]) line('WAN mask '+ip(53)+', gateway '+ip(57));
        line('DNS '+(b[61] ? ip(62)+(b[66] ? ', '+ip(66) : '') : 'automatic'));
        if (b[70]) line('Host name '+text(70,61));
        if (b[131]) line('Domain '+text(131,61));
        if (b.slice(192,198).some(x => x)) line('Custom WAN MAC '+mac(192));
        line('Log filter '+b[198]);
        for (let k=0,i=202;k<v.reservations;k++,i+=30)
            line(text(i+10,20)+' — '+ip(i)+' ('+mac(i+4)+')');
        for (let k=0,i=2122;k<v.routes;k++,i+=45)
            line(text(i,31)+' — '+ip(i+31)+' / '+ip(i+35)+' via '+ip(i+39)+', metric '+b[i+43]+(b[i+44]?' (on)':' (off)'));
        for (let k=0,i=3562;k<v.forwards;k++,i+=45)
            line(text(i,31)+' — '+['','TCP','UDP','TCP/UDP'][b[i+43]]+' '+range(i+35)+' → '+ip(i+31)+':'+range(i+39)+(b[i+44]?' (on)':' (off)'));
        id('warning').textContent = 'Restore replaces all current network settings and restarts the router. '+
            (v.dhcp?'':'DHCP will be off. Set a compatible address on your computer. ')+'Reconnect at http://'+v.ip+'/';
        id('main').hidden = true;
        id('preview').hidden = false;
        message('');
    }
    id('review').onclick = action(async () => {
        const file = id('file').files[0];
        if (!file || file.size!==size) throw Error('Choose a wired WNDR4500v2 version 1 backup (5,034 bytes).');
        message('Checking saved settings…');
        selected = new Uint8Array(await file.arrayBuffer());
        const v = await (await request('restore-preview',selected)).json();
        if (!v.accepted || !/^[0-9a-f]{64}$/.test(v.receipt)) throw Error('Could not verify this backup.');
        receipt = Uint8Array.from(v.receipt.match(/../g),x=>parseInt(x,16));
        target = v;
        show(v);
    });
    id('cancel').onclick = () => {clear();id('browse').focus();};
    id('restore').onclick = action(async () => {
        const data = new Uint8Array(size+32);
        data.set(selected);data.set(receipt,size);
        message('Sending restore request…');
        const v = await (await request('restore',data)).json();
        if (!v.accepted) throw Error('Restore was not confirmed. Check the router.');
        id('reconnect').textContent = (target.dhcp?'Renew your DHCP lease if needed. ':'Use a static address on the restored network. ')+
            'Sign in at http://'+target.ip+'/ with your current password.';
        selected = receipt = target = null;
        id('file').value = '';
        id('preview').hidden = true;
        id('restart').hidden = false;
        message('');
    });
    enable(false);
    request('restore-status').then(r=>r.json()).then(v=>{
        id('last').textContent = ({
            restored:'Settings restored and verified during this boot.',
            'rolled back':'The previous settings were recovered during this boot.',
            rejected:'Restore was rejected during this boot. Settings were unchanged.',
            pending:'A restore is waiting for restart.'
        })[v.status] || '';
    }).catch(e=>message(e.message,true)).finally(()=>enable(true));
}());
