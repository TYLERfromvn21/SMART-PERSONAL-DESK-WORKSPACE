// Script Filter: da mat va quat dang bat
return msg.temperature !== undefined && msg.temperature <= 28.5 && msg.fan === true;
