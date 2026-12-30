(function(){
 "use strict";
 var form=document.querySelector("#login, #password"),logout=document.querySelector("button[name=logout]");
 if(logout)logout.addEventListener("click",function(){send(logout,"logout",null);});
 if(!form)return;
 var message=form.querySelector("[role=alert]");
 form.addEventListener("reset",function(){message.textContent="";});
 form.addEventListener("submit",function(e){
  e.preventDefault();
  var f=form.elements,change=form.id==="password";
  var data=change?{current:f.current.value,new:f.new.value,confirm:f.confirm.value}:{username:f.username.value,password:f.password.value};
  if(change&&data.new!==data.confirm){message.textContent="The new passwords do not match.";return;}
  if(change&&data.current===data.new){message.textContent="Choose a different password.";return;}
  send(form.querySelector("button[type=submit]"),form.id,data);
 });
 function send(button,path,data){
  if(button.disabled)return;
  button.disabled=true;
  var xhr=new XMLHttpRequest();
  xhr.open("POST","/"+path,true);xhr.timeout=120000;
  xhr.setRequestHeader("X-WNDR-Action","1");
  if(data)xhr.setRequestHeader("Content-Type","application/json");
  xhr.onload=xhr.ontimeout=xhr.onerror=function(){
   if(xhr.status===200||(xhr.status===401&&path==="logout")){
    if(path!=="login")try{sessionStorage.removeItem("wndr.edit");sessionStorage.removeItem("wndr.lanMessage");}catch(ignore){}
    window.top.location.replace("/");return;
   }
   button.disabled=false;
   var msg=xhr.status===401?"Check your user name and password.":xhr.status===400?"Check the entered values.":"Router unavailable. Check the connection and try again.";
   if(message)message.textContent=msg;else window.alert(msg);
  };
  xhr.send(data?JSON.stringify(data):null);
 }
}());
