local frame=0; local fields={}
local log=io.open(os.getenv("CAP_LOG"),"w")
emu.register_frame_done(function()
 frame=frame+1
 if frame==1 then for pn,port in pairs(manager.machine.ioport.ports) do for name,fld in pairs(port.fields) do fields[name]=fld end end end
 if frame>=60 and frame<120 then fields["Coin 1"]:set_value(1) end
 if frame>=180 and frame<240 then fields["Coin 2"]:set_value(1) end
 if frame%10==0 then
  local sp=manager.machine.devices[":maincpu"].spaces["program"]
  log:write(string.format("f%d 800018=%02x\n",frame,sp:read_u8(0x800018))); log:flush()
 end
end)
