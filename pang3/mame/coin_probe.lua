local frame=0; local fields={}
local log=io.open(os.getenv("PANG3_LOG"),"w")
emu.register_frame_done(function()
 frame=frame+1
 if frame==1 then for pn,port in pairs(manager.machine.ioport.ports) do
  for name,fld in pairs(port.fields) do fields[name]=fld end end end
 local sp=manager.machine.devices[":maincpu"].spaces["program"]
 if frame==60 then fields["Coin 1"]:set_value(1) end
 if frame>=60 and frame<=75 then log:write(string.format("f%d coin1held 800018=%02x\n",frame,sp:read_u8(0x800018))) end
 if frame==90 then fields["Coin 1"]:set_value(0); fields["Service Mode"]:set_value(1) end
 if frame>=90 and frame<=100 then log:write(string.format("f%d servicemode 800018=%02x\n",frame,sp:read_u8(0x800018))) end
 if frame==110 then fields["Service Mode"]:set_value(0); fields["Coin 1"]:set_value(1) end
 if frame>=110 and frame<=120 then log:write(string.format("f%d coin1again 800018=%02x\n",frame,sp:read_u8(0x800018))) end
 log:flush()
end)
