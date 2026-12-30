/* SPDX-License-Identifier: MIT
 * ES5, no framework or external resources. */
(function () {
    'use strict';
    var data=null,selected=-1,old=null,busy=false;
    var fields=['address'], labels={address:'Internal IP address'};
    var presets={HTTP:80,HTTPS:443,FTP:21,SMTP:25,DNS:53,POP3:110,IMAP:143,SSH:22};
    function el(id){return document.getElementById(id);}
    function message(text,error){el('msg').textContent=text;el('msg').className=error?'error':'';}
    function lock(value){
        busy=value;
        el('add').disabled=busy||!data||data.forwards.length>=data.limit;
        el('edit').disabled=el('del').disabled=busy||selected<0;
        el('refresh').disabled=el('cancel').disabled=el('apply').disabled=busy;
    }
    function send(body,done){
        var x=new XMLHttpRequest(),over=false;
        function finish(){
            if(over)return;
            over=true;
            var obj=null;
            try{obj=JSON.parse(x.responseText);}catch(ignore){}
            lock(false);
            if(x.status===401){message('Sign in to the router again.',true);return;}
            done(x.status,obj);
        }
        lock(true);
        x.open(body?'POST':'GET',body?'/action/forward':'/cgi-bin/forwards.cgi',true);
        x.timeout=20000;
        if(body){
            x.setRequestHeader('Content-Type','application/json');
            x.setRequestHeader('X-WNDR-Action','1');
        }
        x.onload=x.onerror=x.ontimeout=finish;
        x.send(body?JSON.stringify(body):null);
    }
    function row(r){
        return {name:r.name,protocol:r.protocol,external:r.external,internal:r.internal,address:r.address,active:r.active};
    }
    function item(r,i){
        var tr=el('entries').insertRow(-1),radio=document.createElement('input');
        radio.type='radio';radio.name='service';radio.setAttribute('aria-label','Select '+r.name);
        tr.insertCell(-1).appendChild(radio);
        tr.setAttribute('data-index',i);
        var status=!r.active?'Inactive':data.online?'Installed':'WAN down';
        [r.name,r.protocol==='both'?'TCP/UDP':r.protocol.toUpperCase(),r.external,r.internal,r.address,status].forEach(function(value,j){
            var cell=tr.insertCell(-1);
            if(j===0)cell.className='title';
            cell.textContent=value;
        });
        function choose(){
            if(busy)return;
            if(selected>=0)el('entries').rows[selected].className='';
            selected=i;radio.checked=true;tr.className='chosen';lock(false);
        }
        tr.onclick=radio.onchange=choose;
    }
    function list(){
        el('heading').textContent='Port Forwarding';
        el('editbox').hidden=true;el('list').hidden=false;old=null;
    }
    function refresh(note){
        if(busy)return;
        list();data=null;selected=-1;el('entries').textContent='';el('network').textContent='';
        message('Reading services…');
        send(null,function(status,obj){
            if(status!==200||!obj||obj.schema!==1||!Array.isArray(obj.forwards)){
                message('Unable to read the forwarding rules. Choose Refresh to try again.',true);return;
            }
            data=obj;
            el('network').textContent='Internet port  '+(obj.online?obj.wan:'offline')+'    ·    '+obj.forwards.length+
                ' of '+obj.limit+' services    ·    '+obj.slots+' ports total (TCP/UDP counts twice)';
            obj.forwards.forEach(item);
            if(!obj.forwards.length){
                var empty=el('entries').insertRow(-1).insertCell(-1);
                empty.colSpan=7;empty.textContent='No services configured.';
            }
            message(note||'');lock(false);
        });
    }
    function mirror(){
        var same=el('same').checked;
        ['0','1'].forEach(function(i){
            el('int'+i).disabled=same;
            if(same)el('int'+i).value=el('ext'+i).value;
        });
    }
    function fill(key,ports){
        var a=ports.split('-');
        el(key+'0').value=a[0];el(key+'1').value=a[1]||'';
    }
    function editor(r){
        old=r?row(r):null;message('');
        el('heading').textContent=r?'Edit Service':'Add Custom Service';
        el('list').hidden=true;el('editbox').hidden=false;
        el('preset').value='';
        el('rname').value=r?r.name:'';
        el('active').checked=r?r.active:false;
        el('protocol').value=r?r.protocol:'both';
        fill('ext',r?r.external:'');fill('int',r?r.internal:'');
        el('same').checked=!r||r.external===r.internal;mirror();
        var a=r?r.address.split('.'):data.gateway.split('.');
        a.forEach(function(v,i){el('address'+i).value=r||data.mask.split('.')[i]==='255'?v:'';});
        el('rname').focus();
    }
    el('preset').onchange=function(){
        var key=this.value;
        if(!key)return;
        el('rname').value=key;
        el('protocol').value=key==='DNS'?'both':'tcp';
        fill('ext',String(presets[key]));el('same').checked=true;mirror();
    };
    el('same').onchange=el('ext0').oninput=el('ext1').oninput=mirror;
    function submit(op,before,after){
        if(busy)return;
        message('Applying…');
        send({op:op,old:before,new:after},function(status,obj){
            if(status===200&&obj&&obj.accepted===true){refresh('Port forwarding updated.');return;}
            var errors={
                forward_lan:'Choose a server on this LAN. The router cannot be the server.',
                forward_conflict:'Check the service name, overlapping ports and total port count, including inactive entries.',
                forward_stale:'This entry has changed. Cancel and refresh the list.',
                forward_full:'The service table is full.',
                forward_store:'Unable to save forwarding settings.',
                policy_drift:'The live firewall has changed. Check the router console.',
                nat_install:'Unable to install address translation. Check the router console.',
                filter_install:'Unable to install the forwarding rule. Check the router console.'
            };
            var text=status===400?'Check the service name, address and port ranges.':
                (obj&&errors[obj.step])||'Result unconfirmed. Refresh the list before retrying.';
            if(obj&&obj.restore==='incomplete')text+=' Recovery incomplete. Check the forwarding rules.';
            message(text,true);
        });
    }
    function ip(k){
        var a=[],i,v;
        for(i=0;i<4;i++){
            v=el(k+i).value;
            if(!/^[0-9]{1,3}$/.test(v)||Number(v)>255){el(k+i).focus();return '';}
            a.push(Number(v));
        }
        return a.join('.');
    }
    fields.forEach(function(k){
        for(var i=0;i<4;i++){
            var input=document.createElement('input');
            input.type='text';input.id=k+i;input.maxLength=3;input.size=3;input.required=true;
            input.setAttribute('aria-label',labels[k]+' part '+(i+1));
            if(i)el(k).appendChild(document.createTextNode('.'));
            el(k).appendChild(input);
        }
    });
    el('add').onclick=function(){editor(null);};
    el('edit').onclick=function(){if(selected>=0)editor(data.forwards[selected]);};
    el('del').onclick=function(){
        if(selected>=0&&window.confirm('Delete the selected service?'))submit('delete',row(data.forwards[selected]),null);
    };
    el('refresh').onclick=function(){refresh('');};
    el('cancel').onclick=function(){list();message('');};
    el('editbox').onsubmit=function(e){
        e.preventDefault();
        var name=el('rname').value.trim(),address=ip('address');
        var protocol=el('protocol').value;
        function read(key){
            var v=el(key+'0').value,w=el(key+'1').value||v;
            if(!/^[1-9][0-9]{0,4}$/.test(v)||!/^[1-9][0-9]{0,4}$/.test(w)||Number(v)>Number(w)||Number(w)>65535)return null;
            return {first:Number(v),last:Number(w),length:w-v+1,range:v===w?v:v+'-'+w};
        }
        mirror();
        var ext=read('ext'),lan=read('int');
        if(!/^[a-zA-Z0-9 ._-]{1,30}$/.test(name)){message('Use 1–30 letters, numbers, spaces, dots, underscores or hyphens.',true);return;}
        if(!address){message('Check the internal IP address.',true);return;}
        if(!ext||!lan||ext.length!==lan.length){message('Enter two valid port ranges of equal size.',true);return;}
        if(ext.length*(protocol==='both'?2:1)>data.slots){message('This range exceeds the port limit.',true);return;}
        if(protocol!=='tcp'&&ext.first<=68&&ext.last>=67){message('External UDP ports 67 and 68 are reserved.',true);return;}
        var r={name:name,protocol:protocol,external:ext.range,address:address,internal:lan.range,active:el('active').checked};
        submit(old?'edit':'add',old,r);
    };
    refresh('');
}());
