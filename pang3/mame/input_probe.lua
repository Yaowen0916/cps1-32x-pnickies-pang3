-- M2 input mapping probe: pulse each ioport field alone, read CPS input addrs.
-- Private research only.
local frame=0; local fields={}
local names={"Coin 1","Coin 2","1 Player Start","2 Players Start","Service 1",
 "P1 Left","P1 Right","P1 Down","P1 Up","P1 Shot",
 "P2 Left","P2 Right","P2 Down","P2 Up","P2 Shot"}
local log=io.open(os.getenv("PANG3_LOG") or "/tmp/pang3_input.log","w")
emu.register_frame_done(function()
 frame=frame+1
 if frame==1 then
  for pn,port in pairs(manager.machine.ioport.ports) do
   for name,fld in pairs(port.fields) do fields[name]=fld; log:write("FIELD "..pn.." | "..name.."\n") end
  end
  local sp=manager.machine.devices[":maincpu"].spaces["program"]
  log:write(string.format("baseline: 800000=%02x 800001=%02x 800018=%02x 80001a=%02x 80001c=%02x 80001e=%02x\n",
   sp:read_u8(0x800000),sp:read_u8(0x800001),sp:read_u8(0x800018),sp:read_u8(0x80001a),sp:read_u8(0x80001c),sp:read_u8(0x80001e)))
 end
 local idx=math.floor((frame-60)/10)+1
 if frame>=60 and frame%10==0 and idx>=1 and idx<=#names then
  for _,n in ipairs(names) do if fields[n] then fields[n]:set_value(n==names[idx] and 1 or 0) end end
 end
 if frame>=65 and (frame-65)%10==0 then
  local i=math.floor((frame-65)/10)+1
  if i>=1 and i<=#names then
   local sp=manager.machine.devices[":maincpu"].spaces["program"]
   log:write(string.format("%s: 800000=%02x 800001=%02x 800018=%02x 80001a=%02x 80001c=%02x 80001e=%02x\n",names[i],
    sp:read_u8(0x800000),sp:read_u8(0x800001),sp:read_u8(0x800018),sp:read_u8(0x80001a),sp:read_u8(0x80001c),sp:read_u8(0x80001e)))
   log:flush()
  end
 end
end)
