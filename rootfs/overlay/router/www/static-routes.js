/* SPDX-License-Identifier: MIT
 * ES5, no framework or external resources. */
(function () {
    'use strict';
    var data=null,selected=-1,old=null,busy=false;
    var fields=['destination','mask','gateway'];
    var labels={destination:'Destination IP address',mask:'Subnet mask',gateway:'Gateway IP address'};
    function el(id){return document.getElementById(id);}
    function message(text,error){el('msg').textContent=text;el('msg').className=error?'error':'';}
    function lock(value){
        busy=value;
        el('add').disabled=busy||!data||data.routes.length>=data.limit;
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
        x.open(body?'POST':'GET',body?'/action/route':'/cgi-bin/static-routes.cgi',true);
        x.timeout=20000;
        if(body){
            x.setRequestHeader('Content-Type','application/json');
            x.setRequestHeader('X-WNDR-Action','1');
        }
        x.onload=x.onerror=x.ontimeout=finish;
        x.send(body?JSON.stringify(body):null);
    }
    function row(r){
        return {name:r.name,destination:r.destination,mask:r.mask,gateway:r.gateway,metric:r.metric,active:r.active};
    }
    function item(r,i){
        var tr=el('entries').insertRow(-1),radio=document.createElement('input');
        radio.type='radio';radio.name='route';radio.setAttribute('aria-label','Select '+r.name);
        tr.insertCell(-1).appendChild(radio);
        tr.setAttribute('data-index',i);
        var status=r.conflict||(!r.active&&r.installed)?'Conflict':!r.active?'Inactive':r.installed?'Installed':'Missing';
        [r.name,r.destination,r.mask,r.gateway,r.metric,status].forEach(function(value,j){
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
        el('heading').textContent='Static Routes';
        el('editbox').hidden=true;el('list').hidden=false;old=null;
    }
    function refresh(note){
        if(busy)return;
        list();data=null;selected=-1;el('entries').textContent='';el('network').textContent='';
        message('Reading routes…');
        send(null,function(status,obj){
            if(status!==200||!obj||obj.schema!==1||!Array.isArray(obj.routes)){
                message('Unable to read the routing table. Choose Refresh to try again.',true);return;
            }
            data=obj;
            el('network').textContent='LAN '+obj.gateway+'   /   '+obj.mask+'    ·    '+obj.routes.length+' of '+obj.limit+
                ' routes    ·    Forwarding '+(obj.forwarding?'on':'off');
            obj.routes.forEach(item);
            if(!obj.routes.length){
                var empty=el('entries').insertRow(-1).insertCell(-1);
                empty.colSpan=7;empty.textContent='No static routes configured.';
            }
            message(note||'');lock(false);
        });
    }
    function editor(r){
        old=r?row(r):null;message('');
        el('heading').textContent=r?'Edit Static Route':'Add Static Route';
        el('list').hidden=true;el('editbox').hidden=false;
        el('rname').value=r?r.name:'';
        el('active').checked=r?r.active:true;
        el('metric').value=r?r.metric:2;
        fields.forEach(function(k){
            var a=(r?r[k]:(k==='mask'?'255.255.255.0':'...')).split('.');
            a.forEach(function(v,i){el(k+i).value=v;});
        });
        el('rname').focus();
    }
    function submit(op,before,after){
        if(busy)return;
        message('Applying…');
        send({op:op,old:before,new:after},function(status,obj){
            if(status===200&&obj&&obj.accepted===true){refresh('Static routes updated.');return;}
            var errors={
                route_network:'Use a different destination from the LAN and WAN. The gateway must be another router on this LAN.',
                route_duplicate:'That name or destination and mask already exists.',
                route_stale:'This entry has changed. Refresh the list before editing.',
                route_full:'The routing table is full.',route_conflict:'The kernel has a conflicting route.',
                route_store:'Could not save the route table.',route_kernel:'The kernel could not apply the route.',
                route_wan:'Unable to check the WAN settings.'
            };
            var text=status===400?'Check the IP addresses, network boundary, mask and metric.':
                (obj&&errors[obj.step])||'Result unconfirmed. Refresh the list before retrying.';
            if(obj&&obj.restore==='incomplete')text+=' Recovery incomplete. Check the routing table.';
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
    el('edit').onclick=function(){if(selected>=0)editor(data.routes[selected]);};
    el('del').onclick=function(){
        if(selected>=0&&window.confirm('Delete the selected static route?'))submit('delete',row(data.routes[selected]),null);
    };
    el('refresh').onclick=function(){refresh('');};
    el('cancel').onclick=function(){list();message('');};
    el('editbox').onsubmit=function(e){
        e.preventDefault();
        var name=el('rname').value.trim(),metric=el('metric').value;
        if(!/^[ -~]{1,30}$/.test(name)){message('Use 1–30 printable ASCII characters for the route name.',true);return;}
        if(!/^([1-9]|1[0-5])$/.test(metric)){message('Enter a metric from 1 to 15.',true);return;}
        var r={name:name,active:el('active').checked,metric:Number(metric)};
        for(var i=0;i<3;i++){
            var k=fields[i];r[k]=ip(k);
            if(!r[k]){message('Check the '+labels[k].toLowerCase()+'.',true);return;}
        }
        submit(old?'edit':'add',old,r);
    };
    refresh('');
}());
