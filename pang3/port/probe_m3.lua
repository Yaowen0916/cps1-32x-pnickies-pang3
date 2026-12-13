-- Pang!3 32X M3 probe: bot input + counters + snapshots.
-- Env: P3_LOG, P3_SYMS, P3_END, P3_BOT (attract|play|play2p)
local log = io.open(os.getenv("P3_LOG"), "w")
local BOT = os.getenv("P3_BOT") or "attract"
local ENDF = tonumber(os.getenv("P3_END") or "3600") or 3600
local frame = 0
local SYM = {}
for line in io.lines(os.getenv("P3_SYMS")) do
  local n, a = line:match("^([%w_]+)=([0-9a-fA-F]+)$")
  if n then SYM[n] = tonumber(a, 16) end
end
local fields = nil
local function get_fields()
  if not fields then
    local p1 = manager.machine.ioport.ports[":ctrl1:mdpad:PAD"].fields
    local ok, p2 = pcall(function()
      return manager.machine.ioport.ports[":ctrl2:mdpad:PAD"].fields end)
    fields = { start=p1["P1 Start"], right=p1["P1 Right"], left=p1["P1 Left"],
      up=p1["P1 Up"], down=p1["P1 Down"], a=p1["P1 A"], b=p1["P1 B"], c=p1["P1 C"] }
    if ok and p2 then
      fields.start2=p2["P2 Start"]; fields.left2=p2["P2 Left"]
      fields.right2=p2["P2 Right"]; fields.down2=p2["P2 Down"]
      fields.a2=p2["P2 A"]; fields.b2=p2["P2 B"]
    end
  end
  return fields
end
local function set(name, v) local f = get_fields()[name]; if f then f:set_value(v) end end
local snaps = {}
for _, f in ipairs({600, 900, 1500, 2100, 2700, 3300, 3599, 4799, 5999}) do snaps[f] = true end
log:write(string.format("pang3 m3 probe bot=%s end=%d\n", BOT, ENDF)); log:flush()
emu.register_frame_done(function()
  frame = frame + 1
  local start, right, left, down, up, a, b, c = 0,0,0,0,0,0,0,0
  local start2, left2, right2, down2, a2, b2 = 0,0,0,0,0,0
  if BOT ~= "attract" then
    if frame >= 420 and frame < 436 then start = 1 end       -- coin+start seq
    if (BOT == "play2p" or BOT == "play2ps") and frame >= 420 and frame < 436 then start2 = 1 end
    if frame >= 900 then
      local g = frame - 900
      local ph = math.floor(g / 90) % 4
      if ph == 0 then left = 1 elseif ph == 1 then right = 1
      elseif ph == 2 then down = 1 end
      if g % 45 == 0 then a = 1 end
      if g % 45 == 22 then a = 1 end
      if g % 180 == 90 then up = 1 end
      if BOT == "play2p" then
        local ph2 = math.floor((g + 45) / 90) % 4
        if ph2 == 0 then right2 = 1 elseif ph2 == 1 then left2 = 1
        elseif ph2 == 2 then right2 = 1 end
        if g % 50 == 10 then a2 = 1 end
        if g % 50 == 35 then b2 = 1 end
      end
    end
  end
  set("start",start); set("right",right); set("left",left); set("down",down)
  set("up",up); set("a",a); set("b",b); set("c",c)
  set("start2",start2); set("left2",left2); set("right2",right2)
  set("down2",down2); set("a2",a2); set("b2",b2)
  if snaps[frame] then pcall(function() manager.machine.video:snapshot() end) end
  if frame % 600 == 0 or frame == ENDF then
    local sh = manager.machine.devices[":sega32x:32x_master_sh2"].spaces["program"]
    local function u32(n) return SYM[n] and sh:read_u32(SYM[n]) or -1 end
    log:write(string.format(
      "f=%d lframes=%d render=%d flip=%d snap=%d skip=%d slots=%d ovf=%d badcode=%d "..
      "dbg_bad=%08x gfx_bad=%d io_bad=%d missed=%d snd=%d last=%02x drop=%d "..
      "pad=%03x pad2=%03x in1=%02x in0=%02x coin=%d start=%d "..
      "ssf=%d ssftest=%d/%d ssftimeout=%d catchup=%d ee=%d/%d dirty=%d full=%d fpal=%d forg=%d prof=%d/%d/%d/%d/%d dsrc=%d/%d/%d/%d hs=%d/%d/%d pwm_trig=%d sfx=%d irqs=%d under=%d voice=%x Cpc=%06x\n",
      frame, u32("lframes"), u32("render_count"), u32("flip_count"),
      u32("snap_count"), u32("snap_skip"), u32("slot_used"), u32("slot_overflow"),
      u32("gfx_bad_code"), u32("dbg_bad"), u32("gfx_bad"), u32("io_bad"),
      u32("logic_missed_g"), u32("snd_count"), u32("snd_last") & 0xFF, u32("snd_drop"),
      u32("pad_raw"), u32("pad2_raw"), u32("pad_in1"), u32("pad_in0"),
      u32("pad_coin_pulses"), u32("pad_start_pulses"), u32("ssf_switches"), u32("ssf_test_ok"), u32("ssf_test_bad"), u32("ssf_timeout"), u32("catchup_count"), u32("ee_reads"), u32("ee_writes"), u32("dirty_cells"), u32("full_renders"), u32("full_pal"), u32("full_org"), u32("prof_hash"), u32("prof_dirty"), u32("prof_draw"), u32("prof_flip"), u32("prof_wait"), u32("dirty_s3"), u32("dirty_s2"), u32("dirty_s1"), u32("dirty_obj"), sh:read_u32(0x0603F000), sh:read_u32(0x0603F004), sh:read_u32(0x0603F008),
      u32("pwm_trig"), u32("pwm_sfx"), u32("pwm_irqs"), u32("pwm_underrun"),
      u32("pwm_voice_mask"), SYM.C_pc and sh:read_u32(SYM.C_pc) or -1))
    log:flush()
  end
end)
