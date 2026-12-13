local frame=0
emu.register_frame_done(function()
 frame=frame+1
 if frame%300==0 then
  local md=manager.machine.devices[":maincpu"]
  local msp=md.spaces["program"]
  local ma=manager.machine.devices[":sega32x:32x_master_sh2"]
  local sl=manager.machine.devices[":sega32x:32x_slave_sh2"]
  local function pc(d) local ok,v=pcall(function() return (d.state["PC"] or d.state["curpc"]).value end); return ok and v or -1 end
  print(string.format("DBG f=%d mdpc=%06x masterpc=%08x slavepc=%08x comm=%04x %04x %04x %04x %04x %04x %04x %04x",
   frame,pc(md),pc(ma),pc(sl),
   msp:read_u16(0xa15120),msp:read_u16(0xa15122),msp:read_u16(0xa15124),msp:read_u16(0xa15126),
   msp:read_u16(0xa15128),msp:read_u16(0xa1512a),msp:read_u16(0xa1512c),msp:read_u16(0xa1512e)))
 end
end)
