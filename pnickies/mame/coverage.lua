-- Pnickies coverage driver. Input via ioport fields (KotR M3-proven API).
-- Env: PNICK_SCENARIO=attract|probe|gameplay|gameplay2p, PNICK_LOG, PNICK_SNAP_EVERY
local SCENARIO = os.getenv("PNICK_SCENARIO") or "attract"
local LOG = os.getenv("PNICK_LOG") or "coverage.log"
local SNAP_EVERY = tonumber(os.getenv("PNICK_SNAP_EVERY") or "0") or 0
local frame = 0
local fields = nil
local dumped = false
local function log(msg)
  local g = io.open(LOG, "a"); if g then g:write(msg .. "\n"); g:close() end
end
local function resolve()
  if fields then return fields end
  fields = {}
  local ok, err = pcall(function()
    for portname, port in pairs(manager.machine.ioport.ports) do
      for name, fld in pairs(port.fields) do
        if not dumped then log(string.format("FIELD %s | %s", portname, name)) end
        fields[name] = fld
      end
    end
  end)
  dumped = true
  if not ok then log("FIELD ERROR " .. tostring(err)) end
  log("fields resolved scenario=" .. SCENARIO)
  return fields
end
local function set(name, v)
  local f = resolve()[name]
  if f then pcall(function() f:set_value(v) end) end
end
local function pulse(start, width) return frame >= start and frame < start + width end
local function rpulse(first, period, width)
  return frame >= first and ((frame - first) % period) < width
end
log("coverage.lua loaded scenario=" .. SCENARIO .. " snap_every=" .. SNAP_EVERY)
emu.register_frame_done(function()
  frame = frame + 1
  resolve()
  if SNAP_EVERY > 0 and frame % SNAP_EVERY == 0 then
    log(string.format("snapshot frame=%d sec=%.1f", frame, frame / 59.637))
    pcall(function() manager.machine.video:snapshot() end)
  end
  if frame % 600 == 0 then log(string.format("frame=%d sec=%.1f", frame, frame / 59.637)) end
  local coin1, coin2, start1, start2 = 0, 0, 0, 0
  local p1l, p1r, p1d, p1u, p1b1, p1b2, p1b3 = 0, 0, 0, 0, 0, 0, 0
  local p2l, p2r, p2d, p2u, p2b1, p2b2, p2b3 = 0, 0, 0, 0, 0, 0, 0
  if SCENARIO == "probe" then
    if rpulse(300, 300, 10) then coin1 = 1 end
    if rpulse(360, 300, 10) then start1 = 1 end
  elseif SCENARIO == "gameplay" or SCENARIO == "gameplay2p" then
    -- coin + start around title (title ~frame 300-600 in attract probe)
    if rpulse(420, 180, 10) and frame < 1500 then coin1 = 1; if SCENARIO=="gameplay2p" then coin2 = 1 end end
    if rpulse(540, 180, 10) and frame < 1500 then start1 = 1; if SCENARIO=="gameplay2p" then start2 = 1 end end
    -- menu navigation: sweep directions + confirm buttons, phase-shifted
    if frame >= 900 and frame < 2700 then
      local g = frame - 900
      if g % 240 < 10 then p1r = 1 end
      if g % 240 >= 60 and g % 240 < 70 then p1d = 1 end
      if g % 240 >= 120 and g % 240 < 130 then p1l = 1 end
      if g % 240 >= 180 and g % 240 < 190 then p1u = 1 end
      if g % 90 == 30 then p1b1 = 1 end
      if g % 90 == 60 then p1b2 = 1 end
      if SCENARIO == "gameplay2p" then
        if g % 240 >= 30 and g % 240 < 40 then p2l = 1 end
        if g % 240 >= 150 and g % 240 < 160 then p2r = 1 end
        if g % 90 == 45 then p2b1 = 1 end
      end
    end
    -- puzzle play: move L/R, rotate both, soft-drop bursts; periodic coin/start for continue
    if frame >= 2700 then
      local g = frame - 2700
      local phase = math.floor(g / 90) % 4
      if phase == 0 then p1l = 1 elseif phase == 1 then p1r = 1
      elseif phase == 2 then p1d = 1 end
      if g % 45 == 0 then p1b1 = 1 end
      if g % 45 == 22 then p1b2 = 1 end
      if g % 180 == 90 then p1b3 = 1 end
      if SCENARIO == "gameplay2p" then
        local ph2 = math.floor((g + 45) / 90) % 4
        if ph2 == 0 then p2r = 1 elseif ph2 == 1 then p2l = 1
        elseif ph2 == 2 then p2d = 1 end
        if g % 50 == 10 then p2b1 = 1 end
        if g % 50 == 35 then p2b2 = 1 end
      end
      if g % 3600 == 1800 then coin1 = 1 end
      if g % 3600 == 1920 then start1 = 1 end
    end
  end
  set("Coin 1", coin1); set("Coin 2", coin2)
  set("1 Player Start", start1); set("2 Players Start", start2)
  set("P1 Left", p1l); set("P1 Right", p1r); set("P1 Down", p1d); set("P1 Up", p1u)
  set("P1 Button 1", p1b1); set("P1 Button 2", p1b2); set("P1 Button 3", p1b3)
  set("P2 Left", p2l); set("P2 Right", p2r); set("P2 Down", p2d); set("P2 Up", p2u)
  set("P2 Button 1", p2b1); set("P2 Button 2", p2b2); set("P2 Button 3", p2b3)
end)
