-- license:BSD-3-Clause
-- copyright-holders:Murilo Queiroz
-- Persistent external beam-search worker. Normal inputs and scheduled saves only.
-- See ALGORITHM.md for the observation map, input format and pause/save protocol.
local m = manager.machine
local phase, job, step, last_frame = 'idle', nil, 0, 0
local saved, fatal = false, false
local recording=false
local artifact_root=''
local paths=io.open('paths.lua','r')
if paths then paths:close();artifact_root=assert(loadfile('paths.lua'))() end
local function artifact(path) return artifact_root..path end
local controls, axes, driver = {}, {}, {}
local work
local input_file
local air_start, air_used, min_lives, hurt, start_stage, start_phase, initial_lives
local objectives, objective_taps = {}, {}
local function structure_type(t) return t==5 or t==0x0e or t==0x2e end
local function encode(x)
 local t = type(x)
 if t == 'boolean' or t == 'number' then return tostring(x) end
 if t == 'string' then
  return '"' .. x:gsub('[\\"\n\r\t]', {['\\']='\\\\',['"']='\\"',['\n']='\\n',['\r']='\\r',['\t']='\\t'}) .. '"'
 end
 if t == 'nil' then return 'null' end
 local fields = {}
 for key, value in pairs(x) do fields[#fields+1] = encode(tostring(key)) .. ':' .. encode(value) end
 table.sort(fields)
 return '{' .. table.concat(fields, ',') .. '}'
end
local function write_json(path, data)
 local text=encode(data)..'\n'
 local existing=io.open(path,'r')
 if existing then
  local previous=existing:read('a');existing:close()
  assert(previous==text,'Conflicting artifact exists: '..path)
  return
 end
 local f = assert(io.open(path .. '.tmp', 'w')); f:write(text); f:close()
 assert(os.rename(path .. '.tmp', path))
end
local function fail(err)
 if fatal then return end
 fatal = true
 local f = io.open('worker-error.txt','w'); if f then f:write(tostring(err)); f:close() end
 print('BEAM ERROR: ' .. tostring(err))
 m:exit()
end
local function guard(fn)
 return function(...)
  if fatal then return end
  local ok, err = xpcall(fn, debug.traceback, ...)
  if not ok then fail(err) end
 end
end
-- Observations use registered save buffers rather than mapped memory read taps.
local function byte(a) return work:read(a - 0xe000) end
local function value(fragment)
 for key, item in pairs(driver) do if key:find(fragment,1,true) then return item:read(0) end end
 error('Missing driver state: ' .. fragment)
end
local function neutral()
 for _, name in ipairs({'Coin 1','1 Player Start','P1 Up','P1 Down','P1 Left','P1 Right',
  'P1 Aim Up','P1 Aim Down','P1 Aim Left','P1 Aim Right','P1 Button 1','P1 Button 2','P1 Air Support'}) do
  assert(controls[name], name):set_value(0)
 end
 for _, axis in pairs(axes) do axis:set_value(32768) end
end
local function bcd(n) return (n >> 4) * 10 + (n & 15) end
local function observe()
 local enemies, nearest, tx, ty = 0, 1000000, nil, nil
 local x, y = byte(0xe103) + byte(0xe104)/256, byte(0xe105) + byte(0xe106)/256
 local function target(a)
  if byte(a) ~= 255 then return end
  local ex, ey = byte(a+3), byte(a+5)
  if ex < 8 or ex > 240 or ey < 4 or ey > 240 then return end
  enemies = enemies + 1
  local dx, dy = ex-x, ey-y
  local distance = dx*dx + dy*dy
  -- A close attacker behind P1 is more urgent than a distant forward target.
  if distance < nearest then nearest, tx, ty = distance, dx, dy end
 end
 for a=0xe600,0xe6e0,32 do target(a) end
 for a=0xe800,0xe850,16 do if byte(a+6)==0 then target(a) end end
 local pickups, officers, structures = {}, {}, {}
 local function nearest_target(list,a)
  local dx,dy=byte(a+3)-x,byte(a+5)-y
  if byte(a+5)<8 or byte(a+5)>240 then return end
  local d=math.sqrt(dx*dx+dy*dy)
  if not list.distance or d<list.distance then
   list.dx,list.dy,list.distance=dx,dy,d
  end
 end
 for a=0xe500,0xe5e0,32 do
  if byte(a)==255 then
   if byte(a+0x13)==0x23 then nearest_target(pickups,a)
   elseif structure_type(byte(a+0x13)) then nearest_target(structures,a) end
  end
 end
 for a=0xe600,0xe6e0,32 do
  if byte(a)==255 and byte(a+0x13)==0x0a then nearest_target(officers,a) end
 end
 local threat = 1000
 for a=0xe2c0,0xe3a0,32 do
  if byte(a)==255 then
   local dx,dy=byte(a+3)-x,byte(a+5)-y
   threat=math.min(threat,math.sqrt(dx*dx+dy*dy))
  end
 end
 local score = (bcd(byte(0xee91))*10000 + bcd(byte(0xee92))*100 + bcd(byte(0xee93)))*10
 return {x=x,y=y,progress=byte(0xe05b)*256+byte(0xe05c)+byte(0xe05d)/256,
  stage=byte(0xeda9),lives=byte(0xeda0),player=byte(0xe100),mode=byte(0xe000),phase=byte(0xe001),
  fort=byte(0xe09f),remaining=byte(0xe0a0),exit=byte(0xe11a),enemies=enemies,score=score,
  grenades=bcd(byte(0xeda8)),threat=threat,target_dx=tx,target_dy=ty,
  pickup_dx=pickups.dx,pickup_dy=pickups.dy,pickup_distance=pickups.distance,
  officer_dx=officers.dx,officer_dy=officers.dy,officer_distance=officers.distance,
  structure_dx=structures.dx,structure_dy=structures.dy,structure_distance=structures.distance,
  air_active=value('m_air_pass_start')~=0 and m.screens[':screen']:frame_number()-value('m_air_pass_start')<202,
  air_count=value('m_air_grenade_count'),frame=m.screens[':screen']:frame_number()}
end
-- Input execution: policies are resolved per frame; file replays are exact.
local function axis(sector)
 if sector < 0 then return 32768,32768 end
 local a=sector*2*math.pi/16
 return 32768+math.floor(24000*math.sin(a)+0.5),32768-math.floor(24000*math.cos(a)+0.5)
end
local function apply()
 neutral()
 if job.replay then
  local row=assert(job.replay[step+1],'Replay input missing')
  local v={};for x in row:gmatch('[^\t]+') do v[#v+1]=assert(tonumber(x)) end
  assert(#v==7)
  axes.MOVE_X:set_value(v[1]);axes.MOVE_Y:set_value(v[2]);axes.AIM_X:set_value(v[3]);axes.AIM_Y:set_value(v[4])
  controls['P1 Button 1']:set_value(v[5]);controls['P1 Button 2']:set_value(v[6]);controls['P1 Air Support']:set_value(v[7])
  input_file:write(row,'\n');return
 end
 local aim=tonumber(job.aim)
 if not aim then
  local o=observe()
  aim=0
  if job.aim=='officer' and o.officer_dx then
   aim=math.floor(math.atan(o.officer_dx,o.officer_dy)*16/(2*math.pi)+0.5)%16
  elseif job.aim=='structure' and o.structure_dx then
   aim=math.floor(math.atan(o.structure_dx,o.structure_dy)*16/(2*math.pi)+0.5)%16
  elseif (job.aim=='auto' or job.aim=='officer' or job.aim=='structure') and o.target_dx then
   aim=math.floor(math.atan(o.target_dx,o.target_dy)*16/(2*math.pi)+0.5)%16
  elseif job.aim=='sweep' then aim=math.floor(step/12)%5-2;aim=aim%16 end
 end
 local mx,my=axis(job.move);local ax,ay=axis(aim)
 axes.MOVE_X:set_value(mx);axes.MOVE_Y:set_value(my);axes.AIM_X:set_value(ax);axes.AIM_Y:set_value(ay)
 local air=job.air==1 and step<3
 local grenade=job.grenade==1 and step<3
 controls['P1 Air Support']:set_value(air and 1 or 0)
 controls['P1 Button 2']:set_value(grenade and 1 or 0)
 input_file:write(('%d\t%d\t%d\t%d\t0\t%d\t%d\n'):format(mx,my,ax,ay,grenade and 1 or 0,air and 1 or 0))
end
-- Endpoint publication follows completion of a scheduled checkpoint save.
local function result()
 local o=observe()
 o.id=job.id;o.frames=step;o.dead=hurt;o.min_lives=min_lives;o.air_used=air_used
 for key,v in pairs(objectives) do o[key]=v end
 o.goal=o.stage>start_stage
 local raw=work:read_block(0,work.size*work.count)
 local f=assert(io.open(artifact('results/'..job.id..'.ram'),'wb'));f:write(raw);f:close()
 -- Include every custom gameplay field in a compact endpoint signature.
 local pieces,keys={},{}
 for key,item in pairs(driver) do
  if key:find('m_aim_',1,true) or key:find('m_move_',1,true) or key:find('m_player_',1,true)
   or key:find('m_shot_',1,true) or key:find('m_pending_',1,true) or key:find('m_air_',1,true)
   or key:find('m_helicopter',1,true) or key:find('m_extra_',1,true) or key:find('m_scroll_',1,true) then
   keys[#keys+1]=key
  end
 end
 table.sort(keys)
 for _,key in ipairs(keys) do local item=driver[key];pieces[#pieces+1]=key..'='..item:read_block(0,item.size*item.count) end
 f=assert(io.open(artifact('results/'..job.id..'.driver'),'wb'));f:write(table.concat(pieces));f:close()
 write_json(artifact('results/'..job.id..'.json'),o)
 phase='idle'
end
local function finish()
 if input_file then input_file:close();input_file=nil end
 m.screens[':screen']:snapshot('snap/'..job.id..'.png')
 emu.pause()
 if hurt then result();return end
 phase='saving';saved=false
 m:save(job.child)
end
local function start()
 local o=observe()
 step=0;last_frame=o.frame;hurt=false;min_lives=o.lives;initial_lives=o.lives;air_start=value('m_air_pass_start');air_used=false;start_stage=o.stage;start_phase=o.phase
 objectives={grenades_collected=0,pickups_collected=0,officers_killed=0,
  structures_destroyed=0,structure_hits=0,air_calls=0,air_fort_stage=-1,air_overstock_calls=0}
 if job.aim:sub(1,5)=='file:' and not recording then
  local request=io.open('record-video.txt','r')
  if request then
   local filename=request:read('l');request:close()
   assert(filename:match('^[%w_.-]+%.avi$'),'Invalid movie filename')
   m.video:begin_recording(filename,'avi');recording=true
   print('Recording '..filename)
  end
 end
 if job.aim:sub(1,5)=='file:' then
  local id=job.aim:sub(6);assert(id:match('^[%w_-]+$'))
  job.replay={};for line in io.lines(artifact('inputs/'..id..'.tsv')) do job.replay[#job.replay+1]=line end
  assert(#job.replay==job.frames,'Replay length mismatch')
 end
 input_file=assert(io.open(artifact('inputs/'..job.id..'.tsv'),'w'))
 if job.frames==0 then input_file:close();input_file=nil;emu.pause();result();return end
 phase='arming';apply();emu.pause()
end
-- One command per worker; '=' continues the current state without loading.
local function poll()
 if phase=='saving' and saved then result();return end
 if phase~='idle' then return end
 local f=io.open('command.tsv','r');if not f then return end
 local line=f:read('l');f:close();assert(os.remove('command.tsv'))
 if line=='STOP' then phase='done';if recording then m.video:end_recording() end;m:exit();return end
 local fields={};for v in line:gmatch('[^\t]+') do fields[#fields+1]=v end
 assert(#fields==8,'Malformed command')
 job={id=fields[1],parent=fields[2],child=fields[3],frames=tonumber(fields[4]),move=tonumber(fields[5]),aim=fields[6],air=tonumber(fields[7]),grenade=tonumber(fields[8])}
 assert(job.id:match('^[%w_-]+$') and job.child:match('^[%w_-]+$'))
 if job.parent=='=' then start() else
  assert(job.parent:match('^[%w_-]+$'));phase='loading';m:load(job.parent)
 end
end
-- Retain notifier subscriptions and stop emulated time at every handoff.
local subscriptions={}
local function main()
 for _,port in pairs(m.ioport.ports) do for _,field in pairs(port.fields) do controls[field.name]=field end end
 for _,tag in ipairs({'MOVE_X','MOVE_Y','AIM_X','AIM_Y'}) do axes[tag]=assert(m.ioport.ports[':'..tag]):field(65535) end
 for key,index in pairs(m.devices[':'].items) do driver[key]=emu.item(index) end
 for key,index in pairs(m.devices[':maincpu'].items) do if key=='0/e000-fdff' then work=emu.item(index) end end
 assert(work,'Raw RAM not found')
 -- Count actual native game events, never inferred disappearances or score.
 objective_taps[1]=m.devices[':maincpu'].spaces.program:install_write_tap(0xeda8,0xeda8,'search pickup events',function(_,data)
  if phase~='running' then return end
  local pc=m.devices[':maincpu'].state.PC.value
  if pc>=0x3110 and pc<=0x3113 and bcd(data)>bcd(byte(0xeda8)) then
   objectives.grenades_collected=objectives.grenades_collected+bcd(data)-bcd(byte(0xeda8))
   objectives.pickups_collected=objectives.pickups_collected+1
  end
 end)
 objective_taps[2]=m.devices[':maincpu'].spaces.program:install_write_tap(0xe500,0xe6ff,'search defeat events',function(a,data)
  if phase~='running' or a%32~=0 or byte(a)~=255 or data~=0x3f then return end
  local t=byte(a+0x13)
  if a>=0xe600 and t==0x0a then objectives.officers_killed=objectives.officers_killed+1
  elseif a<0xe600 and structure_type(t) then
   objectives.structure_hits=objectives.structure_hits+1
   -- Type 5 buildings survive their first grenade hit; byte 18 is damage.
   if t~=5 or byte(a+0x18)~=0 then objectives.structures_destroyed=objectives.structures_destroyed+1 end
  end
 end)
 local schema={}
 for key,item in pairs(driver) do
  if key:find('m_aim_',1,true) or key:find('m_move_',1,true) or key:find('m_player_',1,true)
   or key:find('m_shot_',1,true) or key:find('m_pending_',1,true) or key:find('m_air_',1,true)
   or key:find('m_helicopter',1,true) or key:find('m_extra_',1,true) or key:find('m_scroll_',1,true) then
   schema[key]=item.size*item.count
  end
 end
 write_json('driver-schema.json',schema)
 neutral()
 subscriptions[1]=emu.add_machine_post_load_notifier(guard(function() assert(phase=='loading');start() end))
 subscriptions[2]=emu.add_machine_pre_save_notifier(guard(function() if phase=='saving' then emu.pause();saved=true end end))
 emu.register_frame_done(guard(function()
  assert(#subscriptions==2 and #objective_taps==2)
  -- Resume before this frame's input-port poll, for both load and continue.
  -- Resuming in a periodic/post-load callback samples digital buttons at
  -- different times and shifts later Air Support/grenade presses by a frame.
  if phase=='arming' then phase='running';emu.unpause();return end
  if phase~='running' then return end
  local frame=m.screens[':screen']:frame_number()
  if frame==last_frame then return end
  assert(frame==last_frame+1,'Frame skipped');last_frame=frame;step=step+1
  local o=observe()
  min_lives=math.min(min_lives,o.lives)
  if value('m_air_pass_start')~=0 and value('m_air_pass_start')~=air_start and not air_used then
   air_used=true;objectives.air_calls=objectives.air_calls+1
   if o.fort~=0 then objectives.air_fort_stage=o.stage end
   if o.grenades>16 then objectives.air_overstock_calls=objectives.air_overstock_calls+1 end
  end
  air_start=value('m_air_pass_start')
  if o.lives<initial_lives or (o.mode==3 and o.phase==4 and o.player~=255 and o.exit==0) or o.mode~=3 then hurt=true end
  -- Return control as soon as a cutscene hands back to live gameplay. File
  -- replays retain their exact original lengths, including older wait segments.
  local handoff=start_phase>4 and o.phase==4 and not job.replay
  if o.stage>start_stage or hurt or handoff or step>=job.frames then finish() else apply() end
 end))
 emu.register_periodic(guard(poll))
 emu.pause()
 local f=assert(io.open('worker-ready.txt','w'));f:write('ready\n');f:close()
 print('BEAM worker ready')
end
local ok,err=xpcall(main,debug.traceback);if not ok then fail(err) end
