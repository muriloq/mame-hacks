-- license:BSD-3-Clause
-- copyright-holders:Murilo Queiroz
-- Launched by analog-aim.py in an isolated working directory.
local m = manager.machine
local cpu = m.devices[':maincpu']
local p = cpu.spaces.program
local options = assert(io.open('case.txt'))
local directions = tonumber(options:read('l'))
local slots = tonumber(options:read('l'))
local scenario = options:read('l') or 'sweep'
options:close()
local log = assert(io.open('shots.tsv', 'w'))
local tick, age, sector, phase = 0, -1, -1, 'boot'
local maximum_occupied = 0
local controls = {}
for _, port in pairs(m.ioport.ports) do
 for _, field in pairs(port.fields) do controls[field.name] = field end
end
local analog_x = m.ioport.ports[':AIM_X'] and m.ioport.ports[':AIM_X']:field(0xffff)
local analog_y = m.ioport.ports[':AIM_Y'] and m.ioport.ports[':AIM_Y']:field(0xffff)
local move_x = m.ioport.ports[':MOVE_X'] and m.ioport.ports[':MOVE_X']:field(0xffff)
local move_y = m.ioport.ports[':MOVE_Y'] and m.ioport.ports[':MOVE_Y']:field(0xffff)
local player_frame
local walk_frame
for key, index in pairs(m.devices[':'].items) do
 if key:find('m_player_aim_frame') then player_frame = emu.item(index) end
 if key:find('m_player_walk_frame') then walk_frame = emu.item(index) end
end
local seen_poses = {}
local function byte(a) return p:read_u8(a) end
local function signed_word(a)
 local n = 256 * byte(a) + byte(a + 1)
 return n < 32768 and n or n - 65536
end
local function button(name, on) controls[name]:set_value(on and 1 or 0) end
local function stick(x, y)
 if analog_x then analog_x:set_value(x); analog_y:set_value(y) end
end
local shot_tap = p:install_read_tap(0x93db, 0x93db, 'test bullet spawn', function(_, data)
 local slot = cpu.state['IX'].value
 local base = slots == 10 and 0xc100 or 0xe200
 if slot < base or slot >= base + slots * 32 or (slot - base) % 32 ~= 0 then return end
 log:write(('SHOT\t%d\t%d\t%s\t%d\t%04x\t%d\t%d\t%d\t%d\t%d\n'):format(
  tick, age, phase, sector, slot, byte(slot + 1), signed_word(slot + 11), signed_word(slot + 13), byte(slot + 3), byte(slot + 5)))
 log:flush()
end)
local move_tap = p:install_read_tap(0x8b5a, 0x8b5a, 'test movement velocity', function()
 if scenario:find('analog%-movement') and cpu.state['IX'].value == 0xe100 then
  local vx, vy = cpu.state['DE'].value, cpu.state['BC'].value
  if vx >= 32768 then vx = vx - 65536 end
  if vy >= 32768 then vy = vy - 65536 end
  log:write(('MOVE\t%d\t%s\t%d\t%d\t%d\n'):format(age, phase, sector, vx, vy))
 end
end)
-- Keep the stationary test player alive while the controller sweeps a full circle.
-- Enemy and obstacle collision handling for the bullets is left untouched.
local protect = p:install_write_tap(0xe100, 0xe100, 'test player protection', function(_, data)
 if byte(0xe000) == 3 and byte(0xe001) == 4 and byte(0xe100) == 0xff then return 0xff end
end)
local saved_items, loaded = {}, false
local old_velocities, preserved_velocity = {}, false
local function aim_items()
 local result = {}
 for key, index in pairs(m.devices[':'].items) do
  if key:find('m_aim_') or key:find('m_pending_aim') or key:find('m_shot_') or key:find('m_player_') or key:find('m_move_') or key:find('m_extra_bullet') then
   local item = emu.item(index)
   result[key] = item:read_block(0, item.size * item.count)
  end
 end
 return result
end
local before_save = emu.add_machine_pre_save_notifier(function()
 if scenario == 'lifecycle' or scenario:find('analog%-movement') then saved_items = aim_items(); log:write('SAVED\n'); log:flush() end
end)
local after_load = emu.add_machine_post_load_notifier(function()
 if scenario == 'lifecycle' or scenario:find('analog%-movement') then
  local restored = aim_items()
  for key, value in pairs(saved_items) do assert(restored[key] == value, 'Save/load changed ' .. key) end
  assert(next(saved_items), 'No aim save items captured')
  loaded = true; log:write('LOAD_OK\n'); log:flush()
 end
end)
local function analog_sector(n, index)
 local theta = index * 2 * math.pi / n
 stick(0x8000 + math.floor(24000 * math.sin(theta) + 0.5), 0x8000 - math.floor(24000 * math.cos(theta) + 0.5))
end
local function lifecycle()
 phase, sector = 'neutral', -1
 if age >= 40 and age < 120 then
  phase, sector = 'save16', 3; analog_sector(16, 3)
  if age == 70 then m:save('analog-aim') end
  if age == 100 then m:load('analog-aim') end
 elseif age >= 120 and age < 160 then
  if age == 120 then
   for a = 0xc100, 0xc100 + slots * 32 - 1, 32 do
    if byte(a) == 0xff and byte(a + 20) <= 1 then
     old_velocities[a] = {byte(a + 1), signed_word(a + 11), signed_word(a + 13)}
    end
   end
   m.ioport.ports[':DUAL_STICK']:field(6).user_value = 2
  elseif age == 121 then
   for a, old in pairs(old_velocities) do
    if byte(a) == 0xff and byte(a + 20) <= 1 and byte(a + 1) == old[1] then
     assert(signed_word(a + 11) == old[2] and signed_word(a + 13) == old[3], 'Retargeted a flying bullet')
     preserved_velocity = true
    end
   end
   assert(preserved_velocity, 'No flying bullets survived the mode change')
   log:write('FLIGHT_OK\n')
  end
  phase, sector = 'switch12', 8; analog_sector(12, 8)
 elseif age >= 180 and age < 220 then
  if age == 180 then m.ioport.ports[':DUAL_STICK']:field(1).user_value = 0 end
  phase = 'disabled'; analog_sector(12, 2)
 elseif age >= 230 and age < 250 then
  phase = 'disabled_manual'; button('P1 Button 1', age < 233)
 elseif age >= 270 and age < 310 then
  if age == 270 then
   m.ioport.ports[':DUAL_STICK']:field(6).user_value = 4
   m.ioport.ports[':DUAL_STICK']:field(1).user_value = 1
  end
  phase, sector = 'restart16', 4; analog_sector(16, 4)
  if age == 280 then m.ioport.ports[':ENHANCEMENTS']:field(1).user_value = 1 end
  button('P1 Air Support', age >= 280 and age < 283)
  if age == 300 then
   local started = false
   for key, index in pairs(m.devices[':'].items) do
    if key:find('m_air_pass_start') then started = emu.item(index):read(0) ~= 0 end
   end
   assert(started, 'Air Support did not start during analog fire')
   log:write('AIR_OK\n')
  end
 elseif age >= 330 then
  assert(loaded, 'Save state never restored')
  log:write('CAPACITY\t', maximum_occupied, '\nPASS lifecycle\n'); log:close(); m:exit()
 end
end
local function boundaries()
 phase, sector = 'edge_neutral', -1
 stick(0x8000 + 3277, 0x8000)
 local sweep = age - 40
 if sweep >= 0 and sweep < directions * 2 * 24 then
  local probe = math.floor(sweep / 24)
  local lower = math.floor(probe / 2)
  local side = probe % 2
  local theta = (lower + 0.5) * 2 * math.pi / directions + (side == 0 and -1 or 1) * math.pi / 180
  sector, phase = (lower + side) % directions, 'boundary'
  stick(0x8000 + math.floor(24000 * math.sin(theta) + 0.5), 0x8000 - math.floor(24000 * math.cos(theta) + 0.5))
 elseif sweep >= directions * 2 * 24 then
  local after = sweep - directions * 2 * 24
  phase, sector = 'edge_active', directions / 4
  stick(0x8000 + 3278, 0x8000)
  if after >= 40 then
   phase, sector = 'disconnected', -1
   analog_x:clear_value(); analog_y:clear_value()
  end
  if after >= 100 then log:write('PASS boundaries\n'); log:close(); m:exit() end
 end
end
local walking_frames, walking_positions = {}, {}
local function movement()
 phase, sector = 'walking', 3
 analog_sector(16, sector)
 button('P1 Right', age >= 40 and age < 100)
 button('P1 Left', age >= 100 and age < 160)
 if age >= 50 and age < 160 then
  walking_frames[walk_frame and walk_frame:read(0) or byte(0xff3c)] = true
  walking_positions[byte(0xff38 + 2)] = true
  if age % 8 == 0 and player_frame:read(0) == 15 then
   m.screens[':screen']:snapshot(('walking-%03d.png'):format(age))
   log:write('WALK_POSE\n')
  end
 elseif age >= 180 then
  local flipped
  for key, index in pairs(m.devices[':'].items) do
   if key:find('m_flip_screen_x') then flipped = emu.item(index):read(0) ~= 0 end
  end
  assert(flipped == (scenario == 'movement-flipped'), 'Unexpected screen orientation')
  local frames, positions = 0, 0
  for _ in pairs(walking_frames) do frames = frames + 1 end
  for _ in pairs(walking_positions) do positions = positions + 1 end
  assert(frames >= 2, 'Leg animation stopped while aiming')
  assert(positions >= 8, 'Player did not move while aiming')
  log:write(('WALK\t%d\t%d\nPASS movement\n'):format(frames, positions))
  log:close(); m:exit()
 end
end
local still_position
local function analog_movement()
 local sweep = age - 40
 phase, sector = 'move-neutral', -1
 if scenario:find('strafe') then analog_sector(16, 3) end
 if scenario:find('digital%-aim') then button('P1 Aim Up', true); button('P1 Aim Right', true) end
 if sweep >= 0 and sweep < directions * 24 then
  sector, phase = math.floor(sweep / 24), 'move'
  if sweep % 24 == 0 then
   p:write_u8(0xe103, 136); p:write_u8(0xe104, 0)
   p:write_u8(0xe105, 52); p:write_u8(0xe106, 0)
  end
  local theta = sector * 2 * math.pi / directions
  move_x:set_value(0x8000 + math.floor(24000 * math.sin(theta) + 0.5))
  move_y:set_value(0x8000 - math.floor(24000 * math.cos(theta) + 0.5))
  if sweep % 24 == 5 then
   log:write(('POSITION\t%d\t%d\t%d\n'):format(sector, signed_word(0xe103) % 65536 - 136 * 256, signed_word(0xe105) % 65536 - 52 * 256))
  end
  local expected = (directions == 12 and 0 or 12) + sector
  if scenario:find('strafe') then expected = 15 end
  if scenario:find('digital%-aim') then expected = 14 end
  if sweep % 24 >= 8 and player_frame:read(0) == expected then
   log:write(('MOVE_POSE\t%d\t%d\n'):format(sector, walk_frame:read(0)))
   if sweep % 24 == 16 then m.screens[':screen']:snapshot(('move-%02d.png'):format(sector)) end
  end
  if age == 60 then m:save('analog-movement') end
  if age == 80 then m:load('analog-movement') end
 elseif sweep >= directions * 24 then
  local after = sweep - directions * 24
  if after < 24 then
   phase = 'move-wall'
   if after == 0 then
    p:write_u8(0xe103, 16); p:write_u8(0xe104, 0)
    p:write_u8(0xe105, 32); p:write_u8(0xe106, 0)
   end
   move_x:set_value(0x8000 - 24000)
   if after > 2 then assert(signed_word(0xe103) >= 16 * 256, 'Moved through the left boundary') end
  elseif after < 64 then
   phase = 'move-stopped'
   local position = signed_word(0xe103) * 65536 + signed_word(0xe105)
   if after == 28 then still_position = position end
   if after > 28 then assert(position == still_position, 'Movement continued with centered stick') end
  elseif after < 88 then
   phase = 'move-disabled'
   m.ioport.ports[':DUAL_STICK']:field(0x18).user_value = 0
   move_x:set_value(0x8000 + 24000)
   if after == 68 then still_position = signed_word(0xe103) end
   if after > 68 then assert(signed_word(0xe103) == still_position, '8-way mode still used analog movement') end
  else
   assert(loaded, 'Moving save state never restored')
   local flipped
   for key, index in pairs(m.devices[':'].items) do
    if key:find('m_flip_screen_x') then flipped = emu.item(index):read(0) ~= 0 end
   end
   assert(flipped == (scenario == 'analog-movement-flipped'), 'Unexpected analog movement screen orientation')
   log:write('PASS analog-movement\n'); log:close(); m:exit()
  end
 end
end
emu.register_frame_done(function()
	if not shot_tap or not move_tap or not protect or not before_save or not after_load then return end
 tick = tick + 1
 button('Coin 1', tick >= 1300 and tick < 1306)
 button('1 Player Start', tick >= 1345 and tick < 1351)
 button('P1 Button 1', false)
 button('P1 Air Support', false)
 for _, name in ipairs({'P1 Aim Up', 'P1 Aim Down', 'P1 Aim Left', 'P1 Aim Right'}) do button(name, false) end
 stick(0x8000, 0x8000)
 if move_x then move_x:set_value(0x8000); move_y:set_value(0x8000) end
 local base = slots == 10 and 0xc100 or 0xe200
 local occupied = 0
 for a = base, base + slots * 32 - 1, 32 do if byte(a) ~= 0 then occupied = occupied + 1 end end
 maximum_occupied = math.max(maximum_occupied, occupied)
 if tick >= 2000 and byte(0xe000) == 3 and byte(0xe001) == 4 and byte(0xe100) == 0xff then
  age = age + 1
  if scenario == 'sweep' and directions ~= 8 and walk_frame and age >= 40 then
   assert(player_frame:read(0) ~= 255, 'Full-body pose flickered back to ROM tiles')
  end
  if scenario == 'lifecycle' then lifecycle(); return end
  if scenario == 'boundaries' then boundaries(); return end
  if scenario == 'movement' or scenario == 'movement-flipped' then movement(); return end
  if scenario:find('analog%-movement') then analog_movement(); return end
  local sweep = age - 40
  if sweep < 0 then phase, sector = 'neutral', -1
  elseif sweep < directions * 32 then
   phase, sector = 'sweep', math.floor(sweep / 32)
   if directions == 8 then
    local keys = {{'Up'}, {'Up','Right'}, {'Right'}, {'Down','Right'}, {'Down'}, {'Down','Left'}, {'Left'}, {'Up','Left'}}
    for _, direction in ipairs(keys[sector + 1]) do button('P1 Aim ' .. direction, true) end
   else
    analog_sector(directions, sector)
   end
   if player_frame and sweep % 32 >= 8 then
    local frame = player_frame:read(0)
    if directions == 8 then assert(frame == 255, 'Custom sprite used in 8-way mode')
    elseif frame ~= 255 then
     local expected = (directions == 12 and 0 or 12) + sector
     -- A full bullet pool can delay the next shot. The buffered artwork
     -- continues to show the previous shot until a new round is emitted.
     if frame == expected and not seen_poses[sector] then
      seen_poses[sector] = true
      log:write(('POSE\t%d\t%d\n'):format(sector, frame))
      m.screens[':screen']:snapshot(('pose-%02d.png'):format(sector))
     end
    end
   end
   if sweep % 32 == 16 then m.screens[':screen']:snapshot(('sector-%02d.png'):format(sector)) end
  else
   local after = sweep - directions * 32
   phase, sector = 'centered', -1
   if after >= 40 and after < 70 then phase = 'drift'; stick(0x8000 + 1000, 0x8000 - 1000) end
   if after >= 80 and after < 110 then phase = 'manual'; button('P1 Button 1', after < 83) end
   if after == 120 then
    phase = 'pulse'
    if directions == 8 then button('P1 Aim Up', true) else stick(0x8000, 0x8000 - 24000) end
   elseif after > 120 then phase = 'pulse_release' end
   if after >= 160 then
    log:write('CAPACITY\t', maximum_occupied, '\n')
    log:write(('PASS\t%d\t%d\n'):format(directions, slots));log:close();m:exit()
   end
  end
 elseif age >= 0 then
  log:write(('WAIT\t%d\t%d\t%d\t%d\n'):format(tick, byte(0xe000), byte(0xe001), byte(0xe100)))
 end
 if tick >= 7500 then log:write('FAIL timeout\n');log:close();m:exit() end
end)
