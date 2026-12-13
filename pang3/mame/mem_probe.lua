local frame=0
local log=io.open(os.getenv("PANG3_LOG"),"w")
emu.register_frame_done(function()
 frame=frame+1
 if frame==120 then
  local sp=manager.machine.devices[":maincpu"].spaces["program"]
  local function rd(a) return sp:read_u16(a) end
  log:write(string.format("before 900000=%04x 904000=%04x 908000=%04x 910000=%04x 920000=%04x\n",rd(0x900000),rd(0x904000),rd(0x908000),rd(0x910000),rd(0x920000)))
  sp:write_u16(0x904100,0xbeef)
  log:write(string.format("write beef@904100: 900100=%04x 904100=%04x 908100=%04x 910100=%04x\n",rd(0x900100),rd(0x904100),rd(0x908100),rd(0x910100)))
  sp:write_u16(0x900100,0x1234)
  log:write(string.format("write 1234@900100: 900100=%04x 904100=%04x\n",rd(0x900100),rd(0x904100)))
  log:flush()
 end
end)
