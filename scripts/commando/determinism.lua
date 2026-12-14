-- license:BSD-3-Clause
-- copyright-holders:Murilo Queiroz
-- Driven by determinism.py. No RAM writes, protection hooks or buffer_save/load.
local machine = manager.machine
local events
local trace
local failed = false
local function event(message)
 if events then events:write(message, '\n'); events:flush() end
end
local function abort(message)
 if failed then return end
 failed = true
 event('ERROR\t' .. tostring(message):gsub('[\r\n]', ' '))
 if trace then trace:close(); trace = nil end
 local file = io.open('failed.txt', 'w')
 if file then file:write(tostring(message)); file:close() end
 machine:exit()
end
local function guarded(fn)
 return function(...)
  if failed then return end
  local ok, err = xpcall(fn, debug.traceback, ...)
  if not ok then abort(err) end
 end
end

local function main()
 local cfg = assert(loadfile('config.lua'))()
 events = assert(io.open('events.tsv', 'w'))
 local cpu = assert(machine.devices[':maincpu'])
 local audio = assert(machine.devices[':audiocpu'])
 local screen = assert(machine.screens[':screen'])
 local controls = {}
 for _, port in pairs(machine.ioport.ports) do
  for _, field in pairs(port.fields) do controls[field.name] = field end
 end
 local function button(name, value)
  assert(controls[name], 'Missing control: ' .. name):set_value(value and 1 or 0)
 end
 local axes = {}
 for _, tag in ipairs({'MOVE_X', 'MOVE_Y', 'AIM_X', 'AIM_Y'}) do
  axes[tag] = assert(machine.ioport.ports[':' .. tag], 'Requires the 16-way Commando build'):field(0xffff)
 end
 local function neutral()
  for _, name in ipairs({'Coin 1', '1 Player Start', 'P1 Up', 'P1 Down', 'P1 Left', 'P1 Right',
    'P1 Aim Up', 'P1 Aim Down', 'P1 Aim Left', 'P1 Aim Right', 'P1 Button 1', 'P1 Button 2', 'P1 Air Support'}) do
   button(name, false)
  end
  for _, field in pairs(axes) do field:set_value(0x8000) end
 end
 local actions = {}
 for line in io.lines('actions.tsv') do
  local row = {}
  for value in line:gmatch('[^\t]+') do row[#row + 1] = assert(tonumber(value)) end
  assert(#row == 7, 'Invalid action row')
  actions[#actions + 1] = row
 end
 assert(#actions == cfg.frames, 'Action count mismatch')
 local function apply(index)
  neutral()
  local a = assert(actions[index])
  axes.MOVE_X:set_value(a[1]); axes.MOVE_Y:set_value(a[2])
  axes.AIM_X:set_value(a[3]); axes.AIM_Y:set_value(a[4])
  button('P1 Button 1', a[5] ~= 0)
  button('P1 Button 2', a[6] ~= 0)
  button('P1 Air Support', a[7] ~= 0)
 end
 local function check_settings()
  local dual = assert(machine.ioport.ports[':DUAL_STICK'])
  local enhancements = assert(machine.ioport.ports[':ENHANCEMENTS'])
  assert(dual:field(1).user_value == 1, 'Dual Stick must be On')
  assert(dual:field(6).user_value == 4, 'Aim Directions must be 16')
  assert(dual:field(24).user_value == 16, 'Movement Directions must be 16')
  assert(enhancements:field(1).user_value == 1, 'Air Support must be On')
  assert(enhancements:field(2).user_value == (cfg.more_bullets and 2 or 0), 'More Bullets differs from requested configuration')
 end
 check_settings()

 -- Capture all allocated save items, including global items such as MAME's
 -- random seed. Device.items alone omits global items. Names are diagnostic;
 -- the sequential save-item indices ensure key collisions cannot omit data.
 local labels, driver = {}, {}
 for tag, device in pairs(machine.devices) do
  for key, index in pairs(device.items) do
   labels[index] = tag .. '/' .. key
   if tag == ':' then driver[key] = emu.item(index) end
  end
 end
 local function driver_value(fragment)
  for key, item in pairs(driver) do
   if key:find(fragment, 1, true) then return item:read(0) end
  end
  error('Required driver save item not found: ' .. fragment)
 end
 -- Read backing save buffers, not address-space handlers: observer reads must
 -- never trigger the driver's input/sprite read taps or change the simulation.
 local work_item
 local shared_addresses = {[':videoram2'] = 0xd000, [':colorram2'] = 0xd400,
  [':videoram1'] = 0xd800, [':colorram1'] = 0xdc00, [':spriteram'] = 0xfe00}
 local covered = {}
 local sections = {}
 for index = 0, 100000 do
  local item = emu.item(index)
  if item.size == 0 then break end
  assert(index < 100000, 'Save-item enumeration did not terminate')
  local label = labels[index] or ('global_or_unmapped_item_' .. index)
  local scope = 'strict'
  local first, last = label:match('^:maincpu/0/([%x]+)%-([%x]+)$')
  local address
  if first then
   first, last = tonumber(first, 16), tonumber(last, 16)
   assert(item.size * item.count == last - first + 1, 'RAM block length mismatch: ' .. label)
   address, scope = first, 'gameplay'
   covered[first] = true
   if first == 0xe000 and last == 0xfdff then work_item = item end
  end
  local shared = label:match('^:maincpu/0/(:[%w_]+)$')
  if shared_addresses[shared] then
   address, scope = shared_addresses[shared], 'gameplay'
   assert(item.size * item.count == (shared == ':spriteram' and 384 or 1024), 'Shared RAM length mismatch: ' .. label)
   covered[address] = true
  end
  if label:sub(1, 2) == ':/' and
    (label:find('m_aim_', 1, true) or label:find('m_move_', 1, true)
    or label:find('m_player_', 1, true) or label:find('m_shot_', 1, true)
    or label:find('m_pending_', 1, true) or label:find('m_extra_', 1, true)
    or label:find('m_air_', 1, true) or label:find('m_helicopter', 1, true)
    or label:find('m_scroll_', 1, true)) then scope = 'gameplay' end
  local length = item.size * item.count
  sections[#sections + 1] = {name = ('save[%d]:%s'):format(index, label), scope = scope,
   length = length, address = address, read = function() return item:read_block(0, length) end}
 end
 assert(work_item, 'Raw work RAM save item not found')
 for _, address in ipairs({0xe000, 0xff80, 0xfe00, 0xd000, 0xd400, 0xd800, 0xdc00}) do
  assert(covered[address], ('Raw RAM coverage missing at %04x'):format(address))
 end
 local function byte(address)
  assert(address >= 0xe000 and address <= 0xfdff)
  return work_item:read(address - 0xe000)
 end
 local payload_bytes = 0
 local schema = assert(io.open('sections.tsv', 'w'))
 schema:write('name\tscope\tbytes\taddress\n')
 for _, section in ipairs(sections) do
  payload_bytes = payload_bytes + section.length
  schema:write(section.name:gsub('[\t\r\n]', ' '), '\t', section.scope, '\t', section.length,
   '\t', section.address and tostring(section.address) or '', '\n')
 end
 schema:close()
 event(('SCHEMA\t%d\t%d'):format(#sections, payload_bytes))

 local trial, step, phase, save_seen = 0, 0, cfg.existing_checkpoint and 'initial-load' or 'boot', false
 local ticks, ready_wait, last_frame = 0, 0, nil
 local subscriptions = {}
 local air_initial, air_active, air_grenades, alive_frames, scroll_changes, last_scroll
 local function scroll_state()
  local result = {}
  for key, item in pairs(driver) do
   -- Native X scrolling becomes vertical after the game's ROT270 display.
   if key:find('m_scroll_x', 1, true) then result[#result + 1] = key .. '=' .. item:read_block(0, item.size * item.count) end
  end
  table.sort(result)
  assert(#result > 0, 'Vertical scroll state not found')
  return table.concat(result)
 end
 local function capture(frame)
  trace:write(string.pack('<I4', frame))
  for _, section in ipairs(sections) do
   local data = section.read()
   assert(#data == section.length, 'Save-item size changed: ' .. section.name)
   trace:write(data)
  end
  if frame % 60 == 0 then trace:flush() end
  if byte(0xe100) == 0xff then alive_frames = alive_frames + 1 end
  local start = driver_value('m_air_pass_start')
  if start ~= 0 and start ~= air_initial then air_active = true end
  air_grenades = math.max(air_grenades, driver_value('m_air_grenade_count'))
  local scroll = scroll_state()
  if scroll ~= last_scroll then scroll_changes = scroll_changes + 1; last_scroll = scroll end
 end
 local function request_load()
  trial = trial + 1
  assert(trial <= cfg.trials)
  phase = 'loading'
  neutral()
  machine:load('origin')
  event('LOAD_REQUEST\t' .. trial)
 end
 subscriptions[#subscriptions + 1] = emu.add_machine_pre_save_notifier(guarded(function()
  if phase == 'saving' then save_seen = true; event('CHECKPOINT_SAVING') end
 end))
 subscriptions[#subscriptions + 1] = emu.add_machine_post_load_notifier(guarded(function()
  assert(phase == 'loading', 'Unexpected load notification')
  check_settings()
  neutral()
  step, phase, last_frame = 0, 'replay', screen:frame_number()
  trace = assert(io.open(('trial-%03d.bin'):format(trial), 'wb'))
  trace:write(string.pack('<c8I4I4', 'CMDDET1\0', payload_bytes, cfg.frames + 1))
  air_initial = driver_value('m_air_pass_start')
  air_active, air_grenades, alive_frames, scroll_changes = false, 0, 0, 0
  last_scroll = scroll_state()
  capture(0)
  apply(1)
  event(('TRIAL_START\t%d\t%d'):format(trial, last_frame))
 end))
 emu.register_frame_done(guarded(function()
  -- Keep notifier userdata alive for the entire process.
  assert(#subscriptions == 2)
  ticks = ticks + 1
  assert(ticks <= cfg.watchdog_frames, 'Frame watchdog expired')
  if phase == 'initial-load' then request_load(); return end
  if phase == 'loading' or phase == 'done' then return end
  if phase == 'saving' then
   if save_seen then request_load() end
   return
  end
  if phase == 'boot' then
   neutral()
   button('Coin 1', ticks >= 1300 and ticks < 1306)
   button('1 Player Start', ticks >= 1345 and ticks < 1351)
   if ticks > 1360 and byte(0xe000) == 3 and byte(0xe001) == 4 and byte(0xe100) == 0xff then
    ready_wait = ready_wait + 1
    if driver_value('m_helicopter_captured') == 63 then
     neutral(); phase = 'saving'; machine:save('origin'); event('CHECKPOINT_REQUEST')
    else
     assert(ready_wait < 600, 'Opening helicopter was not fully captured; Air Support cannot be tested')
    end
   end
   assert(ticks < 6000, 'Failed to reach normal P1 gameplay during boot')
   return
  end
  assert(phase == 'replay')
  local frame = screen:frame_number()
  if frame == last_frame then return end -- Same render callback after a load.
  assert(frame == last_frame + 1, 'Skipped a frame after load: ' .. last_frame .. ' -> ' .. frame)
  last_frame = frame
  step = step + 1
  capture(step)
  if step < cfg.frames then apply(step + 1); return end
  trace:close(); trace = nil
  local coverage = assert(io.open(('coverage-%03d.tsv'):format(trial), 'w'))
  coverage:write(('air_active\t%d\nair_grenades\t%d\nalive_frames\t%d\nscroll_changes\t%d\n'):format(
   air_active and 1 or 0, air_grenades, alive_frames, scroll_changes))
  coverage:close()
  event(('TRIAL_DONE\t%d\t%d'):format(trial, step))
  neutral()
  if trial < cfg.trials then request_load()
  else
   phase = 'done'
   local done = assert(io.open('completed.txt', 'w')); done:write('completed\n'); done:close()
   event('COMPLETED'); machine:exit()
  end
 end))
 event('READY')
end
local ok, err = xpcall(main, debug.traceback)
if not ok then abort(err) end
