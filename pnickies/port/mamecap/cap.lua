local frame=0
local log=io.open(os.getenv("CAP_LOG"),"w")
emu.register_frame_done(function()
 frame=frame+1
 if frame==600 or frame==900 or frame==3600 then
  manager.machine.video:snapshot()
  log:write("frame "..frame.."\n")
  for name,reg in pairs(manager.machine.memory.regions) do
   log:write(string.format("region %s size %x\n",name,reg.size))
  end
  local r=manager.machine.memory.regions[":gfxram"]
  if r then
   local f=io.open(string.format("%s/gfxram_%d.bin",os.getenv("CAP_DIR"),frame),"wb")
   -- read via byte access
   local t={}
   for i=0,r.size-1 do t[#t+1]=string.char(r:read_u8(i)) end
   f:write(table.concat(t)); f:close()
  end
  log:flush()
 end
end)
