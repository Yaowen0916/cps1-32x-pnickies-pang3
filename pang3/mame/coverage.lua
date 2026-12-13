local SCENARIO=os.getenv("PANG3_SCENARIO") or "attract"
local LOG=os.getenv("PANG3_LOG") or "coverage.log"
local SNAP_EVERY=tonumber(os.getenv("PANG3_SNAP_EVERY") or "0") or 0
-- M2 capture: PANG3_CAP_FRAMES="600,900" PANG3_CAP_DIR=dir -> at those frames
-- snapshot + gfxram region dump + CPS regs log (same frame, for host renderer)
local frame=0
local function log(m) local g=io.open(LOG,"a"); if g then g:write(m.."\n"); g:close() end end
local CAP_DIR=os.getenv("PANG3_CAP_DIR"); local CAP={}
for s in string.gmatch(os.getenv("PANG3_CAP_FRAMES") or "","%d+") do CAP[tonumber(s)]=true end
local function capture()
 pcall(function() manager.machine.video:snapshot() end)
 local g=io.open(CAP_DIR.."/cap_regs.txt","a")
 g:write(string.format("frame %d scenario %s\n",frame,SCENARIO))
 for name,reg in pairs(manager.machine.memory.regions) do
  g:write(string.format("region %s size %s\n",name,tostring(reg.size))) end
 local sp=manager.machine.devices[":maincpu"].spaces["program"]
 for a=0x800100,0x80017e,2 do g:write(string.format("reg %06x %04x\n",a,sp:read_u16(a))) end
 g:write(string.format("in 800000 %04x 800018 %02x 80001a %02x 80001c %02x 80001e %02x 800030 %02x\n",
  sp:read_u16(0x800000),sp:read_u8(0x800018),sp:read_u8(0x80001a),sp:read_u8(0x80001c),sp:read_u8(0x80001e),sp:read_u8(0x800030)))
 g:close()
 -- CPS regs are write-only (readback 0/ffff); gfxram/wram via program space
 for _,spec in ipairs({{"gfxram",0x900000,0x30000},{"wram",0xff0000,0x10000}}) do
  local f=io.open(string.format("%s/%s_%d.bin",CAP_DIR,spec[1],frame),"wb"); local t={}
  for i=0,spec[3]-1 do t[#t+1]=string.char(sp:read_u8(spec[2]+i)) end
  f:write(table.concat(t)); f:close() end
 log("captured frame="..frame)
end
local fields=nil; local dumped=false
local function resolve()
 if fields then return fields end; fields={}
 local ok,err=pcall(function() for pn,port in pairs(manager.machine.ioport.ports) do
   for name,fld in pairs(port.fields) do if not dumped then log(string.format("FIELD %s | %s",pn,name)) end; fields[name]=fld end end end)
 dumped=true; if not ok then log("FIELD ERROR "..tostring(err)) end
 log("fields resolved scenario="..SCENARIO); return fields end
local function set(n,v) local f=resolve()[n]; if f then pcall(function() f:set_value(v) end) end end
local function rpulse(first,period,width) return frame>=first and ((frame-first)%period)<width end
log("coverage.lua loaded scenario="..SCENARIO)
emu.register_frame_done(function()
 frame=frame+1; resolve()
 if SNAP_EVERY>0 and frame%SNAP_EVERY==0 then pcall(function() manager.machine.video:snapshot() end) end
 if CAP_DIR and CAP[frame] then capture() end
 if frame%600==0 then log(string.format("frame=%d",frame)) end
 local coin1,coin2,start1,start2,p1l,p1r,p1b1,p1b2,p2l,p2r,p2b1=0,0,0,0,0,0,0,0,0,0,0
 if SCENARIO=="gameplay" or SCENARIO=="gameplay2p" then
  if rpulse(420,180,10) and frame<2400 then coin1=1; if SCENARIO=="gameplay2p" then coin2=1 end end
  if rpulse(540,180,10) and frame<2400 then start1=1; if SCENARIO=="gameplay2p" then start2=1 end end
  if frame>=900 then local g=frame-900; local ph=math.floor(g/70)%4
   if ph==0 then p1l=1 elseif ph==2 then p1r=1 end
   if g%50<8 then p1b1=1 end
   if g%130==65 then p1b2=1 end
   if SCENARIO=="gameplay2p" then if ph==1 then p2r=1 elseif ph==3 then p2l=1 end; if g%55<8 then p2b1=1 end end
   if g%3600==1800 then coin1=1 end; if g%3600==1920 then start1=1 end
  end
 end
 set("Coin 1",coin1); set("Coin 2",coin2); set("1 Player Start",start1); set("2 Players Start",start2)
 set("P1 Left",p1l); set("P1 Right",p1r); set("P1 Shot",p1b1); set("P1 Up",p1b2)
 set("P2 Left",p2l); set("P2 Right",p2r); set("P2 Shot",p2b1)
end)
