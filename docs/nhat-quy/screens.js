/* Offline review artwork. Each scene uses the LCD's 320 × 240 coordinate space. */
const groups = [
  ['Đồng hồ và thời tiết', [
    ['home','Mặt đồng hồ'],['lunar','Lịch âm'],['menu','Menu'],['four','Bốn giờ tới'],
    ['weather','Thời tiết'],['hourly','Dự báo 24 giờ'],['daily','Dự báo 7 ngày'],['weatherOff','Thời tiết ngoại tuyến']]],
  ['Thiết bị', [
    ['devices','Danh sách thiết bị'],['bulb','Đèn phòng ngủ'],['colors','Màu đèn'],['bulbTime','Hẹn tắt đèn'],
    ['terrarium','Bể cạn'],['fish','Bể cá'],['plug','Ổ cắm i7'],['plugReady','Ổ cắm đủ điều kiện tắt'],['plugConfirm','Xác nhận tắt nguồn'],['purifier','Máy lọc khí']]],
  ['Máy in 3D', [
    ['printer','Tiến độ in'],['metrics','Thông số máy'],['job','Tệp và lệnh in'],['status','Trạng thái máy'],
    ['pausePrint','Xác nhận tạm dừng'],['pausedPrint','Đã tạm dừng in'],['cancelPrint','Xác nhận hủy in'],['printOff','Máy in ngoại tuyến']]],
  ['Làm việc', [
    ['work','Phiên làm việc'],['workPause','Phiên tạm dừng'],['workIdle','Chưa bắt đầu phiên'],['reminders','Lịch nhắc'],['meds','Lịch uống thuốc'],['editDose','Chỉnh giờ uống thuốc']]],
  ['Bộ đếm', [
    ['timer','Đếm ngược'],['running','Đang đếm ngược'],['paused','Tạm dừng đếm'],['undo','Hoàn tác hủy đếm'],
    ['add','Cộng thời gian'],['watch','Bấm giờ'],['watchRun','Bấm giờ đang chạy'],['alarms','Báo thức'],['editAlarm','Chỉnh giờ báo thức']]],
  ['Cài đặt', [
    ['settings','Danh mục cài đặt'],['display','Màn hình và âm thanh'],['wifi','Wi-Fi'],['wifiSetup','Cấu hình Wi-Fi'],
    ['model','Mô hình dự báo'],['system','Hệ thống'],['lang','Ngôn ngữ'],['editStart','Giờ bắt đầu ngủ'],['editEnd','Giờ thức dậy'],
    ['sleep','Tùy chọn ngủ sâu'],['update','Cập nhật firmware'],['available','Có bản cập nhật'],['webOta','Web OTA'],['otaBusy','Đang cập nhật'],['otaFail','Cập nhật thất bại']]],
  ['Lời nhắc và thông báo', [
    ['water','Nhắc uống nước'],['move','Nhắc vận động'],['eye','Nhắc nghỉ mắt'],['eyeRun','Trong giờ nghỉ mắt'],['breakRun','Trong giờ nghỉ vận động'],['breakEnd','Kết thúc nghỉ'],
    ['dose','Nhắc uống thuốc'],['missedDose','Lỡ lịch thuốc'],['alarm','Báo thức đến giờ'],['missedAlarm','Báo thức đã lỡ'],['timesUp','Hết giờ'],
    ['finished','In hoàn tất'],['printError','Lỗi máy in'],['idlePower','Nhắc tắt nguồn'],['toast','Thông báo ngắn']]]
];
const entries=groups.flatMap(g=>g[1]), captions=Object.fromEntries(entries);
const roots=['home','devices','printer','work','timer','settings'];
const demoPower={bulb:true,terrarium:true,purifier:true};
const mainTitles=['Đồng hồ','Thiết bị','Máy in 3D','Làm việc','Bộ đếm','Cài đặt'];
const themes=[
  {bg:'#fbf3e1',ink:'#252d29',soft:'#605c50',rule:'#bdb6a2',panel:'#eee3cb',accent:'#a93621',bold:'#a93621',on:'#fff6e6',field:'#f1cd89',line:'#8b472c',gold:'#e89847',blue:'#12666a'},
  {bg:'#18232e',ink:'#f6e8cd',soft:'#c0bfb4',rule:'#52616a',panel:'#273744',accent:'#ffb58a',bold:'#f0bd75',on:'#212b32',field:'#253745',line:'#a7aaa0',gold:'#efc16f',blue:'#9ed8cd'}
];
const glyphs={
  menu:'M3 5h7v6H3z M14 5h7v6h-7z M3 15h7v5H3z M14 15h7v5h-7z',
  back:'m15 5-7 7 7 7',next:'m9 5 7 7-7 7',down:'m5 9 7 7 7-7',
  home:'M3 12l9-8 9 8 M6 10v10h12V10 M10 20v-6h4v6',
  devices:'M7 16h10l-2-8H9z M12 16v5m-4 0h8 M10 5h4',
  printer:'M3 21h18 M5 20V4h14v16 M5 8h14 M10 8h5v4l-2.5 3-2.5-3z M8 18h8',
  work:'M2 9h20v12H2z M8 9V5h8v4 M2 13q10 5 20 0 M11 14h2v3h-2z',
  timer:'M10 2h5 M12.5 2v3 M17 6l2-2 M12 6a7.5 7.5 0 1 0 .1 0 M12 9v5l3 1',
  settings:'M3 6h7m4 0h7 M3 12h12m4 0h2 M3 18h4m4 0h10 M10 3v6m5 0v6m-7 0v6',
  leaf:'M4 18Q3 5 20 4q0 14-13 14 M3 21l12-12',fish:'M2 12q7-11 15-2l5-4v12l-5-4q-8 9-15-2z M8 11h.5',
  plug:'M8 3v6m8-6v6 M5 9h14v2q0 6-7 6t-7-6z M12 17v5',
  air:'M2 8h12q6 0 4-4-2-3-4 0 M2 12h17q4 0 3 4 M4 16h8q4 0 2 4',
  sun:'M12 7a5 5 0 1 0 .1 0 M12 1v3m0 16v3M1 12h3m16 0h3 M4 4l2 2m12 12 2 2M4 20l2-2M18 6l2-2',
  cloud:'M5 18a4 4 0 0 1-1-8 7 7 0 0 1 13-1 4.5 4.5 0 1 1 2 9z',
  moon:'M19 16A9 9 0 0 1 9 4a9 9 0 1 0 10 12z',
  rain:'M5 14a3.5 3.5 0 0 1 0-7 6 6 0 0 1 11-1 4 4 0 1 1 2 8z M6 17l-2 4m8-4-2 4m8-4-2 4',
  water:'M12 2C10 6 5 11 5 15a7 7 0 1 0 14 0c0-4-5-9-7-13z M8 15q0 3 3 4',
  pin:'M12 21s7-8 7-12A7 7 0 1 0 5 9c0 4 7 12 7 12z M12 7a2 2 0 1 0 .1 0',
  wifi:'M2 8q10-9 20 0 M5 12q7-6 14 0 M9 16q3-3 6 0 M12 20h.1',
  bell:'M4 17h16l-2-4V9a6 6 0 1 0-12 0v4z M9 20q3 4 6 0',
  meds:'M4 12l8-8a5.5 5.5 0 0 1 8 8l-8 8a5.5 5.5 0 0 1-8-8z M8 8l8 8',
  eye:'M2 12q10-15 20 0-10 15-20 0z M12 9a3 3 0 1 0 .1 0',
  move:'M14 3a1.6 1.6 0 1 0 .1 0 M6 13l4-5 4 1 3 4h4 M13 9l-2 6 4 3 1 4 M11 15l-4 6',
  sound:'M3 10h4l5-5v14l-5-5H3z M15 8q5 4 0 8m3-11q8 7 0 14',
  update:'M12 2v13m-5-5 5 5 5-5 M4 16v5h16v-5',check:'m4 12 5 5L20 6',
  alarm:'M3 6l4-4m10 0 4 4 M12 6a7 7 0 1 0 .1 0 M12 9v4l3 2 M7 19l-2 3m12-3 2 3',
  warn:'M12 3l10 18H2z M12 9v5m0 3v.3',clock:'M12 3a9 9 0 1 0 .1 0 M12 6v7l4 2',
  power:'M12 2v10 M7 5a8.5 8.5 0 1 0 10 0',stack:'m2 8 10-5 10 5-10 5z M2 12l10 5 10-5 M2 16l10 5 10-5',
  globe:'M12 2a10 10 0 1 0 .1 0 M2 12h20 M12 2q-9 10 0 20 9-10 0-20',night:'M19 16A9 9 0 0 1 9 4a9 9 0 1 0 10 12z'
};
const esc=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('"','&quot;');
function scene(id,night) {
  const p=themes[+night], time=night?'20:42':'08:42', parts=[], hits=[];
  const add=s=>parts.push(s);
  function box(x,y,w,h,c,r=0){add('<rect x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" rx="'+r+'" fill="'+c+'"/>')}
  function path(d,c,stroke='none',w=1){add('<path d="'+d+'" fill="'+c+'" stroke="'+stroke+'" stroke-width="'+w+'" stroke-linejoin="round" stroke-linecap="round"/>')}
  function line(x,y,X,Y,c=p.rule,w=1){path('M'+x+' '+y+'L'+X+' '+Y,'none',c,w)}
  function circ(x,y,r,c,stroke='none',w=1){add('<circle cx="'+x+'" cy="'+y+'" r="'+r+'" fill="'+c+'" stroke="'+stroke+'" stroke-width="'+w+'"/>')}
  function txt(x,y,s,size=15,c=p.ink,weight=500,a='start',font='Segoe UI,Arial,sans-serif'){
    add('<text x="'+x+'" y="'+y+'" text-anchor="'+a+'" font-family="'+font+'" font-size="'+size+'" font-weight="'+weight+'" fill="'+c+'">'+esc(s)+'</text>');
  }
  const num=(x,y,s,size,c=p.ink,a='start')=>txt(x,y,s,size,c,500,a,'Bahnschrift,Arial,sans-serif');
  const serif=(x,y,s,size,c=p.ink)=>txt(x,y,s,size,c,400,'start','Georgia,serif');
  function icon(name,x,y,size=19,c=p.accent){add('<g transform="translate('+x+' '+y+') scale('+size/24+')" fill="none" stroke="'+c+'" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="'+glyphs[name]+'"/></g>')}
  function hit(x,y,w,h,dest,label){if(dest)hits.push('<rect class="hit" fill="transparent" x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" role="button" tabindex="0" aria-label="'+esc(label||captions[dest]||dest)+'" data-to="'+dest+'"/>')}
  function toggle(x,y,w,h,key,label){
    hits.push('<rect class="hit" fill="transparent" x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" role="button" tabindex="0" aria-pressed="'+demoPower[key]+'" aria-label="'+esc(label)+'" data-toggle="'+key+'"/>')
  }
  function stamp(x,y,r){
    for(let i=0;i<16;i++){let a=i*Math.PI/8;line(x+Math.cos(a)*r*.58,y+Math.sin(a)*r*.58,x+Math.cos(a)*r,y+Math.sin(a)*r,p.accent,1.4)}
    circ(x,y,r*.4,p.accent);
  }
  function header(title,parent,root){
    if(parent){icon('back',10,13,17,p.ink);hit(0,0,36,42,parent);txt(37,29,title,19,p.ink,650)}
    else {txt(12,29,title,21,p.ink,650);let n=roots.indexOf(root||id);for(let i=0;i<6;i++)box(13+i*9,36,i===n?7:4,2,i===n?p.accent:p.rule)}
    icon('menu',292,12,17,p.ink);hit(279,0,41,42,'menu');line(12,44,308,44);
  }
  function btn(x,y,w,h,label,dest,primary=false){
    box(x,y,w,h,primary?p.bold:p.panel,5);txt(x+w/2,y+h/2+5,label,14,primary?p.on:p.ink,650,'middle');hit(x,y,w,h,dest,label);
  }
  function foot(items){const w=(296-(items.length-1)*5)/items.length;items.forEach(([label,dest,pri],i)=>btn(12+i*(w+5),194,w,36,label,dest,pri))}
  function rows(items,top=49,bottom=235){
    let h=(bottom-top)/items.length;
    items.forEach(([name,value,dest,g],i)=>{let y=top+i*h,mid=y+h/2;
      if(g)icon(g,14,mid-10,20);txt(g?44:14,mid+5,name,15,p.ink,600);
      if(value)txt(dest?282:306,mid+5,value,14,p.soft,500,'end');
      if(dest)icon('next',291,mid-6,13,p.accent);if(i<items.length-1)line(13,y+h,307,y+h);
      hit(10,y,300,h,dest);
    });
  }
  function tabs(items,sel){let w=296/items.length;items.forEach(([s,to],i)=>{let x=12+i*w;txt(x+w/2,69,s,13,to===sel?p.accent:p.soft,to===sel?700:500,'middle');line(x,79,x+w-2,79,to===sel?p.accent:p.rule,to===sel?3:1);hit(x,45,w,35,to,s)})}
  function meter(x,y,w,f){box(x,y,w,5,p.rule,2);box(x,y,w*f,5,p.accent,2)}
  function metric(x,y,label,val){txt(x,y,label,12,p.soft);num(x,y+24,val,23)}
  function printArt(x,y,sz){
    add('<g transform="translate('+x+' '+y+') scale('+sz/86+')">');
    for(let i=0;i<8;i++){let k=i*4;path('M5 '+(53-k)+'l38 -16 38 16 -38 16z',i===7?p.gold:p.panel,p.line,1.25)}
    path('M34 4h18v7l-9 9-9-9z',p.accent);line(43,21,43,26,p.accent,1.5);add('</g>');
  }
  function dial(cx,cy,r){
    const dot=(a,d)=>[cx+Math.cos(a)*d,cy+Math.sin(a)*d];
    circ(cx,cy,r,p.field);
    for(let i=0;i<60;i++){let a=i*Math.PI/30;let u=dot(a,r-2),v=dot(a,r-(i%5===0?9:4));line(...u,...v,p.line,i%5===0?1.7:.8)}
    circ(cx,cy,r-12,'none',p.line,.65);
    let rad=r-18,uid='dial-'+id+'-'+Number(night);
    add('<defs><clipPath id="'+uid+'"><circle cx="'+cx+'" cy="'+cy+'" r="'+rad+'"/></clipPath></defs><g clip-path="url(#'+uid+')">');
    if(night){
      circ(cx+2,cy-9,r*.29,p.gold);circ(cx+11,cy-15,r*.28,p.field);
      [[-21,-19,2],[-26,2,1.4],[23,-9,1.7],[17,-27,1.3],[-4,-31,1]].forEach(([x,y,k])=>{line(cx+x-k,cy+y,cx+x+k,cy+y,p.ink,.9);line(cx+x,cy+y-k,cx+x,cy+y+k,p.ink,.9)});
    }else{
      for(let i=0;i<24;i++){let a=i*Math.PI/12;line(cx+Math.cos(a)*19,cy-7+Math.sin(a)*19,cx+Math.cos(a)*25,cy-7+Math.sin(a)*25,p.line,1)}
      circ(cx,cy-7,15,p.accent);
    }
    for(let i=0;i<12;i++){let y=cy+5+i*3.2;path('M'+(cx-r)+' '+y+'q26 -13 55 0t64 -1','none',p.line,1.3)}
    add('</g>');
  }
  function home(lunar=false){
    stamp(23,23,10);serif(41,29,'DeskBuddy',18);icon('menu',290,14,17,p.ink);hit(272,0,48,43,'menu');line(12,44,308,44);
    txt(14,72,lunar?'ÂM LỊCH  /  BÍNH NGỌ':'THỨ BẢY',12,p.accent,700);
    num(11,139,time,67);txt(15,167,lunar?'27 tháng Mười':'05 tháng 12, 2026',17,p.ink,550);hit(10,46,175,130,lunar?'home':'lunar');
    dial(253,113,58);box(0,186,320,54,p.panel);line(0,186,320,186,p.line,.8);
    icon(night?'moon':'sun',12,199,26);num(47,220,night?'24°':'28°',29);txt(110,207,night?'Trời quang':'Trời nắng',15,p.ink,650);
    txt(110,226,'Tân Phú · Đồng Nai',12,p.soft);icon('next',289,204,17,p.accent);hit(0,184,320,56,'four');
  }
  function menu(){header('Menu','home');roots.forEach((to,i)=>{let x=12+i%3*100,y=53+Math.floor(i/3)*90;box(x,y,96,83,i===0?p.field:p.panel,5);icon(to,x+10,y+12,25);txt(x+10,y+65,mainTitles[i],15,p.ink,650);hit(x,y,96,83,to)})}
  function weatherHero(off=false){icon(off?'cloud':night?'moon':'sun',13,61,32);num(53,92,off?'—':night?'24°':'28°',43);txt(143,72,off?'Chờ dữ liệu':night?'Trời quang':'Trời nắng',17,p.ink,650);txt(143,93,'Tân Phú · Đồng Nai',13,p.soft)}
  function weather(){
    if(id==='four'){header('Bốn giờ tới','home');weatherHero();let hours=night?[21,22,23,0]:[9,10,11,12];hours.forEach((h,i)=>{let x=13+75*i;line(x,110,x+68,110);txt(x,128,h+'h',13,p.soft);icon(i<2?(night?'moon':'sun'):'cloud',x,135,20);num(x,181,(night?[24,23,23,22]:[29,30,30,31])[i]+'°',23)});foot([['Mặt đồng hồ','home'],['Chi tiết','weather',true]]);return}
    if(['weather','weatherOff'].includes(id)){let off=id==='weatherOff';header('Thời tiết','four');weatherHero(off);line(13,105,307,105);[['Cảm giác',night?'25°':'31°'],['Mưa','10%'],['Độ ẩm','72%'],['Gió','8 km/h']].forEach(([k,v],i)=>{txt(13+i*74,127,k,12,p.soft);num(13+i*74,150,off?'—':v,19)});txt(14,178,off?'Ngoại tuyến · Đang chờ kết nối':'AQI 34  ·  Chất lượng khí tốt',14,off?p.accent:p.blue,600);foot([['24 giờ','hourly'],['7 ngày','daily']]);return}
    header('Dự báo','weather');tabs([['24 giờ','hourly'],['7 ngày','daily']],id);
    if(id==='hourly'){
      txt(13,101,'Nhiệt độ',12,p.soft);txt(307,101,'Khả năng mưa',12,p.blue,550,'end');
      const vals=night?[24,23,22,22,25,29,31,28]:[28,31,32,29,26,24,23,22], hrs=night?[21,0,3,6,9,12,15,18]:[9,12,15,18,21,0,3,6];
      vals.forEach((v,i)=>{let x=29+37*i,y=174-(v-20)*4;box(x-6,y,12,183-y,p.field,2);line(x-6,y,x+6,y,p.accent,2);num(x,y-6,v+'°',14,p.ink,'middle');txt(x,201,hrs[i]+'h',12,p.soft,500,'middle');num(x,223,[10,15,30,45,20,10,5,5][i]+'%',12,p.blue,'middle')});
    }else{
      ['T7','CN','T2','T3','T4','T5','T6'].forEach((s,i)=>{let x=31+43*i;txt(x,107,s,13,p.soft,600,'middle');icon(['sun','cloud','rain','rain','cloud','sun','sun'][i],x-10,119,20);num(x,161,[31,32,29,28,30,32,31][i]+'°',18,p.accent,'middle');num(x,185,[23,24,23,22,23,24,23][i]+'°',15,p.ink,'middle')});line(13,199,307,199);txt(14,221,'Cao nhất',12,p.accent,650);txt(93,221,'/  Thấp nhất',12,p.ink);
    }
  }
  const devices=[['Đèn phòng ngủ','Bật','bulb','devices'],['Bể cạn','Bật','terrarium','leaf'],['Bể cá','Ngoại tuyến','fish','fish'],['Ổ cắm i7','Bật','plug','plug'],['Máy lọc khí','Tự động','purifier','air']];
  function devicePage(){
    if(id==='devices'){
      header('Thiết bị');devices.forEach(([name,val,to,g],i)=>{
        let y=47+i*38,controllable=Object.hasOwn(demoPower,to);
        icon(g,14,y+8,21);txt(48,y+24,name,16,p.ink,600);
        if(controllable){
          box(215,y+5,53,27,demoPower[to]?p.field:p.panel,5);
          txt(241,y+23,demoPower[to]?'Bật':'Tắt',13,p.ink,650,'middle');
        }else txt(268,y+24,val,13,i===2?p.soft:p.blue,600,'end');
        icon('next',291,y+12,13);if(i<4)line(12,y+36,308,y+36);hit(12,y,296,37,to);
        if(controllable)toggle(209,y,65,36,to,name);
      });return
    }
    if(['bulb','colors','bulbTime'].includes(id)){
      header({bulb:'Đèn phòng ngủ',colors:'Màu đèn',bulbTime:'Hẹn tắt đèn'}[id],id==='bulb'?'devices':'bulb');
      if(id==='bulb'){[['Độ sáng','70%',.7],['Tông trắng','Ấm',.33]].forEach(([l,v,f],i)=>{let y=73+i*66;txt(14,y,l,15,p.ink,650);txt(305,y,v,15,p.accent,650,'end');meter(14,y+15,288,f);circ(14+288*f,y+17,6,p.bold)});foot([['Màu đèn','colors'],['Hẹn tắt','bulbTime'],['Đang bật',null,true]])}
      if(id==='colors'){[['Trắng ấm','#dbb16b'],['Trắng lạnh','#99becc'],['Đỏ','#bd5644'],['Lục','#55856c'],['Lam','#4c78ae']].forEach(([s,c],i)=>{let cols=i<2?2:3,j=i<2?i:i-2,w=296/cols,x=12+j*w,y=i<2?57:118;box(x,y,w-4,49,p.panel,5);circ(x+15,y+24,6,c);txt(x+28,y+29,s,14,p.ink,600)});foot([['Điều chỉnh','bulb'],['Hẹn tắt','bulbTime'],['Đang bật',null,true]])}
      if(id==='bulbTime'){txt(13,70,'Tắt đèn sau',15,p.soft);[5,10,30,60].forEach((s,i)=>btn(12+i%2*151,82+Math.floor(i/2)*51,145,43,s+' giây'));foot([['Hủy hẹn tắt','bulb']])}return
    }
    if(id==='purifier'){header('Máy lọc khí','devices');txt(13,68,'Xiaomi Purifier 4',16,p.ink,650);num(11,127,'08',60);txt(86,124,'µg/m³',16,p.soft);icon('air',239,77,44);txt(13,150,'PM2.5 trong phòng',13,p.soft);txt(306,150,'Bật · Tự động',14,p.blue,650,'end');line(13,168,307,168);metric(13,192,'Nhiệt độ','27°');metric(110,192,'Độ ẩm','58%');metric(205,192,'Lõi lọc còn','82%');return}
    if(id==='fish'||id==='terrarium'){let fish=id==='fish';header(fish?'Bể cá':'Bể cạn','devices');icon(fish?'fish':'leaf',14,68,44);txt(14,144,fish?'Ngoại tuyến':'Đã kết nối',25,p.ink,600);txt(14,168,'Kết nối mạng nội bộ',14,p.soft);foot([[fish?'Chưa thể điều khiển':'Đang bật',null,!fish]]);return}
    if(id==='plugConfirm'){notice('power','Tắt nguồn máy in?','Máy đang rảnh, bộ gia nhiệt đã tắt.','Đầu in và bàn đều ≤ 40°C.','Giữ nguồn','plugReady','Tắt nguồn','devices',true);return}
    let ready=id==='plugReady';header('Ổ cắm i7','devices');txt(13,72,ready?'Máy đã nguội':'Đang cấp nguồn',20,p.ink,650);metric(13,101,'Công suất',ready?'8 W':'128 W');metric(158,101,'Dòng điện',ready?'0,04 A':'0,58 A');line(13,137,307,137);txt(13,159,ready?'Đầu in 31°  ·  Bàn 29°':'Đầu in 210°  ·  Bàn 60°',15,p.soft);txt(13,180,ready?'Máy rảnh · Gia nhiệt đã tắt':'Khóa tắt nguồn khi máy đang in',13,p.accent,600);foot([[ready?'Tắt nguồn…':'Tắt nguồn bị khóa',ready?'plugConfirm':null,ready]])
  }
  function printer(){
    if(id==='pausePrint'||id==='cancelPrint'){let cancel=id==='cancelPrint';notice(cancel?'warn':'printer',cancel?'Hủy lệnh in?':'Tạm dừng in?','desk_tray_v2.gcode',cancel?'Lệnh in hiện tại sẽ kết thúc.':'Có thể tiếp tục lệnh in sau đó.','Quay lại',cancel?'job':'printer',cancel?'Hủy lệnh in':'Tạm dừng',cancel?'status':'pausedPrint',cancel);return}
    if(['printer','pausedPrint','printOff'].includes(id)){
      let off=id==='printOff',paused=id==='pausedPrint';header('Máy in 3D',null,'printer');
      txt(13,68,off?'Ngoại tuyến':paused?'Đã tạm dừng':'Đang in',15,off?p.soft:p.accent,650);
      num(10,123,off?'—':'64%',59);printArt(209,56,90);meter(13,137,294,off?0:.64);
      txt(13,165,off?'Lớp —':'Lớp 128 / 200',15,p.ink,600);txt(307,165,off?'Thời gian —':'Còn 42 phút',15,p.ink,600,'end');
      txt(13,185,off?'Chờ dữ liệu mới từ Moonraker':'desk_tray_v2.gcode',12,p.soft);
      foot([['Chi tiết','metrics'],[paused?'Tiếp tục':'Tạm dừng',off?null:paused?'printer':'pausePrint',!off]]);return
    }
    header('Chi tiết máy in','printer');tabs([['Thông số','metrics'],['Lệnh in','job'],['Trạng thái','status']],id);
    if(id==='metrics'){[['Đầu in','210°'],['Bàn in','60°'],['Quạt','80%'],['Trục Z','25,6 mm'],['Sợi đã dùng','8,4 m'],['Kết thúc',night?'21:24':'09:24']].forEach(([s,v],i)=>{let x=13+i%3*99,y=100+Math.floor(i/3)*48;metric(x,y,s,v)})}
    if(id==='job'){txt(13,106,'Tệp đang in',13,p.soft);txt(13,133,'desk_tray_v2.gcode',20,p.ink,600);line(13,145,307,145);txt(13,172,'Đã in  1 giờ 14 phút',14);txt(307,172,'128 W',16,p.accent,650,'end')}
    if(id==='status'){icon('printer',13,99,25);txt(50,118,'Đang in',21,p.ink,650);txt(13,151,'Máy đang thực hiện lệnh in.',15,p.soft)}foot([['Hủy lệnh in…','cancelPrint']])
  }
  function work(){
    if(id==='reminders'){header('Lịch nhắc','work');[['move','Vận động','Đứng dậy, đi bộ 5 phút.'],['water','Uống nước','Mục tiêu 250 ml mỗi giờ.'],['eye','Nghỉ mắt 20–20–20','Mỗi 20 phút, nhìn xa 6 m trong 20 giây.']].forEach(([g,t,d],i)=>{let y=53+i*60;icon(g,14,y+12,23);txt(49,y+19,t,16,p.ink,650);txt(49,y+40,d,13,p.soft);if(i<2)line(13,y+52,307,y+52)});return}
    if(id==='meds'){header('Lịch uống thuốc','work');txt(13,69,'Số liều mỗi ngày',14,p.soft);txt(305,69,'4 liều',15,p.accent,650,'end');[['07:30','Đã uống'],['12:00','Bật'],['17:30','Bật'],['21:00','Tắt']].forEach(([t,v],i)=>{let x=12+i%2*151,y=80+Math.floor(i/2)*76;box(x,y,145,70,p.panel,5);num(x+10,y+30,t,25);txt(x+10,y+55,v,13,i===3?p.soft:p.blue,600);icon('next',x+118,y+24,14);hit(x,y,145,70,'editDose')});return}
    if(id==='editDose'){editor('Giờ uống thuốc','07:30','meds');return}
    let paused=id==='workPause',idle=id==='workIdle';header('Làm việc',null,'work');txt(13,68,idle?'Chưa bắt đầu':paused?'Phiên tạm dừng':'Đang tập trung',15,p.accent,650);num(10,119,idle?'00:00':'00:42',51);
    icon('water',203,70,24,p.blue);num(238,92,'3 / 8',24);txt(204,116,'cốc nước',13,p.soft);
    for(let i=0;i<8;i++)box(204+12*i,126,8,4,i<3?p.blue:p.rule,1);
    let w=96;[[idle?'Bắt đầu':'Kết thúc',idle?'work':'workIdle'],[paused?'Tiếp tục':'Tạm dừng',idle?null:paused?'work':'workPause'],['+1 cốc','toast']].forEach(([s,t],i)=>btn(12+100*i,147,w,34,s,t,i===0));foot([['Lịch nhắc','reminders'],['Thuốc','meds']])
  }
  function editor(title,val,back){
    header(title,back);num(160,111,val,52,p.ink,'middle');
    ['−1 giờ','+1 giờ','−5 phút','+5 phút'].forEach((s,i)=>btn(12+i*75,134,70,39,s));foot([['Hủy',back],['Lưu',back,true]]);
  }
  function timer(){
    if(id==='editAlarm'){editor('Giờ báo thức','06:30','alarms');return}
    if(id==='add'){header('Cộng thời gian','timer');num(13,101,'25:00',46);[['+10 giây','+1 phút'],['+5 phút','+10 phút']].forEach((pair,j)=>pair.forEach((s,i)=>btn(12+151*i,116+56*j,145,49,s,'timer')));return}
    let watch=id.startsWith('watch'),alarm=id==='alarms';header('Bộ đếm',null,'timer');tabs([['Đếm ngược','timer'],['Bấm giờ','watch'],['Báo thức','alarms']],watch?'watch':alarm?'alarms':'timer');
    if(alarm){[['06:30','Bật'],['21:15','Tắt']].forEach(([t,s],i)=>{let y=88+i*69;txt(14,y+19,'Báo thức '+(i+1),13,p.soft);num(13,y+53,t,32);btn(230,y+12,76,41,s,null,!i);hit(12,y,200,66,'editAlarm');if(!i)line(13,y+64,307,y+64)});return}
    let running=id==='running'||id==='watchRun',paused=id==='paused',undone=id==='undo';
    num(160,145,watch?(running?'01:38.46':'00:00.00'):(undone?'00:00':running||paused?'24:12':'25:00'),watch?46:53,p.ink,'middle');
    txt(160,171,undone?'Đã hủy · Hoàn tác trong 5 giây':paused?'Đã tạm dừng':running?'Đang chạy':'Sẵn sàng',14,p.soft,550,'middle');
    if(watch){foot([['Đặt lại','watch'],[running?'Dừng':'Bắt đầu',running?'watch':'watchRun',true]])}
    else{foot([['+ Thời gian','add'],[undone?'Hoàn tác':'Hủy',undone?'paused':'undo'],[running?'Tạm dừng':paused?'Tiếp tục':'Bắt đầu',running?'paused':'running',true]])}
  }
  function settings(){
    if(id==='settings'){header('Cài đặt');rows([['Màn hình và âm thanh','','display','sound'],['Wi-Fi','','wifi','wifi'],['Thời tiết','','model','sun'],['Hệ thống','','system','settings'],['Cập nhật','','update','update']]);return}
    if(id==='display'){header('Màn hình và âm thanh','settings');txt(13,70,'Độ sáng',15,p.ink,650);txt(305,70,'70%',15,p.accent,650,'end');meter(14,87,292,.7);circ(218,89,6,p.bold);[['Giao diện',night?'Tối':'Sáng'],['Tắt đèn nền','30 giây'],['Âm lượng','50%'],['Xoay màn hình','180°']].forEach(([s,v],i)=>{let x=12+i%2*150,y=105+Math.floor(i/2)*65;box(x,y,145,58,p.panel,5);txt(x+10,y+21,s,13,p.soft);txt(x+10,y+44,v,16,p.ink,650)});return}
    if(id==='system'){header('Hệ thống','settings');rows([['Ngủ sâu','Bật','sleep','moon'],['Bắt đầu ngủ','23:00','editStart','clock'],['Thức dậy','06:00','editEnd','sun'],['Ngôn ngữ','Tiếng Việt','lang','globe']]);return}
    if(id==='editStart'||id==='editEnd'){editor(id==='editStart'?'Bắt đầu ngủ':'Thức dậy',id==='editStart'?'23:00':'06:00','system');return}
    if(id==='sleep'){header('Ngủ sâu','system');icon('moon',13,62,38);txt(14,126,'23:00 – 06:00',29,p.ink,600);txt(14,155,'Lịch ngủ sâu đang bật.',15,p.soft);foot([['Thử ngủ sâu',null],['Ngủ ngay',null,true]]);return}
    if(id==='lang'||id==='model'){let lang=id==='lang';header(lang?'Ngôn ngữ':'Mô hình dự báo',lang?'system':'settings');(lang?['English','Tiếng Việt']:['Tự động','ICON Global','GFS Global']).forEach((s,i)=>{let y=59+i*53,sel=lang?i===1:i===0;box(12,y,296,46,sel?p.field:p.panel,4);txt(25,y+29,s,16,p.ink,650);if(sel)icon('check',279,y+14,18,p.ink)});return}
    if(id==='wifi'||id==='wifiSetup'){let ap=id==='wifiSetup';header('Wi-Fi','settings');icon('wifi',13,63,32);txt(55,86,ap?'Điểm truy cập':'Đã kết nối',23,p.ink,650);line(13,105,307,105);rows(ap?[['Tên mạng','DeskBuddy-Setup'],['Khóa mẫu','DEMO-4826'],['Địa chỉ','192.0.2.1']]:[['Tên mạng','Studio'],['Địa chỉ IP','192.0.2.24'],['Cường độ','−56 dBm']],108,187);foot([[ap?'Hủy cấu hình':'Mở cấu hình Wi-Fi',ap?'wifi':'wifiSetup',true]]);return}
    let content={
      update:['DeskBuddy 3.0.0','Kiểm tra bản phát hành trên GitHub.','Kiểm tra','available'],
      available:['Có phiên bản mới','Gói cập nhật đã sẵn sàng.','Cài đặt','otaBusy'],
      webOta:['Web OTA','Mở trang cập nhật trên cùng mạng Wi-Fi.','Quay lại','update'],
      otaBusy:['Đang tải · 64%','Giữ nguồn điện trong khi cập nhật.','Đang tải',null],
      otaFail:['Cập nhật thất bại','Mất kết nối. Có thể kiểm tra lại.','Thử lại','update']
    }[id];header('Cập nhật firmware','settings');icon(id==='otaFail'?'warn':'update',13,59,30);txt(13,119,content[0],23,p.ink,650);txt(13,146,content[1],14,p.soft);
    if(id==='otaBusy')meter(13,168,292,.64);if(id==='webOta')txt(13,170,'http://192.0.2.24/update',14,p.blue,600);
    foot([[content[2],content[3],id!=='otaBusy'],['Web OTA','webOta']]);
  }
  function notice(g,title,a,b,left,to,right,to2,urgent=false){
    const color=urgent?(night?'#f6a08e':'#9d3326'):p.accent;
    box(0,0,320,240,p.panel);
    box(10,11,300,218,p.bg,7);icon(g,24,27,29,color);
    line(67,41,295,41,p.rule);txt(24,93,title,23,p.ink,650);txt(24,125,a,15,p.ink);if(b)txt(24,149,b,14,p.soft);
    if(right){btn(23,175,133,41,left,to);btn(162,175,134,41,right,to2,true)}else btn(23,175,273,41,left,to,true)
  }
  const notes={
    water:['water','Uống một cốc nước','Một cốc tương đương 250 ml.','','Nhắc sau 10′','work','Đã uống','toast'],
    move:['move','Đến giờ vận động','Đứng dậy, đi bộ và giãn cơ.','Thời gian nghỉ 5 phút.','Nhắc sau 10′','work','Bắt đầu','breakRun'],
    eye:['eye','Cho mắt nghỉ một chút','Nhìn xa khoảng 6 mét.','Giữ tầm nhìn trong 20 giây.','Nhắc sau 10′','work','Bắt đầu','eyeRun'],
    eyeRun:['eye','Đang nghỉ mắt','Nhìn ra xa khoảng 6 mét.','Còn 00:14','Nhắc sau 10′','work','00:14','breakEnd'],
    breakRun:['move','Đang nghỉ vận động','Đi bộ và thả lỏng vai.','Còn 04:32','Nhắc sau 10′','work','04:32','breakEnd'],
    breakEnd:['check','Đã hết giờ nghỉ','Bạn có thể trở lại bàn làm việc.','','Hoàn tất','work'],
    dose:['meds','Đến giờ uống thuốc','Liều thứ hai trong ngày.','Giờ đã đặt 12:00.','Nhắc sau 10′','work','Đã uống','meds'],
    missedDose:['meds','Lỡ lịch uống thuốc','Đã qua giờ nhắc của liều 07:30.','','Đóng','meds'],
    alarm:['alarm','Báo thức 1','06:30','','Dừng chuông','alarms'],
    missedAlarm:['alarm','Đã lỡ báo thức 1','Giờ đã đặt 06:30.','','Dừng chuông','alarms'],
    timesUp:['timer','Đã hết giờ','Bộ đếm ngược đã kết thúc.','','Dừng chuông','timer'],
    finished:['check','Đã in xong','desk_tray_v2.gcode','','Đóng','job'],
    printError:['warn','Lỗi máy in','Máy in đã báo lỗi gia nhiệt.','Kiểm tra thông báo trên máy in.','Dừng chuông','status',null,null,true],
    idlePower:['power','Máy in đang rảnh','Máy đã nghỉ 30 phút và đã nguội.','Bạn muốn tắt nguồn ổ cắm i7?','Giữ nguồn','plugReady','Tắt nguồn','plugConfirm']
  };
  box(0,0,320,240,p.bg);
  let group=groups.findIndex(g=>g[1].some(e=>e[0]===id));
  if(id==='home'||id==='lunar')home(id==='lunar');
  else if(id==='menu')menu();
  else if(id==='toast'){home();box(21,80,278,74,p.bold,6);icon('check',33,104,24,p.on);txt(70,121,'Đã ghi thêm một cốc nước',15,p.on,650);hit(21,80,278,74,'work')}
  else if(notes[id])notice(...notes[id]);
  else [weather,devicePage,printer,work,timer,settings][group]();
  if(['bulb','colors'].includes(id)){
    const x=12+2*((296-10)/3+5),w=(296-10)/3;
    btn(x,194,w,36,demoPower.bulb?'Đang bật':'Đang tắt',null,demoPower.bulb);toggle(x,194,w,36,'bulb','Bật hoặc tắt đèn');
  }else if(id==='terrarium'){
    btn(12,194,296,36,demoPower.terrarium?'Đang bật':'Đang tắt',null,demoPower.terrarium);toggle(12,194,296,36,'terrarium','Bật hoặc tắt bể cạn');
  }else if(id==='purifier'){
    box(190,130,118,32,p.panel,5);txt(249,151,demoPower.purifier?'Bật · Tự động':'Đang tắt',14,p.ink,600,'middle');toggle(190,130,118,32,'purifier','Bật hoặc tắt máy lọc khí');
  }
  return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 320 240" width="320" height="240" aria-label="'+esc(captions[id])+'">'+parts.join('')+hits.join('')+'</svg>';
}
